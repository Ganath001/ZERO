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
#include "ZSNet.h"
#include "ZSNetMatch.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"
#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"
#include "CoreGlobals.h"

static TAutoConsoleVariable<int32> CVarAdvanced(TEXT("zs.ai.Advanced"),1,TEXT("1: sentinels use the advanced AI (navigation, squad, utility decisions). 0: basic sentinels."));
static TAutoConsoleVariable<float> CVarSkill(TEXT("zs.ai.Skill"),.65f,TEXT("Bot skill 0..1 (sentinels and teammates): reaction time, aim settling, recoil control, head aim. Takes effect next round."));
static TAutoConsoleVariable<int32> CVarDamage(TEXT("zs.ai.Damage"),27,TEXT("Damage of one bot bullet to the body (a rifle round). Shields soak it first."));
static TAutoConsoleVariable<float> CVarHeadMul(TEXT("zs.ai.HeadMul"),3.f,TEXT("Bot head shots do this many times zs.ai.Damage."));
static TAutoConsoleVariable<int32> CVarAllies(TEXT("zs.ai.Allies"),4,TEXT("Teammate bots beside you in Competitive (0-4). Takes effect next round."));
static TAutoConsoleVariable<int32> CVarDebug(TEXT("zs.ai.Debug"),0,TEXT("1: draw sentinel paths, states and sight lines."));

namespace {
constexpr float CellSize=50;          // cm
constexpr float BodyInflate=35;       // cm added round each cell when testing for walls
constexpr float EyeOffset=60;         // above the actor centre, as in the basic sentinel
constexpr float ViewRange=6000;       // cm (the map is about 94 x 73 m)
constexpr float ViewHalfAngle=70;     // degrees; outside the middle 30 it reacts a little slower
constexpr float CloseSense=500;       // cm: noticed even from behind
constexpr float GunshotRange=6000;    // cm
constexpr float FootstepRange=2000;   // cm, running only
constexpr float EngageRange=2200;     // cm: beyond this a bot in a fight closes in between bursts
// Footsteps: the player is heard above AZSRunner::LoudSpeed (running; Shift-walking and crouching are silent).
constexpr float ThinkInterval=.2f;    // seconds
// The player runs at 560 and walks at 300 (AZSRunner).
constexpr float WalkSpeed=200, PushSpeed=320, RunSpeed=500, StrafeSpeed=260;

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
 // Send only the nearest free teammate to watch the fallen player's lane.
 if(B.LastLife>0&&Bot->IsDown()&&Mode->CanSentinelsAct()){
  float Best=1450;
  FZSBotRun* Support=nullptr;
  for(AZSSentinel* Mate:(Bot->bAlly?Mode->Allies:Mode->Sentinels)){
   if(!Mate||Mate->IsDown()||Mate->Index<0||Mate->Index>=int32(Self->Bots.size())) continue;
   auto& Other=Self->Bots[Mate->Index];
   const float D=float(FVector::Dist2D(Loc,Mate->GetActorLocation()));
   if(Other.bReady&&!Other.Foe.IsValid()&&Other.ReloadLeft<=0&&D<Best){
    Best=D; Support=&Other;
   }
  }
  if(Support){
   const double At=Bot->GetWorld()->GetTimeSeconds();
   Support->TradeSpot=B.Intel.bValid&&At-B.Intel.Time<1.5?B.Intel.Pos:To2(Loc);
   Support->TradeUntil=At+1.9;
  }
 }
 B.Speed=0;

 // Online (Teams mode) the host runs every bot that plays a slot; guests only show them.
 bool bAct=Mode->CanSentinelsAct()&&Mode->Player;
 if(Mode->IsOnline()){
  const AZSNetMatch* Match=AZSNetMatch::Get(Bot);
  bAct=Bot->bNetActive&&Match&&Match->bTeams&&Match->OverFor<=0&&Match->IsLive();  // Competitive: frozen in the buy phase
 }
 if(bAct&&!Bot->IsDown()){
  Self->FrameUpdate(Mode);
  B.ReloadLeft=FMath::Max(0.f,B.ReloadLeft-Dt);
  if(B.Magazine==0&&B.ReloadLeft<=0) B.Magazine=30;
  Self->Run(Bot,B,Mode,Dt);
  const float Travel=float(FVector::Dist2D(Loc,Bot->GetActorLocation()));
  if(Travel>0&&Travel<100&&Dt>0&&Travel/Dt>130){
   B.StepDistance+=Travel;
   if(B.StepDistance>=155){
    B.StepDistance-=155;
    ZSAudio::BotStep(Bot,Bot->GetActorLocation()-FVector(0,0,76),Travel/Dt);
   }
  }
 }
 B.LastLife=Bot->Life;
 B.LastLocation=Bot->GetActorLocation();
 return true;
}

// Once per frame, whichever bot ticks first: round changes and what the squad hears.
void UZSTactics::FrameUpdate(AZSMode* Mode){
 if(LastFrame==GFrameCounter) return;
 LastFrame=GFrameCounter;
 if(Mode->Clock>LastClock+.5f||Mode->Attempts<LastAttempts){Squad[0]=Squad[1]=FZSIntel{};LastAttempts=Mode->Attempts;}
 LastClock=Mode->Clock;

 // The nearest standing bot defuses a planted bomb (bots defending) or picks up a dropped one
 // (bots attacking). When the sentinels' bomb is down, the nearest teammate goes to defuse it.
 DefuserIndex=PickupIndex=AllyDefuserIndex=-1;
 const bool bDefuse=Mode->Bomb.IsPlanted()&&Mode->PlayerAttacks();
 const bool bPickup=Mode->Bomb.State==EZSBomb::Dropped&&!Mode->PlayerAttacks();
 auto Nearest=[&](const TArray<TObjectPtr<AZSSentinel>>& Team){
  float Best=1e30f; int32 Who=-1;
  for(TObjectPtr<AZSSentinel> Other:Team){
   if(!Other||Other->IsDown()) continue;
   const float D=(float)FVector::Dist2D(Other->GetActorLocation(),Mode->BombLocation());
   if(D<Best){Best=D; Who=Other->Index;}
  }
  return Who;
 };
 if(bDefuse||bPickup) (bDefuse?DefuserIndex:PickupIndex)=Nearest(Mode->Sentinels);
 if(Mode->Bomb.IsPlanted()&&!Mode->PlayerAttacks()) AllyDefuserIndex=Nearest(Mode->Allies);

 if(Mode->IsOnline()){
  // Everyone's running footsteps; gunshots come through HearShot (AZSRunner::ServerFire).
  for(TActorIterator<AZSRunner> It(GetWorld());It;++It)
   if(It->HP>0&&It->GetVelocity().Size2D()>AZSRunner::LoudSpeed)
    Hear(It->Team==0?Mode->Allies:Mode->Sentinels,It->GetActorLocation(),FootstepRange);
  return;
 }
 AZSRunner* P=Mode->Player;
 if(!P) return;
 FVector PL=P->GetActorLocation();
 float Loud=0;
 if(Mode->Attempts>LastAttempts) Loud=GunshotRange;                      // the player fired
 else if(P->GetVelocity().Size2D()>AZSRunner::LoudSpeed) Loud=FootstepRange;  // the player is running
 LastAttempts=Mode->Attempts;
 if(Loud>0) Hear(Mode->Sentinels,PL,Loud);
}

void UZSTactics::HearShot(UWorld* World,const FVector& At,int32 ShooterTeam){
 auto* Self=World?World->GetSubsystem<UZSTactics>():nullptr;
 const AZSMode* Mode=AZSMode::Find(World);
 if(!Self||!Mode) return;
 // Red players are heard by Blue's bots; Blue and free-for-all players by the sentinels.
 Self->Hear(ShooterTeam==0?Mode->Allies:Mode->Sentinels,At,GunshotRange);
}

// Bots of one team within Range of a sound note where it came from (far sounds only roughly).
void UZSTactics::Hear(const TArray<TObjectPtr<AZSSentinel>>& Team,const FVector& At,float Range){
 const double Now=GetWorld()->GetTimeSeconds();
 for(TObjectPtr<AZSSentinel> Other:Team){
  if(!Other||Other->IsDown()||Other->Index<0||Other->Index>=(int32)Bots.size()) continue;
  const float D=(float)FVector::Dist2D(Other->GetActorLocation(),At);
  if(D>Range) continue;
  const float Blur=FMath::Clamp((D-800)/Range,0.f,1.f)*350;
  FZSIntel& I=Bots[Other->Index].Intel;
  if(I.bValid&&Now-I.Time<.5&&FZSNavPoint::Dist(I.Pos,To2(At))<Blur+100) continue;  // already knows
  I.bValid=true; I.Time=Now; I.Pos=To2(At)+FZSNavPoint(FMath::FRandRange(-Blur,Blur),FMath::FRandRange(-Blur,Blur));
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

FZSIntel UZSTactics::Known(const FZSBotRun& B,int32 Team) const {
 const FZSIntel& S=Squad[Team&1];
 return B.Intel.Time>=S.Time?B.Intel:S;
}

FZSNavPoint UZSTactics::SiteNear(const FZSNavPoint& P) const {
 return FZSNavPoint::Dist(P,Sites[0])<=FZSNavPoint::Dist(P,Sites[1])?Sites[0]:Sites[1];
}

FZSNavPoint UZSTactics::OpenNear(const FZSNavPoint& P,const FZSNavPoint& Fallback) const {
 if(Nav.Walkable(P)) return P;
 const int32 C=Nav.NearestWalkable(P,400);
 return C>=0?Nav.Centre(C):Fallback;
}

// Walks a bot along a path to Goal at Speed, looking where it's going (or at LookAt when set).
// Returns true while it's still on the way.
bool UZSTactics::Go(AZSSentinel* Bot,FZSBotRun& B,const FZSNavPoint& Goal,float Speed,float Dt,const FVector* LookAt){
 const FZSNavPoint Me=To2(Bot->GetActorLocation());
 if(!MoveTo(Bot,B,Goal,Speed,Dt)) return false;
 if(LookAt) Face(Bot,(*LookAt-Bot->GetActorLocation()).GetSafeNormal2D(),Dt,300);
 else if(B.PathStep<(int32)B.Path.size()) Face(Bot,To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D(),Dt,360);
 else Face(Bot,To3(Goal-Me,0).GetSafeNormal2D(),Dt,360);
 return true;
}

// Bots attacking (second half). Sets where the squad heads, and drives the bomb carrier, the
// bot fetching a dropped bomb and the escorts directly. Returns true when it moved this bot
// itself this frame; otherwise the normal decisions run (fights, chasing a sound).
bool UZSTactics::RunAttack(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,bool Sees,float Dt){
 const FZSBomb& Bm=Mode->Bomb;
 const FZSNavPoint Me=To2(Bot->GetActorLocation());
 const FZSNavPoint Target=Sites[FMath::Clamp(Mode->BotSite,0,1)];
 // Escorts gather round the target site (or round the bomb once it's down), spread out a little.
 const FZSNavPoint Centre=Bm.IsPlanted()||Bm.State==EZSBomb::Dropped?To2(Mode->BombLocation()):Target;
 const float Ang=Bot->Index*1.2566f;  // 72 degrees apart
 const FZSNavPoint Spot=OpenNear(Centre+FZSNavPoint(FMath::Cos(Ang)*350,FMath::Sin(Ang)*350),Centre);
 if(FZSNavPoint::Dist(B.Post,Spot)>200) B.Post=Spot;
 if(Sees) return false;  // fight first

 // Carrier: run to the site, then hold still on it to plant.
 if(Bm.State==EZSBomb::Carried&&Bm.Carrier==Bot->Index){
  const FVector P=Bot->GetActorLocation();
  const bool bOnSite=FZSBomb::SiteAt(P.X,P.Y)>=0;
  if(bOnSite&&(FZSNavPoint::Dist(Me,Target)<400||!Go(Bot,B,Target,RunSpeed,Dt))){
   Mode->NoteBotPlanting(Bot);
   const FZSIntel K=Known(B,0);
   if(K.bValid) Face(Bot,To3(K.Pos-Me,0).GetSafeNormal2D(),Dt,200);
  }else if(!bOnSite) Go(Bot,B,Target,RunSpeed,Dt);
  return true;
 }
 // Fetch a dropped bomb.
 if(Bm.State==EZSBomb::Dropped&&Bot->Index==PickupIndex){
  const FZSNavPoint At=To2(Mode->BombLocation());
  if(!Go(Bot,B,At,RunSpeed,Dt)) Step(Bot,B,To3(At-Me,0).GetSafeNormal2D()*WalkSpeed,Dt);
  return true;
 }
 // Escorts: commit to the site with the carrier unless they're hunting a fresh, close sound
 // or getting out of a bad fight. Before the plant they clear ahead of it; after it they hold
 // angles round the bomb (the normal Hold watches the last callout).
 const EZSBotState St=B.Mind.State;
 if(St==EZSBotState::Engage||St==EZSBotState::Retreat) return false;
 const FZSIntel K=Known(B,0);
 const double Now=GetWorld()->GetTimeSeconds();
 const bool bLead=K.bValid&&Now-K.Time<4&&FZSNavPoint::Dist(Me,K.Pos)<1500;
 if(bLead&&(St==EZSBotState::Investigate||St==EZSBotState::Flank)) return false;
 if(FZSNavPoint::Dist(Me,B.Post)<150) return false;  // there: hold
 const FVector Watch=To3(Target,Bot->GetActorLocation().Z);
 return Go(Bot,B,B.Post,Bm.IsPlanted()?PushSpeed:RunSpeed,Dt,FZSNavPoint::Dist(Me,Target)<1800?&Watch:nullptr);
}

// The player's teammates. Attacking: they move with the player, a few metres behind and to
// each side, covering the angles beside them. Defending: two hold each site and the normal
// decisions rotate them to callouts. A planted bomb: they guard it (yours) or retake and defuse
// it (theirs). Returns true when it moved this bot itself this frame.
bool UZSTactics::RunAlly(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,bool Sees,float Dt){
 const FZSBomb& Bm=Mode->Bomb;
 AZSRunner* P=Mode->Player;
 if(Mode->IsOnline()){
  // Online: stay with the nearest Blue player (people lead; bots follow).
  P=nullptr; float Best=1e30f;
  for(TActorIterator<AZSRunner> It(GetWorld());It;++It){
   if(It->Team!=1||It->HP<=0) continue;
   const float D=(float)FVector::Dist2D(It->GetActorLocation(),Bot->GetActorLocation());
   if(D<Best){Best=D; P=*It;}
  }
 }
 const FVector Pos=Bot->GetActorLocation();
 const FZSNavPoint Me=To2(Pos);
 const int32 Slot=FMath::Max(0,Bot->Index-ZSArena::SentinelCount);
 const double Now=GetWorld()->GetTimeSeconds();
 auto Around=[&](const FZSNavPoint& C,float R){
  const float Ang=Slot*1.5708f+.6f;
  return OpenNear(C+FZSNavPoint(FMath::Cos(Ang)*R,FMath::Sin(Ang)*R),C);
 };
 FZSNavPoint Want=B.Post;
 bool bFollow=false;
 FVector Watch=B.WatchDir;
 if(Bm.IsPlanted()){
  const FZSNavPoint BombAt=To2(Mode->BombLocation());
  Want=Around(BombAt,350);
  if(!Mode->PlayerAttacks()){
   // Retake: everyone knows where the bomb is.
   if(!Sees&&(!B.Intel.bValid||Now-B.Intel.Time>4)){B.Intel.bValid=true; B.Intel.Time=Now; B.Intel.Pos=BombAt;}
   if(Bot->Index==AllyDefuserIndex&&!Sees&&Bm.DefuseInTime()){
    if(FZSNavPoint::Dist(Me,BombAt)<=FZSBomb::DefuseReach*.6f||!Go(Bot,B,BombAt,RunSpeed,Dt)){
     Mode->NoteAllyDefusing(Bot);
     Face(Bot,To3(BombAt-Me,0).GetSafeNormal2D(),Dt,300);
    }
    return true;
   }
  }
 }else if(Mode->PlayerAttacks()){
  if(P&&P->HP>0){
   static constexpr float Side[]={-1.f,1.f,-1.f,1.f}, Back[]={260.f,260.f,560.f,560.f};
   const FVector Fwd=FRotator(0,P->GetControlRotation().Yaw,0).Vector(), Right(-Fwd.Y,Fwd.X,0);
   Want=OpenNear(To2(P->GetActorLocation()-Fwd*Back[Slot%4]+Right*(Side[Slot%4]*240)),To2(P->GetActorLocation()));
   Watch=Fwd.RotateAngleAxis(Side[Slot%4]*(Slot<2?35.f:75.f),FVector::UpVector);
   bFollow=true;
  }
 }else{
  Want=Around(Sites[Slot%2],420);
 }
 if(FZSNavPoint::Dist(B.Post,Want)>(bFollow?150:200)){
  B.Post=Want;
  if(!bFollow){
   // Watch the way attackers come in to this spot.
   std::vector<FZSNavPoint> Route;
   if(Nav.FindPath(B.Post,To2(ZSArena::PlayerStart),Route)&&Route.size()>3){
    const FVector Dir=To3(Route[FMath::Min<int32>(16,(int32)Route.size()-1)]-B.Post,0).GetSafeNormal2D();
    if(!Dir.IsNearlyZero()) B.WatchDir=Dir;
   }
  }
 }
 if(Sees||!bFollow) return false;
 const EZSBotState St=B.Mind.State;
 if(St!=EZSBotState::Hold&&St!=EZSBotState::Patrol) return false;  // chasing a callout or in cover
 const float D=FZSNavPoint::Dist(Me,B.Post);
 if(D>200&&Go(Bot,B,B.Post,D>900?RunSpeed:PushSpeed,Dt)) return true;
 Face(Bot,Watch,Dt,300);
 return true;
}

// Who this bot can see and should shoot. Sentinels: the player, the player's teammates and the
// player's second body. Teammates: the sentinels. It keeps its current target while it stays
// in sight, otherwise takes the nearest one in view.
bool UZSTactics::FindFoe(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,FZSFoe& Out) const {
 TArray<FZSFoe,TInlineAllocator<8>> List;
 auto AddBot=[&](AZSSentinel* O){
  if(!O||O->IsDown()) return;
  FZSFoe F; F.Actor=O; F.Bot=O; F.Feet=O->GetActorLocation(); F.Eye=F.Feet+FVector(0,0,EyeOffset);
  if(O->Index>=0&&O->Index<(int32)Bots.size()) F.Speed=Bots[O->Index].Speed;
  List.Add(F);
 };
 if(Mode->IsOnline()){
  // Online: every person and bot on the other side.
  const int32 Mine=AZSNetMatch::TeamOf(Bot);
  for(TActorIterator<AZSRunner> It(GetWorld());It;++It){
   AZSRunner* R=*It;
   if(R->HP<=0||R->IsHidden()||R->Team==Mine) continue;
   FZSFoe F; F.Actor=R; F.Runner=R; F.Eye=R->EyeLocation(); F.Feet=R->GetActorLocation(); F.Speed=(float)R->GetVelocity().Size2D();
   List.Add(F);
  }
  for(TObjectPtr<AZSSentinel> O:Bot->bAlly?Mode->Sentinels:Mode->Allies) if(O&&O->bNetActive) AddBot(O);
 }else if(Bot->bAlly){
  for(TObjectPtr<AZSSentinel> O:Mode->Sentinels) AddBot(O);
 }else{
  AZSRunner* P=Mode->Player;
  if(P&&P->HP>0){
   FZSFoe F; F.Actor=P; F.Runner=P; F.Eye=P->EyeLocation(); F.Feet=P->GetActorLocation(); F.Speed=(float)P->GetVelocity().Size2D();
   List.Add(F);
   if(AZSEcho* E=UZSSplit::EchoOf(P)) if(E->IsUp()){
    FZSFoe G; G.Actor=E; G.Echo=E; G.Eye=E->EyeLocation(); G.Feet=E->GetActorLocation();
    List.Add(G);
   }
  }
  for(TObjectPtr<AZSSentinel> O:Mode->Allies) AddBot(O);
 }
 // In view: the head, or the chest when the head is hidden.
 auto Seen=[&](FZSFoe& F){
  if(CanSee(Bot,B,F.Eye,F.Actor)){F.Aim=F.Eye; return true;}
  const FVector Chest=F.Eye-FVector(0,0,45);
  if(CanSee(Bot,B,Chest,F.Actor)){F.Aim=Chest; return true;}
  return false;
 };
 const AActor* Current=B.Foe.Get();
 for(FZSFoe& F:List) if(F.Actor==Current&&Seen(F)){Out=F; return true;}
 const FVector Pos=Bot->GetActorLocation();
 float Best=1e30f; int32 Pick=-1;
 for(int32 I=0;I<List.Num();++I){
  if(List[I].Actor==Current) continue;
  const float D=(float)FVector::Dist(Pos,List[I].Feet);
  if(D<Best&&Seen(List[I])){Best=D; Pick=I;}
 }
 if(Pick<0) return false;
 Out=List[Pick];
 return true;
}

void UZSTactics::Run(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,float Dt){
 UWorld* W=GetWorld();
 const double Now=W->GetTimeSeconds();
 const int32 Team=Bot->bAlly?1:0;
 const FVector Pos=Bot->GetActorLocation();
 const FZSNavPoint Me=To2(Pos);

 // Hit: the bot knows roughly where the shot came from, flinches, and turns to it.
 B.bHurt=Bot->Life<B.LastLife;
 if(B.bHurt){
  if(Now-B.HurtFromTime>.3) B.HurtFrom=Mode->Player?To2(Mode->Player->GetActorLocation()):Me;  // the player's shot
  B.HurtFromTime=Now;
  B.Intel.bValid=true; B.Intel.Time=Now; B.Intel.Pos=B.HurtFrom;
 }

 FZSFoe Foe;
 bool Sees=FindFoe(Bot,B,Mode,Foe);
 float ReactExtra=0;
 if(Sees&&B.Mind.Visible<=0){
  // Seen out of the corner of its eye: a little slower to react than dead ahead.
  const FVector Facing=-Bot->GetActorForwardVector();
  if(FVector::DotProduct(Facing.GetSafeNormal2D(),(Foe.Feet-Pos).GetSafeNormal2D())<.87f) ReactExtra=.12f;
 }
 if(Sees&&B.Foe.Get()!=Foe.Actor) B.Mind.Visible=0;  // a new target: aim and react afresh
 B.Foe=Sees?Foe.Actor:nullptr;
 B.Mind.Tick(Dt,Sees,ReactExtra);
 if(!Bot->bAlly) RunSplit(Bot,B,Mode,Sees,Foe.Echo);
 const float Dist=Sees?(float)FVector::Dist2D(Pos,Foe.Feet):0.f;
 if(Sees){
  B.Intel.bValid=true; B.Intel.Time=Now; B.Intel.Pos=To2(Foe.Feet);
  if(B.Mind.Visible>.15f) Squad[Team]=B.Intel;  // callout
 }

 // Online Teams is a kill race with no bomb: out of a fight, every bot pushes toward the
 // nearest enemy (a person or a bot), repicking every few seconds, so both sides meet.
 // Online Competitive (ZSNetMatch::bComp) plays the bomb first: RunOnlineBomb.
 if(Mode->IsOnline()){
  if(RunOnlineBomb(Bot,B,Mode,Sees,Dt)){if(CVarDebug.GetValueOnGameThread()) DrawDebug(Bot,B); return;}
  if(!Sees&&(B.HuntIn-=Dt)<=0){
   B.HuntIn=3.5f+2.5f*B.Mind.Rand();
   const int32 Mine=AZSNetMatch::TeamOf(Bot);
   float Best=1e30f; FVector Target=FVector::ZeroVector; bool bFound=false;
   auto Consider=[&](const FVector& At){
    const float D=(float)FVector::Dist2D(Pos,At);
    if(D<Best){Best=D; Target=At; bFound=true;}
   };
   for(TActorIterator<AZSRunner> It(W);It;++It)
    if(It->HP>0&&!It->IsHidden()&&It->Team!=Mine&&It->Team!=255) Consider(It->GetActorLocation());
   for(TObjectPtr<AZSSentinel> O:Bot->bAlly?Mode->Sentinels:Mode->Allies)
    if(O&&O->bNetActive&&!O->IsDown()) Consider(O->GetActorLocation());
   // Competitive: attackers push the round's site (or guard the planted bomb), defenders hold a
   // site each; they meet there. The nearest-enemy hunt takes over in the last 30 s.
   const AZSNetMatch* M=AZSNetMatch::Get(Bot);
   if(M&&M->bComp&&M->PhaseLeft()>30){
    const bool bAtk=Mine==M->AttackTeam();
    float SX,SY; FZSBomb::SiteCentre(bAtk?M->BotSite:(Bot->Index%2),SX,SY);
    Target=EZSBomb(M->BombState)==EZSBomb::Planted?FVector(M->BombPos):FVector(SX,SY,0);
    bFound=true;
   }
   if(bFound){
    // Not straight onto them: somewhere in their area, so bots spread and come from angles.
    const FZSNavPoint Goal=To2(Target)+FZSNavPoint(FMath::FRandRange(-600.f,600.f),FMath::FRandRange(-600.f,600.f));
    const int32 C=Nav.NearestWalkable(Goal,800);
    if(C>=0){
     B.Post=Nav.Centre(C);
     B.Intel.bValid=true; B.Intel.Time=Now; B.Intel.Pos=B.Post;
     B.Path.clear(); B.RepathIn=0; B.bAtGoal=false; B.bHasPatrol=false;
    }
   }
  }
 }

 // Objectives (offline: the bomb, and teammates following the player).
 if(Mode->IsOnline()){
 }else if(Bot->bAlly){
  if(RunAlly(Bot,B,Mode,Sees,Dt)){if(CVarDebug.GetValueOnGameThread()) DrawDebug(Bot,B); return;}
 }else if(!Mode->PlayerAttacks()){
  if(RunAttack(Bot,B,Mode,Sees,Dt)){if(CVarDebug.GetValueOnGameThread()) DrawDebug(Bot,B); return;}
 }else if(Mode->Bomb.IsPlanted()){
  // The player's bomb is down: everyone knows where it is and converges on it (a retake). The
  // defuser goes straight to it and works on it, but fights back whenever it sees someone.
  const FZSNavPoint BombAt=To2(Mode->BombLocation());
  if(!Sees&&(!B.Intel.bValid||Now-B.Intel.Time>4)){B.Intel.bValid=true; B.Intel.Time=Now; B.Intel.Pos=BombAt;}
  if(Bot->Index==DefuserIndex&&!Sees&&Mode->Bomb.DefuseInTime()){
   if(FZSNavPoint::Dist(Me,BombAt)<=FZSBomb::DefuseReach*.6f||!Go(Bot,B,BombAt,RunSpeed,Dt)){
    Mode->NoteDefusing(Bot);  // counts only within FZSBomb::DefuseReach
    Face(Bot,To3(BombAt-Me,0).GetSafeNormal2D(),Dt,300);
   }
   if(CVarDebug.GetValueOnGameThread()) DrawDebug(Bot,B);
   return;
  }
 }

 // Decide.
 B.ThinkIn-=Dt;
 const bool Hurt=B.bHurt;
 if(B.ThinkIn<=0||Hurt||(Sees&&B.Mind.State!=EZSBotState::Engage&&B.Mind.State!=EZSBotState::Retreat)){
  B.ThinkIn=ThinkInterval;
  const FZSIntel K=Known(B,Team);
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
   const FZSNavPoint Threat=Sees?To2(Foe.Feet):(K.bValid?K.Pos:B.HurtFrom);
   const int32 C=Nav.FindCover(Me,Threat,1600);
   B.bHasCover=C>=0; if(B.bHasCover) B.Cover=Nav.Centre(C);
  }
  S.CoverAvailable=B.bHasCover;
  if(B.Mind.Think(S)){B.Path.clear();B.RepathIn=0;B.bAtGoal=false;B.bHasPatrol=false;}
 }

 // Preserve objective assignments above. Never track an unseen attacker.
 if(Sees) B.TradeUntil=-1;
 if(B.ReloadLeft>0&&B.bReloadCover){
  MoveTo(Bot,B,B.ReloadCover,RunSpeed,Dt);
  if(Sees) Face(Bot,(Foe.Feet-Pos).GetSafeNormal2D(),Dt,540);
  return;
 }
 if(!Sees&&Now<B.TradeUntil&&B.ReloadLeft<=0&&B.Mind.State!=EZSBotState::Retreat){
  if(FZSNavPoint::Dist(Me,B.TradeSpot)>450) MoveTo(Bot,B,B.TradeSpot,RunSpeed,Dt);
  Face(Bot,To3(B.TradeSpot-Me,0).GetSafeNormal2D(),Dt,540);
  return;
 }
 // Act.
 const FZSIntel K=Known(B,Team);
 const bool Fresh=K.bValid&&Now-K.Time<B.Mind.Tune.IntelMemory;
 FVector LookDir=B.WatchDir;
 float TurnRate=300;
 switch(B.Mind.State){
 case EZSBotState::Engage:{
  TurnRate=540;
  if(!Sees){if(Fresh) LookDir=To3(K.Pos-Me,0).GetSafeNormal2D(); break;}  // lost sight: aim where it was
  const FVector ToP=(Foe.Feet-Pos).GetSafeNormal2D(), Side(-ToP.Y,ToP.X,0);
  LookDir=ToP;
  // Stop dead to shoot (bursts land), then reposition between bursts: close in from long
  // range, otherwise ADAD strafe.
  if(!B.Mind.Settling()){
   if(Dist>EngageRange) MoveTo(Bot,B,To2(Foe.Feet),PushSpeed,Dt);
   else{
    B.StrafeFor-=Dt;
    if(B.StrafeFor<=0){B.StrafeDir=B.Mind.Rand()<.5f?-1:1;B.StrafeFor=.25f+.45f*B.Mind.Rand();}
    if(!Nav.CanWalkStraight(Me,Me+To2(Side*B.StrafeDir*120))) B.StrafeDir*=-1;
    Step(Bot,B,Side*B.StrafeDir*StrafeSpeed,Dt);
   }
  }
  Fire(Bot,B,Mode,Foe);
  break;}
 case EZSBotState::Retreat:
  if(B.bHasCover&&MoveTo(Bot,B,B.Cover,RunSpeed,Dt)) LookDir=To3(B.Cover-Me,0).GetSafeNormal2D();
  else LookDir=Sees?(Foe.Feet-Pos).GetSafeNormal2D():To3((Fresh?K.Pos:B.HurtFrom)-Me,0).GetSafeNormal2D();
  if(B.bHasCover&&FZSNavPoint::Dist(Me,B.Cover)<120) B.Post=B.Cover;  // hold from cover
  if(Sees){LookDir=(Foe.Feet-Pos).GetSafeNormal2D(); TurnRate=540; Fire(Bot,B,Mode,Foe);}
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
  const bool Moving=MoveTo(Bot,B,K.Pos,B.Mind.State==EZSBotState::Flank?PushSpeed+30:PushSpeed,Dt,Extra);
  if(!Moving&&B.ArrivedIntelTime<K.Time){B.ArrivedIntelTime=K.Time;B.Mind.BeginSearch();}
  if(B.Mind.SearchLeft>0){
   // Look around: sweep left and right.
   const float Yaw=FMath::Sin((float)Now*1.7f+Bot->Index)*80;
   LookDir=To3(K.Pos-Me,0).GetSafeNormal2D().RotateAngleAxis(Yaw,FVector::UpVector);
   if(LookDir.IsNearlyZero()) LookDir=Bot->GetActorForwardVector()*-1;
  }else if(Moving&&FZSNavPoint::Dist(Me,K.Pos)<1600) LookDir=To3(K.Pos-Me,0).GetSafeNormal2D();  // pre-aim the spot
  else if(Moving&&B.PathStep<(int32)B.Path.size()) LookDir=To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D();
  break;}
 case EZSBotState::Rotate:{
  const FZSNavPoint Site=SiteNear(K.bValid?K.Pos:B.Post);
  if(MoveTo(Bot,B,Site,RunSpeed,Dt)) LookDir=To3(Site-Me,0).GetSafeNormal2D();
  else{B.Post=Site; if(K.bValid) LookDir=To3(K.Pos-Me,0).GetSafeNormal2D();}
  break;}
 case EZSBotState::Patrol:{
  if(!B.bHasPatrol){
   // Pick a site or a random open spot within 25 m of the bot.
   const float R=B.Mind.Rand();
   const FZSNavPoint Goal=R<.35f?Sites[0]:(R<.7f?Sites[1]:Me+FZSNavPoint(FMath::FRandRange(-2500.f,2500.f),FMath::FRandRange(-2500.f,2500.f)));
   const int32 C=Nav.NearestWalkable(Goal,600);
   if(C>=0){B.PatrolGoal=Nav.Centre(C);B.bHasPatrol=true;}
  }
  if(B.bHasPatrol&&!MoveTo(Bot,B,B.PatrolGoal,WalkSpeed,Dt)) B.bHasPatrol=false;
  if(B.PathStep<(int32)B.Path.size()) LookDir=To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D();
  break;}
 case EZSBotState::Hold:
 default:{
  const float Far=FZSNavPoint::Dist(Me,B.Post);
  if(MoveTo(Bot,B,B.Post,Far>1500?RunSpeed:WalkSpeed,Dt)&&B.PathStep<(int32)B.Path.size()) LookDir=To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D();
  else{
   // Watch the approach (or the last callout), with a slow scan either side.
   FVector Base=Fresh?To3(K.Pos-Me,0).GetSafeNormal2D():B.WatchDir;
   if(Base.IsNearlyZero()) Base=B.WatchDir;
   LookDir=Base.RotateAngleAxis(FMath::Sin((float)Now*.6f+Bot->Index*1.3f)*25,FVector::UpVector);
  }
  if(Sees){LookDir=(Foe.Feet-Pos).GetSafeNormal2D(); Fire(Bot,B,Mode,Foe);}
  break;}
 }
 // Just shot from out of sight: snap round toward it.
 if(!Sees&&Now-B.HurtFromTime<1.2){
  const FVector To=To3(B.HurtFrom-Me,0).GetSafeNormal2D();
  if(!To.IsNearlyZero()){LookDir=To; TurnRate=720;}
 }
 Face(Bot,LookDir,Dt,TurnRate);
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
   const FZSIntel K=Known(B,0);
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

void UZSTactics::Fire(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,const FZSFoe& Foe){
 if(!Foe.Actor||B.ReloadLeft>0||B.Magazine<=0) return;
 const FVector Pos=Bot->GetActorLocation(), Origin=Pos+FVector(0,0,EyeOffset);
 // Only once it has turned to face the target (visor on -X).
 const FVector Facing=-Bot->GetActorForwardVector();
 if(FVector::DotProduct(Facing.GetSafeNormal2D(),(Foe.Aim-Origin).GetSafeNormal2D())<.96f) return;
 const float Dist=(float)FVector::Dist(Origin,Foe.Aim);
 if(!B.Mind.TryFire(Dist)) return;
 UWorld* W=GetWorld();
 FCollisionQueryParams Q(SCENE_QUERY_STAT(ZSShot),false,Bot);
 Q.AddIgnoredActor(Foe.Actor);
 if(W->LineTraceTestByChannel(Origin,Foe.Aim,ECC_Visibility,Q)) return;  // lost the line (or a teammate is in the way)
 if(AZSVfx::IsBlind(Bot)||AZSVfx::BlocksSight(Bot,Origin,Foe.Aim)) return;  // flashed, or smoke in the way
 ZSAudio::EnemyShot(Bot,Origin);
 Bot->OnFired();
 if(--B.Magazine==0){
  B.ReloadLeft=2.2f;
  const int32 SafeCell=Nav.FindCover(To2(Pos),To2(Foe.Feet),720);
  B.bReloadCover=SafeCell>=0;
  if(B.bReloadCover){B.ReloadCover=Nav.Centre(SafeCell); B.RepathIn=0;}
  ZSAudio::BotReload(Bot,Origin);
 }
 // The other side hears it.
 Hear(Bot->bAlly?Mode->Sentinels:Mode->Allies,Origin,GunshotRange);

 // Where the bullet goes: head, body or a miss, from the aim error model (ZSBrain.h). The
 // head is only on offer when the head is what it can see.
 const bool bHeadVisible=Foe.Aim.Equals(Foe.Eye,1.0);
 const FZSShotOdds Odds=FZSBotMind::ShotOdds(Dist,Foe.Speed,B.Speed,B.Mind.Visible,B.Mind.Tune.Skill,
  B.Mind.SinceHurt<.35f,B.Mind.ShotInBurst,B.Mind.AimHead&&bHeadVisible);
 const float Roll=B.Mind.Rand();
 const bool bHead=Roll<Odds.Head, bBody=!bHead&&Roll<Odds.Hit();
 const int32 Body=FMath::Max(1,CVarDamage.GetValueOnGameThread());
 const int32 Damage=bHead?FMath::RoundToInt(Body*CVarHeadMul.GetValueOnGameThread()):Body;
 const FVector Dir=(Foe.Aim-Origin).GetSafeNormal();
 if(bHead||bBody){
  FVector Hit=bHead?Foe.Eye:Foe.Eye-FVector(0,0,40);
  if(Foe.Runner) Foe.Runner->ReceiveHit(Damage,Bot->Index+1,Bot);
  else if(Foe.Echo) Foe.Echo->TakeShot(Damage,Hit);
  else if(Foe.Bot){
   // AZSSentinel::TakeShot doubles a hit above HeadHeight, so a head shot passes half.
   Hit=Foe.Bot->GetActorLocation()+FVector(0,0,bHead?70:10);
   const bool bDown=Foe.Bot->TakeShot(bHead?FMath::Max(1,Damage/2):Damage,Hit,false,Dir);
   if(Foe.Bot->Index>=0&&Foe.Bot->Index<(int32)Bots.size()){
    FZSBotRun& V=Bots[Foe.Bot->Index]; V.HurtFrom=To2(Pos); V.HurtFromTime=W->GetTimeSeconds();
   }
   Mode->Impact.Hit(Bot->Index+1,Foe.Bot->Index+1,bDown);
   if(bDown&&!Foe.Bot->bAlly&&!Mode->IsOnline()) Mode->OnSentinelDown();
   if(bDown&&Mode->IsOnline()){
    if(AZSNetMatch* Match=AZSNetMatch::Get(Bot)){
     Match->NoteKill(AZSNetMatch::TeamOf(Bot));
     Match->MulticastFeed(FString::Printf(TEXT("%s  %s  %s"),*AZSNetMatch::BotName(Bot),bHead?TEXT("[HEADSHOT]"):TEXT("killed"),*AZSNetMatch::BotName(Foe.Bot)));
    }
   }
  }
  AZSNetMatch::NoteBotShot(Bot,Hit,true);
  if(AZSVfx* Fx=AZSVfx::Get(Bot)) Fx->EnemyShot(Bot,-Bot->GetActorForwardVector(),Hit,true);
 }else{
  // A near miss you can see go past and hit the wall behind.
  const FVector Off=FVector(FMath::FRandRange(-1.f,1.f),FMath::FRandRange(-1.f,1.f),FMath::FRandRange(-.5f,.5f)).GetSafeNormal()*FMath::FRandRange(40.f,100.f);
  if(AZSVfx* Fx=AZSVfx::Get(Bot)) Fx->EnemyShot(Bot,-Bot->GetActorForwardVector(),Foe.Aim+Off,false);
  AZSNetMatch::NoteBotShot(Bot,Foe.Aim+Off,false);
 }
}

// ---------------------------------------------------------------------------------------
// Movement
// ---------------------------------------------------------------------------------------

// Follows a path to Goal. Returns true while still moving, false once there (or unreachable
// and already close). With no path at all it heads straight for the goal for a second before
// trying to plan again, and a bot that stays jammed pushes through whatever it's caught on.
bool UZSTactics::MoveTo(AZSSentinel* Bot,FZSBotRun& B,const FZSNavPoint& Goal,float Speed,float Dt,const std::vector<float>* Extra){
 FZSNavPoint Me=To2(Bot->GetActorLocation());
 if(FZSNavPoint::Dist(Me,Goal)<90){B.Path.clear();B.PathGoal=Goal;B.bAtGoal=true;B.bDirect=false;return false;}
 B.RepathIn-=Dt;
 const bool GoalMoved=FZSNavPoint::Dist(B.PathGoal,Goal)>150;
 if(B.bAtGoal&&!GoalMoved) return false;  // arrived, or unreachable, and the goal hasn't moved
 auto Push=[&](const FVector& Dir){
  const FVector Before=Bot->GetActorLocation();
  Step(Bot,B,Dir*Speed,Dt);
  const float Moved=(float)FVector::Dist2D(Before,Bot->GetActorLocation());
  if(Moved<Speed*Dt*.15f){B.StuckFor+=Dt; B.JamFor+=Dt;}
  else{B.StuckFor=0; if(Moved>Speed*Dt*.5f) B.JamFor=0;}
  // Jammed for 2.5 s through several replans: step through (out of an overlap, or off another body).
  if(B.JamFor>2.5f){Bot->AddActorWorldOffset(Dir*Speed*Dt,false); B.JamFor=1.5f;}
 };
 if(B.bDirect&&!GoalMoved&&B.RepathIn>0){Push(To3(Goal-Me,0).GetSafeNormal2D()); return true;}
 if(B.Path.empty()||GoalMoved||B.RepathIn<=0||B.StuckFor>.8f){
  B.PathGoal=Goal; B.PathStep=0; B.StuckFor=0; B.RepathIn=2.f; B.bAtGoal=false; B.bDirect=false;
  if(!Nav.FindPath(Me,Goal,B.Path,Extra)||B.Path.empty()){
   B.Path.clear();
   if(FZSNavPoint::Dist(Me,Goal)<250){B.bAtGoal=true; return false;}
   B.bDirect=true; B.RepathIn=1.f;
   Push(To3(Goal-Me,0).GetSafeNormal2D());
   return true;
  }
 }
 while(B.PathStep<(int32)B.Path.size()&&FZSNavPoint::Dist(Me,B.Path[B.PathStep])<60) B.PathStep++;
 if(B.PathStep>=(int32)B.Path.size()){B.Path.clear();B.bAtGoal=true;return false;}
 Push(To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D());
 return true;
}

void UZSTactics::Step(AZSSentinel* Bot,FZSBotRun& B,const FVector& Move,float Dt){
 const FVector Before=Bot->GetActorLocation();
 FHitResult Block;
 Bot->AddActorWorldOffset(Move*Dt,true,&Block);
 // Bots (either side) and second bodies don't block each other's steps: squads in a doorway
 // used to jam. Ignore it from now on and take the step again.
 if(Block.bBlockingHit) if(AActor* Other=Block.GetActor()) if(Other!=Bot&&(Cast<AZSSentinel>(Other)||Cast<AZSEcho>(Other))){
  if(UPrimitiveComponent* Root=Cast<UPrimitiveComponent>(Bot->GetRootComponent())) Root->IgnoreActorWhenMoving(Other,true);
  const float Rest=1-Block.Time;
  Block=FHitResult();
  Bot->AddActorWorldOffset(Move*Dt*Rest,true,&Block);
 }
 if(Block.bBlockingHit){
  // Started inside something (a prop or a crate edge at its spawn spot): slide out without
  // the sweep rather than stand frozen.
  if(Block.bStartPenetrating) Bot->AddActorWorldOffset(Move*Dt,false);
  else Bot->AddActorWorldOffset(FVector::VectorPlaneProject(Move,Block.Normal)*Dt*(1-Block.Time),true);
 }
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

// Online Competitive: the bomb jobs, done straight away (not left to the bot's mind). The bot
// carrying it walks to the round's site and plants; with the bomb dropped, the nearest attacking
// bot fetches it; once it's planted, the nearest defending bot goes to defuse it. Returns true
// when this bot did one of those this frame (it fights instead whenever it sees someone).
bool UZSTactics::RunOnlineBomb(AZSSentinel* Bot,FZSBotRun& B,AZSMode* Mode,bool Sees,float Dt){
 const AZSNetMatch* M=AZSNetMatch::Get(Bot);
 if(!M||!M->bComp||M->Phase!=AZSNetMatch::PhaseLive||Sees) return false;
 const int32 Mine=AZSNetMatch::TeamOf(Bot);
 const bool bAtk=Mine==M->AttackTeam();
 const EZSBomb State=EZSBomb(M->BombState);
 const FVector Pos=Bot->GetActorLocation();
 const FZSNavPoint Me=To2(Pos);
 const FZSNavPoint BombAt=To2(FVector(M->BombPos));
 // The nearest standing bot of a side to the bomb.
 auto NearestToBomb=[&](int32 Side){
  float Best=1e30f; int32 Who=-1;
  for(int32 I=0;I<Mode->Sentinels.Num()+Mode->Allies.Num();++I){
   const AZSSentinel* O=AZSNetMatch::BotByIndex(Mode,I);
   if(!O||!O->bNetActive||O->IsDown()||AZSNetMatch::TeamOf(O)!=Side) continue;
   const float D=FZSNavPoint::Dist(To2(O->GetActorLocation()),BombAt);
   if(D<Best){Best=D; Who=I;}
  }
  return Who;
 };
 if(bAtk&&State==EZSBomb::Carried&&M->BombBot==Bot->Index){
  float SX,SY; FZSBomb::SiteCentre(M->BotSite,SX,SY);
  FZSNavPoint Site(SX,SY);
  const int32 C=Nav.NearestWalkable(Site,600); if(C>=0) Site=Nav.Centre(C);
  const bool bOnSite=FZSBomb::SiteAt(float(Pos.X),float(Pos.Y))==M->BotSite;
  if((bOnSite&&FZSNavPoint::Dist(Me,Site)<350)||!MoveTo(Bot,B,Site,RunSpeed,Dt)){
   if(bOnSite) AZSNetMatch::NoteBotPlanting(Bot);
   else MoveTo(Bot,B,Site,RunSpeed,Dt);
  }else if(B.PathStep<(int32)B.Path.size()) Face(Bot,To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D(),Dt,360);
  return true;
 }
 if(bAtk&&State==EZSBomb::Dropped&&NearestToBomb(Mine)==Bot->Index){
  MoveTo(Bot,B,BombAt,RunSpeed,Dt);
  if(B.PathStep<(int32)B.Path.size()) Face(Bot,To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D(),Dt,360);
  return true;
 }
 if(!bAtk&&State==EZSBomb::Planted&&NearestToBomb(Mine)==Bot->Index){
  if(FZSNavPoint::Dist(Me,BombAt)<=FZSBomb::DefuseReach*.6f||!MoveTo(Bot,B,BombAt,RunSpeed,Dt)){
   AZSNetMatch::NoteBotDefusing(Bot);
   Face(Bot,To3(BombAt-Me,0).GetSafeNormal2D(),Dt,300);
  }else if(B.PathStep<(int32)B.Path.size()) Face(Bot,To3(B.Path[B.PathStep]-Me,0).GetSafeNormal2D(),Dt,360);
  return true;
 }
 return false;
}
