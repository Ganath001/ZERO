#pragma once
#include "CoreMinimal.h"

class USkeletalMesh;
class UStaticMesh;
class UAnimSequence;
class USkeletalMeshComponent;
class USceneComponent;
class UObject;

// Finds the free ready-made assets that Tools/FreeAssets/import_free_assets.py brings into the
// project (Unreal's template mannequin, first-person arms, rifle and animations; Poly Haven
// props) by searching the asset registry by name. Nothing is hard-coded to one engine
// version's file names, and everything returns null when not found, so callers keep their
// code-built stand-ins.
//
// Overrides: put your own meshes or animations under /Game/ZSAssets/Enemy, /Game/ZSAssets/Arms
// or /Game/ZSAssets/Weapons (e.g. a Mixamo soldier) and they win over the template ones.
// The log line "ZSAssets:" lists what was picked.
namespace ZSAssets {
 enum class EAnim : uint8 { Idle, Walk, Run, Fire, Hit, Death, Reload, Count };

 struct FCharacter {
  USkeletalMesh* Mesh=nullptr;
  UAnimSequence* Anims[(int32)EAnim::Count]={};
  UAnimSequence* Get(EAnim A) const {return Anims[(int32)A];}
 };

 // Third-person soldier body for the enemies, with its rifle animations.
 const FCharacter& Enemy();
 // First-person arms for the player, with their animations.
 const FCharacter& Arms();
 // A rifle mesh: a USkeletalMesh or a UStaticMesh, or null.
 UObject* Rifle();
 // A Poly Haven prop imported under /Game/Environment/Props/<Id>, or null.
 UStaticMesh* Prop(const TCHAR* Id);

 // Adds the rifle to Holder's right hand (a weapon or hand socket, whichever the skeleton has).
 // Returns the new component, or null if there's no rifle asset.
 USceneComponent* AttachRifle(USkeletalMeshComponent* Holder,bool bOwnerOnly);
}
