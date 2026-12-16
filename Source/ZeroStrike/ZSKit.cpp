#include "ZSKit.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/WeakObjectPtrTemplates.h"

namespace {
struct FLook {const TCHAR* Name; uint32 Fallback;};
const FLook Looks[]={
 {TEXT("ConcreteWarm"),0xb9b1a4},{TEXT("ConcreteRaw"),0xa89d88},{TEXT("ConcreteCeiling"),0x8f8b85},{TEXT("ConcreteFloor"),0x847d72},
 {TEXT("FloorPlate"),0x4a4d52},{TEXT("Graphite"),0x45484e},{TEXT("GraphiteDark"),0x2a2c30},
 {TEXT("Titanium"),0xb8bcc0},{TEXT("TealAccent"),0x2a8c88},
 {TEXT("WallPaint"),0xd2c8ac},{TEXT("WallBand"),0x4e7d74},{TEXT("CinderBlock"),0xbdb6a2},{TEXT("FloorTile"),0x9c9884},
 {TEXT("SteelGrey"),0x5f646a},{TEXT("SteelBlue"),0x34587a},{TEXT("SteelYellow"),0xc8971c},{TEXT("SteelMint"),0x7fa596},
 {TEXT("Rust"),0x6a4a36},{TEXT("Copper"),0x8a5a3c},
 {TEXT("Wood"),0x7a5232},{TEXT("Hazard"),0xd9a514},{TEXT("Screen"),0x40d0ff},{TEXT("LedTeal"),0x40ffe0},
 {TEXT("LedWarm"),0xffd090},{TEXT("Glass"),0x8ab8c0},
};
static_assert(UE_ARRAY_COUNT(Looks)==int32(EZSKit::Count),"one entry per EZSKit look");

// Weak: the level's components keep the materials loaded; a static strong pointer would
// outlive the object system at shutdown.
TWeakObjectPtr<UMaterialInterface> Cache[int32(EZSKit::Count)];
bool Tried[int32(EZSKit::Count)]={};
}

UMaterialInterface* ZSKit::Get(EZSKit Look){
 const int32 I=int32(Look);
 if(I<0||I>=int32(EZSKit::Count)) return nullptr;
 if(!Cache[I].IsValid()&&!Tried[I]){  // Tried stops repeated disk checks within one build
  Tried[I]=true;
  const FString Pkg=FString::Printf(TEXT("/Game/Environment/Kit/Materials/MI_Kit_%s"),Looks[I].Name);
  if(FPackageName::DoesPackageExist(Pkg)){
   const FString Obj=Pkg+TEXT(".MI_Kit_")+Looks[I].Name;
   Cache[I]=LoadObject<UMaterialInterface>(nullptr,*Obj,nullptr,LOAD_NoWarn|LOAD_Quiet);
  }
 }
 return Cache[I].Get();
}

uint32 ZSKit::Fallback(EZSKit Look){
 const int32 I=int32(Look);
 return I>=0&&I<int32(EZSKit::Count)?Looks[I].Fallback:0x808080;
}

bool ZSKit::Available(){
 return Get(EZSKit::ConcreteWarm)!=nullptr;
}

void ZSKit::Rescan(){
 for(int32 I=0;I<int32(EZSKit::Count);I++) if(!Cache[I].IsValid()) Tried[I]=false;
}

const TCHAR* ZSKit::Name(EZSKit Look){
 const int32 I=int32(Look);
 return I>=0&&I<int32(EZSKit::Count)?Looks[I].Name:TEXT("");
}
