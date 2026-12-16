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


// ---------------------------------------------------------------------------------------
// Weapon sounds. Each is a short clip rendered once into a buffer and then replayed.
// ---------------------------------------------------------------------------------------
enum class ESfx : uint8_t {
 ShotPistol, ShotRifle, ShotSniper,   // first person: crack, body, slide/bolt, concrete tail
 ShotEnemy,                           // a sentinel's rifle, heard from across the map
 Dry,                                 // trigger click on an empty magazine
 ReloadPistol, ReloadRifle, ReloadSniper,  // timed to ZSWeapons::ReloadSeconds (1.25 s)
 Equip,                               // weapon raise
 Hit, Headshot, Kill,                 // 2D hit confirmation for the shooter
 Jump, Land,                          // footwork: push-off scuff, boots and gear landing
 Step,                                // one running footstep on concrete (render 4 seeds for variety)
 BombBeep,                            // the planted bomb's chirp (3D, faster as the fuse runs down)
 BombPlanted, BombDefused,            // 2D cues: armed (rising), disarmed (falling, powering down)
 DefuseStart,                         // 2D cue for the attacker: someone started defusing
 BombBlast,                           // detonation: huge low blast and a long rumble
 WarpOut,                             // body swap wind-up: a rising, tightening void hum
 WarpIn,                              // body swap arrival: reversed whoosh, sub drop, glassy shimmer
 EchoThrow,                           // body 2 thrown: a soft woody flick and a humming orb
 EchoForm,                            // body 2 materialising: crystalline upward chime
 EchoReady,                           // 2D: body 2 has formed and can be swapped into
 EchoShatter,                         // a body shattering: glass break with a falling tone
 Count
};

inline float SfxSeconds(ESfx S){
 switch(S){
  case ESfx::ShotPistol: return .75f;
  case ESfx::ShotRifle: return .8f;
  case ESfx::ShotSniper: return 1.9f;
  case ESfx::ShotEnemy: return 1.1f;
  case ESfx::Dry: return .12f;
  case ESfx::ReloadPistol: case ESfx::ReloadRifle: case ESfx::ReloadSniper: return 1.3f;
  case ESfx::Equip: return .35f;
  case ESfx::Hit: return .09f;
  case ESfx::Headshot: return .45f;
  case ESfx::Kill: return .55f;
  case ESfx::Jump: return .2f;
  case ESfx::Land: return .35f;
  case ESfx::Step: return .24f;
  case ESfx::BombBeep: return .16f;
  case ESfx::BombPlanted: return .9f;
  case ESfx::BombDefused: return 1.1f;
  case ESfx::DefuseStart: return .4f;
  case ESfx::BombBlast: return 3.5f;
  case ESfx::WarpOut: return .45f;
  case ESfx::WarpIn: return 1.1f;
  case ESfx::EchoThrow: return .6f;
  case ESfx::EchoForm: return .8f;
  case ESfx::EchoReady: return .35f;
  case ESfx::EchoShatter: return .9f;
  default: return .1f;
 }
}

struct FSfxBuilder {
 float* Buf; int N; float Rate; uint32_t Seed;
 float Rand01(){ Seed^=Seed<<13; Seed^=Seed>>17; Seed^=Seed<<5; return (Seed&0xffffff)/float(0x1000000); }
 float White(){ return Rand01()*2-1; }
 int At(float Sec) const { return int(Sec*Rate); }

 // Gunshot made of five layers. All levels are linear gains before the final limiter.
 struct FShot {
  float Crack, CrackDecay, CrackHp;      // supersonic crack: high-passed noise burst
  float Body, BodyHz0, BodyHz1, BodyDecay;  // muzzle blast thump: falling sine
  float Growl, GrowlLp, GrowlDecay;      // mid-range blast: low-passed noise
  float Mech, MechHz, MechAt;            // slide / bolt ring
  float Tail, TailDecay, TailLp;         // room tail with concrete slap-back taps
  float CrackLp=5500;                    // top of the crack band, Hz
 };
 void Shot(float Start,const FShot& P){
  float Hp=0,HpS=0,Lp=0,Lt=0,C1=0,C2=0; double Ph=0;
  float Acl=1-std::exp(-6.2831853f*P.CrackLp/Rate);
  int S0=At(Start);
  float Ac=1-std::exp(-6.2831853f*P.CrackHp/Rate), Ag=1-std::exp(-6.2831853f*P.GrowlLp/Rate), At_=1-std::exp(-6.2831853f*P.TailLp/Rate);
  for(int I=S0;I<N;I++){
   float T=(I-S0)/Rate, Nz=White();
   HpS+=Ac*(Nz-HpS); Hp=Nz-HpS;
   C1+=Acl*(Hp-C1); C2+=Acl*(C1-C2); Hp=C2*1.8f;   // band-limit the crack so it bites, not hisses
   float Crack=P.Crack*Hp*std::exp(-T*P.CrackDecay)*(T<.0015f?T/.0015f:1);
   float Hz=P.BodyHz1+(P.BodyHz0-P.BodyHz1)*std::exp(-T*35);
   Ph+=Hz/Rate; Ph-=std::floor(Ph);
   float Body=P.Body*float(std::sin(6.283185307*Ph))*std::exp(-T*P.BodyDecay)*(T<.002f?T/.002f:1);
   Lp+=Ag*(Nz-Lp);
   float Growl=P.Growl*Lp*3*std::exp(-T*P.GrowlDecay);
   Lt+=At_*(Nz-Lt);
   float Tail=P.Tail*Lt*3*std::exp(-T*P.TailDecay)*(T<.02f?T/.02f:1);
   Buf[I]+=Crack+Body+Growl+Tail;
  }
  if(P.Mech>0) Ring(Start+P.MechAt,P.Mech,P.MechHz,45);
  // Concrete slap-back: two quieter, darker copies of the blast.
  for(int K=0;K<2;K++){
   float D=(K?.13f:.055f)+.01f*Rand01(), G=P.Tail*(K?.35f:.55f);
   float L=0; int S1=At(Start+D);
   for(int I=S1;I<N&&I<S1+At(.25f);I++){ float T=(I-S1)/Rate; L+=.08f*(White()-L); Buf[I]+=G*L*4*std::exp(-T*18); }
  }
 }
 // Metallic ring: inharmonic partials, like a part of a gun or a steel plate.
 void Ring(float Start,float Gain,float Hz,float Decay){
  const float Ratios[4]={1.f,1.59f,2.14f,2.83f}, Gains[4]={1.f,.6f,.4f,.25f};
  int S0=At(Start);
  for(int I=S0;I<N;I++){
   float T=(I-S0)/Rate, V=0;
   for(int K=0;K<4;K++) V+=Gains[K]*std::sin(6.2831853f*Hz*Ratios[K]*T)*std::exp(-T*Decay*(1+K*.5f));
   Buf[I]+=Gain*V*(T<.0005f?T/.0005f:1);
  }
 }
 // Mechanical clack: a band-passed noise click plus a short ring. Bright=true for small parts.
 void Clack(float Start,float Gain,float Hz,bool Bright){
  float Lo=0,Hi=0; int S0=At(Start);
  float A1=1-std::exp(-6.2831853f*Hz*1.8f/Rate), A2=1-std::exp(-6.2831853f*Hz*.35f/Rate);
  for(int I=S0;I<N&&I<S0+At(.05f);I++){
   float T=(I-S0)/Rate, Nz=White();
   Lo+=A1*(Nz-Lo); Hi+=A2*(Nz-Hi);
   Buf[I]+=Gain*(Lo-Hi)*2.5f*std::exp(-T*(Bright?160:90));
  }
  Ring(Start,Gain*.25f,Hz,Bright?90:60);
 }
 // A short scrape: noise swept between two band centres (magazine sliding in or out).
 void Slide(float Start,float Len,float Gain,float Hz0,float Hz1){
  float Lo=0,Hi=0; int S0=At(Start);
  for(int I=S0;I<N&&I<S0+At(Len);I++){
   float T=(I-S0)/Rate, U=T/Len, Hz=Hz0+(Hz1-Hz0)*U;
   float A1=1-std::exp(-6.2831853f*Hz*1.5f/Rate), A2=1-std::exp(-6.2831853f*Hz*.5f/Rate), Nz=White();
   Lo+=A1*(Nz-Lo); Hi+=A2*(Nz-Hi);
   Buf[I]+=Gain*(Lo-Hi)*2*std::sin(3.1415926f*U)*(.6f+.4f*Rand01());
  }
 }
 // Pitch glide from Hz0 to Hz1 (exponential) with an attack and a release, optionally
 // with tremolo (Wobble Hz) and a detuned twin for width.
 void Sweep(float Start,float Len,float Gain,float Hz0,float Hz1,float Attack,float Wobble=0){
  int S0=At(Start); double Ph=0,Ph2=0;
  for(int I=S0;I<N&&I<S0+At(Len);I++){
   float T=(I-S0)/Rate, U=T/Len;
   float Hz=Hz0*std::pow(Hz1/Hz0,U);
   Ph+=Hz/Rate; Ph2+=Hz*1.007f/Rate;
   float Env=(T<Attack?T/Attack:1)*(1-U);
   if(Attack>=Len*.9f) Env=U*U;          // swell up to the end (a wind-up)
   float Trem=Wobble>0?(.65f+.35f*std::sin(6.2831853f*Wobble*T)):1;
   Buf[I]+=Gain*Env*Trem*float(std::sin(6.283185307*Ph)*.6+std::sin(6.283185307*Ph2)*.4);
  }
 }
 // Filtered noise with a moving band (a whoosh). Rising=true swells toward the end.
 void Whoosh(float Start,float Len,float Gain,float Hz0,float Hz1,bool Rising){
  float Lo=0,Hi=0; int S0=At(Start);
  for(int I=S0;I<N&&I<S0+At(Len);I++){
   float T=(I-S0)/Rate, U=T/Len, Hz=Hz0*std::pow(Hz1/Hz0,U);
   float A1=1-std::exp(-6.2831853f*Hz*1.4f/Rate), A2=1-std::exp(-6.2831853f*Hz*.6f/Rate), Nz=White();
   Lo+=A1*(Nz-Lo); Hi+=A2*(Nz-Hi);
   float Env=Rising?U*U*U:(1-U)*(1-U)*(T<.01f?T/.01f:1);
   Buf[I]+=Gain*(Lo-Hi)*3*Env;
  }
 }
 void Tone(float Start,float Len,float Gain,float Hz,float Decay){
  int S0=At(Start);
  for(int I=S0;I<N&&I<S0+At(Len);I++){
   float T=(I-S0)/Rate;
   Buf[I]+=Gain*std::sin(6.2831853f*Hz*T)*std::exp(-T*Decay)*(T<.002f?T/.002f:1);
  }
 }
};

// Renders sound S into Out (Count mono 16-bit samples at Rate). Count should be
// SfxSeconds(S)*Rate. Seed varies the noise so repeated shots don't sound identical.
inline void RenderSfx(ESfx S,int16_t* Out,int Count,float Rate,uint32_t Seed){
 float* Buf=new float[Count]();
 FSfxBuilder B{Buf,Count,Rate,Seed?Seed:1};
 using FShot=FSfxBuilder::FShot;
 float Drive=1.6f;
 switch(S){
  case ESfx::ShotPistol:   // snappy 9 mm: bright crack, short body, slide snap
   B.Shot(0,FShot{.9f,70,1800, 1.0f,170,70,22, .45f,1400,30, .10f,2600,.045f, .22f,7,1100, 6500});
   B.Clack(.07f,.18f,1900,true);
   break;
  case ESfx::ShotRifle:    // AK-9 Vermillion: heavy crack, chesty body, growl; short tail so autofire stays clear
   B.Shot(0,FShot{1.0f,55,1500, 1.2f,140,55,16, .7f,1100,22, .08f,1700,.03f, .28f,6,900, 5000});
   Drive=2.0f;
   break;
  case ESfx::ShotSniper:   // Longshot: huge blast, long rolling tail, then the bolt is worked
   B.Shot(0,FShot{1.2f,35,1200, 1.6f,95,34,7, .9f,800,9, .0f,0,0, .45f,2.2f,600, 4200});
   B.Clack(.62f,.35f,900,false); B.Slide(.66f,.12f,.18f,1500,2600);
   B.Slide(.86f,.1f,.18f,2600,1500); B.Clack(.98f,.4f,1100,false);
   Drive=2.2f;
   break;
  case ESfx::ShotEnemy:    // distant rifle: little crack, mostly blast and room
   B.Shot(0,FShot{.35f,60,2200, .8f,120,50,14, .7f,700,15, 0,0,0, .45f,4,700, 2200});
   break;
  case ESfx::Dry:
   B.Clack(0,.5f,3400,true); B.Clack(.035f,.25f,2600,true);
   break;
  case ESfx::ReloadPistol:  // mag release and drop, new mag seated, slide released
   B.Clack(.08f,.4f,2200,true); B.Slide(.12f,.15f,.2f,1800,900);
   B.Slide(.62f,.12f,.2f,900,1800); B.Clack(.76f,.6f,1500,false);
   B.Clack(1.06f,.55f,1900,false); B.Clack(1.1f,.35f,2600,true);
   break;
  case ESfx::ReloadRifle:   // mag rocked out, new mag slapped in, charging handle pulled and released
   B.Clack(.1f,.45f,1300,false); B.Slide(.14f,.2f,.22f,1400,700);
   B.Slide(.58f,.14f,.22f,700,1500); B.Clack(.72f,.8f,1000,false); B.Clack(.75f,.3f,2400,true);
   B.Slide(.96f,.08f,.2f,1800,3000); B.Clack(1.04f,.45f,2000,true); B.Clack(1.12f,.6f,1300,false);
   break;
  case ESfx::ReloadSniper:  // bolt up and back, round pressed in, bolt home and down
   B.Clack(.08f,.45f,1200,false); B.Slide(.12f,.14f,.22f,2600,1500);
   B.Clack(.5f,.35f,2400,true); B.Slide(.55f,.1f,.15f,1200,1800);
   B.Slide(.85f,.14f,.22f,1500,2600); B.Clack(1.0f,.5f,1100,false); B.Clack(1.06f,.3f,1800,true);
   break;
  case ESfx::Equip:
   B.Slide(0,.12f,.15f,900,1700); B.Clack(.13f,.4f,1600,false);
   break;
  case ESfx::Hit:           // dry tick so the shooter knows a shot landed
   B.Tone(0,.06f,.45f,2100,70); B.Clack(0,.25f,3000,true);
   break;
  case ESfx::Headshot:      // bright metallic dink
   B.Ring(0,.35f,1750,9); B.Clack(0,.3f,3600,true);
   break;
  case ESfx::Kill:          // low thunk then a rising two-note confirm
   B.Tone(0,.2f,.7f,110,18); B.Tone(.06f,.18f,.3f,880,14); B.Tone(.16f,.35f,.35f,1320,9);
   break;
  case ESfx::Jump:          // boot scuff on concrete and a cloth rustle
   B.Slide(0,.09f,.35f,900,500); B.Slide(.02f,.14f,.12f,2500,3500);
   break;
  case ESfx::Land:          // heavy boot thud, grit, and the kit rattling
   B.Tone(0,.18f,.9f,75,22); B.Slide(0,.06f,.5f,700,400); B.Clack(.02f,.12f,1400,false);
   B.Slide(.03f,.15f,.12f,3000,2000); B.Clack(.07f,.08f,2600,true);
   break;
  case ESfx::Step: {        // rubber heel strike, grit under the sole, faint gear jingle
   const float Lean=B.Rand01();   // each seed lands a little differently (left/right foot)
   B.Tone(0,.09f,.55f,85+30*Lean,45);
   B.Slide(0,.045f,.42f,900+300*Lean,500);
   B.Slide(.035f,.07f,.16f,2600,1800+600*Lean);
   B.Clack(.01f,.05f,1500+500*Lean,false);
   if(Lean>.6f) B.Clack(.05f,.03f,3100,true);
   Drive=1.3f;
   break;
  }
  case ESfx::BombBeep:      // short bright chirp with a little body
   B.Tone(0,.11f,.55f,2700,22); B.Tone(0,.11f,.18f,5400,35); B.Tone(0,.05f,.15f,900,60);
   Drive=1.3f;
   break;
  case ESfx::BombPlanted:   // latch clack, then three rising arming tones
   B.Clack(0,.55f,1100,false); B.Clack(.04f,.3f,2400,true);
   B.Tone(.15f,.18f,.35f,660,10); B.Tone(.33f,.18f,.38f,990,10); B.Tone(.51f,.35f,.42f,1320,7);
   break;
  case ESfx::BombDefused:   // snip, then a falling power-down
   B.Clack(0,.5f,3000,true); B.Clack(.03f,.35f,1800,false);
   B.Tone(.12f,.25f,.4f,1320,8); B.Tone(.32f,.25f,.38f,880,8); B.Tone(.52f,.5f,.4f,440,5);
   break;
  case ESfx::DefuseStart:   // tool on casing: scrape and two ticks
   B.Slide(0,.14f,.3f,1400,2600); B.Clack(.15f,.35f,2200,true); B.Clack(.24f,.3f,2600,true);
   break;
  case ESfx::BombBlast:     // detonation in a concrete bunker: crack, chest thump, long rumble
   B.Shot(0,FShot{1.1f,22,900, 2.4f,80,26,2.2f, 1.6f,600,2.0f, 0,0,0, .9f,1.1f,450, 3200});
   B.Tone(0,2.5f,.9f,38,1.6f);
   Drive=2.6f;
   break;
  case ESfx::WarpOut:       // the void pulls: rising hum with a fast tremolo, air rushing in
   B.Sweep(0,.45f,.45f,90,340,.44f,22); B.Sweep(0,.45f,.18f,360,1360,.44f,31);
   B.Whoosh(0,.45f,.5f,300,3200,true);
   break;
  case ESfx::WarpIn:        // snap out: sub drop, a falling whoosh, then a glassy shimmer tail
   B.Tone(0,.5f,.9f,58,6); B.Sweep(0,.35f,.5f,420,70,.005f);
   B.Whoosh(0,.6f,.6f,4200,300,false);
   B.Ring(.02f,.12f,2350,7); B.Ring(.05f,.08f,3170,8); B.Ring(.09f,.06f,4020,9);
   Drive=1.8f;
   break;
  case ESfx::EchoThrow:     // a flick and a humming orb leaving the hand
   B.Slide(0,.08f,.3f,800,1800); B.Sweep(.03f,.55f,.22f,520,300,.03f,14);
   B.Whoosh(.02f,.3f,.25f,2400,700,false);
   break;
  case ESfx::EchoForm:      // crystalline chime climbing as the body opens out
   B.Whoosh(0,.25f,.3f,600,3000,true);
   B.Ring(.22f,.12f,1180,6); B.Ring(.3f,.1f,1770,7); B.Ring(.38f,.09f,2360,8);
   B.Tone(.22f,.5f,.35f,88,8);
   break;
  case ESfx::EchoReady:     // soft two-note confirm in the head
   B.Tone(0,.15f,.25f,990,16); B.Tone(.09f,.25f,.25f,1480,12);
   break;
  case ESfx::EchoShatter:   // glass breaking into the void, with a falling moan
   B.Whoosh(0,.3f,.8f,6000,1500,false); B.Clack(0,.5f,4200,true); B.Clack(.02f,.4f,3100,true);
   B.Ring(.01f,.2f,2900,14); B.Ring(.03f,.15f,3700,16);
   B.Sweep(.02f,.8f,.4f,300,60,.01f,9);
   Drive=1.7f;
   break;
  default: break;
 }
 // Fade the last 30 ms, then a soft limiter for loudness without hard clipping.
 int Fade=int(.03f*Rate);
 for(int I=0;I<Count;I++){
  float V=Buf[I]*Drive;
  if(I>Count-Fade) V*=float(Count-I)/Fade;
  V=std::tanh(V)*.92f;
  Out[I]=int16_t(V*32000.f);
 }
 delete[] Buf;
}
}
