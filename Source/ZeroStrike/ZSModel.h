#pragma once
#include "CoreMinimal.h"

class AActor;
class USceneComponent;
class UProceduralMeshComponent;
class UMaterialInterface;

// Runtime loader for Zero Strike's own model files (Content/ZSModels/*.zsm).
//
// The rifle, first-person hands and enemy soldiers are built outside Unreal and saved in this
// small binary format, so they appear in game with no editor import step. A model is a list of
// parts (rigid pieces with a joint pivot and a parent, so code can animate them), each made of
// sections that share one material.
//
// File layout, little endian. Positions in cm, Unreal axes (X forward, Y right, Z up):
//   "ZSM1"
//   u32 MaterialCount, then per material: u8 NameLen, Name, f32 R G B (linear), f32 Metallic,
//       f32 Roughness, f32 Emissive R G B (linear, already multiplied by intensity)
//   u32 PartCount, then per part: u8 NameLen, Name, i32 Parent (-1 = root), f32 Pivot X Y Z
//       (model space), u32 SectionCount, then per section: u32 Material, u32 VertexCount,
//       f32 Positions[3*VertexCount] (relative to the part pivot), f32 Normals[3*VertexCount],
//       u32 IndexCount, u32 Indices[IndexCount]
//
// Materials: if the editor has created /Game/ZS/Materials/M_ZS_Lit (Content/Python/init_unreal.py
// does that on editor start) its instances give real metal, roughness and glowing emissive.
// Without it the engine's basic shape material is tinted instead, so models still show.
struct FZSModelMaterial {
 FString Name;
 FLinearColor Color=FLinearColor::White;
 float Metallic=0, Roughness=.5f;
 FLinearColor Emissive=FLinearColor::Black;
};
struct FZSModelSection {
 int32 Material=0;
 TArray<FVector> Positions, Normals;
 TArray<int32> Indices;
};
struct FZSModelPart {
 FString Name;
 int32 Parent=-1;
 FVector Pivot=FVector::ZeroVector;
 TArray<FZSModelSection> Sections;
 FBox Bounds=FBox(ForceInit);  // in part space
};
struct FZSModelData {
 TArray<FZSModelMaterial> Materials;
 TArray<FZSModelPart> Parts;
 int32 FindPart(const FString& Name) const;
};

namespace ZSModel {
 // Loads Content/ZSModels/<File> once and caches it. Null if missing or malformed (logged).
 const FZSModelData* Load(const FString& File);

 // Builds the model under Parent: one scene component per part at its pivot (children follow
 // the parent chain), holding one procedural mesh with the part's sections. Returns the part
 // components in file order, so callers animate parts by index. No collision, no shadows
 // unless bShadows.
 TArray<USceneComponent*> Spawn(AActor* Owner,USceneComponent* Parent,const FZSModelData& Model,bool bShadows,const TCHAR* Prefix);

 // A material for this model material (see the header comment), cached per name.
 UMaterialInterface* MaterialFor(const FZSModelMaterial& M);
}
