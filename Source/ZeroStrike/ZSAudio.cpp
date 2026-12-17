#include "ZSAudio.h"
#include "ZSAudioSynth.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWaveProcedural.h"
#include "TimerManager.h"
#include "UObject/Package.h"

using ZSSynth::ESfx;

namespace {
constexpr int32 SampleRate=48000;
constexpr int32 Variants=4;  // shots and hit ticks cycle through slightly different renders

TArray<uint8> Cache[int32(ESfx::Count)][Variants];
int32 NextVariant=0;
TWeakObjectPtr<UAudioComponent> ReloadVoice;

const TArray<uint8>& Clip(ESfx S,int32 Variant){
 TArray<uint8>& C=Cache[int32(S)][Variant];
 if(C.Num()==0){
  const int32 Samples=int32(ZSSynth::SfxSeconds(S)*SampleRate);
  C.SetNumZeroed(Samples*2);
  ZSSynth::RenderSfx(S,reinterpret_cast<int16_t*>(C.GetData()),Samples,float(SampleRate),0x51EDu+uint32(S)*977u+uint32(Variant)*7919u);
 }
 return C;
}

// Distance falloff for sounds placed in the world: natural falloff to 60 m, duller with
// distance, and muffled and quieter when a wall is in the way (line trace on Visibility).
USoundAttenuation* WorldFalloff(){
 static USoundAttenuation* Att=nullptr;
 if(!Att){
  Att=NewObject<USoundAttenuation>(GetTransientPackage(),TEXT("ZSWorldFalloff"));
  Att->AddToRoot();
  FSoundAttenuationSettings& A=Att->Attenuation;
  A.bAttenuate=true;
  A.bSpatialize=true;
  A.AttenuationShape=EAttenuationShape::Sphere;
  A.AttenuationShapeExtents=FVector(400,0,0);
  A.FalloffDistance=6000;
  A.DistanceAlgorithm=EAttenuationDistanceModel::NaturalSound;
  A.dBAttenuationAtMax=-50;
  A.bAttenuateWithLPF=true;
  A.LPFRadiusMin=800;
  A.LPFRadiusMax=6000;
  A.LPFFrequencyAtMin=20000;
  A.LPFFrequencyAtMax=3500;
  A.bEnableOcclusion=true;
  A.OcclusionTraceChannel=ECC_Visibility;
  A.OcclusionLowPassFilterFrequency=1200;
  A.OcclusionVolumeAttenuation=.45f;
  A.OcclusionInterpolationTime=.05f;
 }
 return Att;
}

UAudioComponent* Play(const UObject* Ctx,ESfx S,float Volume,bool bVary,const FVector* At=nullptr){
 UWorld* W=Ctx?Ctx->GetWorld():nullptr;
 if(!W||W->IsNetMode(NM_DedicatedServer)) return nullptr;
 const int32 Variant=bVary?(NextVariant++%Variants):0;
 const TArray<uint8>& Pcm=Clip(S,Variant);
 const float Seconds=ZSSynth::SfxSeconds(S);

 USoundWaveProcedural* Wave=NewObject<USoundWaveProcedural>(GetTransientPackage());
 Wave->SetSampleRate(SampleRate);
 Wave->NumChannels=1;
 Wave->QueueAudio(Pcm.GetData(),Pcm.Num());

 const float Pitch=bVary?FMath::FRandRange(.97f,1.03f):1.f;
 UAudioComponent* Voice=At
  ?UGameplayStatics::SpawnSoundAtLocation(Ctx,Wave,*At,FRotator::ZeroRotator,Volume,Pitch,0,WorldFalloff())
  :UGameplayStatics::SpawnSound2D(Ctx,Wave,Volume,Pitch,0,nullptr,false,true);
 if(Voice){
  // A procedural wave plays silence once its buffer runs out, so stop it after the clip.
  FTimerHandle Handle;
  W->GetTimerManager().SetTimer(Handle,FTimerDelegate::CreateWeakLambda(Voice,[Voice]{Voice->Stop();}),Seconds/Pitch+.05f,false);
 }
 return Voice;
}
}

void ZSAudio::Shot(const UObject* Ctx,int32 Slot){
 static const ESfx Shots[3]={ESfx::ShotPistol,ESfx::ShotRifle,ESfx::ShotSniper};
 Play(Ctx,Shots[FMath::Clamp(Slot,0,2)],.9f,true);
}

void ZSAudio::Dry(const UObject* Ctx){ Play(Ctx,ESfx::Dry,.7f,false); }

void ZSAudio::Reload(const UObject* Ctx,int32 Slot){
 static const ESfx Reloads[3]={ESfx::ReloadPistol,ESfx::ReloadRifle,ESfx::ReloadSniper};
 StopReload();
 ReloadVoice=Play(Ctx,Reloads[FMath::Clamp(Slot,0,2)],.75f,false);
}

void ZSAudio::StopReload(){
 if(UAudioComponent* V=ReloadVoice.Get()) V->Stop();
 ReloadVoice=nullptr;
}

void ZSAudio::Equip(const UObject* Ctx){ Play(Ctx,ESfx::Equip,.6f,false); }

void ZSAudio::Hit(const UObject* Ctx,bool bHeadshot,bool bKill){
 Play(Ctx,bHeadshot?ESfx::Headshot:ESfx::Hit,.55f,!bHeadshot);
 if(bKill) Play(Ctx,ESfx::Kill,.6f,false);
}

void ZSAudio::BotStep(const UObject* Ctx,const FVector& At,float Speed){
 Play(Ctx,ESfx::Step,FMath::Clamp(Speed*.0014f,.22f,.72f),true,&At);
}
void ZSAudio::BotReload(const UObject* Ctx,const FVector& At){
 Play(Ctx,ESfx::ReloadRifle,.58f,false,&At);
}

void ZSAudio::EnemyShot(const UObject* Ctx,const FVector& At){
 Play(Ctx,ESfx::ShotEnemy,1.f,true,&At);
}

void ZSAudio::Jump(const UObject* Ctx){ Play(Ctx,ESfx::Jump,.6f,true); }

void ZSAudio::Land(const UObject* Ctx,float FallSpeed){
 const float Volume=FMath::GetMappedRangeValueClamped(FVector2f(250,900),FVector2f(.15f,.8f),FallSpeed);
 Play(Ctx,ESfx::Land,Volume,true);
}

void ZSAudio::Footstep(const UObject* Ctx,float Volume){ Play(Ctx,ESfx::Step,.42f*FMath::Clamp(Volume,0.f,1.f),true); }

void ZSAudio::BombBeep(const UObject* Ctx,const FVector& At){ Play(Ctx,ESfx::BombBeep,.8f,false,&At); }
void ZSAudio::BombPlanted(const UObject* Ctx){ Play(Ctx,ESfx::BombPlanted,.7f,false); }
void ZSAudio::BombDefused(const UObject* Ctx){ Play(Ctx,ESfx::BombDefused,.7f,false); }
void ZSAudio::DefuseStart(const UObject* Ctx){ Play(Ctx,ESfx::DefuseStart,.6f,false); }
void ZSAudio::BombBlast(const UObject* Ctx,const FVector& At){
 Play(Ctx,ESfx::BombBlast,1.f,false,&At);
 Play(Ctx,ESfx::BombBlast,.45f,false);  // felt everywhere on the map, not only near it
}

void ZSAudio::WarpOut(const UObject* Ctx,const FVector& At,bool bOwn){
 if(bOwn) Play(Ctx,ESfx::WarpOut,.8f,false); else Play(Ctx,ESfx::WarpOut,1.f,false,&At);
}
void ZSAudio::WarpIn(const UObject* Ctx,const FVector& At,bool bOwn){
 if(bOwn) Play(Ctx,ESfx::WarpIn,.85f,false); else Play(Ctx,ESfx::WarpIn,1.f,false,&At);
}
void ZSAudio::EchoThrow(const UObject* Ctx,const FVector& At,bool bOwn){
 if(bOwn) Play(Ctx,ESfx::EchoThrow,.6f,true); else Play(Ctx,ESfx::EchoThrow,.9f,true,&At);
}
void ZSAudio::EchoReady(const UObject* Ctx,bool bOwn){ if(bOwn) Play(Ctx,ESfx::EchoReady,.45f,false); }
void ZSAudio::EchoForm(const UObject* Ctx,const FVector& At){ Play(Ctx,ESfx::EchoForm,.9f,false,&At); }
void ZSAudio::EchoShatter(const UObject* Ctx,const FVector& At){ Play(Ctx,ESfx::EchoShatter,1.f,false,&At); }
