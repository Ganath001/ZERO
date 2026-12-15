#pragma once
// Procedural sound generators for Zero Strike. Plain C++ with no Unreal types, so the same
// code runs inside the game (through UZSProceduralSound in ZSAudio.cpp) and in the native
// preview tool (Tools/AudioPreview), which writes each sound to a .wav file.
//
// Every sound is synthesised from noise and oscillators, so the game needs no audio assets
// and there is nothing to license.
#include <cmath>
#include <cstdint>

namespace ZSSynth {

enum class EKind : uint8_t {
 RoomTone,    // 2D bed: deep concrete rumble, faint mains hum, slow air movement
 LightBuzz,   // 3D, at each ceiling light: 120 Hz ballast buzz with the odd flicker crackle
 Vent,        // 3D, ventilation duct: band-limited rushing air with a slow fan beat
 Drip,        // 3D, random water drips with a short tunnel echo
 Alarm,       // 3D, at each alarm lamp: two-tone klaxon
 Generator,   // 2D, emergency generator idling during a blackout
 PowerDown,   // one-shot: breaker thump and a falling whine as the power dies
 PowerUp,     // one-shot: relay clack and a rising whine as the power returns
 Shot,        // one-shot: a gunshot crack with a low body (for gameplay code to call)
};

// Length of a one-shot in seconds, or 0 for sounds that loop forever.
inline float OneShotSeconds(EKind K){
 switch(K){
  case EKind::PowerDown: return 3.0f;
  case EKind::PowerUp: return 2.0f;
  case EKind::Shot: return 0.9f;
  default: return 0;
 }
}

struct FVoice {
 EKind Kind=EKind::RoomTone;
 float Rate=48000;
 double T=0;            // seconds rendered so far
 uint32_t Seed=0x9e3779b9u;
 // Filter and oscillator state.
 float Brown=0, Lp1=0, Lp2=0, Bp1=0, Bp2=0, Hp=0, HpIn=0;
 double Ph1=0, Ph2=0, Ph3=0;
 float Crackle=0, NextEvent=0, EventAge=99, EventPitch=1800, Echo[4096]={}; int EchoPos=0;

 void Init(EKind InKind,float SampleRate,uint32_t InSeed){
  *this=FVoice();
  Kind=InKind; Rate=SampleRate; Seed=InSeed?InSeed:1;
  NextEvent=0.3f+Rand01()*2.0f;
 }

 float Rand01(){ Seed^=Seed<<13; Seed^=Seed>>17; Seed^=Seed<<5; return (Seed&0xffffff)/float(0x1000000); }
 float White(){ return Rand01()*2-1; }
 static float OnePole(float& S,float In,float Cut,float Rate){
  float A=1-std::exp(-6.2831853f*Cut/Rate); S+=A*(In-S); return S;
 }
 static float SoftClip(float X){ return X/(1+std::fabs(X)); }
 float Sine(double& Ph,double Hz){ Ph+=Hz/Rate; Ph-=std::floor(Ph); return std::sin(6.283185307*Ph); }

 float Next(){
  const float Dt=1.0f/Rate;
  float S=0;
  switch(Kind){
  case EKind::RoomTone:{
   Brown=(Brown+0.02f*White())*0.995f;                 // brown noise: deep, wall-filtered rumble
   float Air=OnePole(Lp1,White(),380,Rate);            // soft air hiss
   float Swell=0.75f+0.25f*std::sin(6.2831853*0.07*T)*std::sin(6.2831853*0.031*T+1);
   float Hum=0.05f*Sine(Ph1,50)+0.025f*Sine(Ph2,100)+0.01f*Sine(Ph3,150);
   S=1.6f*Brown*Swell+0.12f*Air*Swell+Hum;
   break;}
  case EKind::LightBuzz:{
   double P=Ph1+120.0/Rate; Ph1=P-std::floor(P);
   float Saw=float(2*Ph1-1);
   float Buzz=OnePole(Lp1,Saw,900,Rate);                // band-limited ballast buzz
   float Body=0.35f*Sine(Ph2,240);
   if(Crackle<=0&&Rand01()<0.6f*Dt) Crackle=0.05f+0.12f*Rand01();  // occasional flicker
   float Crk=0;
   if(Crackle>0){ Crackle-=Dt; Crk=(Rand01()<0.08f?White():0)*0.9f; }
   S=0.22f*(Buzz+Body)+Crk*0.5f;
   break;}
  case EKind::Vent:{
   float N=White();
   float Low=OnePole(Lp1,N,700,Rate), Low2=OnePole(Lp2,N,140,Rate);
   float Band=Low-Low2;                                 // 140-700 Hz rushing air
   float Fan=0.8f+0.2f*std::sin(6.2831853*7.5*T);       // blade beat
   float Gust=0.85f+0.15f*std::sin(6.2831853*0.13*T);
   S=1.6f*Band*Fan*Gust+0.04f*Sine(Ph1,45);
   break;}
  case EKind::Drip:{
   NextEvent-=Dt;
   if(NextEvent<=0){ EventAge=0; EventPitch=1300+1500*Rand01(); NextEvent=1.2f+5.0f*Rand01(); }
   float D=0;
   if(EventAge<0.25f){
    float F=EventPitch*(0.55f+0.45f*std::exp(-EventAge*40));   // pitch drops as the drop lands
    D=std::sin(6.2831853f*float(Ph1))*std::exp(-EventAge*38);
    Ph1+=F/Rate; Ph1-=std::floor(Ph1);
    EventAge+=Dt;
   }
   // Short tunnel echo: ~85 ms feedback delay, darkened.
   const int Len=int(0.085f*Rate)<4096?int(0.085f*Rate):4095;
   float Wet=Echo[(EchoPos+4096-Len)%4096];
   Echo[EchoPos]=D+OnePole(Lp1,Wet,2500,Rate)*0.45f; EchoPos=(EchoPos+1)%4096;
   S=0.7f*D+0.5f*Wet;
   break;}
  case EKind::Alarm:{
   double Cycle=std::fmod(T,1.2);
   float Hz=Cycle<0.6?660.f:880.f;
   float Edge=float(std::fmod(T,0.6));
   float Env=std::fmin(1.f,Edge*60)*std::fmin(1.f,(0.6f-Edge)*60);
   double P=Ph1+Hz/Rate; Ph1=P-std::floor(P);
   float Sq=(Ph1<0.5?1.f:-1.f);
   float Tone=OnePole(Lp1,Sq,2400,Rate);               // soften the square so it isn't harsh
   S=0.45f*Tone*Env;
   break;}
  case EKind::Generator:{
   float Wob=1+0.01f*std::sin(6.2831853*0.9*T);
   float Firing=0.6f+0.4f*std::fabs(std::sin(6.2831853*12.5*T));  // diesel firing pulses
   float Tone=0.5f*Sine(Ph1,30*Wob)+0.3f*Sine(Ph2,60*Wob)+0.12f*Sine(Ph3,90*Wob);
   float Grit=OnePole(Lp1,White(),300,Rate);
   S=(Tone+0.6f*Grit)*Firing*0.6f;
   break;}
  case EKind::PowerDown:{
   float Thump=(T<0.25)?std::sin(6.2831853*55*T)*std::exp(-T*16):0;
   float Clack=(T<0.03)?White()*float(1-T/0.03):0;
   float Hz=float(40+900*std::exp(-T*1.6));
   float Whine=Sine(Ph1,Hz)*std::exp(-T*0.9)*std::fmin(1.0,T*20);
   float Fade=T<2.6?1:float(std::fmax(0.0,(3.0-T)/0.4));
   S=(0.9f*Thump+0.6f*Clack+0.35f*Whine)*Fade;
   break;}
  case EKind::PowerUp:{
   float Clack=(T<0.03)?White()*float(1-T/0.03):0;
   float Hz=float(60+800*(1-std::exp(-T*2.0)));
   float Whine=Sine(Ph1,Hz)*std::fmin(1.0,T*4)*float(std::fmax(0.0,(2.0-T)/2.0));
   S=0.6f*Clack+0.3f*Whine;
   break;}
  case EKind::Shot:{
   float Crack=White()*std::exp(-float(T)*55);
   Crack=Crack-OnePole(Hp,Crack,500,Rate);             // high-passed crack
   float Body=std::sin(6.2831853f*float(Ph1))*std::exp(-float(T)*14);
   Ph1+=(60+120*std::exp(-T*30))/Rate; Ph1-=std::floor(Ph1);
   float Tail=OnePole(Lp1,White(),900,Rate)*std::exp(-float(T)*5)*0.4f;  // concrete slap tail
   S=1.1f*Crack+0.9f*Body+Tail;
   break;}
  }
  T+=Dt;
  return SoftClip(S*1.2f);
 }

 // Fills Out with Count mono 16-bit samples.
 void Render(int16_t* Out,int Count){
  for(int I=0;I<Count;I++){
   float V=Next();
   Out[I]=int16_t(V*30000.f);
  }
 }
};

}
