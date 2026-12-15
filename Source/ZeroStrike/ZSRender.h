#pragma once
#include "CoreMinimal.h"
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
enum class EZSGraphicsPreset : uint8 {Low, Medium, High, Ultra};

// Graphics presets and frame pacing. Lives for the whole game session.
// - First launch of a packaged game: runs the engine's hardware benchmark and picks a preset.
// - The choice is saved in GameUserSettings.ini, section [ZeroStrike.Graphics].
// - In the editor nothing is applied automatically (it would change the editor's own
//   scalability); use the console commands.
// Console: zs.gfx.Preset Low|Medium|High|Ultra, zs.gfx.FrameCap <fps, 0 = uncapped>,
//          zs.gfx.Benchmark (re-detect). The settings menu should call ApplyPreset/SetFrameCap.
UCLASS()
class UZSGraphics : public UGameInstanceSubsystem {
 GENERATED_BODY()
public:
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;

 UFUNCTION(BlueprintCallable, Category="ZeroStrike|Graphics")
 void ApplyPreset(EZSGraphicsPreset Preset, bool bSave=true);
 UFUNCTION(BlueprintCallable, Category="ZeroStrike|Graphics")
 void SetFrameCap(int32 Fps, bool bSave=true);
 UFUNCTION(BlueprintPure, Category="ZeroStrike|Graphics")
 EZSGraphicsPreset GetPreset() const {return Preset;}
 UFUNCTION(BlueprintPure, Category="ZeroStrike|Graphics")
 int32 GetFrameCap() const {return FrameCap;}

 // Runs the engine benchmark (about a second) and returns the preset it suggests.
 static EZSGraphicsPreset Recommend();
 static const TCHAR* Name(EZSGraphicsPreset P);
 // Turns shadows on for the preset's budget of "ZS.Fixture" lights, off for the rest.
 void ApplyFixtureShadows(UWorld* World) const;

private:
 EZSGraphicsPreset Preset=EZSGraphicsPreset::High;
 int32 FrameCap=0;
};
