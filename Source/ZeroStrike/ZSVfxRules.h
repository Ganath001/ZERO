#pragma once
// Engine-free rules behind the effects and utility grenades, so they can be checked with g++
// (Tests/Vfx). ZSVfx.cpp and ZSGrenade.cpp call these.
#include <cmath>
#include <cstring>
#include <cctype>
#include <cstdint>

// What a bullet hit, which picks the impact effect (sparks, dust, splinters...).
enum class EZSSurface : uint8_t {Concrete, Metal, Wood, Glass, Armour, Echo};

namespace ZSVfxRules {

// Picks the surface from an asset name (material or mesh), e.g. MI_Kit_SteelBlue -> Metal.
// Anything unknown is concrete: most of Stillpoint is walls and floors.
inline EZSSurface SurfaceFromName(const char* Name){
 if(!Name) return EZSSurface::Concrete;
 char L[256]; size_t N=0;
 for(;Name[N]&&N<sizeof(L)-1;++N) L[N]=(char)std::tolower((unsigned char)Name[N]);
 L[N]=0;
 auto Has=[&](const char* K){return std::strstr(L,K)!=nullptr;};
 if(Has("glass")||Has("window")||Has("screen")||Has("monitor")) return EZSSurface::Glass;
 if(Has("wood")||Has("crate")||Has("pallet")||Has("plank")) return EZSSurface::Wood;
 if(Has("steel")||Has("metal")||Has("rust")||Has("copper")||Has("iron")||Has("door")||Has("gate")
  ||Has("rail")||Has("pipe")||Has("vent")||Has("locker")||Has("barrel")||Has("brace")||Has("frame")
  ||Has("post")||Has("hazard")||Has("rifle")||Has("weapon")) return EZSSurface::Metal;
 return EZSSurface::Concrete;
}

// Smoke cloud timing: it billows out over GrowSeconds, holds, then thins over FadeSeconds.
struct FSmoke {
 static constexpr float GrowSeconds=1.6f, Seconds=18.f, FadeSeconds=2.5f;
 static constexpr float Radius=430.f;  // cm, full size
 // Radius that blocks sight at this age (a little inside the visible edge), 0 when gone.
 static float BlockRadius(float Age){
  if(Age<0||Age>=Seconds) return 0;
  const float Grow=Age<GrowSeconds?Age/GrowSeconds:1.f;
  const float Fade=Age>Seconds-FadeSeconds?(Seconds-Age)/FadeSeconds:1.f;
  const float R=Radius*.88f*std::sqrt(Grow);
  return Fade>.35f?R:R*Fade/.35f;   // stops blocking just before it is visibly gone
 }
 // Opacity of the whole cloud 0..1 (drives the sprites and the in-smoke screen haze).
 static float Density(float Age){
  if(Age<0||Age>=Seconds) return 0;
  const float In=Age<.35f?Age/.35f:1.f;
  const float Out=Age>Seconds-FadeSeconds?(Seconds-Age)/FadeSeconds:1.f;
  return In*Out;
 }
};

// Does the segment A->B pass through the sphere (C, R)? Points as x,y,z.
inline bool SegmentHitsSphere(const float A[3],const float B[3],const float C[3],float R){
 if(R<=0) return false;
 float D[3]={B[0]-A[0],B[1]-A[1],B[2]-A[2]};
 float M[3]={A[0]-C[0],A[1]-C[1],A[2]-C[2]};
 const float DD=D[0]*D[0]+D[1]*D[1]+D[2]*D[2];
 float T=DD>1e-6f?-(M[0]*D[0]+M[1]*D[1]+M[2]*D[2])/DD:0.f;
 T=T<0?0:T>1?1:T;
 const float P[3]={M[0]+D[0]*T,M[1]+D[1]*T,M[2]+D[2]*T};
 return P[0]*P[0]+P[1]*P[1]+P[2]*P[2]<=R*R;
}

// How strongly a flashbang blinds someone, 0..1. Facing is the dot product between where they
// look and the direction to the flash (1 = staring at it); Dist in cm; bSeen = clear line.
// Looking straight at it blinds fully; turned away still leaves a short white-out.
struct FFlash {
 static constexpr float Range=2600.f;       // cm, no effect beyond
 static constexpr float FullSeconds=2.6f;   // white-out at full strength
 static constexpr float Fuse=1.1f;          // seconds after the throw
 static float Amount(float Facing,float Dist,bool bSeen){
  if(!bSeen||Dist>=Range) return 0;
  const float Face=Facing>.5f?1.f:Facing>-.2f?.35f+.65f*(Facing+.2f)/.7f:.25f;
  const float Near=Dist<400?1.f:1.f-(Dist-400)/(Range-400)*.75f;
  return Face*Near;
 }
 static float Seconds(float Amount){return Amount<=0?0:.35f+FullSeconds*Amount;}
};

// Per-round utility charges (like Valorant signature abilities): refilled every round.
struct FUtility {
 static constexpr int Smokes=1, Flashes=2;
 static constexpr float FreeRecharge=1.5f;  // seconds between throws in Free Roam / Range
};

// Bullet-hit debris bounce: reflect a velocity off a surface normal with restitution and
// friction. V and N as x,y,z (N unit length). Returns true when it should come to rest.
inline bool Bounce(float V[3],const float N[3],float Restitution,float Friction){
 const float Vn=V[0]*N[0]+V[1]*N[1]+V[2]*N[2];
 if(Vn>=0) return false;
 float T[3]={V[0]-Vn*N[0],V[1]-Vn*N[1],V[2]-Vn*N[2]};
 for(int i=0;i<3;i++) V[i]=T[i]*(1-Friction)-Vn*N[i]*Restitution;
 const float S=std::sqrt(V[0]*V[0]+V[1]*V[1]+V[2]*V[2]);
 return S<45.f&&N[2]>.6f;
}

}  // namespace ZSVfxRules
