#define NOMINMAX
#include <windows.h>
#include <GL/gl.h>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <vector>
#include <chrono>
#include <mmsystem.h>
#pragma comment(lib,"winmm.lib")
#include <cassert>
#include "../Source/ZeroStrike/ZSDrill.h"
using namespace std;
struct Block{float x,z,w,d,h;int color;float c=1,s=0;
 bool inside(float a,float b,float r=0)const{a-=x;b-=z;return abs(a*c+b*s)<w*.5f+r&&abs(b*c-a*s)<d*.5f+r;}};
vector<Block> walls;
struct Bot{float x,z,delay;int hp;};
Bot bots[5];
FZSDrill match;
float x,z,yaw,pitch,height,vy,timer,endTime,cool,reload,hit,hurt,dash,speedBoost,zoom,sens=.0022f;
int hp,ammo[3],slot=1,leftCount,zone;
const int cap[]={12,30,5},damage[]={34,28,100};
const float gap[]={.30f,.105f,.85f};
const char* names[]={"SIDEWINDER","VORTEX AR","LONGSHOT"};
bool menu=true,paused=false,keys[256],lastKeys[256];
bool tap(int k){return keys[k]&&!lastKeys[k];}
bool soundOn=false;
void chime(int kind){
 if(!soundOn)return;
 struct Clip{char riff[4];int length;char format[8];int chunk;short pcm,channels;int hz,rate;short align,bits;char data[4];int bytes;short wave[3600];};
 static Clip clips[5]={};
 Clip& c=clips[kind];
 if(!c.hz){
  memcpy(c.riff,"RIFF",4);c.length=sizeof(Clip)-8;memcpy(c.format,"WAVEfmt ",8);
  c.chunk=16;c.pcm=c.channels=1;c.hz=24000;c.rate=48000;c.align=2;c.bits=16;
  memcpy(c.data,"data",4);c.bytes=7200;
  for(int i=0;i<3600;i++){
   float t=i/24000.f,base=kind==0?120.f:kind==1?780.f:kind==2?73.f:kind==3?520.f:195.f;
   c.wave[i]=short(5200*sin(6.283f*base*t*(1.5f-3*t))*exp(-31*t));
  }
 }
 PlaySoundA((LPCSTR)&c,nullptr,SND_ASYNC|SND_MEMORY|SND_NODEFAULT);
}
#include "Stillpoint.h"
float vx=0,vz=0,bob=0,stride=0,duck=0,fov=100;
bool motion=true;
bool clearAt(float a,float b,float radius=.39f){
 for(auto& w:walls)if(w.inside(a,b,radius))return false;
 return true;
}
void slide(float& a,float& b,float dx,float dz){
 if(clearAt(a+dx,b))a+=dx;
 if(clearAt(a,b+dz))b+=dz;
}
void resetRound(){
 x=yaw=pitch=vy=endTime=cool=reload=hit=hurt=dash=speedBoost=zoom=0;
 x=-38.88f;z=17.1f;vx=vz=bob=stride=duck=0;height=1.7f;hp=100;timer=100;leftCount=5;zone=0;
 for(int i=0;i<3;i++)ammo[i]=cap[i];
 for(int i=0;i<5;i++)bots[i]={SentinelSpots[i].x,SentinelSpots[i].z,1+i*.25f,100};
 match.Begin();
}
float trace(float a,float b,float y,float u,float v,float q,bool target){
 for(float r=.08f;r<70;r+=.075f){
  float X=a+r*u,Z=b+r*v,Y=y+r*q;
  if(Y<0||Y>6)return r;
  for(auto& w:walls)if(Y<w.h&&w.inside(X,Z))return r;
  if(target)for(auto& bot:bots)if(bot.hp>0&&abs(X-bot.x)<.42&&abs(Z-bot.z)<.42&&Y<1.91){
   bot.hp-=damage[slot]*(Y>1.44?2:1);hit=.15f;
   if(bot.hp<=0)--leftCount;chime(1);
   return r;
  }
 }
 return 70;
}
// Shared distance field lets opponents route around the Stillpoint walls.
int costs[105][105];float refresh=0;
bool walkable[105][105],ready=false;
void field(){
 struct Cell{int a,b;};Cell queue[105*105];int head=0,tail=0;
 for(int i=0;i<=104;i++)for(int j=0;j<=104;j++){
  if(!ready)walkable[i][j]=clearAt(float(i-52),float(j-52),.86f);
  costs[i][j]=walkable[i][j]?9999:10000;
 }
 ready=true;
 auto add=[&](int a,int b,int cost){
  if(a<0||a>104||b<0||b>104||costs[a][b]!=9999)return;
  costs[a][b]=cost;queue[tail++]={a,b};
 };
 int px=int(round(x))+52,pz=int(round(z))+52;
 add(px,pz,0);
 for(int r=1;!tail&&r<=3;r++)for(int i=-r;i<=r;i++)for(int j=-r;j<=r;j++)add(px+i,pz+j,0);
 while(head<tail){
  auto [a,b]=queue[head++];int n=costs[a][b]+1;
  add(a+1,b,n);add(a-1,b,n);add(a,b+1,n);add(a,b-1,n);
 }
}
void tick(float dt){

 if(!menu&&tap(VK_ESCAPE)){paused=true;return;}
 if(!paused&&endTime>0){endTime-=dt;if(endTime<=0){if(match.Complete())menu=true;else resetRound();}return;}
 if(tap('V'))motion=!motion;
 if(tap(VK_OEM_4))fov=max(80.f,fov-2);
 if(tap(VK_OEM_6))fov=min(110.f,fov+2);
 if(tap(77))soundOn=!soundOn;
 if(tap(VK_OEM_PLUS))sens=min(.006f,sens+.0003f);
 if(tap(VK_OEM_MINUS))sens=max(.0005f,sens-.0003f);
 if(menu||paused){if(tap(VK_RETURN)){if(menu){match={};resetRound();}menu=paused=false;}return;}
 if(match.Buy>0){match.Shop(tap('B'),tap('F'),dt);return;}
 for(int i=0;i<3;i++)if(tap('1'+i)&&slot!=i){slot=i;reload=0;}
 zoom+=(float(keys[VK_RBUTTON])-zoom)*min(1.f,14*dt);
 float f=float(keys['W']-keys['S']),s=float(keys['D']-keys['A']);
 dash-=dt;speedBoost-=dt;
 if(tap('Q')&&dash<=0){dash=3;speedBoost=.14f;}
 if(speedBoost>0&&!s&&!f)f=1;
 float dist=dt*(speedBoost>0?16.f:keys[VK_CONTROL]?2.6f:keys[VK_SHIFT]?7.f:4.5f)/(s&&f?1.4142f:1.f);
 float k=1-exp(-dt*(speedBoost>0?55.f:(!s&&!f?33.f:24.f)));
 vx+=k*((sin(yaw)*f+cos(yaw)*s)*dist/dt-vx);
 vz+=k*((-cos(yaw)*f+sin(yaw)*s)*dist/dt-vz);
 float oldX=x,oldZ=z;
 slide(x,z,vx*dt,vz*dt);
 float travel=hypot(x-oldX,z-oldZ);
 stride+=travel*2.8f;
 bob+=((motion&&vy==0?min(1.f,travel/dt*.2f)*(1-zoom):0)-bob)*(1-exp(-dt*15));
 duck+=(float(keys[VK_CONTROL])-duck)*(1-exp(-dt*19));
 float floorY=1.7f-.58f*duck;
 if(vy==0)height=floorY;
 if(tap(VK_SPACE)&&height<=floorY+.01f)vy=5;
 vy-=14*dt;height+=vy*dt;if(height<=floorY){height=floorY;vy=0;}
 zone=0;for(int k=0;k<2;k++)if(hypot(x-goals[k].x,z-goals[k].z)<3)zone=k+1;
 cool-=dt;hit-=dt;hurt-=dt;
 if(reload>0){reload-=dt;if(reload<=0)ammo[slot]=cap[slot];}
 else if((tap('R')||ammo[slot]==0)&&ammo[slot]<cap[slot])reload=1.25f;
 else if(keys[VK_LBUTTON]&&cool<=0){
  chime(0);ammo[slot]--;cool=gap[slot];
  trace(x,z,height,sin(yaw)*cos(pitch),-cos(yaw)*cos(pitch),sin(pitch),true);
 }
 refresh-=dt;if(refresh<=0){field();refresh=.25f;}
 int i=0;
 for(auto& b:bots){
  ++i;if(b.hp<=0)continue;
  float X=x-b.x,Z=z-b.z,D=max(.01f,hypot(X,Z)),U=X/D,V=Z/D;
  b.delay-=dt;
  bool seen=D<23&&trace(b.x,b.z,1.5f,U,V,(height-1.5f)/D,false)>=D-.1f;
  if(seen&&b.delay<=0){hp=max(0,hp-match.Absorb(5));chime(2);hurt=.18f;b.delay=1.1f+i*.12f;}
  float walk=D>7?1.75f:0,side=sin(timer+i)*1.4f;
  if(!seen){
   int a=int(round(b.x))+52,c=int(round(b.z))+52,best=9999;
   for(int j=-1;j<=1;j++)for(int k=-1;k<=1;k++){
    if(abs(j)+abs(k)!=1||a+j<0||a+j>104||c+k<0||c+k>104)continue;
    if(costs[a+j][c+k]<best){best=costs[a+j][c+k];U=a+j-52-b.x;V=c+k-52-b.z;}
   }
   float mag=max(.01f,hypot(U,V));U/=mag;V/=mag;walk=1.85f;side=0;
  }
  slide(b.x,b.z,(U*walk+V*side)*dt,(V*walk-U*side)*dt);
 }
 if(match.Step(dt,timer,hp,leftCount,zone,keys['E'])){endTime=3;chime(match.Won?3:4);}
}

void color(int rgb,float scale=1){glColor3f((rgb>>16)*scale/255,((rgb>>8)&255)*scale/255,(rgb&255)*scale/255);}
void box(float a,float y,float b,float w,float h,float d,int rgb){
 const int faces[6][4]={{0,1,3,2},{4,5,7,6},{0,2,6,4},{1,3,7,5},{2,3,7,6},{0,1,5,4}};
 const float shades[]={.65f,.85f,.57f,.73f,1,.42f};
 glBegin(GL_QUADS);
 for(int j=0;j<6;j++){
  color(rgb,shades[j]);
  for(int i:faces[j])glVertex3f(a+(i&1?w:-w)/2,y+(i&2?h:-h)/2,b+(i&4?d:-d)/2);
 }
 glEnd();
}
void rect(float a,float b,float w,float h,int rgb){
 color(rgb);glRectf(a,b,a+w,b+h);
}
GLuint fonts[2];int W,H;
void label(int a,int b,const char* str,int rgb=0xf3f5ed,int size=0){
 color(rgb);glRasterPos2i(a,b);glListBase(fonts[size]);glCallLists((GLsizei)strlen(str),GL_UNSIGNED_BYTE,str);
}
void render(){
 const int gold=0xffaf53,teal=0x61f0d3,ink=0x101f2a,red=0xff584d;
 glViewport(0,0,W,H);glEnable(GL_DEPTH_TEST);
 glClearColor(.44f,.62f,.73f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 glMatrixMode(GL_PROJECTION);glLoadIdentity();
 double u=.1*tan((fov+(62-fov)*zoom)*.008726646),v=u*H/W;
 glFrustum(-u,u,-v,v,.1,130);
 glMatrixMode(GL_MODELVIEW);glLoadIdentity();glRotatef(-pitch*57.29578f,1,0,0);glRotatef(yaw*57.29578f,0,1,0);glTranslatef(-x,-height-.012f*bob*sin(stride),-z);
 static GLuint level=0;
 glEnable(GL_FOG);GLfloat haze[]={.07f,.11f,.15f,1};glFogfv(GL_FOG_COLOR,haze);glFogi(GL_FOG_MODE,GL_EXP2);glFogf(GL_FOG_DENSITY,.024f);
 if(!level){
 level=glGenLists(1);glNewList(level,GL_COMPILE);
 box(0,6.15f,0,108,.3f,90,0x465059);
 for(int i=-13;i<=13;i++)for(int j=-11;j<=11;j++){
  float l=.22f;
  for(auto p:Lights)l+=.53f*expf(-.035f*((4*i-p.x)*(4*i-p.x)+(4*j-p.z)*(4*j-p.z)));
  l=min(l,1.f);
  box(i*4,-.13f,j*4,4,.24f,4,0x252e39);
  glBegin(GL_QUADS);
  for(int a=0;a<6;a++)for(int b=0;b<6;b++)for(int corner:{0,1,3,2}){
   float X=i*4-1.985f+(a+(corner&1))*3.97f/6,Z=j*4-1.985f+(b+(corner>>1))*3.97f/6;
   float lum=.21f,alarm=0;
   for(auto p:Lights)lum+=.62f*expf(-.06f*((p.x-X)*(p.x-X)+(p.z-Z)*(p.z-Z)));
   for(auto p:Alarms)alarm+=.28f*expf(-.15f*((p.x-X)*(p.x-X)+(p.z-Z)*(p.z-Z)));
   if(!clearAt(X,Z,.43f))lum*=.55f;
   glColor3f(.61f*lum+alarm,.64f*lum,.67f*lum);glVertex3f(X,0,Z);
  }
  glEnd();
 }
 for(auto w:walls){
  glPushMatrix();glTranslatef(w.x,0,w.z);glRotatef(-atan2(w.s,w.c)*57.29578f,0,1,0);
  box(0,w.h/2,0,w.w,w.h,w.d,w.color);
  if(w.h>4){
   glBegin(GL_QUADS);
   for(int side:{-1,1})for(int j=0;j<int(ceil(w.w));j++)for(int n=0;n<6;n++)for(int corner:{0,1,3,2}){
    float A=w.w*((j+(corner&1))/ceilf(w.w)-.5f),Y=n+(corner>>1),B=.506f*side;
    float X=w.x+A*w.c-B*w.s,Z=w.z+A*w.s+B*w.c;
    float lum=.27f,alarm=0;
    for(auto p:Lights)lum+=.69f*expf(-.055f*((p.x-X)*(p.x-X)+(p.z-Z)*(p.z-Z))-.035f*(5-Y)*(5-Y));
    for(auto p:Alarms)alarm+=.58f*expf(-.22f*((p.x-X)*(p.x-X)+(p.z-Z)*(p.z-Z))-.22f*(4-Y)*(4-Y));
    if(n==0&&Y==0)lum*=.45f;
    glColor3f(lum*.65f+alarm,lum*.68f+alarm*.07f,lum*.72f);glVertex3f(A,Y,B);
   }
   glEnd();
  }
  box(0,w.h-.22f,0,w.w+.04f,.13f,w.d+.04f,w.h<4?gold:0x344252);
  box(0,.17f,0,w.w+.06f,.34f,w.d+.06f,0x283440);
  if(w.h>4){
   box(0,4.8f,0,w.w+.06f,.7f,1.28f,0x38404a);
   box(0,3.96f,0,w.w,.065f,1.09f,0xd99b55);
   for(float i=-w.w*.5f+.2f;i<w.w*.5f;i+=3.5f){
    box(i,2.8f,0,.078f,5.6f,1.04f,0x596069);
    box(i,5.6f,0,.32f,.8f,1.6f,0x222d36);
   }
  }else box(0,w.h,0,w.w+.035f,.05f,w.d+.035f,0x78828c);
  glPopMatrix();
 }
 for(auto p:Lights){
  box(p.x,5.75f,p.z,3,.35f,.65f,0x131e2a);
  box(p.x,5.54f,p.z,2.7f,.09f,.45f,0xffffef);box(p.x,5.48f,p.z,2.5f,.045f,.3f,0xffffff);
 }
 for(auto p:goals){
  int c=p.x>0?gold:teal;
  for(int i=0;i<64;i++){float t=i*.098175f;box(p.x+3*cos(t),.016f,p.z+3*sin(t),.27f,.03f,.27f,c);}
  box(p.x,.015f,p.z,1,.03f,1,c);
 }
 for(int i=0;i<2;i++){
  float a=i?41.85f:-38.7f,b=i?-1.8f:9.45f;
  for(int k:{-1,1}){
   box(a+3.4f*k,2.8f,b,.48f,5.6f,1.4f,0x273441);
   box(a+3.4f*k,2.6f,b,.5f,2.4f,1.42f,0xe6a540);
   for(int n=0;n<4;n++)box(a+3.4f*k,1.75f+n*.5f,b,.52f,.18f,1.44f,0x303742);
  }
  box(a,4.85f,b,7,.65f,1.4f,0x27333f);
  box(a,4.5f,b,4.9f,.1f,1.1f,0xffffee);
  box(a,.025f,b,6.5f,.05f,.18f,teal);
 }
 glEndList();
 }
 glCallList(level);
 for(auto p:Alarms){
  box(p.x,5,p.z,.23f,2,.23f,0x283340);
  box(p.x,4,p.z,.42f,.45f,.42f,sin(timer*2+p.x)>.45f?0xff3d27:0x8d322d);
 }
 if(match.Buy>0)for(int k=1;k<14;k++)box(-38.7f,k*.27f,9.45f,6.5f,.024f,.05f,0x51cbfc);
 for(auto b:bots)if(b.hp>0){
  box(b.x,.022f,b.z,.91f,.01f,.61f,0x222c36);for(float k:{-.18f,.18f}){
   float step=sin(timer*10+b.x)*k;
   box(b.x+k,.33f,b.z+step,.26f,.66f,.36f,0x222a38);
   box(b.x+2.55f*k,1.06f,b.z-step,.18f,.54f,.31f,0x4c303b);
  }
  box(b.x,1,b.z,.78f,.88f,.54f,0xc42f3f);
  box(b.x,1.67f,b.z,.51f,.46f,.51f,0x282f39);
  box(b.x,1.68f,b.z,.54f,.14f,.54f,gold);
  box(b.x,2.12f,b.z,b.hp*.0075f,.045f,.04f,red);
 }
 glDisable(GL_FOG);glLoadIdentity();glClear(GL_DEPTH_BUFFER_BIT);
 glTranslatef(.21f-.15f*zoom+.012f*bob*sin(stride*.5f),-.173f+.007f*bob*cos(stride)-.17f*sin(max(0.f,reload)*2.513f),-.49f+(cool>gap[slot]-.06f?.04f:0));
 glRotatef(7-7*zoom,0,1,0);box(0,0,0,.125f,.12f,.42f,0x354457);box(0,.022f,.19f,.14f,.08f,.08f,0x172330);for(int n=0;n<7;n++)box(0,.062f,n*.035f-.18f,.14f,.015f,.012f,0x778591);box(0,.08f,0,.1f,.025f,.37f,0x526475);
 box(0,.04f,.234f,.065f,.005f,.01f,teal);box(0,.01f,-.32f,.076f,.075f,slot==2?.55f:.25f,0x151b21);
 glDisable(GL_DEPTH_TEST);glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,W,H,0,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();
 int X=W/2,Y=H/2;
 char buf[190];
 rect(0,0,W,46,ink);rect(0,H-64,W,64,ink);
 label(20,30,"ZERO STRIKE   /   STILLPOINT",gold);
 sprintf_s(buf,"%d   :   %d     /     %03ds     /     %d BOTS",match.Wins,match.Losses,(int)ceil(timer),leftCount);
 label(X-135,30,buf);
 sprintf_s(buf,"$%d   /   %.1f SENS",match.Credits,sens*1000);label(W-190,30,buf,teal);
 sprintf_s(buf,"HP %d    ARMOR %d",hp,match.Shield);label(20,H-32,buf);
 rect(20,H-20,200,6,0x3c5059);rect(20,H-20,hp*2,6,hp<30?red:teal);
 sprintf_s(buf,"%s    %02d / %d",names[slot],ammo[slot],cap[slot]);label(W-270,H-28,reload>0?"RELOADING":buf,gold);
 label(X-70,H-28,dash>0?"RECHARGING":"Q   DASH READY",dash>0?0x95a4ad:teal);
 for(int a:{-1,1}){rect(X+9*a-3,Y-1,6,2,hit>0?red:0xffffff);rect(X-1,Y+9*a-3,2,6,hit>0?red:0xffffff);}
 if(hurt>0){rect(0,46,9,H-110,red);rect(W-9,46,9,H-110,red);}
 rect(18,64,160,160,ink);
 glPushMatrix();glTranslatef(98,144,0);glScalef(1.5f,1.5f,1);
 for(auto w:walls){glPushMatrix();glTranslatef(w.x,w.z,0);glRotatef(atan2(w.s,w.c)*57.29578f,0,0,1);rect(-w.w/2,-w.d/2,w.w,w.d,0x60717d);glPopMatrix();}
 for(auto b:bots)if(b.hp>0)rect(b.x-1,b.z-1,2,2,red);
 rect(x-1.5f,z-1.5f,3,3,0xffffff);
 rect(x-1+5*sin(yaw),z-1-5*cos(yaw),2,2,teal);glPopMatrix();
 label(66,114,"B",teal);label(128,185,"A",gold);
 if(menu||paused){
  rect(X-312,Y-158,624,316,ink);rect(X-312,Y-158,5,316,gold);
  label(X-270,Y-113,"STILLPOINT    /    SOLO     +     FIRST TO THREE",teal);
  label(X-270,Y-53,paused?"PAUSED":match.Complete()?(match.Wins==3?"MATCH WON":"MATCH LOST"):"ZERO STRIKE",0xffffff,1);
  label(X-270,Y-12,"Clear five bots or hold E on A or B for 3s and survive 12s.");
  label(X-270,Y+22,"WASD move    Shift sprint    Ctrl crouch    Space jump    Q dash");
  label(X-270,Y+53,"Click fire    Right zoom    R reload    1-3 slots    +/- sensitivity");
  sprintf_s(buf,"[ ] FOV %.0f     V motion %s     M audio %s",fov,motion?"ON":"OFF",soundOn?"ON":"OFF");label(X-270,Y+81,buf,teal);
  label(X-270,Y+112,paused?"ENTER   /   RESUME":"ENTER   /   START MATCH",gold);
  label(X+103,Y+112,"Alt+F4 exit");
 }else if(endTime>0||match.Buy>0||match.Link>0||zone){
  rect(X-246,70,492,50,ink);
  if(endTime>0)sprintf_s(buf,"%s    /    %d - %d",match.Won?"ROUND WON":"ROUND LOST",match.Wins,match.Losses);
  else if(match.Buy>0)sprintf_s(buf,"BUY  %02ds    B   %s     F   START NOW",(int)ceil(match.Buy),match.Shield?"EQUIPPED":"ARMOR $400");
  else if(match.Link>0)sprintf_s(buf,"LINK ACTIVE    /    SURVIVE %.1fs",match.Link);
  else sprintf_s(buf,"SITE %c    /    HOLD E    %.1f / 3s",zone==1?'A':'B',match.Hold);
  label(X-218,102,buf,gold);
 }
}

int mouseX=0,mouseY=0;
bool captured=false;
LRESULT CALLBACK events(HWND win,UINT m,WPARAM a,LPARAM b){
 if(m==WM_INPUT&&captured){
  RAWINPUT data{};UINT size=sizeof(data);
  if(GetRawInputData((HRAWINPUT)b,RID_INPUT,&data,&size,sizeof(RAWINPUTHEADER))==sizeof(data)&&data.header.dwType==RIM_TYPEMOUSE&&!(data.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)){
   mouseX+=data.data.mouse.lLastX;mouseY+=data.data.mouse.lLastY;
  }
 }
 if(m==WM_CLOSE){PostQuitMessage(0);return 0;}
 if(m==WM_KILLFOCUS){if(!menu)paused=true;captured=false;mouseX=mouseY=0;}
 return DefWindowProcA(win,m,a,b);
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR args,int){
 layout();resetRound();
 if(strstr(args,"--test")){
  _set_error_mode(_OUT_TO_STDERR);
  for(int fps:{30,60,144,240}){
   resetRound();menu=false;match.Buy=0;keys['W']=true;
   for(int n=0;n<fps;n++)tick(1.f/fps);
   assert(z>12.5f&&z<12.93f);
   keys['W']=false;
   for(int n=0;n<fps/3;n++)tick(1.f/fps);
   assert(abs(vz)<.002f);
  }
  resetRound();
  assert(walls.size()>80&&clearAt(x,z)&&!clearAt(-46.35f,17.1f));
  menu=false;keys['B']=keys['F']=true;tick(.01f);
  assert(match.Shield==50&&!match.Buy);
  keys['B']=keys['F']=false;
  keys['W']=true;for(int i=0;i<200;i++)tick(.01f);
  assert(z>7&&z<9);
  keys['W']=false;keys['E']=true;x=23.85f;z=22.95f;
  for(int i=0;i<301;i++)tick(.01f);
  assert(match.Link>11);
  for(int i=0;i<1201;i++){hp=100;tick(.01f);}
  assert(match.Wins==1&&endTime>0);
  for(int i=0;i<301;i++)tick(.01f);
  assert(match.Buy>0&&hp==100&&match.Shield==0&&match.Credits==1200);
  keys['E']=false;keys['F']=true;tick(.01f);keys['F']=false;
  float closest=99;
  for(int i=0;i<5000;i++){
   hp=100;tick(.01f);
   for(auto bot:bots)closest=min(closest,hypot(bot.x-x,bot.z-z));
  }
  assert(closest<12);
  x=-38.88f;z=17;bots[0]={-38.88f,12,1,100};
  slot=2;keys[VK_LBUTTON]=true;tick(.01f);
  assert(bots[0].hp<=0&&leftCount==4&&ammo[2]==4);
  keys[VK_LBUTTON]=false;keys['R']=true;tick(.01f);keys['R']=false;
  for(int i=0;i<127;i++)tick(.01f);
  assert(ammo[2]==5);
  hp=0;tick(.01f);assert(match.Losses==1&&endTime>0);
  return 0;
 }
 WNDCLASSA wc={};wc.style=CS_OWNDC;wc.hInstance=instance;wc.lpfnWndProc=events;wc.lpszClassName="ZeroSolo";
 RegisterClassA(&wc);
 HWND win=CreateWindowA(wc.lpszClassName,"Zero Strike | Stillpoint - Solo Playtest",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,1200,740,nullptr,nullptr,instance,nullptr);
 if(!win)return 1;
 HDC dc=GetDC(win);PIXELFORMATDESCRIPTOR pf={};pf.nSize=sizeof(pf);pf.nVersion=1;pf.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;pf.cColorBits=32;pf.cDepthBits=24;
 if(!SetPixelFormat(dc,ChoosePixelFormat(dc,&pf),&pf)||!wglMakeCurrent(dc,wglCreateContext(dc)))return 2;
 for(int i=0;i<2;i++){
  HFONT font=CreateFontA(i?-48:-18,0,0,0,700,0,0,0,ANSI_CHARSET,0,0,ANTIALIASED_QUALITY,0,"Segoe UI");
  auto old=SelectObject(dc,font);fonts[i]=glGenLists(128);wglUseFontBitmapsA(dc,0,128,fonts[i]);SelectObject(dc,old);DeleteObject(font);
 }
 if(strstr(args,"--render")){
  W=960;H=540;render();menu=false;match.Buy=0;x=-38.88f;z=16;render();glFinish();
  vector<unsigned char> pix(W*H*3);
  glReadPixels(0,0,W,H,GL_RGB,GL_UNSIGNED_BYTE,pix.data());
  for(int i=0;i<W*H*3;i+=3)swap(pix[i],pix[i+2]);
  BITMAPFILEHEADER file={};file.bfType=0x4D42;file.bfOffBits=54;file.bfSize=54+(DWORD)pix.size();
  BITMAPINFOHEADER info={};info.biSize=40;info.biWidth=W;info.biHeight=H;info.biPlanes=1;info.biBitCount=24;
  FILE* out=nullptr;if(!fopen_s(&out,"preview.bmp","wb")){
   fwrite(&file,14,1,out);fwrite(&info,40,1,out);fwrite(pix.data(),1,pix.size(),out);fclose(out);
  }return glGetError()==GL_NO_ERROR?0:3;
 }
 RAWINPUTDEVICE device={1,2,0,win};
 bool raw=RegisterRawInputDevices(&device,1,sizeof(device))!=0;
 soundOn=true;ShowWindow(win,SW_SHOWMAXIMIZED);
 auto last=chrono::steady_clock::now();bool grab=false;
 for(;;){
  MSG msg;while(PeekMessage(&msg,nullptr,0,0,PM_REMOVE)){
   if(msg.message==WM_QUIT){return 0;}
   TranslateMessage(&msg);DispatchMessage(&msg);
  }
  auto now=chrono::steady_clock::now();float dt=clamp(chrono::duration<float>(now-last).count(),.00001f,.05f);last=now;
  RECT rc;GetClientRect(win,&rc);W=rc.right;H=rc.bottom;
  if(GetForegroundWindow()!=win||W<1||H<1){Sleep(50);grab=false;continue;}
  for(int k=0;k<256;k++)keys[k]=false;
  for(int k=1;k<256;k++)if(k<=2||k==VK_RETURN||k==VK_ESCAPE||k==VK_CONTROL||k==VK_SHIFT||k==VK_SPACE||k==VK_OEM_4||k==VK_OEM_6||k==86||k==VK_OEM_PLUS||k==VK_OEM_MINUS||strchr("WASDQERBFM123",k))keys[k]=(GetAsyncKeyState(k)&0x8000)!=0;
  bool active=!menu&&!paused;
  SetCursor(active?nullptr:LoadCursor(nullptr,IDC_ARROW));
  if(active){
   POINT p,c={W/2,H/2};ClientToScreen(win,&c);GetCursorPos(&p);
   if(grab){yaw+=(raw?mouseX:p.x-c.x)*sens*(1-.4f*zoom);pitch=clamp(pitch-(raw?mouseY:p.y-c.y)*sens*(1-.4f*zoom),-1.45f,1.45f);}
   SetCursorPos(c.x,c.y);
  }
  captured=grab=active;mouseX=mouseY=0;tick(dt);copy(keys,keys+256,lastKeys);render();SwapBuffers(dc);Sleep(1);
 }
}

