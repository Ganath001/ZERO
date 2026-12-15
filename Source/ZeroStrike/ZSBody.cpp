#include "ZSBody.h"
#include "ZSRunner.h"
#include "ZSSentinel.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "EngineUtils.h"
#include "TimerManager.h"

// ---------------------------------------------------------------------------------------
// The reference figure: 175 cm tall, standing on Z=0, facing +X, right side on +Y (Unreal's
// axes). Every number is a model-space position in cm. Other heights scale all of it evenly.
// ---------------------------------------------------------------------------------------
namespace {

struct FJointDef { const TCHAR* Name; const TCHAR* Parent; FVector At; };

// Parents come before children. Names match the Unreal mannequin's bones.
const FJointDef JointDefs[]={
 {TEXT("pelvis"),     nullptr,            {0,  0, 95}},
 {TEXT("spine"),      TEXT("pelvis"),     {0,  0,108}},
 {TEXT("chest"),      TEXT("spine"),      {0,  0,128}},
 {TEXT("neck"),       TEXT("chest"),      {0,  0,146}},
 {TEXT("head"),       TEXT("neck"),       {0,  0,154}},
 {TEXT("upperarm_l"), TEXT("chest"),      {0,-19,143}},
 {TEXT("lowerarm_l"), TEXT("upperarm_l"), {0,-21,114}},
 {TEXT("hand_l"),     TEXT("lowerarm_l"), {0,-22, 88}},
 {TEXT("upperarm_r"), TEXT("chest"),      {0, 19,143}},
 {TEXT("lowerarm_r"), TEXT("upperarm_r"), {0, 21,114}},
 {TEXT("hand_r"),     TEXT("lowerarm_r"), {0, 22, 88}},
 {TEXT("thigh_l"),    TEXT("pelvis"),     {0,-10, 91}},
 {TEXT("calf_l"),     TEXT("thigh_l"),    {0,-10, 49}},
 {TEXT("foot_l"),     TEXT("calf_l"),     {0,-10,  8}},
 {TEXT("thigh_r"),    TEXT("pelvis"),     {0, 10, 91}},
 {TEXT("calf_r"),     TEXT("thigh_r"),    {0, 10, 49}},
 {TEXT("foot_r"),     TEXT("calf_r"),     {0, 10,  8}},
};

enum class EShape : uint8 { Box, Sphere, Limb };

// A body piece on joint Joint. Box and Sphere: centre and full size. Limb: a cylinder from the
// joint to the joint named in To, Size.X wide.
struct FPieceDef { const TCHAR* Joint; EShape Shape; FVector Centre; FVector Size; const TCHAR* To; EZSBodyRegion Region; };

const FPieceDef PieceDefs[]={
 {TEXT("pelvis"),     EShape::Box,    {0,  0, 94},{20,30,14},nullptr,           EZSBodyRegion::Torso},
 {TEXT("spine"),      EShape::Box,    {0,  0,112},{18,28,22},nullptr,           EZSBodyRegion::Torso},
 {TEXT("chest"),      EShape::Box,    {0,  0,134},{22,36,24},nullptr,           EZSBodyRegion::Torso},
 {TEXT("neck"),       EShape::Limb,   {},         {10, 0, 0},TEXT("head"),      EZSBodyRegion::Head},
 {TEXT("head"),       EShape::Sphere, {1,  0,164},{21,18,22},nullptr,           EZSBodyRegion::Head},
 {TEXT("upperarm_l"), EShape::Limb,   {},         { 9, 0, 0},TEXT("lowerarm_l"),EZSBodyRegion::Arm},
 {TEXT("lowerarm_l"), EShape::Limb,   {},         { 8, 0, 0},TEXT("hand_l"),    EZSBodyRegion::Arm},
 {TEXT("hand_l"),     EShape::Box,    {0,-22, 79},{ 8, 4,17},nullptr,           EZSBodyRegion::Arm},
 {TEXT("upperarm_r"), EShape::Limb,   {},         { 9, 0, 0},TEXT("lowerarm_r"),EZSBodyRegion::Arm},
 {TEXT("lowerarm_r"), EShape::Limb,   {},         { 8, 0, 0},TEXT("hand_r"),    EZSBodyRegion::Arm},
 {TEXT("hand_r"),     EShape::Box,    {0, 22, 79},{ 8, 4,17},nullptr,           EZSBodyRegion::Arm},
 {TEXT("thigh_l"),    EShape::Limb,   {},         {15, 0, 0},TEXT("calf_l"),    EZSBodyRegion::Leg},
 {TEXT("calf_l"),     EShape::Limb,   {},         {11, 0, 0},TEXT("foot_l"),    EZSBodyRegion::Leg},
 {TEXT("foot_l"),     EShape::Box,    {6,-10,  4},{26,10, 8},nullptr,           EZSBodyRegion::Leg},
 {TEXT("thigh_r"),    EShape::Limb,   {},         {15, 0, 0},TEXT("calf_r"),    EZSBodyRegion::Leg},
 {TEXT("calf_r"),     EShape::Limb,   {},         {11, 0, 0},TEXT("foot_r"),    EZSBodyRegion::Leg},
 {TEXT("foot_r"),     EShape::Box,    {6, 10,  4},{26,10, 8},nullptr,           EZSBodyRegion::Leg},
};

const FJointDef* FindJointDef(const TCHAR* Name){
 for(const FJointDef& J:JointDefs) if(FCString::Strcmp(J.Name,Name)==0) return &J;
 return nullptr;
}

// Neutral mid grey: a stand-in until the character designs are decided.
const FLinearColor Neutral(.18f,.18f,.18f);

} // namespace

UZSBody::UZSBody(){
 PrimaryComponentTick.bCanEverTick=false;
}

UZSBody* UZSBody::AttachTo(AActor* Owner,float InHeight,float FacingYaw){
 USceneComponent* Root=Owner?Owner->GetRootComponent():nullptr;
 if(!Root) return nullptr;

 // Floor under the owner, in cm below its origin: the bottom of its capsule or of its box.
 float Below;
 if(auto* Capsule=Cast<UCapsuleComponent>(Root)) Below=Capsule->GetScaledCapsuleHalfHeight();
 else {
  FBoxSphereBounds B=Root->CalcBounds(Root->GetComponentTransform());
  Below=Owner->GetActorLocation().Z-(B.Origin.Z-B.BoxExtent.Z);
 }

 auto* Body=NewObject<UZSBody>(Owner,TEXT("Body"));
 Body->Height=InHeight;
 Body->SetupAttachment(Root);
 // Absolute scale so a stretched owner (sentinels are scaled boxes) doesn't stretch the model.
 // The relative offset is still multiplied by the owner's scale, so divide it out.
 Body->SetUsingAbsoluteScale(true);
 FVector OwnerScale=Root->GetComponentScale();
 Body->SetRelativeLocation(FVector(0,0,-Below/FMath::Max(OwnerScale.Z,KINDA_SMALL_NUMBER)));
 Body->SetRelativeRotation(FRotator(0,FacingYaw,0));
 Owner->AddInstanceComponent(Body);
 Body->RegisterComponent();
 Body->SetWorldScale3D(FVector(InHeight/ReferenceHeight));
 Body->Build();
 return Body;
}

void UZSBody::Build(){
 AActor* Owner=GetOwner();
 UStaticMesh* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 UStaticMesh* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
 UStaticMesh* Cylinder=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
 UMaterialInstanceDynamic* Skin=nullptr;
 if(auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))){
  Skin=UMaterialInstanceDynamic::Create(Base,this);
  Skin->SetVectorParameterValue(TEXT("Color"),Neutral);
 }

 // Joints, in the still standing pose. Each sits at its parent's position plus an offset.
 for(const FJointDef& J:JointDefs){
  USceneComponent* Parent=this;
  FVector ParentAt=FVector::ZeroVector;
  if(J.Parent){
   Parent=Joints.FindRef(J.Parent);
   ParentAt=FindJointDef(J.Parent)->At;
  }
  auto* Joint=NewObject<USceneComponent>(Owner,*FString::Printf(TEXT("Joint_%s"),J.Name));
  Joint->SetupAttachment(Parent);
  Joint->SetRelativeLocation(J.At-ParentAt);
  Owner->AddInstanceComponent(Joint);
  Joint->RegisterComponent();
  Joints.Add(J.Name,Joint);
 }

 // Pieces, each placed relative to its joint so it follows when the joint turns.
 for(const FPieceDef& P:PieceDefs){
  USceneComponent* Joint=Joints.FindRef(P.Joint);
  FVector JointAt=FindJointDef(P.Joint)->At;
  UStaticMesh* Mesh=P.Shape==EShape::Box?Cube:(P.Shape==EShape::Sphere?Sphere:Cylinder);
  if(!Joint||!Mesh) continue;
  FVector Centre=P.Centre, Size=P.Size;
  FRotator Turn=FRotator::ZeroRotator;
  if(P.Shape==EShape::Limb){
   FVector End=FindJointDef(P.To)->At, Span=End-JointAt;
   Centre=JointAt+Span/2;
   Size=FVector(P.Size.X,P.Size.X,Span.Size());
   Turn=FRotationMatrix::MakeFromZ(Span).Rotator();  // engine cylinders run along Z
  }
  auto* Piece=NewObject<UStaticMeshComponent>(Owner,*FString::Printf(TEXT("Piece_%s"),P.Joint));
  Piece->SetupAttachment(Joint);
  Piece->SetStaticMesh(Mesh);
  Piece->SetRelativeLocation(Centre-JointAt);
  Piece->SetRelativeRotation(Turn);
  Piece->SetRelativeScale3D(Size/100);  // engine shapes are 100 cm across
  Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Piece->SetCanEverAffectNavigation(false);
  Piece->SetGenerateOverlapEvents(false);
  if(Skin) Piece->SetMaterial(0,Skin);
  Owner->AddInstanceComponent(Piece);
  Piece->RegisterComponent();
  Pieces.Add(Piece);
  Regions.Add(Piece,P.Region);
 }
}

USceneComponent* UZSBody::GetJoint(FName Joint) const {
 return Joints.FindRef(Joint);
}

EZSBodyRegion UZSBody::RegionOf(const UPrimitiveComponent* Piece) const {
 const EZSBodyRegion* R=Regions.Find(Piece);
 return R?*R:EZSBodyRegion::Torso;
}

void UZSBody::SetOwnerView(bool bOwnerSees,bool bShadows){
 for(UStaticMeshComponent* Piece:Pieces){
  Piece->SetOwnerNoSee(!bOwnerSees);
  Piece->SetCastShadow(bShadows);
 }
}

// ---------------------------------------------------------------------------------------

bool UZSBodySpawner::DoesSupportWorldType(const EWorldType::Type WorldType) const {
 return WorldType==EWorldType::Game||WorldType==EWorldType::PIE;
}

void UZSBodySpawner::OnWorldBeginPlay(UWorld& World){
 Super::OnWorldBeginPlay(World);
 // Sentinels are spawned while the session starts, so catch actors as they spawn,
 // and dress anything that already exists.
 SpawnHandle=World.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this,&UZSBodySpawner::DressNextTick));
 for(TActorIterator<AActor> It(&World);It;++It) Dress(*It);
}

void UZSBodySpawner::Deinitialize(){
 if(UWorld* W=GetWorld()) W->RemoveOnActorSpawnedHandler(SpawnHandle);
 Super::Deinitialize();
}

void UZSBodySpawner::DressNextTick(AActor* Actor){
 if(!Actor||!(Actor->IsA<AZSSentinel>()||Actor->IsA<AZSRunner>())) return;
 // The arena sets a sentinel's mesh, size and visor only after spawning it, so wait a tick.
 TWeakObjectPtr<AActor> Weak(Actor);
 TWeakObjectPtr<UZSBodySpawner> Self(this);
 Actor->GetWorldTimerManager().SetTimerForNextTick([Weak,Self](){
  if(Weak.IsValid()&&Self.IsValid()) Self->Dress(Weak.Get());
 });
}

void UZSBodySpawner::Dress(AActor* Actor){
 if(!Actor||Actor->FindComponentByClass<UZSBody>()) return;

 if(auto* Bot=Cast<AZSSentinel>(Actor)){
  // Its box is 170 cm tall and its front is -X (where the visor sat).
  USceneComponent* Root=Bot->GetRootComponent();
  FBoxSphereBounds B=Root->CalcBounds(Root->GetComponentTransform());
  float Tall=FMath::Clamp(float(B.BoxExtent.Z*2),150.f,200.f);
  if(!UZSBody::AttachTo(Bot,Tall,180)) return;
  // Hide the box but keep it: it still blocks shots and decides headshots. Hidden-in-game is
  // separate from the visibility the sentinel switches when it goes down and comes back,
  // so the model still disappears and returns with it.
  Root->SetHiddenInGame(true,false);
  // Hide the visor box too: the model's head now shows which way the sentinel faces.
  TArray<AActor*> Attached; Bot->GetAttachedActors(Attached);
  for(AActor* A:Attached) A->SetActorHiddenInGame(true);
  return;
 }

 if(auto* Player=Cast<AZSRunner>(Actor)){
  float Half=Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
  if(UZSBody* Body=UZSBody::AttachTo(Player,Half*2,0)) Body->SetOwnerView(false,false);
 }
}
