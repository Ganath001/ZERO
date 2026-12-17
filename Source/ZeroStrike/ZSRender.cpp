#include "ZSRender.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/RectLight.h"
#include "Engine/Light.h"
#include "Components/LightComponent.h"
#include "Containers/Ticker.h"
#include "Misc/App.h"
#include "Components/RectLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "ZSNav.h"
#include "ZSSettings.h"
#include "ZSStillpointLayout.h"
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
constexpr float FillLux=2.4f;  // shadowless top-down fill, keeps shade readable

// Ceiling fixture tones: research-facility neutral white (about 5000 K), with about one in
// four a warmer 3800 K panel so warm concrete reads warm. Picked from the light's position.
const FLinearColor Neutral(.86f,.94f,1.f), Warm(1.f,.84f,.66f);

// Cove LEDs: a strip under the cornice of every wall face, shining up and out so the
// ceiling is lit (no black ceilings) and walls get a soft gradient. A thin teal guide strip
// runs above the kick plate. Emissive looks come from the kit if imported.
constexpr float CoveDrop=50.f;          // cm below the ceiling: just under the kit wall cove lip
constexpr float CoveMaxRun=800.f;       // longest strip one rect light covers, cm
constexpr float CoveCandelaPerM=22.f;   // rect light brightness per metre of strip
constexpr float CoveRadius=795.f;       // cm
const FLinearColor CoveColor(1.f,.81f,.60f), TealGuide(.1f,.75f,.72f);

template<class T> T* FindOrSpawn(UWorld* W, TFunctionRef<bool(T*)> Accept){
 for(TActorIterator<T> It(W);It;++It) if(IsValid(*It)&&Accept(*It)) return *It;
 return W->SpawnActor<T>();
}
template<class T> T* FindOrSpawn(UWorld* W){return FindOrSpawn<T>(W,[](T*){return true;});}

bool IsWhite(const FLinearColor& C){return C.R>.8f&&C.G>.8f&&C.B>.75f;}

// Layout pixel to world cm (same mapping as ZSArena).
FVector2D CoveToWorld(ZSStillpointLayout::FPx P){
 using namespace ZSStillpointLayout;
 return FVector2D(-(P.Y-MapCentre.Y)*PxToCm,(P.X-MapCentre.X)*PxToCm);
}

// An emissive kit material if the environment kit provides one, else a flat-colour
// instance of the engine's basic material. Looked up once per name.
UMaterialInterface* LedMaterial(UWorld* W,const TCHAR* KitName,const FLinearColor& Color){
 static TMap<FString,TWeakObjectPtr<UMaterialInterface>> Cache;
 const FString Key=FString::Printf(TEXT("%s_%p"),KitName,W);
 if(auto* Hit=Cache.Find(Key)) if(Hit->IsValid()) return Hit->Get();
 const FString Path=FString::Printf(TEXT("/Game/Environment/Kit/Materials/MI_Kit_%s.MI_Kit_%s"),KitName,KitName);
 UMaterialInterface* M=nullptr;
 if(FPackageName::DoesPackageExist(FString::Printf(TEXT("/Game/Environment/Kit/Materials/MI_Kit_%s"),KitName)))
  M=LoadObject<UMaterialInterface>(nullptr,*Path);
 if(!M)
  if(auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))){
   auto* D=UMaterialInstanceDynamic::Create(Base,W);
   D->SetVectorParameterValue(TEXT("Color"),Color);
   M=D;
  }
 Cache.Add(Key,M);
 return M;
}

AStaticMeshActor* Strip(UWorld* W,UStaticMesh* Cube,const TCHAR* Tag,const FVector& Centre,const FVector& Size,double Yaw,UMaterialInterface* M){
 auto* A=W->SpawnActor<AStaticMeshActor>(Centre,FRotator(0,Yaw,0));
 if(!A) return nullptr;
 auto* C=A->GetStaticMeshComponent();
 C->SetMobility(EComponentMobility::Movable);
 C->SetStaticMesh(Cube);
 A->SetActorScale3D(Size/100);
 C->SetCollisionProfileName(TEXT("NoCollision"));
 C->SetCastShadow(false);
 if(M) C->SetMaterial(0,M);
 A->Tags.Add(Tag);  // not a "ZS." tag, so ZSInstancer merges the strips
 return A;
}

// Spawns cove strips and their up-lights along every closed wall polygon of Stillpoint.
void BuildCoveLighting(UWorld* W){
 using namespace ZSStillpointLayout;
 // Remove the previous set, so re-running the setup doesn't stack them.
 for(TActorIterator<AActor> It(W);It;++It)
  if(It->ActorHasTag(TEXT("ZS.Cove"))||It->ActorHasTag(TEXT("CoveStrip"))||It->ActorHasTag(TEXT("CoveBracket"))||It->ActorHasTag(TEXT("GuideStrip")))
   It->Destroy();  // loose strips, or the instanced groups ZSInstancer made from them

 UStaticMesh* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 if(!Cube) return;
 UMaterialInterface* Glow=LedMaterial(W,TEXT("LedWarm"),CoveColor);
 UMaterialInterface* Guide=LedMaterial(W,TEXT("LedTeal"),TealGuide);
 UMaterialInterface* Bracket=LedMaterial(W,TEXT("Graphite"),FLinearColor(.08f,.085f,.09f));
 int32 NumLights=0;
 for(const FZSPoly& Poly:Walls){
  if(!Poly.Closed) continue;
  const bool bOuterShell=&Poly==&Walls[0];  // the facility shell: lit side faces in; rocks face out
  for(int32 I=0;I<Poly.N;I++){
   const FPx PA=Poly.P[I], PB=Poly.P[(I+1)%Poly.N];
   const FVector2D A=CoveToWorld(PA), B=CoveToWorld(PB), D=B-A;
   const double Len=D.Size();
   if(Len<250) continue;
   const FVector2D Dir=D/Len, Right(-Dir.Y,Dir.X);
   // Which side is the room? Probe 1.5 m to the right of the middle, in pixels.
   const FVector2D Probe=(A+B)/2+Right*150;
   const FPx PP={float(Probe.Y/PxToCm+MapCentre.X),float(-Probe.X/PxToCm+MapCentre.Y)};
   const bool RightIsInside=FZSNav::InPoly(PP,Poly.P,Poly.N);
   const FVector2D Into=(RightIsInside==bOuterShell)?Right:-Right;
   const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Dir.Y,Dir.X));
   const double FaceYaw=FMath::RadiansToDegrees(FMath::Atan2(Into.Y,Into.X));
   // Keep clear of the corner pillars.
   const double Inset=PillarSize/2+20, Usable=Len-2*Inset;
   if(Usable<150) continue;
   const int32 Pieces=FMath::CeilToInt(Usable/CoveMaxRun);
   const double PieceLen=Usable/Pieces;
   for(int32 K=0;K<Pieces;K++){
    const FVector2D Mid=A+Dir*(Inset+PieceLen*(K+.5))+Into*(WallThick/2+14);
    const FVector2D GuideMid=A+Dir*(Inset+PieceLen*(K+.5))+Into*(WallThick/2+3);
    const float Z=WallHeight-CoveDrop;
    Strip(W,Cube,TEXT("CoveBracket"),FVector(Mid.X,Mid.Y,Z-5),FVector(PieceLen,26,8),Yaw,Bracket);
    Strip(W,Cube,TEXT("CoveStrip"),FVector(Mid.X,Mid.Y,Z),FVector(PieceLen-10,8,2),Yaw,Glow);
    Strip(W,Cube,TEXT("GuideStrip"),FVector(GuideMid.X,GuideMid.Y,34),FVector(PieceLen,2,2.5),Yaw,Guide);
    // Up-light: faces up and out from the wall, shadowless (cheap), lights the ceiling.
    auto* RL=W->SpawnActor<ARectLight>(FVector(Mid.X,Mid.Y,Z+3),FRotator(42,FaceYaw,0));
    if(!RL) continue;
    auto* L=CastChecked<URectLightComponent>(RL->GetLightComponent());
    L->SetMobility(EComponentMobility::Movable);
    L->SetIntensityUnits(ELightUnits::Candelas);
    L->SetIntensity(CoveCandelaPerM*PieceLen/100);
    L->SetAttenuationRadius(CoveRadius);
    L->SetSourceWidth(PieceLen);
    L->SetSourceHeight(13);
    L->SetBarnDoorAngle(60);
    L->SetBarnDoorLength(10);
    L->SetLightColor(CoveColor);
    L->SetCastShadows(false);
    L->SetVolumetricScatteringIntensity(.4f);
    L->SetIndirectLightingIntensity(1.f);
    RL->Tags.Add(TEXT("ZS.Cove"));
    NumLights++;
   }
  }
 }
 UE_LOG(LogTemp,Log,TEXT("ZSRender: %d cove lights"),NumLights);
}
}

void ZSRender::SetupEnvironment(UWorld* W, EZSSky Sky){
 if(!W) return;

 // Fill: reuses a directional light the map spawned. No shadows, so it reaches under the
 // ceiling; no volumetric scattering, so it doesn't light the haze.
 if(ADirectionalLight* FillActor=FindOrSpawn<ADirectionalLight>(W,[](ADirectionalLight* D){return !D->ActorHasTag(TEXT("ZS.WallBounce"));})){
  auto* F=CastChecked<UDirectionalLightComponent>(FillActor->GetLightComponent());
  F->SetMobility(EComponentMobility::Movable);
  FillActor->SetActorRotation(FRotator(-54,30,0));
  F->SetForwardShadingPriority(1); // Keep translucent fields and fog on the main fill.
  F->SetIntensity(FillLux);
  F->SetLightColor(FLinearColor(.83f,.92f,1.f));
  F->SetCastShadows(false);
  F->SetVolumetricScatteringIntensity(0);
  F->SetIndirectLightingIntensity(0);  // Lumen bounce should come from the fixtures
  FillActor->Tags.AddUnique(TEXT("ZS.Fill"));
 }

 // Fixtures: tone, soft shadow size, Lumen bounce and haze glow for every near-white point
 // light (red alarms and amber emergency lamps are left as the map made them).
 for(TActorIterator<APointLight> It(W);It;++It){
  auto* L=Cast<UPointLightComponent>(It->GetLightComponent());
  if(!L||!(It->ActorHasTag(TEXT("ZS.Fixture"))||IsWhite(L->GetLightColor()))) continue;
  const FVector P=It->GetActorLocation();
  const uint32 H=GetTypeHash(FIntVector(FMath::RoundToInt(P.X/100),FMath::RoundToInt(P.Y/100),0));
  L->SetLightColor(H%4==0?Warm:Neutral);
  L->SetSourceRadius(22.f);         // panel-sized: softer shadow edges
  L->SetSourceLength(145.f);
  It->SetActorRotation(FRotator(0,90,0)); // Align the source with the long axis of the tube.
  L->ContactShadowLength=.075f;     // screen-space contact shadows ground props and bodies
  L->MarkRenderStateDirty();
  L->SetIndirectLightingIntensity(1.3f);
  L->SetVolumetricScatteringIntensity(1.5f);
  It->Tags.AddUnique(TEXT("ZS.Fixture"));
 }
 if(UZSGraphics* G=W->GetGameInstance()?W->GetGameInstance()->GetSubsystem<UZSGraphics>():nullptr)
  G->ApplyFixtureShadows(W);

 // Low-angle reflected light from the opposite wall lifts vertical surfaces in shade.
 const FName BounceTag(TEXT("ZS.WallBounce"));
 auto* Bounce=FindOrSpawn<ADirectionalLight>(W,[&](ADirectionalLight* D){return D->ActorHasTag(BounceTag);});
 if(Bounce){
  Bounce->Tags.AddUnique(BounceTag);
  auto* ReturnLight=Bounce->GetLightComponent();
  ReturnLight->SetMobility(EComponentMobility::Movable);
  Bounce->SetActorRotation(FRotator(-18,211,0));
  ReturnLight->SetIntensity(1.1f);
  ReturnLight->SetLightColor(FLinearColor(.80f,.92f,1.f));
  ReturnLight->SetCastShadows(false);
  ReturnLight->SetVolumetricScatteringIntensity(0);
  ReturnLight->SetIndirectLightingIntensity(0.f);
 }
 // Cove LEDs along the Stillpoint walls (only for maps built from ZSStillpointLayout).
 BuildCoveLighting(W);

 // Haze: thin, warm-grey, mostly near the floor; volumetric so fixtures throw light cones
 // (r.VolumetricFog is on at High/Ultra only). Starts at 8 m so close fights stay crisp.
 if(AExponentialHeightFog* FogActor=FindOrSpawn<AExponentialHeightFog>(W)){
  UExponentialHeightFogComponent* F=FogActor->GetComponent();
  F->SetMobility(EComponentMobility::Movable);
  F->SetFogDensity(.02f);
  F->SetFogHeightFalloff(.08f);
  F->SetStartDistance(250.f);
  F->SetFogMaxOpacity(.7f);
  F->SetFogInscatteringColor(FLinearColor(.035f,.03f,.025f));
  F->SetVolumetricFog(true);
  F->SetVolumetricFogScatteringDistribution(.72f);  // forward scatter: visible shafts under each fixture
  F->SetVolumetricFogExtinctionScale(.9f);
  F->SetVolumetricFogAlbedo(FColor(230,220,200));
 }

 // Camera: one unbound post-process volume.
 APostProcessVolume* PP=FindOrSpawn<APostProcessVolume>(W,[](APostProcessVolume* V){return V->bUnbound!=0;});
 if(PP){
  PP->bUnbound=true;
  FPostProcessSettings& S=PP->Settings;
  // Exposure: histogram auto exposure in a narrow band (EV100). The floor of the band keeps a
  // blackout dark instead of letting the camera brighten it back up.
  S.bOverride_AutoExposureMethod=true; S.AutoExposureMethod=AEM_Histogram;
  S.bOverride_AutoExposureMinBrightness=true; S.AutoExposureMinBrightness=2.f;
  S.bOverride_AutoExposureMaxBrightness=true; S.AutoExposureMaxBrightness=5.f;
  S.bOverride_AutoExposureBias=true; S.AutoExposureBias=1.25f;
  S.bOverride_AutoExposureSpeedUp=true; S.AutoExposureSpeedUp=3.f;
  S.bOverride_AutoExposureSpeedDown=true; S.AutoExposureSpeedDown=1.5f;
  // Local exposure: pulls bright tubes and dark corners toward the middle, so enemies in
  // shade stay readable.
  S.bOverride_LocalExposureHighlightContrastScale=true; S.LocalExposureHighlightContrastScale=.65f;
  S.bOverride_LocalExposureShadowContrastScale=true; S.LocalExposureShadowContrastScale=.77f;
  // Bloom: tubes glow a little, not enough to hide a head in front of them.
  S.bOverride_BloomIntensity=true; S.BloomIntensity=.32f;
  S.bOverride_BloomThreshold=true; S.BloomThreshold=1.25f;
  // Off for competitive clarity.
  S.bOverride_MotionBlurAmount=true; S.MotionBlurAmount=0;
  S.bOverride_SceneFringeIntensity=true; S.SceneFringeIntensity=0;
  S.bOverride_LensFlareIntensity=true; S.LensFlareIntensity=0;
  S.bOverride_FilmGrainIntensity=true; S.FilmGrainIntensity=.12f;
  S.bOverride_VignetteIntensity=true; S.VignetteIntensity=.22f;
  // Screen-space AO, used where Lumen is off.
  S.bOverride_AmbientOcclusionIntensity=true; S.AmbientOcclusionIntensity=.95f;
  S.bOverride_AmbientOcclusionRadius=true; S.AmbientOcclusionRadius=64;
  // Grade: an original research-bunker look. Neutral graphite midtones, slightly warm
  // highlights on concrete, faintly teal shadows, gentle contrast.
  S.bOverride_ColorSaturation=true; S.ColorSaturation=FVector4(1.f,1.f,1.f,.88f);
  S.bOverride_ColorSaturationShadows=true; S.ColorSaturationShadows=FVector4(1.f,1.f,1.f,.85f);
  S.bOverride_ColorContrast=true; S.ColorContrast=FVector4(1.f,1.f,1.f,1.08f);
  S.bOverride_ColorGainHighlights=true; S.ColorGainHighlights=FVector4(1.03f,1.f,.95f,1.f);
  S.bOverride_ColorGainShadows=true; S.ColorGainShadows=FVector4(.95f,1.f,1.03f,1.f);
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

// Per engine level (0 Low .. 3 Ultra): render scale, virtual shadow maps, sharpening, distance
// field shadows, shadowed fixture budget, map light draw distance (cm, 0 = never culled).
struct FPresetCVars {int32 Overall; float ScreenPct; int32 VSM; float Sharpen; int32 DistanceFieldShadow; int32 ShadowedFixtures; float LightDistance;};
FPresetCVars CVarsFor(int32 Level){
 switch(FMath::Clamp(Level,0,3)){
  case 0:  return {0, 67.f,0,.8f,0, 2,4000.f};
  case 1:  return {1, 77.f,0,.7f,0, 6,5000.f};
  case 2:  return {2,100.f,1,.5f,1,16,7000.f};
  default: return {3,100.f,1,.4f,1,64,   0.f};
 }
}

// Frame cap while the game window is in the background (alt-tab), so a game left running
// doesn't burn the GPU at hundreds of fps. A machine hosting friends keeps at least 60.
TAutoConsoleVariable<int32> CVarBackgroundFps(TEXT("zs.gfx.BackgroundFps"),30,
 TEXT("Frame cap while the game window isn't focused (0 = no change). Hosts of an online game keep at least 60."));

UGameUserSettings* Settings(){return GEngine?GEngine->GetGameUserSettings():nullptr;}
// Engine level the extras follow: the preset's, or for Custom the shadow / post groups.
int32 ShadowLevel(EZSGraphicsPreset P){
 if(P!=EZSGraphicsPreset::Custom) return int32(P);
 UGameUserSettings* S=Settings();
 return S?FMath::Clamp(S->GetShadowQuality(),0,3):2;
}
int32 PostLevel(EZSGraphicsPreset P){
 if(P!=EZSGraphicsPreset::Custom) return int32(P);
 UGameUserSettings* S=Settings();
 return S?FMath::Clamp(S->GetPostProcessingQuality(),0,3):2;
}

void SetCVar(const TCHAR* Name, float V){
 if(IConsoleVariable* C=IConsoleManager::Get().FindConsoleVariable(Name)) C->Set(V,ECVF_SetByGameSetting);
}
void SetCVar(const TCHAR* Name, int32 V){
 if(IConsoleVariable* C=IConsoleManager::Get().FindConsoleVariable(Name)) C->Set(V,ECVF_SetByGameSetting);
}

bool ParsePreset(const FString& S, EZSGraphicsPreset& Out){
 for(int32 I=0;I<=4;I++){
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
 TEXT("zs.gfx.FrameCap <fps>: cap the frame rate, 0 for unlimited."),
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
  case EZSGraphicsPreset::Custom: return TEXT("Custom");
  default: return TEXT("Ultra");
 }
}

int32 UZSGraphics::PresetRenderScale(EZSGraphicsPreset P){
 return P==EZSGraphicsPreset::Custom?100:FMath::RoundToInt(CVarsFor(int32(P)).ScreenPct);
}

EZSGraphicsPreset UZSGraphics::Recommend(){
 const Scalability::FQualityLevels Q=Scalability::BenchmarkQualityLevels();
 return EZSGraphicsPreset(FMath::Clamp(Q.GetMinQualityLevel(),0,3));
}

void UZSGraphics::Initialize(FSubsystemCollectionBase& Collection){
 Super::Initialize(Collection);
 ZSSettings::LoadControls();
 // Read what was saved even in the editor, so the settings page shows it.
 FString Saved;
 EZSGraphicsPreset P=EZSGraphicsPreset::High;
 const bool Have=GConfig->GetString(Section,TEXT("Preset"),Saved,GGameUserSettingsIni)&&ParsePreset(Saved,P);
 GConfig->GetInt(Section,TEXT("FrameCap"),FrameCap,GGameUserSettingsIni);
 GConfig->GetInt(Section,TEXT("RenderScale"),RenderScale,GGameUserSettingsIni);
 GConfig->GetBool(Section,TEXT("ShowFps"),bShowFps,GGameUserSettingsIni);
 if(UGameUserSettings* S=Settings()) bVSync=S->IsVSyncEnabled();
 FrameCap=FMath::Max(0,FrameCap);
 RenderScale=RenderScale<=0?0:FMath::Clamp(RenderScale,50,100);
 Preset=P;
 if(GIsEditor) return;  // don't change the editor's own scalability; use the settings page or zs.gfx.*
 if(!Have) P=Recommend();
 ApplyPreset(P,!Have);
 SetFrameCap(FrameCap,false);
 FocusTicker=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,&UZSGraphics::TickFocus),.25f);
}

void UZSGraphics::Deinitialize(){
 if(FocusTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(FocusTicker);
 FocusTicker.Reset();
 Super::Deinitialize();
}

// Background frame cap (zs.gfx.BackgroundFps): applied when the window loses focus, and the
// player's own cap put back when it returns.
bool UZSGraphics::TickFocus(float){
 const int32 Cap=CVarBackgroundFps.GetValueOnGameThread();
 const bool Back=Cap>0&&!FApp::HasFocus();
 if(Back==bBackground) return true;
 bBackground=Back;
 if(!GEngine) return true;
 if(Back){
  int32 Fps=Cap;
  if(UGameInstance* GI=GetGameInstance()) if(UWorld* W=GI->GetWorld()) if(W->GetNetMode()==NM_ListenServer) Fps=FMath::Max(Fps,60);
  if(FrameCap>0) Fps=FMath::Min(Fps,FrameCap);
  GEngine->SetMaxFPS(float(Fps));
 }else{
  GEngine->SetMaxFPS(float(FrameCap));
 }
 return true;
}

void UZSGraphics::ApplyPreset(EZSGraphicsPreset P, bool bSave){
 Preset=P;
 if(UGameUserSettings* S=Settings()){
  if(P!=EZSGraphicsPreset::Custom) S->SetOverallScalabilityLevel(int32(P));
  // VSync and the frame limit are the player's own choice now; presets leave them alone.
  S->SetVSyncEnabled(bVSync);
  S->ApplyNonResolutionSettings();
  S->SaveSettings();
 }
 ApplyExtras();
 if(bSave) Save();
 if(UGameInstance* GI=GetGameInstance()) ApplyFixtureShadows(GI->GetWorld());
 UE_LOG(LogTemp,Display,TEXT("ZSGraphics: preset %s, %d%% render scale"),Name(P),RenderScale>0?RenderScale:PresetRenderScale(P));
}

void UZSGraphics::ApplyExtras(){
 const FPresetCVars Sh=CVarsFor(ShadowLevel(Preset)), Po=CVarsFor(PostLevel(Preset));
 const int32 L=Sh.Overall, LP=Po.Overall;
 SetCVar(TEXT("r.ScreenPercentage"),float(RenderScale>0?RenderScale:PresetRenderScale(Preset)));
 SetCVar(TEXT("r.Shadow.Virtual.Enable"),Sh.VSM);
 SetCVar(TEXT("r.DistanceFieldShadowing"),Sh.DistanceFieldShadow);
 SetCVar(TEXT("r.Tonemapper.Sharpen"),Po.Sharpen);
 // Image quality: shadow resolution, haze resolution, TSR history.
 SetCVar(TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional"),L>=3?-1.f:(L==2?-.5f:0.f));
 SetCVar(TEXT("r.Shadow.Virtual.ResolutionLodBiasLocal"),L>=3?-.5f:0.f);
 SetCVar(TEXT("r.VolumetricFog.GridPixelSize"),LP>=3?8:16);
 SetCVar(TEXT("r.TSR.History.ScreenPercentage"),LP>=3?200.f:100.f);  // steadier edges, less shimmer
 SetCVar(TEXT("r.Lumen.Reflections.MaxRoughnessToTrace"),LP>=3?.5f:.4f);  // brushed metal keeps real reflections
 // Competitive clarity on every preset.
 SetCVar(TEXT("r.MotionBlurQuality"),0);
 SetCVar(TEXT("r.SceneColorFringeQuality"),0);
 SetCVar(TEXT("r.AntiAliasingMethod"),4);  // TSR
}

void UZSGraphics::Save() const {
 GConfig->SetString(Section,TEXT("Preset"),Name(Preset),GGameUserSettingsIni);
 GConfig->SetInt(Section,TEXT("FrameCap"),FrameCap,GGameUserSettingsIni);
 GConfig->SetInt(Section,TEXT("RenderScale"),RenderScale,GGameUserSettingsIni);
 GConfig->SetBool(Section,TEXT("ShowFps"),bShowFps,GGameUserSettingsIni);
 GConfig->Flush(false,GGameUserSettingsIni);
}

void UZSGraphics::SetFrameCap(int32 Fps, bool bSave){
 FrameCap=FMath::Max(0,Fps);
 if(UGameUserSettings* S=Settings()){
  S->SetFrameRateLimit(float(FrameCap));  // 0 = unlimited
  S->ApplyNonResolutionSettings();
  S->SaveSettings();
 }
 // Belt and braces: the engine's own limiter, also when GameUserSettings is ignored (editor).
 if(GEngine) GEngine->SetMaxFPS(float(FrameCap));
 bBackground=false;  // re-checked on the next focus tick
 if(bSave) Save();
}

void UZSGraphics::SetVSync(bool bOn, bool bSave){
 bVSync=bOn;
 if(UGameUserSettings* S=Settings()){
  S->SetVSyncEnabled(bOn);
  S->ApplyNonResolutionSettings();
  S->SaveSettings();
 }
 SetCVar(TEXT("r.VSync"),bOn?1:0);
 if(bSave) Save();
}

void UZSGraphics::SetRenderScale(int32 Percent, bool bSave){
 RenderScale=Percent<=0?0:FMath::Clamp(Percent,50,100);
 ApplyExtras();
 if(bSave) Save();
}

void UZSGraphics::SetShowFps(bool bOn, bool bSave){
 bShowFps=bOn;
 if(bSave) Save();
}

void UZSGraphics::ApplyFixtureShadows(UWorld* W) const {
 if(!W) return;
 const FPresetCVars Budget=CVarsFor(ShadowLevel(Preset));
 // Every map light (point, rect and spot light actors; the gun flashes, bomb lamp and body-swap
 // glows are components on their own actors and aren't touched): lights far from the camera
 // fade out and stop costing anything (the map is 94 x 73 m, so Low/Medium keep about half of
 // it lit, High almost all, Ultra all). Volumetric shadows in the haze only on Ultra: each
 // shadowed light that casts them is one more shadow lookup per haze cell.
 int32 Culled=0;
 for(TActorIterator<ALight> It(W);It;++It){
  if(It->IsA<ADirectionalLight>()) continue;
  ULightComponent* L=It->GetLightComponent();
  if(!L) continue;
  L->MaxDrawDistance=Budget.LightDistance;
  L->MaxDistanceFadeRange=Budget.LightDistance>0?1000.f:0.f;
  L->bCastVolumetricShadow=Budget.Overall>=3;
  L->MarkRenderStateDirty();
  ++Culled;
 }
 UE_LOG(LogTemp,Log,TEXT("ZSGraphics: %d map lights, draw distance %.0f m"),Culled,Budget.LightDistance/100);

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
 const int32 Shadowed=Budget.ShadowedFixtures;
 const float Step=Shadowed>=Fixtures.Num()?1.f:float(Fixtures.Num())/FMath::Max(1,Shadowed);
 for(int32 I=0;I<Fixtures.Num();I++) Fixtures[I]->SetCastShadows(false);
 for(float F=0;F<Fixtures.Num()&&Shadowed>0;F+=Step) Fixtures[FMath::FloorToInt(F)]->SetCastShadows(true);
}
