#include "ZSSentinel.h"
#include "ZSMode.h"
#include "ZSRunner.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"

AZSSentinel::AZSSentinel(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer){
 PrimaryActorTick.bCanEverTick=true;
}

void AZSSentinel::ResetForRound(){
 Life=100; Attack=1+Index*.3f;
 // 1 cm above the floor so the sliding sweep doesn't snag on it.
 SetActorLocation(FVector(1400+600*(Index%2),-1600+800*Index,86));
 GetRootComponent()->SetVisibility(true,true);
 SetActorEnableCollision(true);
}

bool AZSSentinel::TakeShot(int32 Damage,const FVector& ImpactPoint,bool bPractice){
 if(IsDown()) return false;
 Life-=Damage*(ImpactPoint.Z>HeadHeight?2:1);
 if(bPractice) Life=100;  // practice targets never go down
 if(Life>0) return false;
 SetActorEnableCollision(false);
 GetRootComponent()->SetVisibility(false,true);
 return true;
}

void AZSSentinel::Tick(float Dt){
 Super::Tick(Dt);
 UWorld* W=GetWorld();
 auto* Mode=W->GetAuthGameMode<AZSMode>();
 if(!Mode||!Mode->IsRoundLive()||!Mode->Player||IsDown()) return;
 AZSRunner* Player=Mode->Player;
 FVector Eye=Player->EyeLocation();

 // Face the player, close in, and strafe.
 FVector Pos=GetActorLocation(), Delta=Eye-Pos;
 double D=Delta.Size2D();
 FVector Dir=Delta.GetSafeNormal2D();
 SetActorRotation(FRotator(0,Dir.Rotation().Yaw+180,0));
 FVector Side(-Dir.Y,Dir.X,0);
 FVector Move=Dir*(D>StopDistance?175.:0.)+Side*(110.*FMath::Sin(Mode->Clock*1.6+Index));
 FHitResult Block;
 AddActorWorldOffset(Move*Dt,true,&Block);
 if(Block.bBlockingHit) AddActorWorldOffset(FVector::VectorPlaneProject(Move,Block.Normal)*Dt,true);

 // Fire if in range and nothing blocks the line to the player's eyes.
 Attack-=Dt;
 if(D<SightRange&&Attack<=0){
  Attack=FMath::FRandRange(.95f,1.8f);
  FVector Origin=GetActorLocation()+FVector(0,0,60);
  FCollisionQueryParams Q(NAME_None,false,this); Q.AddIgnoredActor(Player);
  if(!W->LineTraceTestByChannel(Origin,Eye,ECC_Visibility,Q)){
   Player->ReceiveHit(ShotDamage);
   DrawDebugLine(W,Origin,Eye-FVector(0,0,25),FColor::Red,false,.12f,0,2);
  }
 }
}
