#include "ZSRender.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Scalability.h"

// ---------------------------------------------------------------------------------------
// Environment: an enclosed retro shelter. No sky, sun or clouds. The fixtures are the light:
// Lumen bounces them off walls and floors at High/Ultra; a dim shadowless fill and SSAO
// stand in for bounce at Low/Medium so corners never go pitch black. Light units match the
// map's 160 cd ceiling lights. All numbers are first guesses made without the engine
// running: tune by eye.
// ---------------------------------------------------------------------------------------
namespace {
constexpr float FillLux=.25f;  // shadowless top-down fill, keeps shade readable

// Ceiling fixture tones: most are slightly green-white fluorescent tubes, about one in four
// is an old warm sodium lamp. Picked from the light's position, so it never changes.
const FLinearColor Fluorescent(.9f,1.f,.93f), Sodium(1.f,.7f,.38f);

template<class T> T* FindOrSpawn(UWorld* W, TFunctionRef<bool(T*)> Accept){
 for(TActorIterator<T> It(W);It;++It) if(IsValid(*It)&&Accept(*It)) return *It;
 return W->SpawnActor<T>();
}
template<class T> T* FindOrSpawn(UWorld* W){return FindOrSpawn<T>(W,[](T*){return true;});}

bool IsWhite(const FLinearColor& C){return C.R>.8f&&C.G>.8f&&C.B>.75f;}
}

void ZSRender::SetupEnvironment(UWorld* W, EZSSky Sky){
 if(!W) return;

 // Fill: reuses a directional light the map spawned. No shadows, so it reaches under the
 // ceiling; no volumetric scattering, so it doesn't light the haze.
 if(ADirectionalLight* FillActor=FindOrSpawn<ADirectionalLight>(W)){
  auto* F=CastChecked<UDirectionalLightComponent>(FillActor->GetLightComponent());
  F->SetMobility(EComponentMobility::Movable);
  FillActor->SetActorRotation(FRotator(-75,30,0));
  F->SetIntensity(FillLux);
  F->SetLightColor(FLinearColor(.85f,.85f,.8f));
  F->SetCastShadows(false);
  F->SetVolumetricScatteringIntensity(0);
  F->SetIndirectLightingIntensity(0);  // Lumen bounce should come from the fixtures
  FillActor->Tags.AddUnique(TEXT("ZS.Fill"));
 }

 // Fixtures: tone, soft shadow size, Lumen bounce and haze glow for every near-white point
 // light (red alarms and amber emergency lamps are left as the map made them).
 for(TActorIterator<APointLight> It(W);It;++It){
  auto* L=Cast<UPointLightComponent>(It->GetLightComponent());
  if(!L||!IsWhite(L->GetLightColor())) continue;
  const FVector P=It->GetActorLocation();
  const uint32 H=GetTypeHash(FIntVector(FMath::RoundToInt(P.X/100),FMath::RoundToInt(P.Y/100),0));
  L->SetLightColor(H%4==0?Sodium:Fluorescent);
  L->SetSourceRadius(12.f);         // tube-sized: softer shadow edges
  L->SetSourceLength(H%4==0?0.f:150.f);
  L->SetIndirectLightingIntensity(1.3f);
  L->SetVolumetricScatteringIntensity(1.5f);
  It->Tags.AddUnique(TEXT("ZS.Fixture"));
 }
 if(UZSGraphics* G=W->GetGameInstance()?W->GetGameInstance()->GetSubsystem<UZSGraphics>():nullptr)
  G->ApplyFixtureShadows(W);

 // Haze: thin, warm-grey, mostly near the floor; volumetric so fixtures throw light cones
 // (r.VolumetricFog is on at High/Ultra only). Starts at 8 m so close fights stay crisp.
 if(AExponentialHeightFog* FogActor=FindOrSpawn<AExponentialHeightFog>(W)){
  UExponentialHeightFogComponent* F=FogActor->GetComponent();
  F->SetMobility(EComponentMobility::Movable);
  F->SetFogDensity(.012f);
  F->SetFogHeightFalloff(.08f);
  F->SetStartDistance(800.f);
  F->SetFogMaxOpacity(.7f);
  F->SetFogInscatteringColor(FLinearColor(.035f,.03f,.025f));
  F->SetVolumetricFog(true);
  F->SetVolumetricFogScatteringDistribution(.5f);
  F->SetVolumetricFogExtinctionScale(.5f);
  F->SetVolumetricFogAlbedo(FColor(230,220,200));
 }

 // Camera: one unbound post-process volume.
 APostProcessVolume* PP=FindOrSpawn<APostProcessVolume>(W,[](APostProcessVolume* V){return V->bUnbound;});
 if(PP){
  PP->bUnbound=true;
  FPostProcessSettings& S=PP->Settings;
  // Exposure: histogram auto exposure in a narrow band (EV100). The floor of the band keeps a
  // blackout dark instead of letting the camera brighten it back up.
  S.bOverride_AutoExposureMethod=true; S.AutoExposureMethod=AEM_Histogram;
  S.bOverride_AutoExposureMinBrightness=true; S.AutoExposureMinBrightness=2.f;
  S.bOverride_AutoExposureMaxBrightness=true; S.AutoExposureMaxBrightness=5.f;
  S.bOverride_AutoExposureBias=true; S.AutoExposureBias=.3f;
  S.bOverride_AutoExposureSpeedUp=true; S.AutoExposureSpeedUp=3.f;
  S.bOverride_AutoExposureSpeedDown=true; S.AutoExposureSpeedDown=1.5f;
  // Local exposure: pulls bright tubes and dark corners toward the middle, so enemies in
  // shade stay readable.
  S.bOverride_LocalExposureHighlightContrastScale=true; S.LocalExposureHighlightContrastScale=.75f;
  S.bOverride_LocalExposureShadowContrastScale=true; S.LocalExposureShadowContrastScale=.7f;
  // Bloom: tubes glow a little, not enough to hide a head in front of them.
  S.bOverride_BloomIntensity=true; S.BloomIntensity=.4f;
  S.bOverride_BloomThreshold=true; S.BloomThreshold=1.f;
  // Off for competitive clarity.
  S.bOverride_MotionBlurAmount=true; S.MotionBlurAmount=0;
  S.bOverride_SceneFringeIntensity=true; S.SceneFringeIntensity=0;
  S.bOverride_LensFlareIntensity=true; S.LensFlareIntensity=0;
  S.bOverride_FilmGrainIntensity=true; S.FilmGrainIntensity=0;
  S.bOverride_VignetteIntensity=true; S.VignetteIntensity=.3f;
  // Screen-space AO, used where Lumen is off.
  S.bOverride_AmbientOcclusionIntensity=true; S.AmbientOcclusionIntensity=.65f;
  S.bOverride_AmbientOcclusionRadius=true; S.AmbientOcclusionRadius=90;
  // Grade: a worn-shelter look of its own. Warm, slightly creamy highlights, faintly teal
  // shadows, a touch less saturation in the shadows, gentle contrast.
  S.bOverride_ColorSaturation=true; S.ColorSaturation=FVector4(1.f,1.f,1.f,.95f);
  S.bOverride_ColorSaturationShadows=true; S.ColorSaturationShadows=FVector4(1.f,1.f,1.f,.85f);
  S.bOverride_ColorContrast=true; S.ColorContrast=FVector4(1.f,1.f,1.f,1.06f);
  S.bOverride_ColorGainHighlights=true; S.ColorGainHighlights=FVector4(1.04f,1.f,.93f,1.f);
  S.bOverride_ColorGainShadows=true; S.ColorGainShadows=FVector4(.96f,1.f,1.02f,1.f);
 }
}

// ---------------------------------------------------------------------------------------
// Presets. The engine scalability groups (sg.*) do most of the work: at Low and Medium they
// turn Lumen off (sky light + SSAO light the scene instead), at High and Ultra Lumen GI and
// reflections are on. On top of that each preset sets render resolution (TSR upscales back
// to native), virtual shadow maps vs. cheaper cascaded shadows, and sharpening.
// Frame-time budget, 1080p/1440p: Low 4 ms GPU (240 fps class on old GPUs), Medium 6 ms,
// High 8.3 ms (120 fps on a mid-range card), Ultra 11 ms. See docs/RENDERING.md.
// ---------------------------------------------------------------------------------------
namespace {
const TCHAR* Section=TEXT("ZeroStrike.Graphics");

struct FPresetCVars {int32 Overall; float ScreenPct; int32 VSM; float Sharpen; int32 DistanceFieldShadow; int32 ShadowedFixtures;};
FPresetCVars CVarsFor(EZSGraphicsPreset P){
 switch(P){
  case EZSGraphicsPreset::Low:    return {0, 67.f,0,.8f,0, 2};
  case EZSGraphicsPreset::Medium: return {1, 77.f,0,.7f,0, 6};
  case EZSGraphicsPreset::High:   return {2,100.f,1,.5f,1,16};
  default:                        return {3,100.f,1,.4f,1,64};
 }
}

void SetCVar(const TCHAR* Name, float V){
 if(IConsoleVariable* C=IConsoleManager::Get().FindConsoleVariable(Name)) C->Set(V,ECVF_SetByGameSetting);
}
void SetCVar(const TCHAR* Name, int32 V){
 if(IConsoleVariable* C=IConsoleManager::Get().FindConsoleVariable(Name)) C->Set(V,ECVF_SetByGameSetting);
}

bool ParsePreset(const FString& S, EZSGraphicsPreset& Out){
 for(int32 I=0;I<=3;I++){
  EZSGraphicsPreset P=EZSGraphicsPreset(I);
  if(S.Equals(UZSGraphics::Name(P),ESearchCase::IgnoreCase)||S==FString::FromInt(I)){Out=P;return true;}
 }
 if(S.Equals(TEXT("Epic"),ESearchCase::IgnoreCase)){Out=EZSGraphicsPreset::Ultra;return true;}
 return false;
}

UZSGraphics* Active(UWorld* W){
 if(W&&W->GetGameInstance()) return W->GetGameInstance()->GetSubsystem<UZSGraphics>();
 return nullptr;
}

FAutoConsoleCommandWithWorldAndArgs CmdPreset(TEXT("zs.gfx.Preset"),
 TEXT("zs.gfx.Preset Low|Medium|High|Ultra: apply and save a graphics preset."),
 FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W){
  UZSGraphics* G=Active(W);
  EZSGraphicsPreset P;
  if(!G||Args.Num()<1||!ParsePreset(Args[0],P)){
   UE_LOG(LogTemp,Display,TEXT("zs.gfx.Preset: current %s. Use Low, Medium, High or Ultra."),G?UZSGraphics::Name(G->GetPreset()):TEXT("(no game)"));
   return;
  }
  G->ApplyPreset(P);
 }));
FAutoConsoleCommandWithWorldAndArgs CmdCap(TEXT("zs.gfx.FrameCap"),
 TEXT("zs.gfx.FrameCap <fps>: cap the frame rate, 0 for uncapped."),
 FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W){
  if(UZSGraphics* G=Active(W)) G->SetFrameCap(Args.Num()?FCString::Atoi(*Args[0]):0);
 }));
FAutoConsoleCommandWithWorldAndArgs CmdBench(TEXT("zs.gfx.Benchmark"),
 TEXT("zs.gfx.Benchmark: run the hardware benchmark and apply the preset it suggests."),
 FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W){
  if(UZSGraphics* G=Active(W)) G->ApplyPreset(UZSGraphics::Recommend());
 }));
FAutoConsoleCommandWithWorldAndArgs CmdSetup(TEXT("zs.gfx.Environment"),
 TEXT("zs.gfx.Environment: re-run the fixture, haze and camera setup for the current map."),
 FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W){
  ZSRender::SetupEnvironment(W);
 }));
}

const TCHAR* UZSGraphics::Name(EZSGraphicsPreset P){
 switch(P){
  case EZSGraphicsPreset::Low: return TEXT("Low");
  case EZSGraphicsPreset::Medium: return TEXT("Medium");
  case EZSGraphicsPreset::High: return TEXT("High");
  default: return TEXT("Ultra");
 }
}

EZSGraphicsPreset UZSGraphics::Recommend(){
 const Scalability::FQualityLevels Q=Scalability::BenchmarkQualityLevels();
 return EZSGraphicsPreset(FMath::Clamp(Q.GetMinQualityLevel(),0,3));
}

void UZSGraphics::Initialize(FSubsystemCollectionBase& Collection){
 Super::Initialize(Collection);
 if(GIsEditor) return;  // don't change the editor's own scalability; use zs.gfx.* there
 FString Saved;
 EZSGraphicsPreset P=EZSGraphicsPreset::High;
 const bool Have=GConfig->GetString(Section,TEXT("Preset"),Saved,GGameUserSettingsIni)&&ParsePreset(Saved,P);
 GConfig->GetInt(Section,TEXT("FrameCap"),FrameCap,GGameUserSettingsIni);
 if(!Have) P=Recommend();
 ApplyPreset(P,!Have);
 SetFrameCap(FrameCap,false);
}

void UZSGraphics::ApplyPreset(EZSGraphicsPreset P, bool bSave){
 Preset=P;
 const FPresetCVars V=CVarsFor(P);
 if(UGameUserSettings* S=GEngine?GEngine->GetGameUserSettings():nullptr){
  S->SetOverallScalabilityLevel(V.Overall);
  S->SetVSyncEnabled(false);   // VSync adds a frame or more of input latency
  S->ApplySettings(false);
 }
 SetCVar(TEXT("r.ScreenPercentage"),V.ScreenPct);
 SetCVar(TEXT("r.Shadow.Virtual.Enable"),V.VSM);
 SetCVar(TEXT("r.Tonemapper.Sharpen"),V.Sharpen);
 SetCVar(TEXT("r.DistanceFieldShadowing"),V.DistanceFieldShadow);
 // Competitive clarity on every preset.
 SetCVar(TEXT("r.MotionBlurQuality"),0);
 SetCVar(TEXT("r.SceneColorFringeQuality"),0);
 SetCVar(TEXT("r.AntiAliasingMethod"),4);  // TSR
 if(bSave){
  GConfig->SetString(Section,TEXT("Preset"),Name(P),GGameUserSettingsIni);
  GConfig->Flush(false,GGameUserSettingsIni);
 }
 if(UGameInstance* GI=GetGameInstance()) ApplyFixtureShadows(GI->GetWorld());
 UE_LOG(LogTemp,Display,TEXT("ZSGraphics: preset %s (scalability %d, %.0f%% render scale)"),Name(P),V.Overall,V.ScreenPct);
}

void UZSGraphics::SetFrameCap(int32 Fps, bool bSave){
 FrameCap=FMath::Max(0,Fps);
 if(UGameUserSettings* S=GEngine?GEngine->GetGameUserSettings():nullptr){
  S->SetFrameRateLimit(float(FrameCap));
  S->ApplySettings(false);
 }
 if(bSave){
  GConfig->SetInt(Section,TEXT("FrameCap"),FrameCap,GGameUserSettingsIni);
  GConfig->Flush(false,GGameUserSettingsIni);
 }
}

void UZSGraphics::ApplyFixtureShadows(UWorld* W) const {
 if(!W) return;
 // Shadowed point lights are the biggest lighting cost, so each preset has a budget of
 // shadow-casting fixtures, spread evenly over the map in a stable order.
 TArray<UPointLightComponent*> Fixtures;
 for(TActorIterator<APointLight> It(W);It;++It)
  if(It->ActorHasTag(TEXT("ZS.Fixture")))
   if(auto* L=Cast<UPointLightComponent>(It->GetLightComponent())) Fixtures.Add(L);
 if(!Fixtures.Num()) return;
 Fixtures.Sort([](const UPointLightComponent& A,const UPointLightComponent& B){
  const FVector PA=A.GetComponentLocation(), PB=B.GetComponentLocation();
  return PA.X!=PB.X?PA.X<PB.X:PA.Y<PB.Y;
 });
 const int32 Budget=CVarsFor(Preset).ShadowedFixtures;
 const float Step=Budget>=Fixtures.Num()?1.f:float(Fixtures.Num())/FMath::Max(1,Budget);
 for(int32 I=0;I<Fixtures.Num();I++) Fixtures[I]->SetCastShadows(false);
 for(float F=0;F<Fixtures.Num()&&Budget>0;F+=Step) Fixtures[FMath::FloorToInt(F)]->SetCastShadows(true);
}
