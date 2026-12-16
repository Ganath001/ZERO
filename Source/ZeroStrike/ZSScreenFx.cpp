#include "ZSScreenFx.h"
#include "ZSVfx.h"
#include "ZSVfxRules.h"
#include "ZSRunner.h"
#include "ZSSplit.h"
#include "Camera/CameraComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"

namespace {
TAutoConsoleVariable<int32> CVarScreen(TEXT("zs.vfx.Screen"),1,TEXT("1: full-screen effects (flashbang, warp, hurt, smoke) use the post-process material. 0: the simpler camera-settings version."));
}

UZSScreenFx::UZSScreenFx(){
 PrimaryComponentTick.bCanEverTick=true;
 PrimaryComponentTick.TickGroup=TG_PostPhysics;
}

void UZSScreenFx::BeginPlay(){
 Super::BeginPlay();
 auto* R=Cast<AZSRunner>(GetOwner());
 if(!R||!R->View) return;
 if(UMaterialInterface* M=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VFX/Materials/PP_ZSVfx_Screen.PP_ZSVfx_Screen"),nullptr,LOAD_NoWarn|LOAD_Quiet)){
  Screen=UMaterialInstanceDynamic::Create(M,this);
  R->View->PostProcessSettings.AddBlendable(Screen,1.f);
 }
}

void UZSScreenFx::Flashed(float Amount){
 const float S=ZSVfxRules::FFlash::Seconds(Amount);
 if(S>FlashLeft){FlashLeft=S; FlashTotal=S;}
}

void UZSScreenFx::TickComponent(float Dt,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction){
 Super::TickComponent(Dt,TickType,ThisTickFunction);
 auto* R=Cast<AZSRunner>(GetOwner());
 if(!R||!R->View) return;
 Dt=FMath::Min(Dt,.1f);
 // Flash: full white, then the last 1.4 s fades out.
 FlashLeft=FMath::Max(0.f,FlashLeft-Dt);
 Flash=FMath::Clamp(FlashLeft/1.4f,0.f,1.f);
 Flash*=Flash>0?FMath::Clamp(FlashTotal/.8f,.55f,1.f):0;  // a glancing flash never goes fully white
 // Hurt: a kick that decays, plus a steady edge below 30 health.
 HurtKick=FMath::Max(0.f,HurtKick-Dt*3.5f);
 const float Low=R->HP>0&&R->HP<30?.3f*(1-R->HP/30.f)*(.8f+.2f*FMath::Sin(GetWorld()->GetTimeSeconds()*5)):0;
 const float Hurt=FMath::Clamp(HurtKick*.8f+Low,0.f,1.f);
 // Warp: rises while a body swap winds up and arrives.
 const UZSSplit* Sp=R->Split;
 const float WarpTarget=Sp&&Sp->IsWarping()?1.f:0.f;
 Warp+=(WarpTarget-Warp)*(1-FMath::Exp(-(WarpTarget>Warp?14.f:6.f)*Dt));
 // Smoke: how deep the eyes are in a cloud.
 const float SmokeTarget=AZSVfx::SmokeAt(R,R->EyeLocation());
 Smoke+=(SmokeTarget-Smoke)*(1-FMath::Exp(-8.f*Dt));

 if(Screen&&CVarScreen.GetValueOnGameThread()){
  Screen->SetScalarParameterValue(TEXT("Flash"),Flash);
  Screen->SetScalarParameterValue(TEXT("Warp"),Warp);
  Screen->SetScalarParameterValue(TEXT("Hurt"),Hurt);
  Screen->SetScalarParameterValue(TEXT("Smoke"),Smoke*.92f);
  if(bFallbackActive){FPostProcessSettings& S=R->View->PostProcessSettings; S.bOverride_ColorOffset=S.bOverride_ColorSaturation=S.bOverride_ColorContrast=S.bOverride_SceneFringeIntensity=S.bOverride_VignetteIntensity=false; bFallbackActive=false;}
  return;
 }
 if(Screen){
  Screen->SetScalarParameterValue(TEXT("Flash"),0); Screen->SetScalarParameterValue(TEXT("Warp"),0);
  Screen->SetScalarParameterValue(TEXT("Hurt"),0); Screen->SetScalarParameterValue(TEXT("Smoke"),0);
 }
 // Fallback: the camera's colour grading.
 FPostProcessSettings& S=R->View->PostProcessSettings;
 const bool bAny=Flash>.001f||Hurt>.001f||Warp>.001f||Smoke>.001f;
 S.bOverride_ColorOffset=S.bOverride_ColorSaturation=S.bOverride_ColorContrast=bAny;
 S.bOverride_SceneFringeIntensity=S.bOverride_VignetteIntensity=bAny;
 bFallbackActive=bAny;
 if(!bAny) return;
 const float Grey=Smoke*.55f+Flash;
 S.ColorOffset=FVector4(Grey,Grey,Grey,0)+FVector4(.05f*Warp,0,.12f*Warp,0)+FVector4(.08f*Hurt,0,0,0);
 const float Sat=1-.85f*Smoke-.5f*Hurt;
 S.ColorSaturation=FVector4(1,1,1,FMath::Max(0.f,Sat));
 S.ColorContrast=FVector4(1,1,1,1-.7f*Smoke);
 S.SceneFringeIntensity=4*Warp+2*Hurt;
 S.VignetteIntensity=.4f+.5f*Warp+.4f*Hurt;
}
