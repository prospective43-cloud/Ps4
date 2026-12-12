#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "network.h"
typedef unsigned short u_short;
typedef unsigned int u_int;
#include <orbis/libkernel.h>
#include <orbis/VideoOut.h>
#include <orbis/UserService.h>
#include <orbis/Pad.h>

#define W 1920
#define H 1080
#define FB_BYTES ((size_t)W * H * 4)
#define BUFFERS 2

typedef struct { uint8_t r,g,b; } RGB;
static const RGB BG={8,10,22}, PANEL={17,21,39}, PANEL2={23,28,49}, WHITE={239,244,255}, MUTED={133,148,177}, CYAN={70,224,239}, PURPLE={156,111,255}, PINK={239,111,195}, GREEN={105,229,177}, LINE={39,48,75};
static const uint8_t FONT[36][5]={
{0x7e,0x11,0x11,0x11,0x7e},{0x7f,0x49,0x49,0x49,0x36},{0x3e,0x41,0x41,0x41,0x22},{0x7f,0x41,0x41,0x22,0x1c},{0x7f,0x49,0x49,0x49,0x41},{0x7f,0x09,0x09,0x09,0x01},{0x3e,0x41,0x49,0x49,0x7a},{0x7f,0x08,0x08,0x08,0x7f},{0x00,0x41,0x7f,0x41,0x00},{0x20,0x40,0x41,0x3f,0x01},{0x7f,0x08,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},{0x7f,0x02,0x0c,0x02,0x7f},{0x7f,0x04,0x08,0x10,0x7f},{0x3e,0x41,0x41,0x41,0x3e},{0x7f,0x09,0x09,0x09,0x06},{0x3e,0x41,0x51,0x21,0x5e},{0x7f,0x09,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7f,0x01,0x01},{0x3f,0x40,0x40,0x40,0x3f},{0x1f,0x20,0x40,0x20,0x1f},{0x7f,0x20,0x18,0x20,0x7f},{0x63,0x14,0x08,0x14,0x63},{0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},
{0x3e,0x51,0x49,0x45,0x3e},{0x00,0x42,0x7f,0x40,0x00},{0x62,0x51,0x49,0x49,0x46},{0x22,0x49,0x49,0x49,0x36},{0x18,0x14,0x12,0x7f,0x10},{0x2f,0x49,0x49,0x49,0x31},{0x3e,0x49,0x49,0x49,0x32},{0x01,0x71,0x09,0x05,0x03},{0x36,0x49,0x49,0x49,0x36},{0x26,0x49,0x49,0x49,0x3e}
};

static int vh=-1, active=0, direct_alloc=0;
static void *vram=0;
static off_t mem_off=0;
static size_t mem_size=0;
static char *fb[BUFFERS]={0,0};
static OrbisKernelEqueue queue=0;

static uint32_t px(RGB c){ return 0x80000000u|((uint32_t)c.r<<16)|((uint32_t)c.g<<8)|c.b; }
static void rect(int x,int y,int w,int h,RGB c){
 if(x<0){w+=x;x=0;} if(y<0){h+=y;y=0;} if(x+w>W)w=W-x; if(y+h>H)h=H-y; if(w<=0||h<=0)return;
 uint32_t v=px(c);uint64_t pair=((uint64_t)v<<32)|v;uint32_t *p=(uint32_t*)fb[active];
 for(int yy=0;yy<h;yy++){uint32_t *r=p+(y+yy)*W+x;int xx=0;if(((uintptr_t)r&7u)&&w>0){r[0]=v;xx=1;}for(;xx+1<w;xx+=2)((uint64_t*)(r+xx))[0]=pair;if(xx<w)r[xx]=v;}
}
static void line(int x,int y,int w,int h,RGB c){rect(x,y,w,h,c);}
static int glyph(char c){ if(c>='a'&&c<='z')c-=32; if(c>='A'&&c<='Z')return c-'A'; if(c>='0'&&c<='9')return 26+c-'0'; return -1; }
static void txt(const char*s,int x,int y,int scale,RGB c){
 for(;*s;s++,x+=6*scale){int g=glyph(*s);if(g>=0){for(int col=0;col<5;col++){uint8_t bits=FONT[g][col];int row=0;while(row<7){while(row<7&&!(bits&(1u<<row)))row++;int begin=row;while(row<7&&(bits&(1u<<row)))row++;if(row>begin)rect(x+col*scale,y+begin*scale,scale,(row-begin)*scale,c);}}}
 else if(*s=='.')rect(x+2*scale,y+6*scale,scale,scale,c);else if(*s=='-')rect(x+1*scale,y+3*scale,4*scale,scale,c);else if(*s==':'){rect(x+2*scale,y+2*scale,scale,scale,c);rect(x+2*scale,y+6*scale,scale,scale,c);} }
}
static void panel(int x,int y,int w,int h,RGB c,RGB edge){rect(x,y,w,h,c);rect(x,y,w,2,edge);rect(x,y+h-2,w,2,edge);rect(x,y,2,h,edge);rect(x+w-2,y,2,h,edge);}
static int init_video(){
 vh=sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN,ORBIS_VIDEO_OUT_BUS_MAIN,0,0);if(vh<0)return -1;
 size_t need=BUFFERS*FB_BYTES;mem_size=(need+0x1fffff)&~(size_t)0x1fffff;
 int rc=sceKernelAllocateDirectMemory(0,sceKernelGetDirectMemorySize(),mem_size,0x200000,3,&mem_off);if(rc<0)return -2;direct_alloc=1;
 rc=sceKernelMapDirectMemory(&vram,mem_size,0x33,0,mem_off,0x200000);if(rc<0)return -3;
 fb[0]=(char*)vram;fb[1]=(char*)vram+FB_BYTES;
 OrbisVideoOutBufferAttribute a;sceVideoOutSetBufferAttribute(&a,0x80000000,1,0,W,H,W);
 rc=sceVideoOutRegisterBuffers(vh,0,(void**)fb,BUFFERS,&a);if(rc!=0)return -4;
 rc=sceKernelCreateEqueue(&queue,"nova_flip");if(rc<0)return -5;
 if(sceVideoOutAddFlipEvent(queue,vh,0)<0)return -6;
 if(sceVideoOutSetFlipRate(vh,0)<0)return -7;
 return 0;
}
static void close_video(){if(vh>=0){sceVideoOutClose(vh);vh=-1;}if(queue){sceKernelDeleteEqueue(queue);queue=0;}if(vram){sceKernelMunmap(vram,mem_size);vram=0;}if(direct_alloc){sceKernelReleaseDirectMemory(mem_off,mem_size);direct_alloc=0;}}
static int flip(int64_t id){if(sceVideoOutSubmitFlip(vh,active,1,id)<0)return -1;for(;;){OrbisVideoOutFlipStatus s={0};if(sceVideoOutGetFlipStatus(vh,&s)<0)return -1;if(s.flipArg==id)break;OrbisKernelEvent e;int n=0;OrbisKernelUseconds t=1000000;if(sceKernelWaitEqueue(queue,&e,1,&n,&t)!=0)return -1;}active=(active+1)%BUFFERS;return 0;}

static void background(int tick){
 (void)tick;
 rect(0,0,W,H,BG);
 /* Static stars: no animation means the UI can sleep between input events. */
 for(int i=0;i<28;i++){int x=(i*173)%W;int y=(i*97)%H;rect(x,y,2,2,(i%3)?LINE:PURPLE);}
 rect(0,0,12,H,PURPLE);rect(12,0,4,H,CYAN);
}
static void logo(int x,int y){rect(x+18,y,8,46,CYAN);rect(x+26,y,32,8,CYAN);rect(x+26,y+19,24,8,PURPLE);rect(x+26,y+38,32,8,PINK);rect(x+58,y+8,8,30,CYAN);}
static void nav_item(int y,const char*label,int selected){RGB c=selected?CYAN:MUTED;if(selected){rect(46,y-12,4,42,PURPLE);rect(62,y-10,250,38,PANEL2);}txt(label,82,y,2,c);}
static void draw_home(int tick,int page){
 background(tick);
 rect(40,38,330,1004,PANEL);
 logo(72,68);txt("NOVA",154,73,4,WHITE);txt("PLAY BEYOND",156,108,1,CYAN);
 line(68,170,270,2,LINE);
 txt("WORKSPACE",78,205,1,MUTED);
 nav_item(252,"HOME",page==0);nav_item(318,"AI STUDIO",page==1);nav_item(384,"WAVE MUSIC",page==2);nav_item(450,"LIBRARY",page==3);nav_item(516,"SETTINGS",page==4);
 panel(68,900,274,104,PANEL2,LINE);rect(88,922,10,10,GREEN);txt("SYSTEM READY",112,920,1,GREEN);txt("PS4 HOMEbrew",88,950,1,MUTED);
 txt("NOVA / PERSONAL CONSOLE",420,62,2,MUTED);txt("YOUR WORLD. ONE PLACE.",420,112,4,WHITE);
 txt("A NEW SPACE FOR EVERYTHING YOU DO.",424,162,2,CYAN);
 panel(420,222,1438,354,PANEL,PURPLE);
 rect(420,222,1438,6,PURPLE);
 txt(page==0?"WELCOME BACK, PLAYER":page==1?"NOVA AI STUDIO":page==2?"WAVE MUSIC":page==3?"YOUR LIBRARY":"CONTROL CENTER",472,270,3,WHITE);
 txt(page==0?"THINK BIGGER. EXPLORE FURTHER.":page==1?"ONE SPACE. MANY INTELLIGENCES.":page==2?"YOUR SOUNDTRACK STARTS HERE.":page==3?"YOUR CONTENT, BEAUTIFULLY ORGANIZED.":"MAKE NOVA YOURS.",474,322,2,CYAN);
 txt(page==0?"A smarter layer for your PlayStation.":page==1?"AI WEB COMPANION IS AVAILABLE IN REPO.":page==2?"OFFICIAL YOUTUBE PLAYER IS IN WEB COMPANION.":page==3?"Saved chats, favorites and playlists will live here.":"Tune the experience and provider connections.",474,372,2,MUTED);
 panel(474,438,280,70,PANEL2,LINE);txt("X  OPEN MODULE",496,462,2,WHITE);
 panel(776,438,280,70,PANEL2,LINE);txt("O  BACK / HOME",798,462,2,WHITE);
 /* Feature tiles */
 panel(420,616,448,270,PANEL,CYAN);rect(420,616,448,5,CYAN);txt("01 / INTELLIGENCE",456,654,2,CYAN);txt("AI STUDIO",456,710,3,WHITE);txt("Cloud chat, model choice",456,762,2,MUTED);txt("and saved conversations.",456,794,2,MUTED);
 panel(892,616,448,270,PANEL,PURPLE);rect(892,616,448,5,PURPLE);txt("02 / SOUND",928,654,2,PURPLE);txt("WAVE MUSIC",928,710,3,WHITE);txt("Discover streams and keep",928,762,2,MUTED);txt("your playlists in one place.",928,794,2,MUTED);
 panel(1364,616,494,270,PANEL,PINK);rect(1364,616,494,5,PINK);txt("03 / COLLECTION",1400,654,2,PINK);txt("YOUR LIBRARY",1400,710,3,WHITE);txt("A home for your saved",1400,762,2,MUTED);txt("sessions and favorites.",1400,794,2,MUTED);
 panel(1364,900,494,58,PANEL2,LINE);txt(nexus_status,1390,910,1,strstr(nexus_status,"ONLINE")?GREEN:PINK);char stats[96];snprintf(stats,sizeof(stats),"AI %d  MEM %d  WAVE %d  MIX %d",nexus_chats,nexus_memories,nexus_tracks,nexus_playlists);txt(stats,1390,934,1,WHITE);
 txt("L1 / R1 OR LEFT / RIGHT TO NAVIGATE",420,956,1,MUTED);txt("NOVA NEXUS 6.2",1530,980,1,MUTED);
}

static const char *TRACKS[][2]={
 {"LOSE YOURSELF","EMINEM"},
 {"WITHOUT ME","EMINEM"},
 {"MOCKINGBIRD","EMINEM"},
 {"DIAMONDS","RIHANNA"},
 {"UMBRELLA","RIHANNA"},
 {"ONLY GIRL","RIHANNA"}
};
static int track_index=0, music_playing=0, music_volume=72;
static void draw_music(int tick){
 background(tick);
 txt("NOVA / WAVE MUSIC",72,58,2,CYAN);
 txt("THE SOUND OF YOUR WORLD",72,112,4,WHITE);
 txt("MUSIC PLAYER EXPERIENCE",76,166,1,MUTED);
 panel(72,220,1120,650,PANEL,PURPLE);
 /* Album-art inspired visual, generated from shapes rather than copyrighted artwork. */
 rect(112,270,430,430,(RGB){25,13,48});
 for(int i=0;i<9;i++){int inset=i*22;rect(132+inset,290+inset,390-inset*2,390-inset*2,(i%2)?PURPLE:PINK);}
 rect(305,440,34,150,CYAN);rect(339,440,34,34,CYAN);rect(339,505,34,34,PURPLE);rect(339,556,34,34,PINK);rect(373,474,34,116,CYAN);
 txt("NOW SELECTED",600,292,1,CYAN);
 txt(TRACKS[track_index][0],600,350,4,WHITE);
 txt(TRACKS[track_index][1],604,420,3,PURPLE);
 txt("WAVE QUEUE / DEMO CATALOG",604,476,1,MUTED);
 rect(604,535,520,5,LINE);rect(604,535,(tick%520),5,CYAN);
 txt("00:00",604,560,1,MUTED);txt("SOURCE NOT CONNECTED",856,560,1,PINK);
 panel(600,620,140,72,PANEL2,CYAN);txt("L1 PREV",620,646,1,WHITE);
 panel(758,620,170,72,PANEL2,PURPLE);txt(music_playing?"PAUSE":"PLAY",790,646,2,WHITE);
 panel(946,620,140,72,PANEL2,CYAN);txt("R1 NEXT",966,646,1,WHITE);
 txt("VOLUME",604,744,1,MUTED);rect(700,746,360,8,LINE);rect(700,746,music_volume*3,8,PURPLE);
 txt("L2 / R2 ADJUST",604,780,1,MUTED);
 panel(1230,220,620,650,PANEL,LINE);
 txt("UP NEXT",1270,270,2,CYAN);
 for(int i=0;i<5;i++){int k=(track_index+i+1)%6;int yy=340+i*94;rect(1270,yy-18,520,1,LINE);txt(TRACKS[k][0],1290,yy,2,WHITE);txt(TRACKS[k][1],1292,yy+34,1,MUTED);}
 txt("CONTROLS",1270,790,1,PURPLE);
 txt("L1 / R1  PREVIOUS / NEXT",1270,824,1,MUTED);
 txt("CROSS  PLAY / PAUSE",1270,850,1,MUTED);
 txt("NOTE: ONLINE MUSIC PROVIDER IS NOT YET CONNECTED.",72,930,1,PINK);
 txt("NOVA  /  WAVE MUSIC",1510,990,1,MUTED);
}

static int selected_row=0;
static char network_status[64]="NOT CHECKED";
static char latest_answer[520]="NO RESPONSE SYNCED YET";
static char latest_title[100]="NOVA COMPANION";
static int nexus_chats=0,nexus_memories=0,nexus_tracks=0,nexus_playlists=0;
static char nexus_status[48]="NOT SYNCED";
static int json_int_field(const char *json,const char *field){
 char key[64];snprintf(key,sizeof(key),"\"%s\":",field);
 const char *p=strstr(json,key);if(!p)return 0;p+=strlen(key);
 while(*p==' ')p++;return (*p>='0'&&*p<='9')?atoi(p):0;
}
static void sync_nexus(void){
 mkdir("/data/nova",0777);
 char base[256]={0},token[512]={0},url[320]={0},reply[4096]={0};int code=0;
 FILE *fp=fopen("/data/nova/backend.url","r");
 if(!fp){strncpy(nexus_status,"BACKEND URL MISSING",sizeof(nexus_status)-1);return;}
 if(!fgets(base,sizeof(base),fp)){fclose(fp);strncpy(nexus_status,"BACKEND URL EMPTY",sizeof(nexus_status)-1);return;}fclose(fp);
 base[strcspn(base,"\r\n")]=0;if(!base[0]){strncpy(nexus_status,"BACKEND URL EMPTY",sizeof(nexus_status)-1);return;}
 fp=fopen("/data/nova/backend.token","r");
 if(!fp){strncpy(nexus_status,"DEVICE TOKEN MISSING",sizeof(nexus_status)-1);return;}
 if(!fgets(token,sizeof(token),fp)){fclose(fp);strncpy(nexus_status,"DEVICE TOKEN EMPTY",sizeof(nexus_status)-1);return;}fclose(fp);
 token[strcspn(token,"\r\n")]=0;
 snprintf(url,sizeof(url),"%s%sapi/overview",base,(base[strlen(base)-1]=='/')?"":"/");
 int r=nova_net_get_auth(url,token,reply,sizeof(reply),&code);
 if(r!=0||code!=200){snprintf(nexus_status,sizeof(nexus_status),"LINK ERROR HTTP %d",code);return;}
 nexus_chats=json_int_field(reply,"conversations");nexus_memories=json_int_field(reply,"memories");
 nexus_tracks=json_int_field(reply,"savedTracks");nexus_playlists=json_int_field(reply,"playlists");
 strncpy(nexus_status,"NEXUS ONLINE",sizeof(nexus_status)-1);
}
static char native_prompt[256]="";
static size_t native_prompt_len=0;
static int native_key=0;
static int native_shift=0;
static char native_conversation_id[80]="";
static const char native_keys[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .,?!";
static const int native_key_count=(int)(sizeof(native_keys)-1);
static void json_unescape_field(const char *reply,const char *field,char *out,size_t cap){
 char key[64];snprintf(key,sizeof(key),"\"%s\":\"",field);
 const char *p=strstr(reply,key);if(!p){if(cap)out[0]=0;return;}p+=strlen(key);
 size_t n=0;while(*p&&*p!='"'&&n+1<cap){
  if(*p=='\\'&&p[1]){p++;char ch=*p++;if(ch=='n')out[n++]=' ';else if(ch=='r'){}else if(ch=='t')out[n++]=' ';else if(ch=='u'&&p[0]&&p[1]&&p[2]&&p[3]){p+=4;out[n++]='?';}else out[n++]=ch;}
  else out[n++]=*p++;
 }out[n]=0;
}
static void send_native_prompt(void){
 if(!native_prompt_len){strncpy(network_status,"TYPE A MESSAGE FIRST",sizeof(network_status)-1);return;}
 char base[256]={0},token[512]={0},url[320]={0},body[1024]={0},reply[8192]={0};int code=0;
 FILE *fp=fopen("/data/nova/backend.url","r");
 if(!fp){strncpy(network_status,"BACKEND URL FILE MISSING",sizeof(network_status)-1);return;}
 if(!fgets(base,sizeof(base),fp)){fclose(fp);strncpy(network_status,"BACKEND URL EMPTY",sizeof(network_status)-1);return;}fclose(fp);
 base[strcspn(base,"\r\n")]=0;if(!base[0]){strncpy(network_status,"BACKEND URL EMPTY",sizeof(network_status)-1);return;}
 fp=fopen("/data/nova/backend.token","r");
 if(!fp){strncpy(network_status,"DEVICE TOKEN MISSING",sizeof(network_status)-1);return;}
 if(!fgets(token,sizeof(token),fp)){fclose(fp);strncpy(network_status,"DEVICE TOKEN EMPTY",sizeof(network_status)-1);return;}fclose(fp);
 token[strcspn(token,"\r\n")]=0;
 char escaped[768];size_t j=0;
 for(size_t i=0;i<native_prompt_len&&j+3<sizeof(escaped);i++){unsigned char ch=(unsigned char)native_prompt[i];if(ch=='"'||ch=='\\')escaped[j++]='\\';if(ch>=32)escaped[j++]=(char)ch;}
 escaped[j]=0;
 if(native_conversation_id[0])snprintf(body,sizeof(body),"{\"conversationId\":\"%s\",\"messages\":[{\"role\":\"user\",\"content\":\"%s\"}]}",native_conversation_id,escaped);
 else snprintf(body,sizeof(body),"{\"messages\":[{\"role\":\"user\",\"content\":\"%s\"}]}",escaped);
 snprintf(url,sizeof(url),"%s%sapi/chat",base,(base[strlen(base)-1]=='/')?"":"/");
 strncpy(network_status,"SENDING TO NOVA AI...",sizeof(network_status)-1);
 int r=nova_net_post_json(url,token,body,reply,sizeof(reply),&code);
 if(r!=0||code!=200){snprintf(network_status,sizeof(network_status),"AI REQUEST FAILED HTTP %d",code);return;}
 json_unescape_field(reply,"id",native_conversation_id,sizeof(native_conversation_id));
 json_unescape_field(reply,"answer",latest_answer,sizeof(latest_answer));
 strncpy(latest_title,"NOVA / NATIVE CHAT",sizeof(latest_title)-1);
 fp=fopen("/data/nova/conversation.id","w");if(fp){fputs(native_conversation_id,fp);fclose(fp);}
 native_prompt[0]=0;native_prompt_len=0;
 strncpy(network_status,"AI RESPONSE RECEIVED",sizeof(network_status)-1);
}

static void txt_wrap(const char *s,int x,int y,int max_chars,int max_lines,RGB c){
 const char *p=s;
 for(int line=0;line<max_lines&&*p;line++){
  char out[196];int n=0,last_space=-1;
  while(*p&&n<max_chars){if(*p==' '||*p=='\t')last_space=n;out[n++]=*p++;if(*p==' '&&n>=max_chars-12&&last_space>=0)break;}
  if(*p&&n>=max_chars&&last_space>0){p-=n-last_space;n=last_space;}
  while(n>0&&out[n-1]==' ')n--;out[n]=0;
  txt(out,x,y+line*24,1,c);
  while(*p==' ')p++;
 }
}
static void sync_latest(void){
 mkdir("/data/nova",0777);
 char base[256]={0},token[512]={0},url[320]={0},reply[8192]={0};int code=0;
 FILE *fp=fopen("/data/nova/backend.url","r");
 if(!fp){strncpy(network_status,"BACKEND URL FILE MISSING",sizeof(network_status)-1);return;}
 if(!fgets(base,sizeof(base),fp)){fclose(fp);strncpy(network_status,"BACKEND URL EMPTY",sizeof(network_status)-1);return;}fclose(fp);
 base[strcspn(base,"\r\n")]=0;if(!base[0]){strncpy(network_status,"BACKEND URL EMPTY",sizeof(network_status)-1);return;}
 fp=fopen("/data/nova/backend.token","r");
 if(!fp){strncpy(network_status,"DEVICE LINK TOKEN MISSING",sizeof(network_status)-1);return;}
 if(!fgets(token,sizeof(token),fp)){fclose(fp);strncpy(network_status,"DEVICE TOKEN EMPTY",sizeof(network_status)-1);return;}fclose(fp);
 token[strcspn(token,"\r\n")]=0;
 snprintf(url,sizeof(url),"%s%sapi/native/latest",base,(base[strlen(base)-1]=='/')?"":"/");
 int r=nova_net_get_auth(url,token,reply,sizeof(reply),&code);
 if(r!=0||code!=200){snprintf(network_status,sizeof(network_status),"SYNC ERROR HTTP %d",code);return;}
 const char *p=strstr(reply,"\"title\":\"");
 if(p){p+=9;size_t n=0;while(*p&&*p!='"'&&n+1<sizeof(latest_title)){if(*p=='\\'&&p[1])p++;latest_title[n++]=*p++;}latest_title[n]=0;}
 p=strstr(reply,"\"answer\":\"");
 if(!p){strncpy(network_status,"NO ANSWER FIELD",sizeof(network_status)-1);return;}
 p+=10;size_t n=0;
 while(*p&&*p!='"'&&n+1<sizeof(latest_answer)){
  if(*p=='\\'&&p[1]){p++;char ch=*p++;if(ch=='n')latest_answer[n++]=' ';else if(ch=='r'){}else if(ch=='t')latest_answer[n++]=' ';else latest_answer[n++]=ch;}
  else latest_answer[n++]=*p++;
 }
 latest_answer[n]=0;strncpy(network_status,"LATEST RESPONSE SYNCED",sizeof(network_status)-1);
}
static int setting_values[6]={0,1,0,1,1,0};
static const char *setting_states[6]={"NOT LINKED","USER CONTROLLED","NOT CONNECTED","VIOLET NEON","DUALSHOCK 4","NOVA 6.1"};
static int screen_rows(int page){return page==4?6:5;}
static void move_selection(int delta,int page){int n=screen_rows(page);selected_row=(selected_row+delta+n)%n;}
static void nova_header(const char *name,int tick){background(tick);logo(58,42);txt("NOVA",142,52,3,WHITE);txt(name,360,66,2,CYAN);rect(360,100,1480,2,LINE);txt("NOVA 6.1 / PERSONAL CONSOLE",1450,56,1,MUTED);}
static void draw_ai32(int t){
 nova_header("AI COMPANION / MEMORY STUDIO",t);
 panel(54,142,440,850,PANEL,LINE);txt("YOUR COMPANION",90,184,2,CYAN);txt("LONG-TERM MEMORY",90,244,2,WHITE);
 const char *m[]={"SYNC LATEST RESPONSE","CONVERSATION HISTORY","MEMORY COLLECTION","MODEL AND ACCOUNT","PRIVATE NOTES"};
 for(int i=0;i<5;i++){int y=310+i*105;panel(82,y,380,78,PANEL2,i==selected_row?PURPLE:LINE);txt(m[i],104,y+29,1,i==selected_row?WHITE:MUTED);}
 panel(530,142,1320,620,PANEL,PURPLE);txt("A CONVERSATION THAT CAN CONTINUE",580,190,2,WHITE);
 panel(580,246,1160,112,PANEL2,LINE);txt("NOVA MEMORY ENGINE",610,270,1,CYAN);txt("PHONE COMPANION / CHATGPT ACCOUNT SESSION",610,310,2,WHITE);
 panel(580,388,1160,112,PANEL2,LINE);txt("YOUR CONTROL",610,412,1,PINK);txt("Review, edit, export or erase stored memories.",610,452,2,WHITE);
 panel(580,548,1160,150,(RGB){25,18,48},PURPLE);txt("LATEST AI RESPONSE / PRESS X TO SYNC",610,578,1,CYAN);txt("STATUS:",610,630,1,MUTED);txt(network_status,690,630,1,PINK);
 panel(530,792,1320,200,PANEL,LINE);txt("LATEST AI RESPONSE",580,820,1,CYAN);txt(latest_title,580,846,1,PURPLE);txt_wrap(latest_answer,580,872,180,3,WHITE);txt("PROMPT INPUT IS BELOW / TRIANGLE SENDS",580,972,1,MUTED);
 panel(530,710,1320,64,PANEL2,CYAN);txt("PROMPT:",560,732,1,CYAN);txt(native_prompt,650,732,1,WHITE);
 panel(530,590,1320,100,PANEL,LINE);txt("DUALSHOCK KEYBOARD",560,606,1,PURPLE);
 for(int i=0;i<native_key_count;i++){int x=560+(i%18)*70,y=638+(i/18)*22; if(i==native_key)rect(x-3,y-3,54,20,PURPLE);char ch[2]={native_keys[i],0};if(native_shift&&ch[0]>='A'&&ch[0]<='Z')ch[0]=(char)(ch[0]+32);txt(ch,x,y,1,WHITE);} txt("L2 SHIFT / L3 NEW CHAT / R3 CLEAR",1300,606,1,MUTED);
}
static void draw_music32(int t){
 nova_header("WAVE MUSIC / YOUTUBE MUSIC",t);
 panel(54,142,1180,760,PANEL,PURPLE);txt("YOUR SOUNDTRACK",100,188,3,WHITE);panel(100,260,350,350,(RGB){28,14,54},PURPLE);
 for(int i=0;i<7;i++){int q=i*22;rect(130+q,290+q,290-q*2,290-q*2,(i&1)?PURPLE:PINK);}
 txt("YOUTUBE",530,290,2,CYAN);txt("MUSIC",530,342,4,WHITE);txt("PHONE-LINKED PLAYER",530,414,2,CYAN);
 txt("Playback runs in the official YouTube companion.",530,490,2,MUTED);txt("NATIVE PS4 AUDIO ROUTING IS NOT AVAILABLE YET.",530,526,2,PINK);
 char waveStats[100];snprintf(waveStats,sizeof(waveStats),"SAVED TRACKS: %d    PLAYLISTS: %d",nexus_tracks,nexus_playlists);txt(waveStats,530,566,1,WHITE);
 panel(530,610,590,82,PANEL2,CYAN);txt("CONNECT PROVIDER",560,638,2,WHITE);
 panel(100,690,1020,140,PANEL2,LINE);txt("PLAYER CONTROLS",140,720,1,CYAN);txt("PREVIOUS   PLAY / PAUSE   NEXT",140,770,2,WHITE);
 panel(1270,142,580,760,PANEL,LINE);txt("YOUR MIX",1320,190,3,WHITE);txt("ARTIST SHORTCUTS",1320,260,1,CYAN);
 const char *a[]={"EMINEM","RIHANNA","THE WEEKND","LINKIN PARK","DAFT PUNK"};
 for(int i=0;i<5;i++){int y=320+i*92;panel(1310,y,490,68,PANEL2,i==selected_row?PURPLE:LINE);txt(a[i],1340,y+24,2,i==selected_row?WHITE:MUTED);}
 txt("PHONE PLAYER: OPEN NOVA BACKEND /PLAYER",80,960,2,PINK);txt("R1 ON HOME: SYNC NEXUS STATUS",80,988,1,MUTED);
}
static void draw_library32(int t){
 nova_header("LIBRARY / YOUR COLLECTION",t);
 const char *n[]={"SAVED AI CONVERSATIONS","MEMORY COLLECTION","WAVE PLAYLISTS","FAVORITE ARTISTS","RECENT ACTIVITY"};
 for(int i=0;i<5;i++){int x=70+(i%3)*610,y=170+(i/3)*360;panel(x,y,560,290,PANEL,i==selected_row?PURPLE:LINE);txt("0",x+36,y+35,3,CYAN);txt(n[i],x+36,y+115,2,WHITE);txt("COLLECTION NOT POPULATED",x+36,y+190,1,MUTED);}
}
static void draw_settings32(int t){
 nova_header("SETTINGS / CONTROL CENTER",t);
 const char *n[]={"NOVA ACCOUNT / NETWORK","MEMORY AND PRIVACY","YOUTUBE MUSIC","VISUAL EXPERIENCE","CONTROLLER AND INPUT","ABOUT NOVA 6.1"};
 for(int i=0;i<6;i++){int y=150+i*135;panel(90,y,1720,100,PANEL,i==selected_row?PURPLE:LINE);txt(n[i],140,y+36,2,i==selected_row?WHITE:MUTED);txt(setting_states[i],1320,y+40,1,(i==selected_row)?CYAN:MUTED);}
 txt("X TO TOGGLE LOCAL PREFERENCE  /  UP DOWN TO SELECT",100,1000,1,CYAN);
}

int main(){
 mkdir("/data/nova",0777);FILE *state=fopen("/data/nova/conversation.id","r");if(state){if(fgets(native_conversation_id,sizeof(native_conversation_id),state))native_conversation_id[strcspn(native_conversation_id,"\r\n")]=0;fclose(state);}
 int uid=-1,pad=-1;OrbisUserServiceInitializeParams up;up.priority=ORBIS_KERNEL_PRIO_FIFO_LOWEST;
 int us=sceUserServiceInitialize(&up)==0;if(us)sceUserServiceGetInitialUser(&uid);
 int ps=scePadInit()==0;if(ps&&uid>=0)pad=scePadOpen(uid,ORBIS_PAD_PORT_TYPE_STANDARD,0,0);
 int rc=init_video();if(rc){close_video();if(pad>=0)scePadClose(pad);if(us)sceUserServiceTerminate();return 1;}
 int page=0,opened=0,dirty=1;uint32_t previous=0;int64_t frame=1;selected_row=0;sync_nexus();
 for(;;){
  OrbisPadData d={0};if(pad>=0)scePadReadState(pad,&d);
  uint32_t b=d.buttons,pressed=b&~previous;previous=b;
  if(pressed)dirty=1;
  if(!opened){
   if(pressed&ORBIS_PAD_BUTTON_LEFT)page=(page+4)%5;
   if(pressed&ORBIS_PAD_BUTTON_RIGHT)page=(page+1)%5;
   if(pressed&ORBIS_PAD_BUTTON_R1)sync_nexus();
   if(pressed&ORBIS_PAD_BUTTON_UP)page=(page+4)%5;
   if(pressed&ORBIS_PAD_BUTTON_DOWN)page=(page+1)%5;
   if(pressed&ORBIS_PAD_BUTTON_CROSS){opened=1;selected_row=0;}
  }else{
   if(pressed&ORBIS_PAD_BUTTON_CIRCLE){opened=0;selected_row=0;}
   if(page!=1){if(pressed&ORBIS_PAD_BUTTON_UP)move_selection(-1,page);if(pressed&ORBIS_PAD_BUTTON_DOWN)move_selection(1,page);}
   if(page==2){
    if(pressed&ORBIS_PAD_BUTTON_LEFT)track_index=(track_index+5)%6;
    if(pressed&ORBIS_PAD_BUTTON_RIGHT)track_index=(track_index+1)%6;
    if(pressed&ORBIS_PAD_BUTTON_CROSS)music_playing=!music_playing;
   }else if(page==1){
    if(pressed&ORBIS_PAD_BUTTON_LEFT)native_key=(native_key+native_key_count-1)%native_key_count;
    if(pressed&ORBIS_PAD_BUTTON_RIGHT)native_key=(native_key+1)%native_key_count;
    if(pressed&ORBIS_PAD_BUTTON_UP)native_key=(native_key-18+native_key_count)%native_key_count;
    if(pressed&ORBIS_PAD_BUTTON_DOWN)native_key=(native_key+18)%native_key_count;
    if((pressed&ORBIS_PAD_BUTTON_CROSS)&&native_prompt_len+1<200){char ch=native_keys[native_key];if(native_shift&&ch>='A'&&ch<='Z')ch=(char)(ch+32);native_prompt[native_prompt_len++]=ch;native_prompt[native_prompt_len]=0;}
    if((pressed&ORBIS_PAD_BUTTON_SQUARE)&&native_prompt_len){native_prompt[--native_prompt_len]=0;}
    if(pressed&ORBIS_PAD_BUTTON_TRIANGLE)send_native_prompt();
    if((pressed&ORBIS_PAD_BUTTON_L1)&&native_prompt_len){native_prompt[--native_prompt_len]=0;}
    if((pressed&ORBIS_PAD_BUTTON_R1))sync_latest();
    if((pressed&ORBIS_PAD_BUTTON_L2))native_shift=!native_shift;
    if((pressed&ORBIS_PAD_BUTTON_L3)){native_conversation_id[0]=0;FILE *state=fopen("/data/nova/conversation.id","w");if(state)fclose(state);latest_answer[0]=0;strncpy(latest_title,"NEW CONVERSATION",sizeof(latest_title)-1);strncpy(network_status,"NEW CHAT READY",sizeof(network_status)-1);}
    if((pressed&ORBIS_PAD_BUTTON_R3)){native_prompt[0]=0;native_prompt_len=0;}
   }
   else if(page==4 && (pressed&ORBIS_PAD_BUTTON_CROSS)){
    setting_values[selected_row]=!setting_values[selected_row];
    if(selected_row==3)setting_states[3]=setting_values[3]?"VIOLET NEON":"DIM MODE";
    else if(selected_row==4)setting_states[4]=setting_values[4]?"DUALSHOCK 4":"SIMPLE INPUT";
    else if(selected_row==1)setting_states[1]=setting_values[1]?"USER CONTROLLED":"PRIVACY REVIEW";
   }
  }
  if(dirty){
   if(!opened)draw_home((int)frame,page);
   else if(page==1)draw_ai32((int)frame);
   else if(page==2)draw_music32((int)frame);
   else if(page==3)draw_library32((int)frame);
   else if(page==4)draw_settings32((int)frame);
   else draw_home((int)frame,page);
   if(opened){panel(1600,950,230,58,PANEL2,LINE);txt("O BACK",1640,970,1,WHITE);}
   if(flip(frame)!=0)break;
   frame++;dirty=0;
  }
  /* Poll controller at 125 Hz; render and flip only after actual input. */
  sceKernelUsleep(8000);
 }
 nova_net_term();close_video();if(pad>=0)scePadClose(pad);if(us)sceUserServiceTerminate();return 0;
}
