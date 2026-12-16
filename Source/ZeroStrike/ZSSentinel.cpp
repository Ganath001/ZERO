#include "ZSSentinel.h"
#include "ZSArena.h"
#include "ZSLights.h"
#include "ZSMode.h"
#include "ZSRunner.h"
#include "ZSTactics.h"
#include "ZSAudio.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"

AZSSentinel::AZSSentinel(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer){
 PrimaryActorTick.bCanEverTick=true;
}

void AZSSentinel::ResetForRound(){
 Life=100; Attack=1+Index*.3f;
 SetActorLocation(ZSArena::SentinelStart(Index));
 GetRootComponent()->SetVisibility(true,true);
 SetActorEnableCollision(true);
 bHunting=bHasLastSeen=false; Held=0; Repath=0; Route.Reset();
}

bool AZSSentinel::TakeShot(int32 Damage,const FVector& ImpactPoint,bool bPractice){
 if(IsDown()) return false;
 Life-=Damage*(ImpactPoint.Z>HeadHeight?2:1);
 if(bPractice) Life=100;  // practice targets never go down
 else{bHunting=true;}     // getting shot gives the bot a reason to move
 if(Life>0) return false;
 SetActorEnableCollision(false);
 GetRootComponent()->SetVisibility(false,true);
 return true;
}

bool AZSSentinel::CanSee(const FVector& Eye) const {
 FVector Origin=GetActorLocation()+FVector(0,0,60);
 double D=FVector::Dist2D(Origin,Eye);
 if(D>SightRange) return false;
 if(D>DarkSight&&AZSLightRig::IsDarkAt(GetWorld(),Eye)) return false;
 FCollisionQueryParams Q(NAME_None,false,this);
 if(auto* Mode=GetWorld()->GetAuthGameMode<AZSMode>()) Q.AddIgnoredActor(Mode->Player);
 return !GetWorld()->LineTraceTestByChannel(Origin,Eye,ECC_Visibility,Q);
}

void AZSSentinel::Walk(const FVector& Move,float Dt){
 FHitResult Block;
 AddActorWorldOffset(Move*Dt,true,&Block);
 if(Block.bBlockingHit) AddActorWorldOffset(FVector::VectorPlaneProject(Move,Block.Normal)*Dt*(1-Block.Time),true);
}

void AZSSentinel::Tick(float Dt){
 Super::Tick(Dt);
 if(UZSTactics::Drive(this,Dt)) return;  // advanced AI (ZSTactics); zs.ai.Advanced 0 falls through to the basic bot below
 UWorld* W=GetWorld();
 auto* Mode=W->GetAuthGameMode<AZSMode>();
 if(!Mode||!Mode->IsRoundLive()||!Mode->Player||IsDown()) return;
 AZSRunner* Player=Mode->Player;
 FVector Eye=Player->EyeLocation();
 FVector Pos=GetActorLocation();
 bool Sees=CanSee(Eye);
 auto Face=[&](const FVector& At){
  FVector Dir=(At-Pos).GetSafeNormal2D();
  if(!Dir.IsNearlyZero()) SetActorRotation(FRotator(0,Dir.Rotation().Yaw+180,0));
 };

 if(Sees){
  // Fight: face the player, close in, and strafe.
  bHunting=true; bHasLastSeen=true; LastSeen=Eye; Route.Reset(); Repath=0;
  Face(Eye);
  FVector Delta=Eye-Pos;
  FVector Dir=Delta.GetSafeNormal2D(), Side(-Dir.Y,Dir.X,0);
  bool Close=Delta.Size2D()<=StopDistance;
  FVector Move=Dir*(Close?0.:FightSpeed)+Side*(110.*FMath::Sin(Mode->Clock*1.6+Index));
  Walk(Move,Dt);
 }else{
  // Hold the post for a while, staggered per bot, then hunt.
  Held+=Dt;
  if(Held>HoldSeconds+Index*7) bHunting=true;
  if(bHunting){
   // Head for where the player was last seen; once there, or if never seen, go for the player.
   FVector Goal=bHasLastSeen?LastSeen:Player->GetActorLocation();
   if(bHasLastSeen&&FVector::Dist2D(Pos,LastSeen)<150) bHasLastSeen=false;
   Repath-=Dt;
   if(Repath<=0||Route.Num()==0){
    ZSArena::FindPath(Pos,Goal,Route);
    Repath=.6f+Index*.07f;  // staggered so bots don't all search on the same frame
   }
   // Drop route points already reached, and skip ahead whenever a later point is in a straight line.
   while(Route.Num()>1&&(FVector::Dist2D(Pos,Route[0])<90||ZSArena::IsWalkableLine(Pos,Route[1]))) Route.RemoveAt(0);
   if(Route.Num()){
    FVector Dir=(Route[0]-Pos).GetSafeNormal2D();
    Face(Pos+Dir*100);
    Walk(Dir*HuntSpeed,Dt);
   }
  }
 }

 // Fire if the player is in sight.
 Attack-=Dt;
 if(Sees&&Attack<=0){
  Attack=FMath::FRandRange(.95f,1.8f);
  FVector Origin=GetActorLocation()+FVector(0,0,60);
  ZSAudio::EnemyShot(this,Origin);
  Player->ReceiveHit(ShotDamage);
  DrawDebugLine(W,Origin,Eye-FVector(0,0,25),FColor::Red,false,.12f,0,2);
 }
}
