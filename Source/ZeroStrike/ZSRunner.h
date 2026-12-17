#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "ZSWeapons.h"
#include "ZSArena.h"
#include "ZSRunner.generated.h"

class UAnimSequence;
class UCameraComponent;
class UZSViewWeapon;
class USceneComponent;
class UMaterialInterface;
class UStaticMeshComponent;
class UZSSplit;
class UZSScreenFx;
class ACameraActor;

// Body 2 (the body swap, ZSSplit.h) of an online player as the host knows it, sent to everyone.
USTRUCT()
struct FZSEchoNet {
 GENERATED_BODY()
 UPROPERTY() bool bUp=false;
 UPROPERTY() bool bDied=false;    // it was shot down (shatters), rather than taken back
 UPROPERTY() FVector_NetQuantize Feet=FVector::ZeroVector;
 UPROPERTY() float Yaw=0;
 UPROPERTY() int16 HP=0;
 UPROPERTY() uint8 Swaps=0;       // counts swaps, so everyone plays the warp at both ends
 UPROPERTY() uint8 Escapes=0;     // counts death warps
};

// The player: look, movement, dash, weapon switching, reloading and shooting.
// Ground movement physics are in UZSMovement; this class reads keys and drives the camera feel
// (crouch height, step bob, landing dip, strafe lean), footsteps and movement inaccuracy.
UCLASS()
class AZSRunner : public ACharacter {
 GENERATED_BODY()
public:
 AZSRunner(const FObjectInitializer& ObjectInitializer);
 virtual void BeginPlay() override;
 virtual void Tick(float DeltaSeconds) override;
 virtual void OnStartCrouch(float HalfHeightAdjust,float ScaledHalfHeightAdjust) override;
 virtual void OnEndCrouch(float HalfHeightAdjust,float ScaledHalfHeightAdjust) override;
 // Allows jumping while crouched (crouch-jumps reach higher ledges).
 virtual bool CanJumpInternal_Implementation() const override;
 virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

 // Back to the spawn point with full health and full magazines. Weapons and shield stay
 // (whatever you bought or kept from the last round).
 void ResetForRound();
 // Called by a sentinel's shot. Shield soaks the damage first.
 // SourceSlot: the bot that fired (Index+1, for the impact scoreboard); From: that bot (online,
 // for the kill feed and the score).
 void ReceiveHit(int32 Damage,int32 SourceSlot,AActor* From=nullptr);

 // Loadout. Gear[0] is the sidearm (key 1), Gear[1] the primary (key 2, -1 when none).
 // Starting kit: the free Sidewinder, plus the AK-9 Vermillion outside Competitive.
 void SetLoadout(bool bWithRifle);
 // Puts weapon Id in its slot (replacing what was there) with a full magazine, and draws it.
 void GiveWeapon(int32 Id);
 // Dying in a Competitive round loses everything bought: back to the Sidewinder, no shield.
 void LoseLoadout(){SetLoadout(false);}
 int32 Weapon() const {return Gear[Slot]>=0?Gear[Slot]:Gear[0];}  // id of the gun in hand
 const FZSWeapon& Gun() const {return ZSWeapons::List[Weapon()];}
 FVector EyeLocation() const;

 UPROPERTY() TObjectPtr<UCameraComponent> View;
 // AK-9 Vermillion first-person model; null until the mesh is imported (then the stand-in shows).
 UPROPERTY() TObjectPtr<UZSViewWeapon> ViewWeapon;
 // Holds the stand-in rifle so it can sway; unused once the Vermillion mesh is imported.
 UPROPERTY() TObjectPtr<USceneComponent> Hands;
 // Bullet tracer: a thin glowing rod shown for a moment after each shot. A real mesh, so it
 // shows in packaged builds too (debug lines are stripped from Shipping).
 UPROPERTY() TObjectPtr<UStaticMeshComponent> Tracer;
 // Presentation pivot per inventory item, with a legacy fallback.
 UPROPERTY() TArray<TObjectPtr<USceneComponent>> PlaceholderGuns;
 // Each placeholder's aim point (top of its sights, or scope centre), in Hands space.
 TArray<FVector> PlaceholderSights;
 // Second body and body swapping (ZSSplit.h): X throws body 2, tap X again to warp into it.
 UPROPERTY() TObjectPtr<UZSSplit> Split;
 // Full-screen effects: flashbang, warp, hurt, inside smoke (ZSScreenFx.h).
 UPROPERTY() TObjectPtr<UZSScreenFx> ScreenFx;
 // Utility grenades (ZSGrenade.h): 4 throws smoke, 5 throws a flash. Charges refill each round
 // (Competitive); Free Roam and the Range recharge after a moment instead.
 int32 Smokes=0, Flashes=0;
 float UtilityWait=0;
 void ThrowUtility(bool bSmoke);

 FVector Spawn=ZSArena::PlayerStart;  // where ResetForRound puts the player (the Range moves it)
 // Online the host owns health, shield and the score; they replicate to every machine.
 UPROPERTY(ReplicatedUsing=OnRep_HP) int32 HP=100;
 int32 Gear[2]={ZSWeapons::Sidewinder,ZSWeapons::Vermillion};  // weapon ids carried
 int32 Slot=1;           // 0 sidearm, 1 primary
 int32 Rounds[2]={};     // ammo left in each slot's magazine
 UPROPERTY(Replicated) int32 Shield=0;         // up to ZSWeapons::MaxShield
 float Cool=0;      // seconds until the current weapon can fire again
 float Loading=0;   // seconds of reload left, 0 when not reloading
 float DashWait=0;  // seconds until Q dash is ready
 bool bHitHead=false,bHitKill=false;
 float HitFlash=0;  // HUD hit marker timer
 float HurtFlash=0; // HUD damage flash timer
 bool bPlanting=false;  // planting or defusing the bomb with E (AZSMode::UpdateUse): rooted
 bool bWasFalling=false;  // for the landing sound
 float FallSpeed=0;        // fastest downward speed this fall, cm/s
 float Spread=0;           // current movement inaccuracy, degrees (0 = first shot goes where you aim)

 static constexpr float DashCooldown=3;
 // Speeds in cm/s. Shift walks (silent, more accurate), Ctrl or C crouches, right mouse aims.
 static constexpr float RunSpeed=560, WalkSpeed=300, CrouchSpeed=220, AimSpeedScale=.76f;
 // Below this speed every weapon is fully accurate (about a third of a run, as in CS).
 static constexpr float AccurateSpeed=190;
 // Eye height above the feet, cm.
 static constexpr float StandEye=168, CrouchEye=116;
 // Movement above this speed makes footsteps that you and the sentinels hear.
 static constexpr float LoudSpeed=WalkSpeed+60;


 // ---- Online free-for-all (ZSNet.h, EZSPlay::Online) ----
 UPROPERTY(Replicated) int32 Kills=0;
 UPROPERTY(Replicated) int32 Deaths=0;
 UPROPERTY(Replicated) uint8 HeldWeapon=0;  // weapon id in hand, for the others' shot sounds
 // Teams mode (ZSNetMatch.h): 1 Blue, 0 Red; 255 in free-for-all (and offline).
 UPROPERTY(Replicated) uint8 Team=255;
 // Teams mode money, and the host's clock time when buying closes for this life.
 UPROPERTY(Replicated) int32 Credits=0;
 UPROPERTY(Replicated) float BuyUntil=0;
 bool IsTeamMate(const AZSRunner* Other) const {return Other&&Team!=255&&Other->Team==Team;}
 // Seconds of buying left in this life (Teams mode), from the host's clock.
 float BuyTimeLeft() const;
 // Host: back to full health at a fresh spawn (death, a team switch, a new match).
 void HostRespawn(bool bStrip);
 void HostRestart();
 // Host: down for the rest of a Competitive round (joined mid-round, or the bomb went off).
 void HostSitOut();
 // Host: killed by something that isn't a player (the bomb).
 void HostKill(const FString& By);
 // Competitive bomb: E held (sent to the host when it changes), and G to drop it.
 bool bUseHeld=false;
 // Online lobby (SZSLobby): ready mark, side pick, and the host's settings and start.
 UPROPERTY(Replicated) bool bReady=false;
 // Body swap online: the owner's machine throws and swaps (ZSSplit) and tells the host, which
 // keeps NetEcho; every other machine shows that body from it. Death warps and shots on body 2
 // are the host's.
 UPROPERTY(ReplicatedUsing=OnRep_NetEcho) FZSEchoNet NetEcho;
 UFUNCTION() void OnRep_NetEcho();
 UFUNCTION(Server,Reliable) void ServerEchoUp(FVector_NetQuantize Feet,float Yaw,int16 EchoHP);
 UFUNCTION(Server,Reliable) void ServerSwap(FVector_NetQuantize From,float FromYaw);
 // Host: about to die with body 2 standing: warp into it instead. Returns true if it did.
 bool HostEscapeDeath();
 // Host: body 2 shot for Damage. Returns true if that downed it.
 bool HostHitEcho(int32 Damage);
 uint8 SeenSwaps=0, SeenEscapes=0;
 UFUNCTION(Server,Reliable) void ServerSetReady(bool bInReady);
 UFUNCTION(Server,Reliable) void ServerPickTeam(uint8 InTeam);
 UFUNCTION(Server,Reliable) void ServerLobby(uint8 Action);
 UFUNCTION(Server,Reliable) void ServerSetUse(bool bHeld);
 UFUNCTION(Server,Reliable) void ServerDropBomb();
 // Smoke and flash online: the host checks the throw and everyone simulates the same grenade.
 UFUNCTION(Server,Reliable) void ServerThrow(bool bSmoke,FVector_NetQuantize From,FVector_NetQuantize Velocity);
 UFUNCTION(NetMulticast,Reliable) void MulticastThrow(bool bSmoke,FVector_NetQuantize From,FVector_NetQuantize Velocity);
 // Team pings: middle mouse marks ENEMY HERE where you aim; hold Z and move the mouse toward a
 // choice on the wheel, then let go (up ENEMY HERE, down right GO HERE, down left NEED HELP).
 bool bPingWheel=false;
 FVector2D WheelDir=FVector2D::ZeroVector;
 int32 PingChoice() const;  // -1 none (mouse barely moved), else the kind
 UFUNCTION(Server,Reliable) void ServerPing(FVector_NetQuantize At,uint8 Kind);
 UFUNCTION(NetMulticast,Reliable) void MulticastPing(FVector_NetQuantize At,uint8 Kind,uint8 FromTeam,const FString& Who);
 // Player name from Steam (or the PC name on LAN).
 FString NetName() const;
 static constexpr float RespawnSeconds=3;
 // Damage on a headshot is doubled; the head is the top HeadDepth cm of the capsule.
 static constexpr float HeadDepth=30;

 // Your shot, sent to the host: where it started, where it went, and who it hit on your screen.
 // The host checks it (fire rate, distance, a wall in the way) and applies the damage.
 // BotIndex: the bot it hit (ZSNetMatch), -1 for none.
 UFUNCTION(Server,Reliable) void ServerFire(FVector_NetQuantize Start,FVector_NetQuantizeNormal Dir,AZSRunner* Victim,int16 BotIndex,FVector_NetQuantize HitPoint,uint8 WeaponId);
 // Teams mode buying: the host checks the money and the time, then hands the item over.
 UFUNCTION(Server,Reliable) void ServerBuy(uint8 Item);
 UFUNCTION(Client,Reliable) void ClientBought(uint8 Item);
 UFUNCTION(Server,Reliable) void ServerSwitchTeam();
 // Everyone else sees the muzzle flash and tracer and hears the shot.
 UFUNCTION(NetMulticast,Unreliable) void MulticastShot(FVector_NetQuantize From,FVector_NetQuantize To,uint8 Sound);
 UFUNCTION(Server,Reliable) void ServerDash(FVector_NetQuantizeNormal Dir);
 // Your loadout and shield after buying or switching guns.
 UFUNCTION(Server,Reliable) void ServerKit(uint8 Sidearm,int8 Primary,uint8 InShield,uint8 InHeld);
 UFUNCTION(Client,Reliable) void ClientHitConfirm(bool bHead,bool bKill);
 // bStrip: back to the starting pistol (Teams mode death).
 UFUNCTION(Client,Reliable) void ClientRespawned(FVector_NetQuantize At,float Yaw,bool bStrip);
 UFUNCTION(NetMulticast,Reliable) void MulticastKill(const FString& Killer,bool bHead);
 UFUNCTION(NetMulticast,Reliable) void MulticastBotKill(const FString& Killer,const FString& Victim,bool bHead);
 UFUNCTION() void OnRep_HP(int32 OldHP);

private:
 void ServerTick(float Dt);
 void RemoteTick(float Dt);
 void BecomeRemote();
 void SendKit();
 void ServerDie(const FString& Killer,int32 KillerTeam,bool bHead);
 FVector PickRespawn() const;
 // Down online: watch a living teammate (or anyone, in free-for-all) from over their shoulder.
 // Click or Space switches who you watch.
 void UpdateSpectate(APlayerController* PC,float Dt);
 void StopSpectate(APlayerController* PC);
 UPROPERTY() TObjectPtr<ACameraActor> SpecCam;
 TWeakObjectPtr<AActor> SpecTarget;
 bool bRemoteLook=false;
 uint8 ShownTeam=255;
 FLinearColor LookTint() const;
 float DeadTime=0;
 bool bSentUse=false;
 float PingWait=0;
 double LastPingAt=-10;
 double LastThrowAt=-10;
 double LastServerShot=-1;
 int32 SentKit=-1;
 UPROPERTY() TObjectPtr<UStaticMeshComponent> StandIn;  // remote body when the mannequin isn't installed
 void SetupLegs();
 void UpdateLegs(float Dt,const FRotator& Look);
 UPROPERTY() TArray<TObjectPtr<UAnimSequence>> GaitClips;
 int32 GaitIndex=INDEX_NONE;
 float KickHeight=0, KickSpeed=0;
 void UpdateCamera(float Dt,const FRotator& Look);
 bool BuildFieldModels();
 float HandTurn=0;
 void BuildPlaceholderGuns(UMaterialInterface* Mat);
 void ShowTracer(const FVector& From,const FVector& To);
 float TracerLife=0;   // seconds the tracer stays up
 int32 ShownWeapon=-1; // weapon whose model is showing; models switch only when this changes
 float CamZ=0;              // camera height relative to the capsule centre, smoothed
 float StepPhase=0;         // advances by pi per footstep
 float BobAmount=0, Lean=0; // smoothed 0..1 bob strength and strafe lean (degrees)
 float Dip=0, DipVel=0;     // landing dip spring, cm
 FRotator LastLook=FRotator::ZeroRotator;
 FVector PoseCarry=FVector::ZeroVector;
 float LowerPose=0;
 FVector2D HandSway=FVector2D::ZeroVector;
 // Stand-in guns: draw on swap (1 -> 0), inspect on Y (0..1, <0 idle), airborne float (0..1).
 float HandEquip=0, HandInspect=-1, HandAir=0, HandAim=0;
 int32 HandWeapon=-1;
};
