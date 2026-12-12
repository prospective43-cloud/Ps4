#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <ctype.h>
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
 uint32_t v=px(c), *p=(uint32_t*)fb[active];
 for(int yy=0;yy<h;yy++){uint32_t *r=p+(y+yy)*W+x;for(int xx=0;xx<w;xx++)r[xx]=v;}
}
static void line(int x,int y,int w,int h,RGB c){rect(x,y,w,h,c);}
static int glyph(char c){ if(c>='a'&&c<='z')c-=32; if(c>='A'&&c<='Z')return c-'A'; if(c>='0'&&c<='9')return 26+c-'0'; return -1; }
static void txt(const char*s,int x,int y,int scale,RGB c){
 for(;*s;s++,x+=6*scale){int g=glyph(*s);if(g>=0){for(int col=0;col<5;col++){uint8_t bits=FONT[g][col];for(int row=0;row<7;row++)if(bits&(1u<<row))rect(x+col*scale,y+row*scale,scale,scale,c);}}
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
 rect(0,0,W,H,BG);
 for(int i=0;i<28;i++){int x=(i*173+tick/3)%W;int y=(i*97+tick/7)%H;rect(x,y,2,2,(i%3)?LINE:PURPLE);}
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
 txt(page==0?"A smarter layer for your PlayStation.":page==1?"Connect a cloud AI provider when ready.":page==2?"Streaming integrations are coming in a later build.":page==3?"Saved chats, favorites and playlists will live here.":"Tune the experience and provider connections.",474,372,2,MUTED);
 panel(474,438,280,70,PANEL2,LINE);txt("X  OPEN MODULE",496,462,2,WHITE);
 panel(776,438,280,70,PANEL2,LINE);txt("O  BACK / HOME",798,462,2,WHITE);
 /* Feature tiles */
 panel(420,616,448,270,PANEL,CYAN);rect(420,616,448,5,CYAN);txt("01 / INTELLIGENCE",456,654,2,CYAN);txt("AI STUDIO",456,710,3,WHITE);txt("Cloud chat, model choice",456,762,2,MUTED);txt("and saved conversations.",456,794,2,MUTED);
 panel(892,616,448,270,PANEL,PURPLE);rect(892,616,448,5,PURPLE);txt("02 / SOUND",928,654,2,PURPLE);txt("WAVE MUSIC",928,710,3,WHITE);txt("Discover streams and keep",928,762,2,MUTED);txt("your playlists in one place.",928,794,2,MUTED);
 panel(1364,616,494,270,PANEL,PINK);rect(1364,616,494,5,PINK);txt("03 / COLLECTION",1400,654,2,PINK);txt("YOUR LIBRARY",1400,710,3,WHITE);txt("A home for your saved",1400,762,2,MUTED);txt("sessions and favorites.",1400,794,2,MUTED);
 txt("L1 / R1 OR LEFT / RIGHT TO NAVIGATE",420,956,1,MUTED);txt("NOVA PREVIEW BUILD  0.1.0",1530,956,1,MUTED);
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
int main(){
 int uid=-1,pad=-1;OrbisUserServiceInitializeParams up;up.priority=ORBIS_KERNEL_PRIO_FIFO_LOWEST;
 int us=sceUserServiceInitialize(&up)==0;if(us)sceUserServiceGetInitialUser(&uid);
 int ps=scePadInit()==0;if(ps&&uid>=0)pad=scePadOpen(uid,ORBIS_PAD_PORT_TYPE_STANDARD,0,0);
 int rc=init_video();if(rc){close_video();if(pad>=0)scePadClose(pad);if(us)sceUserServiceTerminate();return 1;}
 int page=0,opened=0;uint32_t previous=0;int64_t frame=1;
 for(;;){
  OrbisPadData d={0};if(pad>=0)scePadReadState(pad,&d);
  uint32_t b=d.buttons,pressed=b&~previous;previous=b;int was_opened=opened;
  if(pressed&ORBIS_PAD_BUTTON_LEFT)page=(page+4)%5;
  if(pressed&ORBIS_PAD_BUTTON_RIGHT)page=(page+1)%5;
  if(pressed&ORBIS_PAD_BUTTON_UP)page=(page+4)%5;
  if(pressed&ORBIS_PAD_BUTTON_DOWN)page=(page+1)%5;
  if(pressed&ORBIS_PAD_BUTTON_CROSS){opened=1;if(page==2)music_playing=0;}
  if(pressed&ORBIS_PAD_BUTTON_CIRCLE){if(opened)opened=0;else page=0;}
  draw_home((int)frame,page);
  if(opened){
   rect(0,0,W,H,(RGB){5,7,16});
   panel(500,300,920,470,PANEL,PURPLE);
   txt("NOVA MODULE",570,360,3,CYAN);
   txt(page==1?"AI STUDIO":page==2?"WAVE MUSIC":page==3?"YOUR LIBRARY":page==4?"SETTINGS":"HOME",570,430,4,WHITE);
   txt(page==1?"CLOUD AI CONNECTION IS NEXT ON THE ROADMAP.":page==2?"MUSIC STREAM INTEGRATION IS IN DEVELOPMENT.":page==3?"SAVED CHATS AND PLAYLISTS WILL APPEAR HERE.":page==4?"PROVIDER AND DISPLAY OPTIONS ARE COMING.":"WELCOME TO NOVA.",570,520,1,MUTED);
   txt("THIS PREVIEW CONFIRMS CONTROLLER NAVIGATION.",570,575,1,MUTED);
   panel(570,650,330,62,PANEL2,CYAN);txt("CIRCLE  CLOSE",594,671,2,WHITE);
  }
  if(flip(frame)!=0)break;
  frame++;
 }
 close_video();if(pad>=0)scePadClose(pad);if(us)sceUserServiceTerminate();return 0;
}
