// Checks the effect and grenade rules in ZSVfxRules.h without Unreal:
//   g++ -std=c++20 -ISource/ZeroStrike Tests/Vfx/VfxTest.cpp -o /tmp/vfx && /tmp/vfx
#include "ZSVfxRules.h"
#include <cstdio>
static int Fails=0;
#define CHECK(X) do{if(!(X)){std::printf("FAIL line %d: %s\n",__LINE__,#X);++Fails;}}while(0)
using namespace ZSVfxRules;

int main(){
 // Surfaces from the Stillpoint kit's material names.
 CHECK(SurfaceFromName("MI_Kit_SteelBlue")==EZSSurface::Metal);
 CHECK(SurfaceFromName("MI_Kit_WallPaint")==EZSSurface::Concrete);
 CHECK(SurfaceFromName("MI_Kit_Wood")==EZSSurface::Wood);
 CHECK(SurfaceFromName("MI_Kit_Screen")==EZSSurface::Glass);
 CHECK(SurfaceFromName("SM_FieldPost")==EZSSurface::Metal);
 CHECK(SurfaceFromName("")==EZSSurface::Concrete);
 CHECK(SurfaceFromName(nullptr)==EZSSurface::Concrete);

 // Smoke: grows, blocks, then stops blocking before it is gone.
 CHECK(FSmoke::BlockRadius(0)==0);
 CHECK(FSmoke::BlockRadius(.4f)>0&&FSmoke::BlockRadius(.4f)<FSmoke::BlockRadius(2));
 CHECK(FSmoke::BlockRadius(10)>300);
 CHECK(FSmoke::BlockRadius(FSmoke::Seconds-.1f)<FSmoke::BlockRadius(10)*.2f);
 CHECK(FSmoke::BlockRadius(FSmoke::Seconds)==0);
 CHECK(FSmoke::Density(5)==1); CHECK(FSmoke::Density(-1)==0);

 // Sight lines through a sphere.
 const float C[3]={0,0,0}, A[3]={-1000,0,0}, B[3]={1000,0,0}, Up[3]={-1000,500,0}, Up2[3]={1000,500,0};
 CHECK(SegmentHitsSphere(A,B,C,400));
 CHECK(!SegmentHitsSphere(Up,Up2,C,400));
 const float Near[3]={-1000,0,0}, Short[3]={-600,0,0};
 CHECK(!SegmentHitsSphere(Near,Short,C,400));   // stops before the cloud
 const float Inside[3]={100,0,0};
 CHECK(SegmentHitsSphere(Inside,B,C,400));      // starts inside the cloud

 // Flash: facing it blinds more than turning away; walls and range stop it.
 CHECK(FFlash::Amount(1,500,true)>FFlash::Amount(-1,500,true));
 CHECK(FFlash::Amount(1,500,false)==0);
 CHECK(FFlash::Amount(1,FFlash::Range+1,true)==0);
 CHECK(FFlash::Amount(1,300,true)==1);
 CHECK(FFlash::Seconds(1)>2.5f&&FFlash::Seconds(0)==0);

 // Debris: bounces up off a floor, then settles.
 float V[3]={300,0,-600}; const float N[3]={0,0,1};
 CHECK(!Bounce(V,N,.35f,.2f)); CHECK(V[2]>0&&V[2]<300&&V[0]<300);
 float Slow[3]={10,0,-40};
 CHECK(Bounce(Slow,N,.35f,.2f));

 std::printf(Fails?"%d failures\n":"All VFX rule checks passed\n",Fails);
 return Fails?1:0;
}
