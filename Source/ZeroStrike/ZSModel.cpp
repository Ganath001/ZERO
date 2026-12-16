#include "ZSModel.h"
#include "ProceduralMeshComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/IConsoleManager.h"
#include "UObject/StrongObjectPtr.h"

namespace {
 TAutoConsoleVariable<int32> CVarFlipWinding(TEXT("zs.model.FlipWinding"),0,
  TEXT("1 reverses the triangle winding of Zero Strike models when they are loaded (use if they render inside out). Restart Play to apply."));

 struct FReader {
  const TArray<uint8>& B; int64 At=0; bool bBad=false;
  explicit FReader(const TArray<uint8>& InB):B(InB){}
  bool Need(int64 N){ if(bBad||At+N>B.Num()){bBad=true; return false;} return true; }
  uint8 U8(){ return Need(1)?B[At++]:0; }
  uint32 U32(){ uint32 V=0; if(Need(4)){FMemory::Memcpy(&V,&B[At],4); At+=4;} return V; }
  int32 I32(){ return (int32)U32(); }
  float F32(){ float V=0; if(Need(4)){FMemory::Memcpy(&V,&B[At],4); At+=4;} return V; }
  FVector Vec(){ const float X=F32(),Y=F32(),Z=F32(); return FVector(X,Y,Z); }
  FString Str(){ const int32 N=U8(); FString S; if(Need(N)){ for(int32 i=0;i<N;i++) S.AppendChar((TCHAR)B[At+i]); At+=N; } return S; }
 };

 float Glow(const FLinearColor& C){ return FMath::Max3(C.R,C.G,C.B); }

 TMap<FString,TUniquePtr<FZSModelData>>& Cache(){ static TMap<FString,TUniquePtr<FZSModelData>> C; return C; }
 TMap<FString,TStrongObjectPtr<UMaterialInterface>>& MatCache(){ static TMap<FString,TStrongObjectPtr<UMaterialInterface>> C; return C; }
}

int32 FZSModelData::FindPart(const FString& Name) const {
 for(int32 i=0;i<Parts.Num();i++) if(Parts[i].Name==Name) return i;
 return INDEX_NONE;
}

const FZSModelData* ZSModel::Load(const FString& File){
 const bool bFlip=CVarFlipWinding.GetValueOnGameThread()!=0;
 const FString Key=File+(bFlip?TEXT("#flip"):TEXT(""));
 if(const TUniquePtr<FZSModelData>* Hit=Cache().Find(Key)) return Hit->Get();
 const FString Path=FPaths::ProjectContentDir()/TEXT("ZSModels")/File;
 TArray<uint8> Bytes;
 if(!FFileHelper::LoadFileToArray(Bytes,*Path)){
  UE_LOG(LogTemp,Warning,TEXT("ZSModel: can't read %s"),*Path);
  return nullptr;
 }
 FReader R(Bytes);
 if(R.U8()!='Z'||R.U8()!='S'||R.U8()!='M'||R.U8()!='1'){
  UE_LOG(LogTemp,Warning,TEXT("ZSModel: %s is not a ZSM1 file"),*Path);
  return nullptr;
 }
 auto Data=MakeUnique<FZSModelData>();
 const uint32 MatCount=R.U32();
 for(uint32 i=0;i<MatCount&&!R.bBad;i++){
  FZSModelMaterial& M=Data->Materials.AddDefaulted_GetRef();
  M.Name=R.Str();
  M.Color.R=R.F32(); M.Color.G=R.F32(); M.Color.B=R.F32();
  M.Metallic=R.F32(); M.Roughness=R.F32();
  M.Emissive.R=R.F32(); M.Emissive.G=R.F32(); M.Emissive.B=R.F32(); M.Emissive.A=0;
 }
 const uint32 PartCount=R.U32();
 for(uint32 p=0;p<PartCount&&!R.bBad;p++){
  FZSModelPart& P=Data->Parts.AddDefaulted_GetRef();
  P.Name=R.Str(); P.Parent=R.I32(); P.Pivot=R.Vec();
  const uint32 SecCount=R.U32();
  for(uint32 s=0;s<SecCount&&!R.bBad;s++){
   FZSModelSection& S=P.Sections.AddDefaulted_GetRef();
   S.Material=(int32)R.U32();
   const uint32 VCount=R.U32();
   if(!R.Need((int64)VCount*24)) break;
   S.Positions.SetNumUninitialized(VCount); S.Normals.SetNumUninitialized(VCount);
   for(uint32 v=0;v<VCount;v++){ S.Positions[v]=R.Vec(); P.Bounds+=S.Positions[v]; }
   for(uint32 v=0;v<VCount;v++) S.Normals[v]=R.Vec();
   const uint32 ICount=R.U32();
   if(!R.Need((int64)ICount*4)) break;
   S.Indices.SetNumUninitialized(ICount);
   for(uint32 k=0;k<ICount;k++){
    const uint32 I=R.U32();
    S.Indices[k]=I<VCount?(int32)I:0;
   }
   if(bFlip) for(uint32 k=0;k+2<ICount;k+=3) Swap(S.Indices[k+1],S.Indices[k+2]);
   if(S.Material<0||S.Material>=Data->Materials.Num()) S.Material=0;
  }
  if(P.Parent>=(int32)p) P.Parent=-1;  // parents must come first
 }
 if(R.bBad||Data->Materials.Num()==0){
  UE_LOG(LogTemp,Warning,TEXT("ZSModel: %s is truncated or malformed"),*Path);
  return nullptr;
 }
 const FZSModelData* Out=Data.Get();
 Cache().Add(Key,MoveTemp(Data));
 return Out;
}

UMaterialInterface* ZSModel::MaterialFor(const FZSModelMaterial& M){
 if(TStrongObjectPtr<UMaterialInterface>* Hit=MatCache().Find(M.Name)) return Hit->Get();
 static UMaterialInterface* Lit=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ZS/Materials/M_ZS_Lit.M_ZS_Lit"),nullptr,LOAD_NoWarn|LOAD_Quiet);
 static UMaterialInterface* Basic=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
 UMaterialInstanceDynamic* D=nullptr;
 if(Lit){
  D=UMaterialInstanceDynamic::Create(Lit,GetTransientPackage());
  D->SetVectorParameterValue(TEXT("BaseColor"),M.Color);
  D->SetScalarParameterValue(TEXT("Metallic"),M.Metallic);
  D->SetScalarParameterValue(TEXT("Roughness"),M.Roughness);
  D->SetVectorParameterValue(TEXT("Emissive"),M.Emissive);
  D->SetScalarParameterValue(TEXT("Pulse"),Glow(M.Emissive)>0?.35f:0.f);
 }else if(Basic){
  // No emissive here: lift glowing parts to their full colour so they still read as lights.
  FLinearColor C=M.Color;
  if(Glow(M.Emissive)>0) C=(M.Emissive/FMath::Max(.001f,Glow(M.Emissive))).CopyWithNewOpacity(1);
  D=UMaterialInstanceDynamic::Create(Basic,GetTransientPackage());
  D->SetVectorParameterValue(TEXT("Color"),C);
 }
 if(!D) return nullptr;
 MatCache().Add(M.Name,TStrongObjectPtr<UMaterialInterface>(D));
 return D;
}

TArray<USceneComponent*> ZSModel::Spawn(AActor* Owner,USceneComponent* Parent,const FZSModelData& Model,bool bShadows,const TCHAR* Prefix){
 TArray<USceneComponent*> Joints;
 if(!Owner||!Parent) return Joints;
 for(int32 p=0;p<Model.Parts.Num();p++){
  const FZSModelPart& P=Model.Parts[p];
  USceneComponent* Up=P.Parent>=0?Joints[P.Parent]:Parent;
  const FVector UpPivot=P.Parent>=0?Model.Parts[P.Parent].Pivot:FVector::ZeroVector;

  auto* Joint=NewObject<USceneComponent>(Owner,*FString::Printf(TEXT("%s_%s"),Prefix,*P.Name));
  Owner->AddInstanceComponent(Joint);
  Joint->SetupAttachment(Up);
  Joint->SetRelativeLocation(P.Pivot-UpPivot);
  Joint->RegisterComponent();

  auto* Mesh=NewObject<UProceduralMeshComponent>(Owner,*FString::Printf(TEXT("%s_%s_Mesh"),Prefix,*P.Name));
  Owner->AddInstanceComponent(Mesh);
  Mesh->SetupAttachment(Joint);
  Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Mesh->SetCastShadow(bShadows);
  Mesh->bUseAsyncCooking=true;
  const TArray<FVector2D> NoUV; const TArray<FLinearColor> NoColor; const TArray<FProcMeshTangent> NoTangent;
  for(int32 s=0;s<P.Sections.Num();s++){
   const FZSModelSection& S=P.Sections[s];
   Mesh->CreateMeshSection_LinearColor(s,S.Positions,S.Indices,S.Normals,NoUV,NoColor,NoTangent,false);
   if(UMaterialInterface* Mat=MaterialFor(Model.Materials[S.Material])) Mesh->SetMaterial(s,Mat);
  }
  Mesh->RegisterComponent();
  Joints.Add(Joint);
 }
 return Joints;
}
