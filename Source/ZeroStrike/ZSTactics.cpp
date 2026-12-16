#include "ZSTactics.h"
#include "ZSVfx.h"
#include "ZSAudio.h"
#include "ZSSentinel.h"
#include "ZSMode.h"
#include "ZSRunner.h"
#include "ZSArena.h"
#include "ZSLights.h"
#include "ZSSplit.h"
#include "ZSEcho.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"
#include "CoreGlobals.h"

static TAutoConsoleVariable<int32> CVarAdvanced(TEXT("zs.ai.Advanced"),1,TEXT("1: sentinels use the advanced AI (navigation, squad, utility decisions). 0: basic sentinels."));
static TAutoConsoleVariable<float> CVarSkill(TEXT("zs.ai.Skill"),.5f,TEXT("Sentinel skill 0..1: reaction time and accuracy."));
static TAutoConsoleVariable<int32> CVarDebug(TEXT("zs.ai.Debug"),0,TEXT("1: draw sentinel paths, states and sight lines."));

namespace {
constexpr float CellSize=50;          // cm
constexpr float BodyInflate=35;       // cm added round each cell when testing for walls
constexpr float EyeOffset=60;         // above the actor centre, as in the basic sentinel
constexpr float ViewRange=3000;       // cm
constexpr float ViewHalfAngle=65;     // degrees
constexpr float CloseSense=350;       // cm: noticed even from behind
constexpr float GunshotRange=3500;    // cm
constexpr float FootstepRange=1300;   // cm, sprinting only
// Footsteps: the player is heard above AZSRunner::LoudSpeed (running; Shift-walking and crouching are silent).
constexpr float ThinkInterval=.2f;    // seconds
constexpr float WalkSpeed=175, PushSpeed=230, RunSpeed=330, StrafeSpeed=210;

FVector To3(const FZSNavPoint& P,double Z){return FVector(P.X,P.Y,Z);}
FZSNavPoint To2(const FVector& V){return FZSNavPoint((float)V.X,(float)V.Y);}
}

// ---------------------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------------------

bool UZSTactics::Drive(AZSSentinel* Bot,float Dt){
 if(!Bot||CVarAdvanced.GetValueOnGameThread()==0) return false;
 UWorld* W=Bot->GetWorld();
 auto* Mode=W?W->GetAuthGameMode<AZSMode>():nullptr;
 auto* Self=W?W->GetSubsystem<UZSTactics>():nullptr;
 if(!Mode||!Self) return false;
 Self->Setup(Mode);
 if(Bot->Index<0) return false;
 if((int32)Self->Bots.size()<=Bot->Index) Self->Bots.resize(Bot->Index+1);
 FZSBotRun& B=Self->Bots[Bot->Index];

 // A jump in position means AZSMode reset the round and put the bot back on its spot.
 FVector Loc=Bot->GetActorLocation();
 // A body swap moved it: not a new round. It holds from where it arrived.
 if(UZSSplit* S=UZSSplit::Of(Bot)) if(S->bJustWarped){
  S->bJustWarped=false;
  if(B.bReady){
   B.LastLocation=Loc; B.Path.clear(); B.RepathIn=0; B.bAtGoal=false; B.bHasPatrol=false;
   B.Post=To2(Loc); B.StuckFor=0; B.LastLife=Bot->Life;
  }
 }
 if(!B.bReady||FVector::Dist2D(Loc,B.LastLocation)>300) Self->ResetBot(Bot,B,Mode);
 B.Speed=0;

 if(Mode->CanSentinelsAct()&&Mode->Player&&!Bot->IsDown()){
  Self->FrameUpdate(Mode);
  Self->Run(Bot,B,Mode,Dt);
 }
 B.LastLife=Bot->Life;
 B.LastLocation=Bot->GetActorLocation();
 return true;
}

// Once per frame, whichever bot ticks first: round changes and what the squad hears.
void UZSTactics::FrameUpdate(AZSMode* Mode){
 if(LastFrame==GFrameCounter) return;
 LastFrame=GFrameCounter;
 if(Mode->Clock>LastClock+.5f||Mode->Attempts<LastAttempts){Squad=FZSIntel{};LastAttempts=Mode->Attempts;}
 LastClock=Mode->Clock;

 // The nearest standing bot defuses a planted bomb (bots defending) or picks up a dropped one
 // (bots attacking).
 DefuserIndex=PickupIndex=-1;
 const bool bDefuse=Mode->Bomb.IsPlanted()&&Mode->PlayerAttacks();
 const bool bPickup=Mode->Bomb.State==EZSBomb::Dropped&&!Mode->PlayerAttacks();
 if(bDefuse||bPickup){
  float Best=1e30f; int32 Who=-1;
  for(TObjectPtr<AZSSentinel> Other:Mode->Sentinels){
   if(!Other||Other->IsDown()) continue;
   const float D=(float)FVector::Dist2D(Other->GetActorLocation(),Mode->BombLocation());
   if(D<Best){Best=D; Who=Other->Index;}
  }
  (bDefuse?DefuserIndex:PickupIndex)=Who;
 }

 AZSRunner* P=Mode->Player;
 FVector PL=P->GetActorLocation();
 double Now=GetWorld()->GetTimeSeconds();
 float Loud=0;
 if(Mode->Attempts>LastAttempts) Loud=GunshotRange;                      // the player fired
 else if(P->GetVelocity().Size2D()>AZSRunner::LoudSpeed) Loud=FootstepRange;  // the player is running
 LastAttempts=Mode->Attempts;
 if(Loud<=0) return;
 for(TObjectPtr<AZSSentinel> Other:Mode->Sentinels){
  if(!Other||Other->IsDown()||Other->Index<0||Other->Index>=(int32)Bots.size()) continue;
  float D=(float)FVector::Dist2D(Other->GetActorLocation(),PL);
  if(D>Loud) continue;
  // Far sounds are only roughly placed.
  float Blur=FMath::Clamp((D-800)/Loud,0.f,1.f)*350;
  FZSIntel& I=Bots[Other->Index].Intel;
  I.bValid=true; I.Time=Now; I.Pos=To2(PL)+FZSNavPoint(FMath::FRandRange(-Blur,Blur),FMath::FRandRange(-Blur,Blur));
 }
}

// ---------------------------------------------------------------------------------------
// Setup: navigation grid, sites, per-round reset
// ---------------------------------------------------------------------------------------

void UZSTactics::Setup(AZSMode* Mode){
 if(!bGridReady) BuildGrid(Mode);
}

void UZSTactics::BuildGrid(AZSMode* Mode){
 UWorld* W=GetWorld();
 // The map's extent is the floor slab ZSArena builds (tagged "Floor").
 FBox Bounds(FVector(-6000,-6000,0),FVector(6000,6000,0));
 for(TActorIterator<AStaticMeshActor> It(W);It;++It)
  if(It->ActorHasTag(TEXT("Floor"))){Bounds=It->GetComponentsBoundingBox();break;}
 Nav.Init((float)Bounds.Min.X,(float)Bounds.Min.Y,(float)Bounds.Max.X,(float)Bounds.Max.Y,CellSize);

 FCollisionQueryParams Q(SCENE_QUERY_STAT(ZSNavGrid),false);
 for(TObjectPtr<AZSSentinel> S:Mode->Sentinels) if(S) Q.AddIgnoredActor(S);
 if(Mode->Player) Q.AddIgnoredActor(Mode->Player);
 FCollisionObjectQueryParams Obj;
 Obj.AddObjectTypesToQuery(ECC_WorldStatic);
 Obj.AddObjectTypesToQuery(ECC_WorldDynamic);
 // Body: 40 cm to 170 cm above the floor, so a 1 m crate blocks walking.
 FCollisionShape Body=FCollisionShape::MakeBox(FVector(CellSize/2+BodyInflate,CellSize/2+BodyInflate,65));
 // Eyes: 150 to 160 cm. Walls and tall (1.6 m) cover block sight; waist-high crates don't.
 FCollisionShape Eye=FCollisionShape::MakeBox(FVector(CellSize/2,CellSize/2,5));
 for(int32 I=0;I<Nav.W*Nav.H;I++){
  FZSNavPoint C=Nav.Centre(I);
  Nav.Blocked[I]=W->OverlapAnyTestByObjectType(To3(C,105),FQuat::Identity,Obj,Body,Q);
  Nav.Opaque[I]=W->OverlapAnyTestByObjectType(To3(C,155),FQuat::Identity,Obj,Eye,Q);
 }
 Nav.Finish();
 bGridReady=true;

 // Sites: tagged markers if the level has them (the drill's ZS.SiteA / ZS.SiteB convention).
 for(TActorIterator<AActor> It(W);It;++It){
  if(It->ActorHasTag(TEXT("ZS.SiteA"))){Sites[0]=To2(It->GetActorLocation());bSitesReady=true;}
  if(It->ActorHasTag(TEXT("ZS.SiteB"))){Sites[1]=To2(It->GetActorLocation());bSitesReady=true;}
 }
 UE_LOG(LogTemp,Log,TEXT("ZSTactics: nav grid %dx%d, %d walkable cells"),Nav.W,Nav.H,(int32)std::count(Nav.Blocked.begin(),Nav.Blocked.end(),0));
}

void UZSTactics::ResetBot(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode){
 int32 Index=Bot->Index;
 // Roles: the two defender-spawn bots rotate and lurk, the rest anchor their sites.
 EZSBotRole Role=Index==0?EZSBotRole::Rotator:(Index==1?EZSBotRole::Lurker:EZSBotRole::Anchor);
 float Skill=FMath::Clamp(CVarSkill.GetValueOnGameThread(),0.f,1.f);
 B=FZSBotRun{};
 B.Mind.Tune.Skill=Skill;
 B.Mind.Reset(Role,0x9E3779B9u*(Index+1)+(uint32)FMath::Rand());
 B.bReady=true;
 B.Post=To2(Bot->GetActorLocation());
 // A start spot hard against cover can fall in a blocked cell; hold from the nearest open one.
 if(!Nav.Walkable(B.Post)){int32 C=Nav.NearestWalkable(B.Post,400); if(C>=0) B.Post=Nav.Centre(C);}
 B.ThinkIn=Index*ThinkInterval/5;  // spread the thinking over frames
 B.LastLife=Bot->Life;

 // Without site markers, the anchors' start spots stand in for the sites.
 if(!bSitesReady&&Mode->Sentinels.Num()>=5){
  FVector A=(Mode->Sentinels[2]->GetActorLocation()+Mode->Sentinels[3]->GetActorLocation())/2;
  Sites[0]=To2(A); Sites[1]=To2(Mode->Sentinels[4]->GetActorLocation());
 }

 // Watch the way attackers arrive: follow the path toward the player's spawn for 8 m.
 std::vector<FZSNavPoint> Route;
 if(Nav.FindPath(B.Post,To2(ZSArena::PlayerStart),Route)){
  FZSNavPoint Prev=B.Post; float Walked=0; FZSNavPoint Look=Route.back();
  for(const FZSNavPoint& P:Route){
   float Seg=FZSNavPoint::Dist(Prev,P);
   if(Walked+Seg>=800){Look=Prev+(P-Prev)*((800-Walked)/FMath::Max(Seg,1.f));break;}
   Walked+=Seg; Prev=P;
  }
  FVector Dir=To3(Look-B.Post,0).GetSafeNormal2D();
  if(!Dir.IsNearlyZero()) B.WatchDir=Dir;
 }
}

// ---------------------------------------------------------------------------------------
// The per-frame brain
// ---------------------------------------------------------------------------------------

FZSIntel UZSTactics::Known(const FZSBotRun& B) const {
 return B.Intel.Time>=Squad.Time?B.Intel:Squad;
}

FZSNavPoint UZSTactics::SiteNear(const FZSNavPoint& P) const {
 return FZSNavPoint::Dist(P,Sites[0])<=FZSNavPoint::Dist(P,Sites[1])?Sites[0]:Sites[1];
}

// Bots attacking (second half). Sets where the squad heads, and drives the bomb carrier and the
// bot fetching a dropped bomb directly. Returns true when it moved this bot itself this frame;
// otherwise the normal decisions run, and their Hold state walks to B.Post.
bool UZSTactics::RunAttack(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,bool Sees,float Dt){
 const FZSBomb& Bm=Mode->Bomb;
 const FZSNavPoint Me=To2(Bot->GetActorLocation());
 const FZSNavPoint Target=Sites[FMath::Clamp(Mode->BotSite,0,1)];
 // Escorts gather round the target site (or round the bomb once it's down), spread out a little.
 const FZSNavPoint Centre=Bm.IsPlanted()||Bm.State==EZSBomb::Dropped?To2(Mode->BombLocation()):Target;
 const float Ang=Bot->Index*1.2566f;  // 72 degrees apart
 FZSNavPoint Spot=Centre+FZSNavPoint(FMath::Cos(Ang)*350,FMath::Sin(Ang)*350);
 if(!Nav.Walkable(Spot)){int32 C=Nav.NearestWalkable(Spot,400); Spot=C>=0?Nav.Centre(C):Centre;}
 if(FZSNavPoint::Dist(B.Post,Spot)>200) B.Post=Spot;
 if(Sees) return false;  // fight first

 auto Go=[&](const FZSNavPoint& Goal)->bool{
  if(!MoveTo(Bot,B,Goal,RunSpeed,Dt)) return false;
  if(B.PathStep<(int32)B.Path.size()) Face(Bot,To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D(),Dt,360);
  return true;
 };
 // Carrier: run to the site, then hold still on it to plant.
 if(Bm.State==EZSBomb::Carried&&Bm.Carrier==Bot->Index){
  const FVector P=Bot->GetActorLocation();
  const bool bOnSite=FZSBomb::SiteAt(P.X,P.Y)>=0;
  if(bOnSite&&(FZSNavPoint::Dist(Me,Target)<400||!Go(Target))) Mode->NoteBotPlanting(Bot);
  else if(!bOnSite) Go(Target);
  return true;
 }
 // Fetch a dropped bomb.
 if(Bm.State==EZSBomb::Dropped&&Bot->Index==PickupIndex){
  const FZSNavPoint At=To2(Mode->BombLocation());
  if(!Go(At)) Step(Bot,B,To3(At-Me,0).GetSafeNormal2D()*WalkSpeed,Dt);
  return true;
 }
 return false;
}

void UZSTactics::Run(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,float Dt){
 UWorld* W=GetWorld();
 double Now=W->GetTimeSeconds();
 AZSRunner* Player=Mode->Player;
 FVector Pos=Bot->GetActorLocation(), PL=Player->GetActorLocation();
 FZSNavPoint Me=To2(Pos), Them=To2(PL);
 float Dist=(float)FVector::Dist2D(Pos,PL);

 // Hit: the bot knows roughly where the shot came from, and flinches.
 B.bHurt=Bot->Life<B.LastLife;
 if(B.bHurt){B.Intel.bValid=true;B.Intel.Time=Now;B.Intel.Pos=Them;}

 bool Sees=Player->HP>0&&CanSee(Bot,B,Player->EyeLocation(),Player);  // a downed player (bomb still ticking) is ignored
 // Can't see the player: the player's second body standing somewhere is a target too.
 AZSEcho* Target=nullptr;
 if(!Sees&&Player->HP>0) if(AZSEcho* E=UZSSplit::EchoOf(Player)) if(CanSee(Bot,B,E->EyeLocation(),E)){
  Target=E; Sees=true;
  PL=E->GetActorLocation(); Them=To2(PL); Dist=(float)FVector::Dist2D(Pos,PL);
 }
 B.Mind.Tick(Dt,Sees);
 RunSplit(Bot,B,Mode,Sees,Target);
 if(Sees){
  B.Intel.bValid=true; B.Intel.Time=Now; B.Intel.Pos=Them;
  if(B.Mind.Visible>.5f){Squad=B.Intel;}  // callout after half a second of contact
 }

 // Bomb planted: everyone knows where it is and converges on it (a retake). The defuser goes
 // straight to it and works on it, but fights back whenever it can see the player.
 if(!Mode->PlayerAttacks()){
  if(RunAttack(Bot,B,Mode,Sees,Dt)) return;
 }else if(Mode->Bomb.IsPlanted()){
  const FZSNavPoint BombAt=To2(Mode->BombLocation());
  if(!Sees&&(!B.Intel.bValid||Now-B.Intel.Time>4)){B.Intel.bValid=true; B.Intel.Time=Now; B.Intel.Pos=BombAt;}
  if(Bot->Index==DefuserIndex&&!Sees&&Mode->Bomb.DefuseInTime()){
   if(FZSNavPoint::Dist(Me,BombAt)>FZSBomb::DefuseReach*.6f&&MoveTo(Bot,B,BombAt,RunSpeed,Dt)){
    if(B.PathStep<(int32)B.Path.size()) Face(Bot,To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D(),Dt,360);
   }else{
    Mode->NoteDefusing(Bot);  // counts only within FZSBomb::DefuseReach
    const FVector ToBomb=To3(BombAt-Me,0).GetSafeNormal2D();
    if(!ToBomb.IsNearlyZero()) Face(Bot,ToBomb,Dt,300);
   }
   if(CVarDebug.GetValueOnGameThread()) DrawDebug(Bot,B);
   return;
  }
 }

 // Decide.
 B.ThinkIn-=Dt;
 bool Hurt=B.bHurt;
 if(B.ThinkIn<=0||Hurt||(Sees&&B.Mind.State!=EZSBotState::Engage&&B.Mind.State!=EZSBotState::Retreat)){
  B.ThinkIn=ThinkInterval;
  FZSIntel K=Known(B);
  FZSSenses S;
  S.SeesPlayer=Sees; S.PlayerDist=Dist; S.Hurt=Hurt; S.Health=Bot->Life;
  S.HasIntel=K.bValid; S.IntelAge=K.bValid?(float)(Now-K.Time):999.f;
  S.IntelDist=K.bValid?FZSNavPoint::Dist(Me,K.Pos):0;
  S.IntelFromPost=K.bValid?FZSNavPoint::Dist(B.Post,K.Pos):0;
  S.IntelNearSite=K.bValid&&FZSNavPoint::Dist(K.Pos,SiteNear(K.Pos))<1800;
  S.ArrivedAtIntel=K.bValid&&B.ArrivedIntelTime>=K.Time;
  S.AtPost=FZSNavPoint::Dist(Me,B.Post)<150;
  // Cover is only worth looking for when it might be needed.
  B.CoverCheckIn-=ThinkInterval;
  if(Bot->Life<B.Mind.Tune.RetreatHealth&&B.CoverCheckIn<=0){
   B.CoverCheckIn=1;
   int32 C=Nav.FindCover(Me,K.bValid?K.Pos:Them,1600);
   B.bHasCover=C>=0; if(B.bHasCover) B.Cover=Nav.Centre(C);
  }
  S.CoverAvailable=B.bHasCover;
  if(B.Mind.Think(S)){B.Path.clear();B.RepathIn=0;B.bAtGoal=false;B.bHasPatrol=false;}
 }

 // Act.
 FZSIntel K=Known(B);
 FVector LookDir=B.WatchDir;
 switch(B.Mind.State){
 case EZSBotState::Engage:{
  FVector ToP=(PL-Pos).GetSafeNormal2D(), Side(-ToP.Y,ToP.X,0);
  LookDir=ToP;
  if(Dist>AZSSentinel::StopDistance){
   MoveTo(Bot,B,Them,PushSpeed,Dt);
  }else{
   // ADAD strafe, but stand still for the moment of each shot.
   B.StrafeFor-=Dt;
   if(B.StrafeFor<=0){B.StrafeDir=B.Mind.Rand()<.5f?-1:1;B.StrafeFor=.35f+.55f*B.Mind.Rand();}
   if(!Nav.CanWalkStraight(Me,Me+To2(Side*B.StrafeDir*120))) B.StrafeDir*=-1;
   bool Settling=B.Mind.FireWait<.2f&&B.Mind.ReactLeft<.2f;
   if(!Settling) Step(Bot,B,Side*B.StrafeDir*StrafeSpeed,Dt);
  }
  Fire(Bot,B,Mode,Target);
  break;}
 case EZSBotState::Retreat:
  if(B.bHasCover&&MoveTo(Bot,B,B.Cover,RunSpeed,Dt)) LookDir=To3(B.Cover-Me,0).GetSafeNormal2D();
  else LookDir=(PL-Pos).GetSafeNormal2D();
  if(B.bHasCover&&FZSNavPoint::Dist(Me,B.Cover)<120) B.Post=B.Cover;  // hold from cover
  if(Sees) Fire(Bot,B,Mode,Target);
  break;
 case EZSBotState::Investigate:
 case EZSBotState::Flank:{
  if(!K.bValid) break;
  const std::vector<float>* Extra=nullptr;
  if(B.Mind.State==EZSBotState::Flank){
   if(Now-FlankFieldTime>3||FZSNavPoint::Dist(FlankFieldAt,K.Pos)>300){
    Nav.ExposureField(K.Pos,2800,6,FlankField);
    FlankFieldAt=K.Pos; FlankFieldTime=Now;
   }
   Extra=&FlankField;
  }
  bool Moving=MoveTo(Bot,B,K.Pos,B.Mind.State==EZSBotState::Flank?PushSpeed+30:PushSpeed,Dt,Extra);
  if(!Moving&&B.ArrivedIntelTime<K.Time){B.ArrivedIntelTime=K.Time;B.Mind.BeginSearch();}
  if(B.Mind.SearchLeft>0){
   // Look around: sweep left and right.
   float Yaw=FMath::Sin((float)Now*1.7f+Bot->Index)*80;
   LookDir=To3(K.Pos-Me,0).GetSafeNormal2D().RotateAngleAxis(Yaw,FVector::UpVector);
   if(LookDir.IsNearlyZero()) LookDir=Bot->GetActorForwardVector()*-1;
  }else if(Moving&&B.PathStep<(int32)B.Path.size()) LookDir=To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D();
  break;}
 case EZSBotState::Rotate:{
  FZSNavPoint Site=SiteNear(K.bValid?K.Pos:B.Post);
  if(MoveTo(Bot,B,Site,RunSpeed,Dt)) LookDir=To3(Site-Me,0).GetSafeNormal2D();
  else{B.Post=Site; LookDir=To3((K.bValid?K.Pos:Them)-Me,0).GetSafeNormal2D();}
  break;}
 case EZSBotState::Patrol:{
  if(!B.bHasPatrol){
   // Pick a site or a random open spot within 25 m of the bot.
   float R=B.Mind.Rand();
   FZSNavPoint Goal=R<.35f?Sites[0]:(R<.7f?Sites[1]:Me+FZSNavPoint(FMath::FRandRange(-2500.f,2500.f),FMath::FRandRange(-2500.f,2500.f)));
   int32 C=Nav.NearestWalkable(Goal,600);
   if(C>=0){B.PatrolGoal=Nav.Centre(C);B.bHasPatrol=true;}
  }
  if(B.bHasPatrol&&!MoveTo(Bot,B,B.PatrolGoal,WalkSpeed,Dt)) B.bHasPatrol=false;
  if(B.PathStep<(int32)B.Path.size()) LookDir=To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D();
  break;}
 case EZSBotState::Hold:
 default:
  if(MoveTo(Bot,B,B.Post,WalkSpeed,Dt)&&B.PathStep<(int32)B.Path.size()) LookDir=To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D();
  else{
   // Watch the approach (or the last callout), with a slow scan either side.
   FVector Base=K.bValid&&Now-K.Time<B.Mind.Tune.IntelMemory?To3(K.Pos-Me,0).GetSafeNormal2D():B.WatchDir;
   if(Base.IsNearlyZero()) Base=B.WatchDir;
   LookDir=Base.RotateAngleAxis(FMath::Sin((float)Now*.6f+Bot->Index*1.3f)*25,FVector::UpVector);
  }
  if(Sees) Fire(Bot,B,Mode,Target);
  break;
 }
 Face(Bot,LookDir,Dt,B.Mind.State==EZSBotState::Engage?540:300);
 if(CVarDebug.GetValueOnGameThread()) DrawDebug(Bot,B);
}

// ---------------------------------------------------------------------------------------
// Body swap (ZSSplit.h)
// ---------------------------------------------------------------------------------------

// Where a bot puts its second body this round. Defending: on the other site from its post, so
// the squad can collapse onto either site. Attacking: part way along the route to the target
// site, a forward point to rotate through.
bool UZSTactics::EchoSpot(AZSSentinel* Bot,const FZSBotRun& B,AZSMode* Mode,FVector& Feet,float& Yaw) const {
 UZSSplit* S=UZSSplit::Of(Bot);
 if(!S) return false;
 FZSNavPoint Goal;
 if(Mode->PlayerAttacks()){
  const FZSNavPoint Far=FZSNavPoint::Dist(B.Post,Sites[0])>FZSNavPoint::Dist(B.Post,Sites[1])?Sites[0]:Sites[1];
  // Spread the bodies round the site so they don't stack.
  const float Angle=Bot->Index*72.f+FMath::FRandRange(-20.f,20.f), R=FMath::FRandRange(250.f,650.f);
  const FVector Off=FRotator(0,Angle,0).RotateVector(FVector(R,0,0));
  Goal=Far+FZSNavPoint((float)Off.X,(float)Off.Y);
 }else{
  const FZSNavPoint Site=Sites[FMath::Clamp(Mode->BotSite,0,1)];
  std::vector<FZSNavPoint> Route;
  Goal=B.Post+(Site-B.Post)*.45f;
  if(Nav.FindPath(B.Post,Site,Route)&&Route.size()>2) Goal=Route[Route.size()*45/100];
 }
 const int32 Cell=Nav.NearestWalkable(Goal,600);
 if(Cell<0) return false;
 const FZSNavPoint At=Nav.Centre(Cell);
 // Stand it on the floor there.
 const float Z=(float)S->OwnerFeet().Z;
 FCollisionQueryParams Q(SCENE_QUERY_STAT(ZSEchoSpot),false,Bot);
 if(Mode->Player) Q.AddIgnoredActor(Mode->Player);
 for(TObjectPtr<AZSSentinel> O:Mode->Sentinels) if(O) Q.AddIgnoredActor(O);
 FHitResult H;
 if(!GetWorld()->LineTraceSingleByChannel(H,To3(At,Z+150),To3(At,Z-400),ECC_Visibility,Q)) return false;
 Feet=H.ImpactPoint+FVector(0,0,1);
 // Face the way attackers come in (toward the player's spawn when defending, the site when attacking).
 const FVector Toward=Mode->PlayerAttacks()?ZSArena::PlayerStart:To3(Sites[FMath::Clamp(Mode->BotSite,0,1)],Feet.Z);
 Yaw=(float)(Toward-Feet).GetSafeNormal2D().Rotation().Yaw;
 return true;
}

void UZSTactics::RunSplit(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,bool Sees,AZSEcho* Target){
 UZSSplit* S=UZSSplit::Of(Bot);
 if(!S||!S->Enabled()) return;
 FZSSplitRules& R=S->Rules;
 // First live moment of the round: place body 2 (once; a lost body stays lost).
 if(R.Echo==EZSEcho::Ready){
  FVector Feet; float Yaw=0;
  if(EchoSpot(Bot,B,Mode,Feet,Yaw)) S->Place(Feet,Yaw);
  return;
 }
 if(!R.CanSwap()||!S->Echo||!S->Echo->IsUp()||S->SinceBotSwap<8) return;
 // Never while carrying the bomb or defusing it.
 if(Mode->Bomb.State==EZSBomb::Carried&&Mode->Bomb.Carrier==Bot->Index) return;
 if(Bot->Index==DefuserIndex) return;
 const FZSNavPoint Me=To2(Bot->GetActorLocation()), There=To2(S->Echo->Feet());
 auto Closer=[&](const FZSNavPoint& G,float By){return FZSNavPoint::Dist(There,G)+By<FZSNavPoint::Dist(Me,G);};
 bool bGo=false;
 // Escape: badly hurt, and body 2 is healthier and away from the fight.
 const int32 EchoHP=R.EchoHP;
 if(Bot->Life<B.Mind.Tune.RetreatHealth&&EchoHP>Bot->Life+30&&B.Mind.SinceHurt<2.f) bGo=true;
 else if(!Sees){
  if(Mode->Bomb.IsPlanted()) bGo=Closer(To2(Mode->BombLocation()),1200);        // retake / guard the plant
  else if(!Mode->PlayerAttacks()) bGo=Closer(Sites[FMath::Clamp(Mode->BotSite,0,1)],1500);  // push the site
  if(!bGo){
   // Rotate to a fresh callout.
   const FZSIntel K=Known(B);
   const double Now=GetWorld()->GetTimeSeconds();
   if(K.bValid&&Now-K.Time<6) bGo=Closer(K.Pos,1500);
  }
 }
 if(bGo&&S->StartSwap()) S->SinceBotSwap=0;
}

// ---------------------------------------------------------------------------------------
// Perception and shooting
// ---------------------------------------------------------------------------------------

bool UZSTactics::CanSee(AZSSentinel* Bot,const FZSBotRun& B,const FVector& Target,const AActor* Ignore) const {
 FVector Eye=Bot->GetActorLocation()+FVector(0,0,EyeOffset);
 float D=(float)FVector::Dist2D(Eye,Target);
 if(D>ViewRange) return false;
 // A player standing in a blacked-out circuit is only visible up close (ZSLights).
 if(D>AZSSentinel::DarkSight&&AZSLightRig::IsDarkAt(GetWorld(),Target)) return false;
 // The visor is on the -X face, so the bot faces -X.
 FVector Facing=-Bot->GetActorForwardVector();
 FVector To=(Target-Eye).GetSafeNormal2D();
 bool InCone=FVector::DotProduct(Facing.GetSafeNormal2D(),To)>=FMath::Cos(FMath::DegreesToRadians(ViewHalfAngle));
 bool Tracking=B.Mind.Visible>0;  // already locked on: keep tracking as it turns
 if(!InCone&&!Tracking&&D>CloseSense) return false;
 FCollisionQueryParams Q(SCENE_QUERY_STAT(ZSSight),false,Bot);
 Q.AddIgnoredActor(Ignore);
 // Flashed bots see nothing; smoke clouds block sight (ZSVfx.h, ZSGrenade.h).
 if(AZSVfx::IsBlind(Bot)||AZSVfx::BlocksSight(Bot,Eye,Target)) return false;
 return !GetWorld()->LineTraceTestByChannel(Eye,Target,ECC_Visibility,Q);
}

void UZSTactics::Fire(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,AZSEcho* AtEcho){
 if(!B.Mind.TryFire()) return;
 AZSRunner* P=Mode->Player;
 UWorld* W=GetWorld();
 if(AtEcho&&!AtEcho->IsUp()) return;
 FVector Origin=Bot->GetActorLocation()+FVector(0,0,EyeOffset), Eye=AtEcho?AtEcho->EyeLocation():P->EyeLocation();
 FCollisionQueryParams Q(SCENE_QUERY_STAT(ZSShot),false,Bot);
 if(AtEcho) Q.AddIgnoredActor(AtEcho); else Q.AddIgnoredActor(P);
 if(W->LineTraceTestByChannel(Origin,Eye,ECC_Visibility,Q)) return;  // lost the line
 if(AZSVfx::IsBlind(Bot)||AZSVfx::BlocksSight(Bot,Origin,Eye)) return;  // flashed, or smoke in the way
 ZSAudio::EnemyShot(Bot,Origin);
 Bot->OnFired();
 float Chance=FZSBotMind::HitChance((float)FVector::Dist(Origin,Eye),AtEcho?0.f:(float)P->GetVelocity().Size2D(),B.Speed,B.Mind.Visible,B.Mind.Tune.Skill,B.Mind.SinceHurt<.35f);
 if(B.Mind.RollHit(Chance)){
  if(AtEcho) AtEcho->TakeShot(AZSSentinel::ShotDamage,Eye-FVector(0,0,40));
  else P->ReceiveHit(AZSSentinel::ShotDamage);
  if(AZSVfx* Fx=AZSVfx::Get(Bot)) Fx->EnemyShot(Bot,-Bot->GetActorForwardVector(),Eye-FVector(0,0,25),true);
 }else{
  // A near miss the player can see go past and hit the wall behind.
  FVector Off=FVector(FMath::FRandRange(-1.f,1.f),FMath::FRandRange(-1.f,1.f),FMath::FRandRange(-.5f,.5f)).GetSafeNormal()*FMath::FRandRange(45.f,110.f);
  if(AZSVfx* Fx=AZSVfx::Get(Bot)) Fx->EnemyShot(Bot,-Bot->GetActorForwardVector(),Eye+Off,false);
 }
}

// ---------------------------------------------------------------------------------------
// Movement
// ---------------------------------------------------------------------------------------

// Follows a path to Goal. Returns true while still moving, false once there (or unreachable).
bool UZSTactics::MoveTo(AZSSentinel* Bot,FZSBotRun& B,const FZSNavPoint& Goal,float Speed,float Dt,const std::vector<float>* Extra){
 FZSNavPoint Me=To2(Bot->GetActorLocation());
 if(FZSNavPoint::Dist(Me,Goal)<90){B.Path.clear();B.PathGoal=Goal;B.bAtGoal=true;return false;}
 B.RepathIn-=Dt;
 bool GoalMoved=FZSNavPoint::Dist(B.PathGoal,Goal)>150;
 if(B.bAtGoal&&!GoalMoved) return false;  // arrived, or unreachable, and the goal hasn't moved
 if(B.Path.empty()||GoalMoved||B.RepathIn<=0||B.StuckFor>.8f){
  B.PathGoal=Goal; B.PathStep=0; B.StuckFor=0; B.RepathIn=2.f; B.bAtGoal=false;
  if(!Nav.FindPath(Me,Goal,B.Path,Extra)||B.Path.empty()){B.Path.clear();B.bAtGoal=true;return false;}
 }
 while(B.PathStep<(int32)B.Path.size()&&FZSNavPoint::Dist(Me,B.Path[B.PathStep])<60) B.PathStep++;
 if(B.PathStep>=(int32)B.Path.size()){B.Path.clear();B.bAtGoal=true;return false;}
 FVector Dir=To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D();
 FVector Before=Bot->GetActorLocation();
 Step(Bot,B,Dir*Speed,Dt);
 float Moved=(float)FVector::Dist2D(Before,Bot->GetActorLocation());
 B.StuckFor=Moved<Speed*Dt*.15f?B.StuckFor+Dt:0;
 return true;
}

void UZSTactics::Step(AZSSentinel* Bot,FZSBotRun& B,const FVector& Move,float Dt){
 FVector Before=Bot->GetActorLocation();
 FHitResult Block;
 Bot->AddActorWorldOffset(Move*Dt,true,&Block);
 if(Block.bBlockingHit) Bot->AddActorWorldOffset(FVector::VectorPlaneProject(Move,Block.Normal)*Dt*(1-Block.Time),true);
 B.Speed=Dt>0?(float)FVector::Dist2D(Before,Bot->GetActorLocation())/Dt:0.f;
}

void UZSTactics::Face(AZSSentinel* Bot,const FVector& Dir,float Dt,float DegPerSec){
 if(Dir.IsNearlyZero()) return;
 float Want=(float)Dir.Rotation().Yaw+180;  // visor on -X
 float Now=(float)Bot->GetActorRotation().Yaw;
 float Delta=FMath::FindDeltaAngleDegrees(Now,Want);
 float Turn=FMath::Clamp(Delta,-DegPerSec*Dt,DegPerSec*Dt);
 Bot->SetActorRotation(FRotator(0,Now+Turn,0));
}

void UZSTactics::DrawDebug(AZSSentinel* Bot,const FZSBotRun& B) const {
 UWorld* W=GetWorld();
 FVector Pos=Bot->GetActorLocation();
 DrawDebugString(W,Pos+FVector(0,0,120),FString::Printf(TEXT("%s %d"),ANSI_TO_TCHAR(ZSBotStateName(B.Mind.State)),Bot->Life),nullptr,FColor::White,0,true);
 FVector Prev=Pos;
 for(size_t I=B.PathStep;I<B.Path.size();I++){
  FVector P=To3(B.Path[I],20);
  DrawDebugLine(W,Prev,P,FColor::Cyan,false,0,0,3);
  Prev=P;
 }
 DrawDebugLine(W,Pos+FVector(0,0,EyeOffset),Pos+FVector(0,0,EyeOffset)-Bot->GetActorForwardVector()*300,FColor::Yellow,false,0,0,1);
}
