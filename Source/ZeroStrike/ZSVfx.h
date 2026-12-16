#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ZSVfxRules.h"
#include "ZSVfx.generated.h"

class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UDecalComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

// The game's particle and impact effects, all from code (no Niagara assets to author).
//
// Particles are simulated on the CPU and drawn as GPU instances: every sprite layer (sparks,
// glows, muzzle flashes, smoke) is one instanced mesh draw. Each instance carries its flipbook
// frame, colour and opacity as per-instance custom data, read by the materials that
// Tools/VFX/build_vfx.py makes: flipbooks with frame blending and soft (depth-faded) edges.
// Debris (concrete chips, splinters, shell casings) are small lit meshes that fly, spin and
// bounce off the map. Bullet holes are fading decals. Short flashes light the room.
//
// One AZSVfx per world, made on first use: AZSVfx::Get(World). If the materials have not been
// built yet (first editor start), sprites and decals are skipped and the rest still works.
//
// Cvars: zs.vfx.Enabled, zs.vfx.Scale (particle count multiplier on top of the graphics
// preset's effects quality), zs.vfx.Decals, zs.vfx.Lights.
UCLASS()
class AZSVfx : public AActor {
 GENERATED_BODY()
public:
 AZSVfx();
 virtual void Tick(float DeltaSeconds) override;
 static AZSVfx* Get(const UObject* WorldContext);
 bool HasSprites() const {return bSprites;}

 // A bullet hit: surface-specific sparks, dust, chips, a bullet hole and a flash of light.
 void Impact(const FHitResult& Hit,const FVector& ShotDir,EZSSurface Surface);
 static EZSSurface SurfaceOf(const FHitResult& Hit);
 // Muzzle flash star, forward cone, glow, sparks and a wisp of smoke. bLight adds a room flash
 // (the player's own gun already has one on the view model).
 void MuzzleFlash(const FVector& At,const FVector& Dir,float Scale,const FLinearColor& Tint,bool bLight);
 // A spent case flying out of the ejection port, bouncing on the floor.
 void EjectCasing(const FVector& At,const FVector& Velocity,const FRotator& Facing,bool bSmall);
 // A bot fires at Target: flash and light at its rifle, a tracer, and on a miss the round
 // carries on past and hits whatever is behind (with its impact).
 void EnemyShot(AActor* Shooter,const FVector& Facing,const FVector& Target,bool bHit);
 // A glowing streak racing from the muzzle to the hit point.
 void Tracer(const FVector& From,const FVector& To,const FLinearColor& Color);
 // Utility grenades (ZSGrenade.h).
 void StartSmoke(const FVector& At);
 void FlashPop(const FVector& At);
 void GrenadeTrail(const FVector& At,const FLinearColor& Color);
 // A quick light in the world (impacts, flashes, enemy muzzle).
 void Light(const FVector& At,const FLinearColor& Color,float Candela,float Radius,float Seconds);

 // Smoke blocks sight: true if the line A->B crosses any live smoke cloud.
 static bool BlocksSight(const UObject* WorldContext,const FVector& A,const FVector& B);
 // How deep in smoke a point is, 0..1 (1 = well inside a full cloud). For the screen haze.
 static float SmokeAt(const UObject* WorldContext,const FVector& P);
 // Flashbangs: bots that are blind can't see or shoot (ZSTactics, ZSSentinel).
 static void Blind(AActor* Who,float Seconds);
 static bool IsBlind(const AActor* Who);
 // Clears smoke, debris and holes (new round).
 void ClearAll();

 enum class ELayer : uint8 {Spark, Glow, Muzzle, Smoke, Count};
 enum class EFade : uint8 {Linear, Smoke, Flash};
 struct FSprite {
  FVector Pos=FVector::ZeroVector, Vel=FVector::ZeroVector;
  float Size=10, SizeEnd=10, SizeRate=3;   // cm; eases from Size to SizeEnd at SizeRate
  float Life=1, Age=0;
  float Drag=0, Gravity=0;                 // 1/s; fraction of normal gravity
  float Angle=0, Spin=0;                   // degrees, degrees/s (around the view axis)
  float Frame=0, FrameRate=0;              // flipbook
  float Stretch=0;                         // >0: streak along velocity, length = |v|*Stretch cm
  float Alpha=1;
  FLinearColor Color=FLinearColor::White;  // HDR
  EFade Fade=EFade::Linear;
  ELayer Layer=ELayer::Glow;
 };
 struct FChunk {
  FVector Pos=FVector::ZeroVector, Vel=FVector::ZeroVector, Scale=FVector(1);
  FQuat Rot=FQuat::Identity;
  FVector Spin=FVector::ZeroVector;  // axis * degrees/s
  float Life=4, Age=0, Restitution=.3f, Friction=.25f;
  FLinearColor Color=FLinearColor::Gray;
  float Metal=0, Rough=.7f, Glow=0;
  bool bCylinder=false, bAsleep=false;
 };

private:
 FSprite& Add(ELayer Layer);
 void AddChunk(const FChunk& C);
 int32 Count(float N) const;  // scales a particle count by the quality setting
 void SimulateSprites(float Dt,const FVector& Cam);
 void SimulateChunks(float Dt);
 void UpdateLights(float Dt);
 void UpdateSmoke(float Dt);
 void Decal(const FHitResult& Hit,EZSSurface Surface);
 UInstancedStaticMeshComponent* MakeLayer(const TCHAR* Name,UStaticMesh* Mesh,UMaterialInterface* Mat,int32 Floats,int32 SortPriority);

 UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> SpriteLayers;   // by ELayer
 UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Cubes;
 UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Cylinders;
 UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lamps;
 UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> DecalMats;    // by EZSSurface
 UPROPERTY() TArray<TObjectPtr<UDecalComponent>> Holes;
 TArray<FSprite> Sprites;
 TArray<FChunk> Chunks;
 struct FLamp {float Age=0, Life=0, Peak=0;};
 TArray<FLamp> LampState;
 struct FCloud {FVector At=FVector::ZeroVector; float Age=0; float Emit=0;};
 TArray<FCloud> Clouds;
 TArray<int32> LastCount;   // instances in each layer last frame (dead ones are hidden)
 int32 LastCubes=0, LastCylinders=0;
 bool bSprites=false;       // sprite materials exist
 TMap<TWeakObjectPtr<AActor>,double> BlindUntil;
};
