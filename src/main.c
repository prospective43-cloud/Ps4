#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include "network.h"
#include "discovery.h"
typedef unsigned short u_short;
typedef unsigned int u_int;
#include <orbis/libkernel.h>
#include <orbis/VideoOut.h>
#include <orbis/UserService.h>
#include <orbis/Pad.h>
#include <orbis/SystemService.h>

#define W 1920
#define H 1080
#define NOVA_MOD_SYSTEM_SERVICE 0x80000010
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
extern int32_t sceSysmoduleLoadModuleInternal(uint32_t moduleId);
static int nova_active_user_id=-1;
/* ABI layout from OpenOrbis _types/sys_service.h, declared locally for C compatibility. */
typedef struct {
 uint32_t size;
 uint32_t user_id;
 uint32_t app_opt;
 uint64_t crash_report;
 int32_t launch_check_flag;
} NovaLncAppParam;

/* A tiny persistent boot trace makes launch failures diagnosable over FTP. */
static void boot_mark(const char *stage){
 FILE *log=fopen("/data/nova/boot.log","a");
 if(log){fprintf(log,"%s\n",stage);fflush(log);fclose(log);}
}

/* Keep device credentials private and replace them atomically. */
static int save_private_text(const char *path,const char *value){
 char temporary[384];
 int n=snprintf(temporary,sizeof(temporary),"%s.tmp",path);
 if(n<0||(size_t)n>=sizeof(temporary))return -1;
 FILE *fp=fopen(temporary,"w");
 if(!fp)return -2;
 int failed=0;
 if(fputs(value,fp)==EOF||fputc('\n',fp)==EOF)failed=1;
 if(fflush(fp)!=0)failed=1;
 if(fclose(fp)!=0)failed=1;
 if(failed){unlink(temporary);return -3;}
 if(chmod(temporary,0600)!=0){unlink(temporary);return -4;}
 if(rename(temporary,path)!=0){unlink(temporary);return -5;}
 return 0;
}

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
 if(sceVideoOutSetFlipRate(vh,0)<0)boot_mark("flip-rate override unavailable; keeping system default");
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
static int nexus_chats=0,nexus_memories=0,nexus_tracks=0,nexus_playlists=0;
static char nexus_status[48]="PRESS R1 TO SYNC";
static void draw_home(int tick,int page){
 background(tick);
 rect(40,38,330,1004,PANEL);
 logo(72,68);txt("NOVA",154,73,4,WHITE);txt("PLAY BEYOND",156,108,1,CYAN);
 line(68,170,270,2,LINE);
 txt("WORKSPACE",78,205,1,MUTED);
 nav_item(252,"HOME",page==0);nav_item(318,"AI STUDIO",page==1);nav_item(384,"WAVE MUSIC",page==2);nav_item(450,"LIBRARY",page==3);nav_item(516,"SETTINGS",page==4);
 panel(68,900,274,104,PANEL2,LINE);rect(88,922,10,10,GREEN);txt("LOCAL SHELL READY",112,920,1,GREEN);txt("PS4 HOMEbrew",88,950,1,MUTED);
 txt("NOVA / PERSONAL CONSOLE",420,62,2,MUTED);txt("YOUR WORLD. ONE PLACE.",420,112,4,WHITE);
 txt("A NEW SPACE FOR EVERYTHING YOU DO.",424,162,2,CYAN);
 panel(420,222,1438,354,PANEL,PURPLE);
 rect(420,222,1438,6,PURPLE);
 txt(page==0?"WELCOME BACK, PLAYER":page==1?"NOVA AI STUDIO":page==2?"WAVE MUSIC":page==3?"YOUR LIBRARY":"CONTROL CENTER",472,270,3,WHITE);
 txt(page==0?"THINK BIGGER. EXPLORE FURTHER.":page==1?"ONE SPACE. MANY INTELLIGENCES.":page==2?"YOUR SOUNDTRACK STARTS HERE.":page==3?"YOUR CONTENT, BEAUTIFULLY ORGANIZED.":"MAKE NOVA YOURS.",474,322,2,CYAN);
 txt(page==0?"A smarter layer for your PlayStation.":page==1?"AI COMPANION RUNS ON YOUR PHONE.":page==2?"OFFICIAL YOUTUBE PLAYER IS IN WEB COMPANION.":page==3?"Live AI, memory and Wave collection counts.":"Tune the experience and provider connections.",474,372,2,MUTED);
 panel(474,438,280,70,PANEL2,LINE);txt("X  OPEN MODULE",496,462,2,WHITE);
 panel(776,438,280,70,PANEL2,LINE);txt("O  BACK / HOME",798,462,2,WHITE);
 /* Feature tiles */
 panel(420,616,448,270,PANEL,CYAN);rect(420,616,448,5,CYAN);txt("01 / INTELLIGENCE",456,654,2,CYAN);txt("AI STUDIO",456,710,3,WHITE);txt("Cloud chat, model choice",456,762,2,MUTED);txt("and saved conversations.",456,794,2,MUTED);
 panel(892,616,448,270,PANEL,PURPLE);rect(892,616,448,5,PURPLE);txt("02 / SOUND",928,654,2,PURPLE);txt("WAVE MUSIC",928,710,3,WHITE);txt("Discover streams and keep",928,762,2,MUTED);txt("your playlists in one place.",928,794,2,MUTED);
 panel(1364,616,494,270,PANEL,PINK);rect(1364,616,494,5,PINK);txt("03 / COLLECTION",1400,654,2,PINK);txt("YOUR LIBRARY",1400,710,3,WHITE);txt("A home for your saved",1400,762,2,MUTED);txt("sessions and favorites.",1400,794,2,MUTED);
 panel(1364,900,494,58,PANEL2,LINE);txt(nexus_status,1390,910,1,strstr(nexus_status,"ONLINE")?GREEN:PINK);char stats[96];snprintf(stats,sizeof(stats),"AI %d  MEM %d  WAVE %d  MIX %d",nexus_chats,nexus_memories,nexus_tracks,nexus_playlists);txt(stats,1390,934,1,WHITE);
 txt("L1 / R1 OR LEFT / RIGHT TO NAVIGATE",420,956,1,MUTED);txt("NOVA LINK 6.5",1530,980,1,MUTED);
}

static char network_status[64]="NOT CHECKED";
static char latest_answer[520]="NO RESPONSE SYNCED YET";
static char latest_title[100]="NOVA COMPANION";
static int discover_backend_if_missing(void){
 FILE *check=fopen("/data/nova/backend.url","r");
 if(check){
  char existing[256]={0};
  int configured=fgets(existing,sizeof(existing),check)!=NULL&&existing[0]!=0;
  fclose(check);
  if(configured)return 0;
 }
 char found[160];
 int rc=nova_discover_backend(found,sizeof(found));
 if(rc==0){boot_mark("phone backend discovered automatically");return 0;}
 return rc;
}
static int json_int_field(const char *json,const char *field){
 char key[64];snprintf(key,sizeof(key),"\"%s\":",field);
 const char *p=strstr(json,key);if(!p)return 0;p+=strlen(key);
 while(*p==' ')p++;return (*p>='0'&&*p<='9')?atoi(p):0;
}
static void sync_nexus(void){
 mkdir("/data/nova",0777);
 char discovered[160];if(nova_discover_backend(discovered,sizeof(discovered))==0)boot_mark("phone backend found by LAN discovery");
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
 if(r!=0||code!=200){snprintf(nexus_status,sizeof(nexus_status),"LINK ERR %d HTTP %d",r,code);boot_mark("Nexus overview request failed");return;}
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
 discover_backend_if_missing();
 if(!native_prompt_len){strncpy(network_status,"TYPE A MESSAGE FIRST",sizeof(network_status)-1);return;}
 char base[256]={0},token[512]={0},url[320]={0},body[1024]={0},reply[8192]={0};int code=0;
 FILE *fp=fopen("/data/nova/backend.url","r");
 if(!fp){strncpy(network_status,"BACKEND URL FILE MISSING",sizeof(network_status)-1);return;}
 if(!fgets(base,sizeof(base),fp)){fclose(fp);strncpy(network_status,"BACKEND URL EMPTY",sizeof(network_status)-1);return;}fclose(fp);
 base[strcspn(base,"\r\n")]=0;if(!base[0]){strncpy(network_status,"BACKEND URL EMPTY",sizeof(network_status)-1);return;}
 fp=fopen("/data/nova/backend.token","r");
 if(!fp){
  if(native_prompt_len!=6){strncpy(network_status,"ENTER 6 DIGIT PAIR CODE",sizeof(network_status)-1);return;}
  for(size_t i=0;i<native_prompt_len;i++)if(native_prompt[i]<'0'||native_prompt[i]>'9'){strncpy(network_status,"PAIR CODE MUST BE SIX DIGITS",sizeof(network_status)-1);return;}
  char pair_url[320],pair_body[160],pair_reply[2048]={0};
  snprintf(pair_url,sizeof(pair_url),"%s%sapi/pair/claim",base,(base[strlen(base)-1]=='/')?"":"/");
    snprintf(pair_body,sizeof(pair_body),"{\"code\":\"%s\",\"label\":\"NOVA PS4\"}",native_prompt);
  strncpy(network_status,"PAIRING WITH PHONE...",sizeof(network_status)-1);
  int pair_result=nova_net_post_json(pair_url,NULL,pair_body,pair_reply,sizeof(pair_reply),&code);
  if(pair_result!=0||code!=200){snprintf(network_status,sizeof(network_status),"PAIR ERR %d HTTP %d",pair_result,code);boot_mark("phone pairing request failed");return;}
  json_unescape_field(pair_reply,"deviceToken",token,sizeof(token));
  if(strlen(token)<32){strncpy(network_status,"PAIR RESPONSE INVALID",sizeof(network_status)-1);return;}
  if(save_private_text("/data/nova/backend.token",token)!=0){
   strncpy(network_status,"CANNOT SAVE DEVICE TOKEN",sizeof(network_status)-1);return;
  }
  native_prompt[0]=0;native_prompt_len=0;
  strncpy(network_status,"PHONE LINKED / TOKEN SAVED",sizeof(network_status)-1);
  return;
 }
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
 if(r!=0||code!=200){snprintf(network_status,sizeof(network_status),"AI ERR %d HTTP %d",r,code);boot_mark("native AI request failed");return;}
 json_unescape_field(reply,"id",native_conversation_id,sizeof(native_conversation_id));
 json_unescape_field(reply,"answer",latest_answer,sizeof(latest_answer));
 strncpy(latest_title,"NOVA / NATIVE CHAT",sizeof(latest_title)-1);
 if(save_private_text("/data/nova/conversation.id",native_conversation_id)!=0)
  boot_mark("conversation ID could not be saved");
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
static void open_orbisweb_on_ps4(void){
 int mod=sceSysmoduleLoadModuleInternal(NOVA_MOD_SYSTEM_SERVICE);
 if(mod<0){snprintf(network_status,sizeof(network_status),"SYSTEM SERVICE ERROR %d",mod);return;}
 struct stat installed;
 if(stat("/user/app/WISP00001/eboot.bin",&installed)==0){
  NovaLncAppParam param={0};
  param.size=sizeof(param);
  param.user_id=(uint32_t)(nova_active_user_id>=0?nova_active_user_id:0);
  param.app_opt=0;
  param.launch_check_flag=0;
  const char *args[]={NULL};
  boot_mark("launching installed OrbisWeb WebKit app");
  sceSystemServiceLaunchApp("WISP00001",args,&param);
  strncpy(network_status,"ORBISWEB LAUNCH REQUESTED",sizeof(network_status)-1);
 }else{
  boot_mark("OrbisWeb not installed; opening PS4 system browser");
  sceSystemServiceLaunchWebBrowser();
  strncpy(network_status,"ORBISWEB MISSING / SYSTEM BROWSER OPENED",sizeof(network_status)-1);
 }
}
static void sync_latest(void){
 mkdir("/data/nova",0777);
 discover_backend_if_missing();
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
 if(r!=0||code!=200){snprintf(network_status,sizeof(network_status),"SYNC ERR %d HTTP %d",r,code);boot_mark("latest response sync failed");return;}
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
static void nova_header(const char *name,int tick){background(tick);logo(58,42);txt("NOVA",142,52,3,WHITE);txt(name,360,66,2,CYAN);rect(360,100,1480,2,LINE);txt("NOVA 6.5 / PERSONAL CONSOLE",1450,56,1,MUTED);}
static void draw_ai32(int t){
 nova_header("AI COMPANION / MEMORY STUDIO",t);
 panel(54,142,440,850,PANEL,LINE);txt("PHONE COMPANION",90,184,2,CYAN);txt("LIVE CONNECTION",90,244,2,WHITE);
 panel(82,292,380,92,PANEL2,LINE);txt("DEVICE LINK",104,310,1,MUTED);txt(nexus_status,104,344,1,strstr(nexus_status,"ONLINE")?GREEN:PINK);
 panel(82,402,380,92,PANEL2,LINE);txt("CONVERSATIONS",104,420,1,MUTED);char chat_count[32];snprintf(chat_count,sizeof(chat_count),"%d SAVED",nexus_chats);txt(chat_count,104,454,2,WHITE);
 panel(82,512,380,92,PANEL2,LINE);txt("LONG-TERM MEMORIES",104,530,1,MUTED);char mem_count[32];snprintf(mem_count,sizeof(mem_count),"%d SAVED",nexus_memories);txt(mem_count,104,564,2,WHITE);
 panel(82,622,380,92,PANEL2,LINE);txt("MODEL SELECTION",104,640,1,MUTED);txt("MANAGED ON PHONE",104,674,1,WHITE);
 panel(82,732,380,92,PANEL2,LINE);txt("CHATGPT ACCOUNT",104,750,1,MUTED);txt("PHONE SIGN-IN SESSION",104,784,1,WHITE);
 txt("R1 SYNC / L3 NEW CHAT",90,910,1,CYAN);
 panel(530,142,1320,620,PANEL,PURPLE);txt("A CONVERSATION THAT CAN CONTINUE",580,190,2,WHITE);
 panel(580,246,1160,112,PANEL2,LINE);txt("NOVA MEMORY ENGINE",610,270,1,CYAN);txt("PHONE COMPANION / CHATGPT ACCOUNT SESSION",610,310,2,WHITE);
 panel(580,388,1160,112,PANEL2,LINE);txt("YOUR CONTROL",610,412,1,PINK);txt("Review, export or erase stored memories.",610,452,2,WHITE);
 panel(580,548,1160,150,(RGB){25,18,48},PURPLE);txt("LATEST AI RESPONSE / PRESS R1 TO SYNC",610,578,1,CYAN);txt("STATUS:",610,630,1,MUTED);txt(network_status,690,630,1,PINK);
 panel(530,792,1320,200,PANEL,LINE);txt("LATEST AI RESPONSE",580,820,1,CYAN);txt(latest_title,580,846,1,PURPLE);txt_wrap(latest_answer,580,872,180,3,WHITE);txt("UNLINKED: ENTER PHONE PAIR CODE / TRIANGLE. LINKED: SEND PROMPT.",580,972,1,MUTED);
 panel(530,710,1320,64,PANEL2,CYAN);txt("PROMPT / PAIR CODE:",560,732,1,CYAN);txt(native_prompt,650,732,1,WHITE);
 panel(530,590,1320,100,PANEL,LINE);txt("DUALSHOCK KEYBOARD",560,606,1,PURPLE);
 for(int i=0;i<native_key_count;i++){int x=560+(i%18)*70,y=638+(i/18)*22; if(i==native_key)rect(x-3,y-3,54,20,PURPLE);char ch[2]={native_keys[i],0};if(native_shift&&ch[0]>='A'&&ch[0]<='Z')ch[0]=(char)(ch[0]+32);txt(ch,x,y,1,WHITE);} txt("L2 SHIFT / L3 NEW CHAT / R3 CLEAR",1300,606,1,MUTED);
}
static void draw_music32(int t){
 nova_header("WAVE MUSIC / PHONE LINK",t);
 panel(54,142,1180,760,PANEL,PURPLE);txt("NOVA WAVE",100,188,3,WHITE);
 panel(100,260,350,350,(RGB){28,14,54},PURPLE);
 for(int i=0;i<7;i++){int q=i*22;rect(130+q,290+q,290-q*2,290-q*2,(i&1)?PURPLE:PINK);}
 txt("OFFICIAL PLAYER",530,290,2,CYAN);txt("ON YOUR PHONE",530,342,3,WHITE);
 txt("Open the NOVA backend /player page.",530,414,2,MUTED);
 txt("Search, queue, playlists and saved tracks",530,454,2,MUTED);
 txt("are managed by the phone companion.",530,490,2,MUTED);
 txt("PHONE PLAYER IS SEPARATE FROM CONSOLE AUDIO.",530,548,1,MUTED);
 panel(530,610,590,82,PANEL2,CYAN);txt("R1  FIND PHONE + SYNC",560,638,2,WHITE);
 panel(530,710,590,82,PANEL2,PINK);txt("R2  LAUNCH ORBISWEB (WISP00001)",560,738,2,WHITE);
 panel(100,820,1020,100,PANEL2,LINE);txt("LINK STATUS",140,844,1,CYAN);txt(nexus_status,140,878,2,strstr(nexus_status,"ONLINE")?GREEN:PINK);
 panel(1270,142,580,760,PANEL,LINE);txt("YOUR MUSIC COLLECTION",1320,190,2,WHITE);
 char tracks[64],mixes[64];snprintf(tracks,sizeof(tracks),"%d SAVED TRACKS",nexus_tracks);snprintf(mixes,sizeof(mixes),"%d PLAYLISTS",nexus_playlists);
 panel(1310,270,490,140,PANEL2,CYAN);txt("LIBRARY",1340,294,1,CYAN);txt(tracks,1340,338,3,WHITE);
 panel(1310,440,490,140,PANEL2,PURPLE);txt("YOUR MIXES",1340,464,1,PURPLE);txt(mixes,1340,508,3,WHITE);
 txt("Queue and playlists sync through NOVA.",1320,650,1,MUTED);
 txt("Playback restrictions are controlled by YouTube.",1320,684,1,MUTED);
 txt("R1: REFRESH CONNECTION AND COUNTS",1320,790,1,CYAN);
 txt("NOVA WAVE / NEXUS",80,960,2,PINK);
}
static void draw_library32(int t){
 nova_header("LIBRARY / YOUR COLLECTION",t);
 const char *n[]={"AI CONVERSATIONS","SAVED MEMORIES","WAVE TRACKS","WAVE PLAYLISTS","RECENT ACTIVITY"};
 int values[]={nexus_chats,nexus_memories,nexus_tracks,nexus_playlists,0};
 for(int i=0;i<5;i++){int x=70+(i%3)*610,y=170+(i/3)*360;panel(x,y,560,290,PANEL,LINE);char count[24];if(i==4)snprintf(count,sizeof(count),"PHONE");else snprintf(count,sizeof(count),"%d",values[i]);txt(count,x+36,y+35,3,CYAN);txt(n[i],x+36,y+115,2,WHITE);txt(i==4?"SYNC WITH R1 ON HOME":"LIVE NEXUS COUNTS",x+36,y+190,1,MUTED);}
}
static int nova_file_exists(const char *path){FILE *f=fopen(path,"r");if(!f)return 0;fclose(f);return 1;}
static void draw_settings32(int t){
 nova_header("SETTINGS / SYSTEM STATUS",t);
 panel(70,150,1780,190,PANEL,PURPLE);
 txt("NOVA LINK",110,184,2,CYAN);
 txt(nexus_status,110,238,2,strstr(nexus_status,"ONLINE")?GREEN:PINK);
 txt(nova_file_exists("/data/nova/backend.token")?"DEVICE TOKEN: SAVED":"DEVICE TOKEN: NOT PAIRED",110,292,1,WHITE);
 panel(70,370,850,220,PANEL,LINE);
 txt("NETWORK CONFIGURATION",110,410,2,WHITE);
 txt(nova_file_exists("/data/nova/backend.url")?"BACKEND URL FILE: PRESENT":"BACKEND URL FILE: MISSING",110,466,1,CYAN);
 txt("AUTO DISCOVERY: UDP 8788 / MANUAL URL FALLBACK",110,510,1,MUTED);
 panel(960,370,890,220,PANEL,LINE);
 txt("STARTUP DIAGNOSTICS",1000,410,2,WHITE);
 txt("BOOT TRACE: /DATA/NOVA/BOOT.LOG",1000,466,1,CYAN);
 txt("FETCH THIS FILE OVER FTP IF STARTUP FAILS",1000,510,1,MUTED);
 panel(70,630,1780,260,PANEL,LINE);
 txt("FEATURE STATUS",110,672,2,PURPLE);
 txt("AI REQUESTS: NATIVE HTTPS TO PHONE BACKEND",110,730,1,WHITE);
 txt("WAVE PHONE PLAYER + ORBISWEB HANDOFF",110,770,1,WHITE);
 txt("EMBEDDED WEBVIEW: NOT INCLUDED",110,810,1,PINK);
 txt("WEBKIT + AUDIO: ORBISWEB SEPARATE APP",980,730,1,CYAN);
 txt("CONTROLLER: DUALSHOCK 4 / R1 REFRESHES LINK",980,770,1,CYAN);
 txt("R1: DISCOVER PHONE + SYNC     CIRCLE: BACK",980,810,1,MUTED);
}

int main(){
 mkdir("/data/nova",0777);
 /* Tighten permissions on credentials created by earlier NOVA versions. */
 (void)chmod("/data/nova/backend.token",0600);
 (void)chmod("/data/nova/conversation.id",0600);
 FILE *boot=fopen("/data/nova/boot.log","w");if(boot){fputs("NOVA BOOT START\n",boot);fclose(boot);}
 boot_mark("main entered");
 FILE *state=fopen("/data/nova/conversation.id","r");if(state){if(fgets(native_conversation_id,sizeof(native_conversation_id),state))native_conversation_id[strcspn(native_conversation_id,"\r\n")]=0;fclose(state);}
 int uid=-1,pad=-1;OrbisUserServiceInitializeParams up={0};up.priority=ORBIS_KERNEL_PRIO_FIFO_LOWEST;
 int us=sceUserServiceInitialize(&up)==0;if(us)sceUserServiceGetInitialUser(&uid);nova_active_user_id=uid;
 boot_mark(us?"user service initialized":"user service unavailable");
 int ps=scePadInit()==0;if(ps&&uid>=0)pad=scePadOpen(uid,ORBIS_PAD_PORT_TYPE_STANDARD,0,0);
 boot_mark(pad>=0?"controller opened":"controller unavailable");
 boot_mark("video init starting");
 int rc=init_video();if(rc){char stage[64];snprintf(stage,sizeof(stage),"video init failed: %d",rc);boot_mark(stage);close_video();if(pad>=0)scePadClose(pad);if(us)sceUserServiceTerminate();return 1;}
 boot_mark("video initialized");
 int page=0,opened=0,dirty=1;uint32_t previous=0;int64_t frame=1;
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
   if(pressed&ORBIS_PAD_BUTTON_CROSS){opened=1;}
  }else{
   if(pressed&ORBIS_PAD_BUTTON_CIRCLE){opened=0;}
   if(page==2){
    if(pressed&ORBIS_PAD_BUTTON_R1)sync_nexus();
    if(pressed&ORBIS_PAD_BUTTON_R2)open_orbisweb_on_ps4();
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

  }
  if(dirty){
   if(!opened)draw_home((int)frame,page);
   else if(page==1)draw_ai32((int)frame);
   else if(page==2)draw_music32((int)frame);
   else if(page==3)draw_library32((int)frame);
   else if(page==4)draw_settings32((int)frame);
   else draw_home((int)frame,page);
   if(opened){panel(1600,950,230,58,PANEL2,LINE);txt("O BACK",1640,970,1,WHITE);}
   if(frame==1)boot_mark("first frame rendered");
   if(flip(frame)!=0){boot_mark("frame flip failed");break;}
   if(frame==1)boot_mark("first frame presented");
   frame++;dirty=0;
  }
  /* Poll controller at 125 Hz; render and flip only after actual input. */
  sceKernelUsleep(8000);
 }
 nova_net_term();close_video();if(pad>=0)scePadClose(pad);if(us)sceUserServiceTerminate();return 0;
}
