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
struct Block{float x,z,w,d,h;int color;};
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
void layout(){
 for(int s:{-1,1}){
  auto wall=[&](int a,int b,int c,int d,int h){walls.push_back({float(s*a),float(b),float(c),float(d),float(h),0xb4afa2});};
  wall(31,0,2,64,8);wall(0,s*31,64,2,8);wall(14,-7,15,3,5);wall(13,12,12,3,5);wall(22,1,3,13,5);
  walls.push_back({5.f*s,-7,1.4f,3,5,0xc0b5a0});
  for(int a:{0,1})walls.push_back({s*(a?17.f:8.f),a?-17.f:0.f,3,3,2.4f,0x344655});
 }
 for(int b:{-21,18})walls.push_back({0,float(b),3,3,2.4f,0x344655});
}
bool clearAt(float a,float b){
 for(auto w:walls)if(abs(a-w.x)<w.w/2+.39f&&abs(b-w.z)<w.d/2+.39f)return false;
 return true;
}
void slide(float& a,float& b,float dx,float dz){
 if(clearAt(a+dx,b))a+=dx;
 if(clearAt(a,b+dz))b+=dz;
}
void resetRound(){
 x=yaw=pitch=vy=endTime=cool=reload=hit=hurt=dash=speedBoost=zoom=0;
 z=25;height=1.7f;hp=100;timer=100;leftCount=5;zone=0;
 for(int i=0;i<3;i++)ammo[i]=cap[i];
 for(int i=0;i<5;i++)bots[i]={-16.f+8*i,-14.f-6*(i%2),1+i*.25f,100};
 match.Begin();
}
float trace(float a,float b,float y,float u,float v,float q,bool target){
 for(float r=.08f;r<70;r+=.075f){
  float X=a+r*u,Z=b+r*v,Y=y+r*q;
  if(Y<0||Y>12)return r;
  if(abs(X)<5.5&&abs(Z+7)<1.5&&Y>4.4&&Y<5.6)return r;
  for(auto w:walls)if(abs(X-w.x)<w.w/2&&abs(Z-w.z)<w.d/2&&Y<w.h)return r;
  if(target)for(auto& bot:bots)if(bot.hp>0&&abs(X-bot.x)<.42&&abs(Z-bot.z)<.42&&Y<1.91){
   bot.hp-=damage[slot]*(Y>1.44?2:1);hit=.15f;
   if(bot.hp<=0)--leftCount;chime(1);
   return r;
  }
 }
 return 70;
}
// Shared distance field lets opponents route around the courtyard walls.
int costs[61][61];float refresh=0;
void field(){
 struct Cell{int a,b;};Cell queue[61*61];int head=0,tail=0;
 for(int i=0;i<=60;i++)for(int j=0;j<=60;j++)costs[i][j]=clearAt(float(i-30),float(j-30))?9999:10000;
 auto add=[&](int a,int b,int cost){
  if(a<0||a>60||b<0||b>60||costs[a][b]!=9999)return;
  costs[a][b]=cost;queue[tail++]={a,b};
 };
 add(int(round(x))+30,int(round(z))+30,0);
 while(head<tail){
  auto [a,b]=queue[head++];int n=costs[a][b]+1;
  add(a+1,b,n);add(a-1,b,n);add(a,b+1,n);add(a,b-1,n);
 }
}
void tick(float dt){
 if(menu||paused){if(tap(VK_RETURN)){if(menu){match={};resetRound();}menu=paused=false;}return;}
 if(tap(VK_ESCAPE)){paused=true;return;}
 if(endTime>0){endTime-=dt;if(endTime<=0){if(match.Complete())menu=true;else resetRound();}return;}
 if(tap(77))soundOn=!soundOn;
 if(tap(VK_OEM_PLUS))sens=min(.006f,sens+.0003f);
 if(tap(VK_OEM_MINUS))sens=max(.0005f,sens-.0003f);
 if(match.Buy>0){match.Shop(tap('B'),tap('F'),dt);return;}
 for(int i=0;i<3;i++)if(tap('1'+i)&&slot!=i){slot=i;reload=0;}
 zoom+=(float(keys[VK_RBUTTON])-zoom)*min(1.f,14*dt);
 float f=float(keys['W']-keys['S']),s=float(keys['D']-keys['A']);
 dash-=dt;speedBoost-=dt;
 if(tap('Q')&&dash<=0){dash=3;speedBoost=.14f;}
 if(speedBoost>0&&!s&&!f)f=1;
 float dist=dt*(speedBoost>0?16.f:keys[VK_CONTROL]?2.6f:keys[VK_SHIFT]?7.f:4.5f)/(s&&f?1.4142f:1.f);
 slide(x,z,(sin(yaw)*f+cos(yaw)*s)*dist,(-cos(yaw)*f+sin(yaw)*s)*dist);
 float floorY=keys[VK_CONTROL]?1.12f:1.7f;
 if(tap(VK_SPACE)&&height<=floorY+.01f)vy=5;
 vy-=14*dt;height+=vy*dt;if(height<floorY){height=floorY;vy=0;}
 zone=0;for(int k:{-1,1})if(hypot(x-k*12.5f,z+12.f)<3)zone=k==1?1:2;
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
   int a=int(round(b.x))+30,c=int(round(b.z))+30,best=9999;
   for(int j=-1;j<=1;j++)for(int k=-1;k<=1;k++){
    if(abs(j)+abs(k)!=1||a+j<0||a+j>60||c+k<0||c+k>60)continue;
    if(costs[a+j][c+k]<best){best=costs[a+j][c+k];U=a+j-30-b.x;V=c+k-30-b.z;}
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
 double v=.065-.027*zoom,u=v*W/H;
 glFrustum(-u,u,-v,v,.1,130);
 glMatrixMode(GL_MODELVIEW);glLoadIdentity();glRotatef(-pitch*57.29578f,1,0,0);glRotatef(yaw*57.29578f,0,1,0);glTranslatef(-x,-height,-z);
 for(int i=-10;i<=10;i++)for(int j=-10;j<=10;j++)box(i*3,-.11f,j*3,3,.22f,3,(i+j)%2?0x848988:0x8c9290);
 for(int i=-10;i<=10;i++){box(i*3+1.5f,.005f,0,.025f,.01f,60,0x5b6061);box(0,.005f,i*3+1.5f,60,.01f,.025f,0x5b6061);}
 for(auto w:walls){
  box(w.x,w.h/2,w.z,w.w,w.h,w.d,w.color);
  box(w.x,w.h,w.z,w.w+.15f,.17f,w.d+.15f,0x465563);
  box(w.x,w.h-.45f,w.z,w.w+.03f,.12f,w.d+.03f,w.h<3?gold:0x78818a);
  box(w.x,.17f,w.z,w.w+.06f,.34f,w.d+.06f,0x37434a);
 }
 box(0,5,-7,11,1.2f,3,0x63727a);
 for(int k:{-1,1}){
  int c=k>0?gold:teal;
  for(int i=0;i<48;i++){
   float angle=i*.1308997f;
   box(12.5f*k+3*cos(angle),.028f,-12.f+3*sin(angle),.32f,.04f,.32f,c);
  }
  box(12.5f*k,.03f,-12.f,1.2f,.06f,1.2f,c);
  box(k*3,.02f,0,.09f,.02f,58,c);
 }
 for(auto b:bots)if(b.hp>0){
  for(float k:{-.18f,.18f})box(b.x+k,.33f,b.z,.26f,.66f,.36f,0x222a38);
  box(b.x,1,b.z,.78f,.88f,.54f,0xc42f3f);
  box(b.x,1.67f,b.z,.51f,.46f,.51f,0x282f39);
  box(b.x,1.68f,b.z,.54f,.14f,.54f,gold);
  box(b.x,2.12f,b.z,b.hp*.0075f,.045f,.04f,red);
 }
 glLoadIdentity();glClear(GL_DEPTH_BUFFER_BIT);
 glTranslatef(.24f-.18f*zoom,-.205f-(reload>0?.16f:0),-.49f+(cool>gap[slot]-.06f?.04f:0));
 box(0,0,0,.145f,.145f,.47f,0x28333e);box(0,.08f,0,.1f,.025f,.37f,0x526475);
 box(0,.04f,.24f,.08f,.012f,.01f,teal);box(0,.01f,-.32f,.076f,.075f,slot==2?.55f:.25f,0x151b21);
 glDisable(GL_DEPTH_TEST);glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,W,H,0,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();
 int X=W/2,Y=H/2;
 char buf[190];
 rect(0,0,W,46,ink);rect(0,H-64,W,64,ink);
 label(20,30,"ZERO STRIKE   /   COURTYARD",gold);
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
 for(auto w:walls)rect(98+2.5f*(w.x-w.w/2),144+2.5f*(w.z-w.d/2),2.5f*w.w,2.5f*w.d,0x60717d);
 label(60,120,"B",teal);label(124,120,"A",gold);
 for(auto b:bots)if(b.hp>0)rect(96+b.x*2.5f,142+b.z*2.5f,4,4,red);
 rect(95+x*2.5f,141+z*2.5f,6,6,0xffffff);
 rect(96+x*2.5f+7*sin(yaw),142+z*2.5f-7*cos(yaw),4,4,teal);
 if(menu||paused){
  rect(X-312,Y-158,624,316,ink);rect(X-312,Y-158,5,316,gold);
  label(X-270,Y-113,"01    /    SOLO     +     FIRST TO THREE",teal);
  label(X-270,Y-53,paused?"PAUSED":match.Complete()?(match.Wins==3?"MATCH WON":"MATCH LOST"):"ZERO STRIKE",0xffffff,1);
  label(X-270,Y-12,"Clear five bots or hold E on A or B for 3s and survive 12s.");
  label(X-270,Y+22,"WASD move    Shift sprint    Ctrl crouch    Space jump    Q dash");
  label(X-270,Y+53,"Click fire    Right zoom    R reload    1-3 slots    +/- sensitivity");
  label(X-270,Y+112,paused?"ENTER   /   RESUME":"ENTER   /   START MATCH",gold);
  label(X+103,Y+112,"M mute   Alt+F4 exit");
 }else if(endTime>0||match.Buy>0||match.Link>0||zone){
  rect(X-246,70,492,50,ink);
  if(endTime>0)sprintf_s(buf,"%s    /    %d - %d",match.Won?"ROUND WON":"ROUND LOST",match.Wins,match.Losses);
  else if(match.Buy>0)sprintf_s(buf,"BUY  %02ds    B   %s     F   START NOW",(int)ceil(match.Buy),match.Shield?"EQUIPPED":"ARMOR $400");
  else if(match.Link>0)sprintf_s(buf,"LINK ACTIVE    /    SURVIVE %.1fs",match.Link);
  else sprintf_s(buf,"SITE %c    /    HOLD E    %.1f / 3s",zone==1?'A':'B',match.Hold);
  label(X-218,102,buf,gold);
 }
}

LRESULT CALLBACK events(HWND win,UINT m,WPARAM a,LPARAM b){
 if(m==WM_CLOSE){PostQuitMessage(0);return 0;}
 if(m==WM_KILLFOCUS){if(!menu)paused=true;}
 return DefWindowProcA(win,m,a,b);
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR args,int){
 layout();resetRound();
 if(strstr(args,"--test")){
  _set_error_mode(_OUT_TO_STDERR);
  assert(walls.size()==18&&clearAt(x,z)&&!clearAt(0,18));
  menu=false;keys['B']=keys['F']=true;tick(.01f);
  assert(match.Shield==50&&!match.Buy);
  keys['B']=keys['F']=false;
  keys['W']=true;for(int i=0;i<200;i++)tick(.01f);
  assert(z>19&&z<20);
  keys['W']=false;keys['E']=true;x=12.5f;z=-12.f;
  for(int i=0;i<301;i++)tick(.01f);
  assert(match.Link>11);
  for(int i=0;i<1201;i++){hp=100;tick(.01f);}
  assert(match.Wins==1&&endTime>0);
  for(int i=0;i<301;i++)tick(.01f);
  assert(match.Buy>0&&hp==100&&match.Shield==0&&match.Credits==1200);
  keys['E']=false;keys['F']=true;tick(.01f);keys['F']=false;
  float closest=99;
  for(int i=0;i<3200;i++){
   hp=100;tick(.01f);
   for(auto bot:bots)closest=min(closest,hypot(bot.x-x,bot.z-z));
  }
  assert(closest<12);
  x=0;z=5;bots[0]={0,-3,1,100};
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
 HWND win=CreateWindowA(wc.lpszClassName,"Zero Strike | Courtyard - Solo Playtest",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,1200,740,nullptr,nullptr,instance,nullptr);
 if(!win)return 1;
 HDC dc=GetDC(win);PIXELFORMATDESCRIPTOR pf={};pf.nSize=sizeof(pf);pf.nVersion=1;pf.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;pf.cColorBits=32;pf.cDepthBits=24;
 if(!SetPixelFormat(dc,ChoosePixelFormat(dc,&pf),&pf)||!wglMakeCurrent(dc,wglCreateContext(dc)))return 2;
 for(int i=0;i<2;i++){
  HFONT font=CreateFontA(i?-48:-18,0,0,0,700,0,0,0,ANSI_CHARSET,0,0,ANTIALIASED_QUALITY,0,"Segoe UI");
  auto old=SelectObject(dc,font);fonts[i]=glGenLists(128);wglUseFontBitmapsA(dc,0,128,fonts[i]);SelectObject(dc,old);DeleteObject(font);
 }
 if(strstr(args,"--render")){
  W=960;H=540;render();menu=false;match.Buy=0;x=3;z=5;render();glFinish();
  vector<unsigned char> pix(W*H*3);
  glReadPixels(0,0,W,H,GL_RGB,GL_UNSIGNED_BYTE,pix.data());
  for(int i=0;i<W*H*3;i+=3)swap(pix[i],pix[i+2]);
  BITMAPFILEHEADER file={};file.bfType=0x4D42;file.bfOffBits=54;file.bfSize=54+(DWORD)pix.size();
  BITMAPINFOHEADER info={};info.biSize=40;info.biWidth=W;info.biHeight=H;info.biPlanes=1;info.biBitCount=24;
  FILE* out=nullptr;if(!fopen_s(&out,"preview.bmp","wb")){
   fwrite(&file,14,1,out);fwrite(&info,40,1,out);fwrite(pix.data(),1,pix.size(),out);fclose(out);
  }return glGetError()==GL_NO_ERROR?0:3;
 }
 soundOn=true;ShowWindow(win,SW_SHOWMAXIMIZED);
 auto last=chrono::steady_clock::now();bool grab=false;
 for(;;){
  MSG msg;while(PeekMessage(&msg,nullptr,0,0,PM_REMOVE)){
   if(msg.message==WM_QUIT){return 0;}
   TranslateMessage(&msg);DispatchMessage(&msg);
  }
  auto now=chrono::steady_clock::now();float dt=min(.033f,chrono::duration<float>(now-last).count());last=now;
  RECT rc;GetClientRect(win,&rc);W=rc.right;H=rc.bottom;
  if(GetForegroundWindow()!=win||W<1||H<1){Sleep(50);grab=false;continue;}
  for(int k=0;k<256;k++)keys[k]=false;
  for(int k=1;k<256;k++)if(k<=2||k==VK_RETURN||k==VK_ESCAPE||k==VK_CONTROL||k==VK_SHIFT||k==VK_SPACE||k==VK_OEM_PLUS||k==VK_OEM_MINUS||strchr("WASDQERBFM123",k))keys[k]=(GetAsyncKeyState(k)&0x8000)!=0;
  bool active=!menu&&!paused;
  SetCursor(active?nullptr:LoadCursor(nullptr,IDC_ARROW));
  if(active){
   POINT p,c={W/2,H/2};ClientToScreen(win,&c);GetCursorPos(&p);
   if(grab){yaw+=(p.x-c.x)*sens*(1-.45f*zoom);pitch=clamp(pitch-(p.y-c.y)*sens*(1-.45f*zoom),-1.45f,1.45f);}
   SetCursorPos(c.x,c.y);
  }
  grab=active;tick(dt);copy(keys,keys+256,lastKeys);render();SwapBuffers(dc);Sleep(5);
 }
}

