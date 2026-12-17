#include "ZSAssets.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Modules/ModuleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace {
 IAssetRegistry& Registry(){
  IAssetRegistry& R=FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
  // Editor builds (-game) start with the registry still scanning. Waiting for the whole scan
  // (engine and plugin content too) froze the first frame for over a minute; everything picked
  // here lives under /Game (OfClass keeps only /Game), so scan just that, once.
  static bool bScanned=false;
  if(!bScanned&&R.IsLoadingAssets()){
   bScanned=true;
   R.ScanPathsSynchronous({TEXT("/Game/")},false);
  }
  return R;
 }

 TArray<FAssetData> OfClass(UClass* Class){
  TArray<FAssetData> All,Out;
  Registry().GetAssetsByClass(Class->GetClassPathName(),All,true);
  for(const FAssetData& A:All) if(A.PackageName.ToString().StartsWith(TEXT("/Game/"))) Out.Add(A);
  return Out;
 }

 struct FRule {
  TArray<const TCHAR*> Any;    // the name must contain at least one of these
  TArray<const TCHAR*> Like;   // each one present adds to the score
  TArray<const TCHAR*> Avoid;  // each one present takes away a lot
 };

 // Higher is better; INDEX_NONE means "not a match".
 int32 Score(const FAssetData& A,const FRule& R,const TCHAR* PreferredFolder){
  const FString Name=A.AssetName.ToString();
  bool bAny=R.Any.Num()==0;
  for(const TCHAR* W:R.Any) if(Name.Contains(W)) {bAny=true; break;}
  if(!bAny) return INDEX_NONE;
  int32 S=1000-Name.Len();  // shorter names are usually the plain version
  for(const TCHAR* W:R.Like) if(Name.Contains(W)) S+=100;
  for(const TCHAR* W:R.Avoid) if(Name.Contains(W)) S-=400;
  if(PreferredFolder&&A.PackagePath.ToString().StartsWith(PreferredFolder)) S+=5000;
  return S;
 }

 FAssetData Best(const TArray<FAssetData>& List,const FRule& R,const TCHAR* PreferredFolder,TFunctionRef<bool(const FAssetData&)> Filter){
  FAssetData Pick; int32 Top=INDEX_NONE;
  for(const FAssetData& A:List){
   if(!Filter(A)) continue;
   const int32 S=Score(A,R,PreferredFolder);
   if(S>Top) {Top=S; Pick=A;}
  }
  return Pick;
 }

 template<class T> T* LoadKeep(const FAssetData& A){
  if(!A.IsValid()) return nullptr;
  T* Obj=Cast<T>(A.GetAsset());
  if(Obj) Obj->AddToRoot();  // a handful of assets, kept for the whole session
  return Obj;
 }

 bool UsesSkeleton(const FAssetData& Anim,const USkeleton* Skel){
  if(!Skel) return false;
  FString Tag;
  if(!Anim.GetTagValue(TEXT("Skeleton"),Tag)) return false;
  return Tag.Contains(Skel->GetPathName());
 }

 const TArray<const TCHAR*> Sides={TEXT("Left"),TEXT("Right"),TEXT("Strafe"),TEXT("Bwd"),TEXT("Back"),TEXT("Start"),TEXT("Stop"),
  TEXT("Turn"),TEXT("Crouch"),TEXT("Pivot"),TEXT("Jump"),TEXT("Land"),TEXT("Fall"),TEXT("Pistol"),TEXT("Launcher"),TEXT("Grenade")};

 void PickAnims(ZSAssets::FCharacter& C,const TCHAR* Folder,bool bFirstPerson){
  if(!C.Mesh) return;
  const USkeleton* Skel=C.Mesh->GetSkeleton();
  const TArray<FAssetData> Anims=OfClass(UAnimSequence::StaticClass());
  auto Mine=[&](const FAssetData& A){return UsesSkeleton(A,Skel);};
  // First-person and third-person sets often share one skeleton: steer each to its own.
  TArray<const TCHAR*> Own=bFirstPerson?TArray<const TCHAR*>{TEXT("FP"),TEXT("Arms"),TEXT("1P"),TEXT("FirstPerson")}:TArray<const TCHAR*>{TEXT("Rifle"),TEXT("Gun"),TEXT("MM_"),TEXT("MF_")};
  TArray<const TCHAR*> Other=bFirstPerson?TArray<const TCHAR*>{TEXT("TP"),TEXT("MM_"),TEXT("MF_")}:TArray<const TCHAR*>{TEXT("FP_"),TEXT("_FP"),TEXT("Arms"),TEXT("1P"),TEXT("FirstPerson")};
  auto Rule=[&](TArray<const TCHAR*> Any,TArray<const TCHAR*> Like,TArray<const TCHAR*> Avoid){
   FRule R; R.Any=Any; R.Like=Like; R.Like.Append(Own); R.Avoid=Avoid; R.Avoid.Append(Other); return R;
  };
  using ZSAssets::EAnim;
  const FRule Rules[(int32)EAnim::Count]={
   Rule({TEXT("Idle")},{TEXT("Rifle"),TEXT("Aim")},{TEXT("Turn"),TEXT("Crouch"),TEXT("Break"),TEXT("Pistol"),TEXT("Unarmed")}),
   Rule({TEXT("Walk")},{TEXT("Fwd"),TEXT("Forward"),TEXT("Rifle")},Sides),
   Rule({TEXT("Run"),TEXT("Jog"),TEXT("Sprint")},{TEXT("Fwd"),TEXT("Forward"),TEXT("Rifle")},Sides),
   Rule({TEXT("Fire"),TEXT("Shoot"),TEXT("Shot"),TEXT("Recoil")},{TEXT("Rifle")},{TEXT("Pistol"),TEXT("Launcher"),TEXT("Grenade"),TEXT("Hit")}),
   Rule({TEXT("Hit"),TEXT("React"),TEXT("Flinch")},{TEXT("Front"),TEXT("Fwd")},{TEXT("Death"),TEXT("Die")}),
   Rule({TEXT("Death"),TEXT("Dying"),TEXT("Dead")},{TEXT("Front"),TEXT("Fwd")},{}),
   Rule({TEXT("Reload")},{TEXT("Rifle")},{TEXT("Pistol"),TEXT("Launcher"),TEXT("Grenade")}),
  };
  for(int32 i=0;i<(int32)EAnim::Count;i++) C.Anims[i]=LoadKeep<UAnimSequence>(Best(Anims,Rules[i],Folder,Mine));
 }

 // Startup cache: what the registry search picked last time, by object path, in
 // GameUserSettings.ini [ZeroStrike.AssetCache]. The search needs the asset registry's scan,
 // which in an editor build (-game) holds up the first frame for up to a minute; loading the
 // same paths directly needs none of it. Launch with -ZSRescanAssets after adding override
 // models to search again (a cached path that no longer loads also searches again).
 const TCHAR* CacheSection=TEXT("ZeroStrike.AssetCache");
 bool Rescan(){return FParse::Param(FCommandLine::Get(),TEXT("ZSRescanAssets"));}

 bool LoadCachedCharacter(const TCHAR* Key,ZSAssets::FCharacter& C){
  FString Line;
  if(Rescan()||!GConfig->GetString(CacheSection,Key,Line,GGameUserSettingsIni)) return false;
  TArray<FString> Paths;
  Line.ParseIntoArray(Paths,TEXT("|"),false);
  if(Paths.Num()!=1+(int32)ZSAssets::EAnim::Count||Paths[0].IsEmpty()) return false;
  USkeletalMesh* Mesh=LoadObject<USkeletalMesh>(nullptr,*Paths[0],nullptr,LOAD_NoWarn|LOAD_Quiet);
  if(!Mesh) return false;
  ZSAssets::FCharacter R; R.Mesh=Mesh;
  for(int32 i=0;i<(int32)ZSAssets::EAnim::Count;i++){
   if(Paths[i+1].IsEmpty()) continue;
   R.Anims[i]=LoadObject<UAnimSequence>(nullptr,*Paths[i+1],nullptr,LOAD_NoWarn|LOAD_Quiet);
   if(!R.Anims[i]) return false;
  }
  Mesh->AddToRoot();
  for(UAnimSequence* A:R.Anims) if(A) A->AddToRoot();
  C=R;
  return true;
 }

 void SaveCachedCharacter(const TCHAR* Key,const ZSAssets::FCharacter& C){
  if(!C.Mesh) return;  // nothing found: search again next time (it may be imported by then)
  FString Line=C.Mesh->GetPathName();
  for(UAnimSequence* A:C.Anims) Line+=TEXT("|")+(A?A->GetPathName():FString());
  GConfig->SetString(CacheSection,Key,*Line,GGameUserSettingsIni);
  GConfig->Flush(false,GGameUserSettingsIni);
 }

 FString Describe(const TCHAR* What,const ZSAssets::FCharacter& C){
  static const TCHAR* Names[]={TEXT("idle"),TEXT("walk"),TEXT("run"),TEXT("fire"),TEXT("hit"),TEXT("death"),TEXT("reload")};
  FString S=FString::Printf(TEXT("%s mesh %s"),What,C.Mesh?*C.Mesh->GetName():TEXT("(none)"));
  for(int32 i=0;i<(int32)ZSAssets::EAnim::Count;i++) S+=FString::Printf(TEXT(", %s %s"),Names[i],C.Anims[i]?*C.Anims[i]->GetName():TEXT("-"));
  return S;
 }
}

const ZSAssets::FCharacter& ZSAssets::Enemy(){
 static FCharacter C=[]{
  FCharacter R;
  if(LoadCachedCharacter(TEXT("Enemy"),R)){UE_LOG(LogTemp,Log,TEXT("ZSAssets (cached): %s"),*Describe(TEXT("enemy"),R)); return R;}
  FRule M; M.Any={TEXT("Manny"),TEXT("Quinn"),TEXT("Mannequin"),TEXT("Soldier"),TEXT("Swat"),TEXT("Character")};
  M.Like={TEXT("Manny"),TEXT("SKM_"),TEXT("Simple")}; M.Avoid={TEXT("Arms"),TEXT("Hand"),TEXT("FP"),TEXT("Head"),TEXT("XR"),TEXT("_left"),TEXT("_right")};
  const TArray<FAssetData> Meshes=OfClass(USkeletalMesh::StaticClass());
  FAssetData Pick=Best(Meshes,M,TEXT("/Game/ZSAssets/Enemy"),[](const FAssetData&){return true;});
  // Anything at all in the override folder wins.
  for(const FAssetData& A:Meshes) if(A.PackagePath.ToString().StartsWith(TEXT("/Game/ZSAssets/Enemy"))) {Pick=A; break;}
  R.Mesh=LoadKeep<USkeletalMesh>(Pick);
  PickAnims(R,TEXT("/Game/ZSAssets/Enemy"),false);
  // UE 5.9 can omit the Skeleton registry tag. Verify the actual skeleton on
  // the installed template clips in that case, keeping custom selections first.
  if(R.Mesh && R.Mesh->GetSkeleton()){
   auto Bind=[&](EAnim Slot,const TCHAR* Clip){
    auto& Seq=R.Anims[int32(Slot)];
    if(Seq) return;
    const FString Path=FString(TEXT("/Game/Mannequins/Anims/Rifle/"))+Clip;
    UAnimSequence* Asset=LoadObject<UAnimSequence>(nullptr,*Path,nullptr,LOAD_NoWarn|LOAD_Quiet);
    if(Asset && Asset->GetSkeleton()==R.Mesh->GetSkeleton()){
     Asset->AddToRoot();
     Seq=Asset;
    }
   };
   Bind(EAnim::Idle,TEXT("MF_Rifle_Idle_ADS.MF_Rifle_Idle_ADS"));
   Bind(EAnim::Walk,TEXT("Walk/MF_Rifle_Walk_Fwd.MF_Rifle_Walk_Fwd"));
   Bind(EAnim::Run,TEXT("Jog/MF_Rifle_Jog_Fwd.MF_Rifle_Jog_Fwd"));
   // A single-node player has no base pose for an additive overlay.
   for(auto& Clip:R.Anims) if(Clip && Clip->IsValidAdditive()) Clip=nullptr;
  }
  UE_LOG(LogTemp,Log,TEXT("ZSAssets: %s"),*Describe(TEXT("enemy"),R));
  SaveCachedCharacter(TEXT("Enemy"),R);
  return R;
 }();
 return C;
}

const ZSAssets::FCharacter& ZSAssets::Arms(){
 static FCharacter C=[]{
  FCharacter R;
  if(LoadCachedCharacter(TEXT("Arms"),R)){UE_LOG(LogTemp,Log,TEXT("ZSAssets (cached): %s"),*Describe(TEXT("arms"),R)); return R;}
  FRule M; M.Any={TEXT("Arms")}; M.Like={TEXT("SKM_"),TEXT("Manny")}; M.Avoid={TEXT("Gun"),TEXT("Rifle"),TEXT("Weapon")};
  const TArray<FAssetData> Meshes=OfClass(USkeletalMesh::StaticClass());
  R.Mesh=LoadKeep<USkeletalMesh>(Best(Meshes,M,TEXT("/Game/ZSAssets/Arms"),[](const FAssetData&){return true;}));
  PickAnims(R,TEXT("/Game/ZSAssets/Arms"),true);
  UE_LOG(LogTemp,Log,TEXT("ZSAssets: %s"),*Describe(TEXT("arms"),R));
  SaveCachedCharacter(TEXT("Arms"),R);
  return R;
 }();
 return C;
}

UObject* ZSAssets::Rifle(){
 static UObject* Found=[]()->UObject*{
  FString Cached;
  if(!Rescan()&&GConfig->GetString(CacheSection,TEXT("Rifle"),Cached,GGameUserSettingsIni)&&!Cached.IsEmpty())
   if(UObject* O=LoadObject<UObject>(nullptr,*Cached,nullptr,LOAD_NoWarn|LOAD_Quiet)){
    O->AddToRoot();
    UE_LOG(LogTemp,Log,TEXT("ZSAssets (cached): rifle %s"),*O->GetPathName());
    return O;
   }
  FRule R; R.Any={TEXT("Rifle"),TEXT("Carbine"),TEXT("AK47"),TEXT("AK_"),TEXT("M4")};
  R.Like={TEXT("SKM_"),TEXT("SK_"),TEXT("SM_")};
  R.Avoid={TEXT("Pistol"),TEXT("Launcher"),TEXT("Grenade"),TEXT("Anim"),TEXT("Pickup"),TEXT("Ammo"),TEXT("Mag"),TEXT("Bullet"),TEXT("Projectile"),TEXT("Shell"),TEXT("Vermillion"),TEXT("Bolt"),TEXT("Shotgun")};
  TArray<FAssetData> All=OfClass(USkeletalMesh::StaticClass());
  All.Append(OfClass(UStaticMesh::StaticClass()));
  UObject* O=LoadKeep<UObject>(Best(All,R,TEXT("/Game/ZSAssets/Weapons"),[](const FAssetData& A){return !A.PackagePath.ToString().StartsWith(TEXT("/Game/Environment"));}));
  UE_LOG(LogTemp,Log,TEXT("ZSAssets: rifle %s"),O?*O->GetPathName():TEXT("(none)"));
  if(O){GConfig->SetString(CacheSection,TEXT("Rifle"),*O->GetPathName(),GGameUserSettingsIni); GConfig->Flush(false,GGameUserSettingsIni);}
  return O;
 }();
 return Found;
}

UStaticMesh* ZSAssets::Prop(const TCHAR* Id){
 static TMap<FString,UStaticMesh*> Cache;
 if(UStaticMesh** Hit=Cache.Find(Id)) return *Hit;
 // Interchange nests each model one level below its import folder.
 const FString Path=FString::Printf(TEXT("/Game/Environment/Props/%s/SM_%s/StaticMeshes/SM_%s.SM_%s"),Id,Id,Id,Id);
 if(auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path,nullptr,LOAD_NoWarn|LOAD_Quiet)){
  Mesh->AddToRoot();
  Cache.Add(Id,Mesh);
  UE_LOG(LogTemp,Display,TEXT("Stillpoint prop: %s"),Id);
  return Mesh;
 }
 TArray<FAssetData> In;
 Registry().GetAssetsByPath(FName(*(FString(TEXT("/Game/Environment/Props/"))+Id)),In,true);
 UStaticMesh* Pick=nullptr;
 for(const FAssetData& A:In) if(A.IsInstanceOf(UStaticMesh::StaticClass())) {Pick=LoadKeep<UStaticMesh>(A); break;}
 Cache.Add(Id,Pick);
 return Pick;
}

USceneComponent* ZSAssets::AttachRifle(USkeletalMeshComponent* Holder,bool bOwnerOnly){
 UObject* Asset=Rifle();
 if(!Holder||!Asset) return nullptr;
 static const TCHAR* Sockets[]={TEXT("GripPoint"),TEXT("HandGrip_R"),TEXT("weapon_r"),TEXT("Weapon_R"),TEXT("WeaponSocket"),
  TEXT("hand_r"),TEXT("mixamorig:RightHand"),TEXT("RightHand"),TEXT("Hand_R")};
 FName Socket=NAME_None;
 for(const TCHAR* S:Sockets) if(Holder->DoesSocketExist(S)) {Socket=S; break;}
 AActor* Owner=Holder->GetOwner();
 UPrimitiveComponent* C=nullptr;
 if(auto* SK=Cast<USkeletalMesh>(Asset)){
  auto* M=NewObject<USkeletalMeshComponent>(Owner);
  M->SetSkeletalMeshAsset(SK); C=M;
 }else if(auto* SM=Cast<UStaticMesh>(Asset)){
  auto* M=NewObject<UStaticMeshComponent>(Owner);
  M->SetStaticMesh(SM); C=M;
 }
 if(!C) return nullptr;
 Owner->AddInstanceComponent(C);
 C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 C->bOnlyOwnerSee=bOwnerOnly;
 if(bOwnerOnly) C->SetCastShadow(false);
 C->SetupAttachment(Holder,Socket);
 C->RegisterComponent();
 return C;
}
