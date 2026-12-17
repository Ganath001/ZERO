#pragma once
#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ZSRender.generated.h"

class UWorld;

// Look of Stillpoint as an enclosed retro shelter: fluorescent and sodium fixtures, Lumen
// bounce, thin haze, and a camera tuned for a readable competitive shooter (no motion blur,
// chromatic aberration, lens flare or film grain; a narrow exposure range).
UENUM(BlueprintType)
enum class EZSSky : uint8 {
 Shelter,  // the only profile for now; kept as an enum so later maps can add their own
};

namespace ZSRender {
 // Finds or spawns one shadowless fill light, height fog and unbound post-process volume
 // (reusing ones the map already spawned), tones every near-white point light as a
 // fluorescent or sodium fixture and tags it "ZS.Fixture", then applies the preset's
 // shadow budget. Call at the end of building a map, after its lights exist.
 void SetupEnvironment(UWorld* World, EZSSky Sky=EZSSky::Shelter);
}

UENUM(BlueprintType)
enum class EZSGraphicsPreset : uint8 {Low, Medium, High, Ultra, Custom};

// Graphics presets, display and frame pacing. Lives for the whole game session.
// - First launch of a packaged game: runs the engine's hardware benchmark and picks a preset.
// - Saved in GameUserSettings.ini: the engine's own keys (resolution, window mode, VSync, frame
//   limit, the scalability groups) plus section [ZeroStrike.Graphics] (preset, render scale,
//   FPS counter).
// - In the editor nothing is applied automatically at startup (it would change the editor's own
//   scalability); the settings page and the console commands still apply when used.
// Console: zs.gfx.Preset Low|Medium|High|Ultra, zs.gfx.FrameCap <fps, 0 = unlimited>,
//          zs.gfx.Benchmark (re-detect). The settings page (ZSSettings.h) uses the setters below.
UCLASS()
class UZSGraphics : public UGameInstanceSubsystem {
 GENERATED_BODY()
public:
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 virtual void Deinitialize() override;

 // Low..Ultra set every engine scalability group to that level. Custom keeps the groups as
 // they are (set one by one on the settings page) and only re-applies Zero Strike's extras.
 UFUNCTION(BlueprintCallable, Category="ZeroStrike|Graphics")
 void ApplyPreset(EZSGraphicsPreset Preset, bool bSave=true);
 // 0 = unlimited.
 UFUNCTION(BlueprintCallable, Category="ZeroStrike|Graphics")
 void SetFrameCap(int32 Fps, bool bSave=true);
 UFUNCTION(BlueprintCallable, Category="ZeroStrike|Graphics")
 void SetVSync(bool bOn, bool bSave=true);
 // Percent of the output resolution the 3D scene renders at before TSR upscales it, 50-100.
 // 0 = the preset's own value.
 UFUNCTION(BlueprintCallable, Category="ZeroStrike|Graphics")
 void SetRenderScale(int32 Percent, bool bSave=true);
 UFUNCTION(BlueprintCallable, Category="ZeroStrike|Graphics")
 void SetShowFps(bool bOn, bool bSave=true);
 UFUNCTION(BlueprintPure, Category="ZeroStrike|Graphics")
 EZSGraphicsPreset GetPreset() const {return Preset;}
 UFUNCTION(BlueprintPure, Category="ZeroStrike|Graphics")
 int32 GetFrameCap() const {return FrameCap;}
 bool GetVSync() const {return bVSync;}
 int32 GetRenderScale() const {return RenderScale;}
 bool GetShowFps() const {return bShowFps;}
 // Render scale the preset uses when GetRenderScale() is 0.
 static int32 PresetRenderScale(EZSGraphicsPreset P);

 // Runs the engine benchmark (about a second) and returns the preset it suggests.
 static EZSGraphicsPreset Recommend();
 static const TCHAR* Name(EZSGraphicsPreset P);
 // Map light budget for the preset: turns shadows on for its budget of "ZS.Fixture" lights (off
 // for the rest), and sets every map light's draw distance and haze shadows.
 void ApplyFixtureShadows(UWorld* World) const;

private:
 // Zero Strike's cvars on top of the engine groups: render scale, shadow method, sharpening,
 // shadow and haze resolution, TSR history. Follows the shadow and post groups, so Custom works.
 void ApplyExtras();
 void Save() const;
 bool TickFocus(float Dt);
 FTSTicker::FDelegateHandle FocusTicker;
 bool bBackground=false;
 EZSGraphicsPreset Preset=EZSGraphicsPreset::High;
 int32 FrameCap=0;
 int32 RenderScale=0;
 bool bVSync=false;
 bool bShowFps=false;
};
