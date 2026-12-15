#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "ZSBody.generated.h"

class UStaticMeshComponent;
class UPrimitiveComponent;

// Which part of the body a piece belongs to. Kept with every piece so per-part hitboxes
// (head, torso, arms, legs) can be added later without rebuilding the model.
UENUM()
enum class EZSBodyRegion : uint8 { Head, Torso, Arm, Leg };

// The base humanoid model: a plain, neutral grey figure built from engine shapes, in a
// still standing pose. It has no animation and no visual design on purpose; both come later.
//
// The model is rig-ready. Every body piece hangs off a named joint (pelvis, spine, chest,
// neck, head, upperarm_l/r, lowerarm_l/r, hand_l/r, thigh_l/r, calf_l/r, foot_l/r), and the
// joint names follow the Unreal mannequin's bone names, so an animation system can rotate
// joints with GetJoint(), and a real skeletal mesh can replace the shapes later.
//
// The pieces have no collision: the owner's own collision stays the hitbox, so attaching a
// model never changes gameplay.
UCLASS()
class UZSBody : public USceneComponent {
 GENERATED_BODY()
public:
 UZSBody();

 // Attaches a model to Owner's root, standing on the floor under it and scaled to Height cm.
 // FacingYaw turns the model relative to the owner (180 when the owner's front is -X).
 static UZSBody* AttachTo(AActor* Owner,float Height,float FacingYaw);

 // The joint with this name (for example "head" or "hand_r"), or null.
 USceneComponent* GetJoint(FName Joint) const;
 // The body region of one of this model's pieces. Torso for anything else.
 EZSBodyRegion RegionOf(const UPrimitiveComponent* Piece) const;
 // Whether the owning player sees the model in their own view, and whether it casts shadows.
 void SetOwnerView(bool bOwnerSees,bool bShadows);

 // Total height in cm the model was built at. The reference figure is 175 cm.
 float Height=175;
 static constexpr float ReferenceHeight=175;

private:
 void Build();

 UPROPERTY() TMap<FName,TObjectPtr<USceneComponent>> Joints;
 UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Pieces;
 TMap<const UPrimitiveComponent*,EZSBodyRegion> Regions;  // keys are kept alive by Pieces
};

// Gives characters a body as they spawn, without changes to their own files:
// - each AZSSentinel gets a model sized to its collision box, and its red box and visor are
//   hidden (the box still blocks shots and decides hits, exactly as before);
// - the player (AZSRunner) gets a model it can't see itself (first person), ready for a
//   spectator view or other players to see later. It casts no shadow yet, because a still
//   standing shadow would look wrong while the player crouches or jumps.
UCLASS()
class UZSBodySpawner : public UWorldSubsystem {
 GENERATED_BODY()
public:
 virtual void OnWorldBeginPlay(UWorld& World) override;
 virtual void Deinitialize() override;

protected:
 virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
 void DressNextTick(AActor* Actor);
 void Dress(AActor* Actor);
 FDelegateHandle SpawnHandle;
};
