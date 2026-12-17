#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Engine/EngineBaseTypes.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "ZSNet.generated.h"

class FOnlineSessionSearch;
class UNetDriver;

// Online play with friends (listen server: the host's game is the server).
//
// Sessions go through the Online Subsystem. With Steam running it uses Steam (dev app id 480,
// Spacewar, set in Config/DefaultEngine.ini): the host's game shows as joinable in the Steam
// friends list, Shift+Tab can invite friends, and "JOIN" in the menu finds a Zero Strike game.
// Without Steam the engine falls back to its NULL subsystem, which finds games on the same LAN.
// A direct join still works from the console: `open 192.168.1.20` (host's address, port 7777).
//
// The match itself (free-for-all on Stillpoint, respawns, kills) is played by AZSRunner and
// AZSMode in EZSPlay::Online. This class only finds, hosts, joins and leaves games, and keeps
// a short status line and kill feed for the menu and HUD.
UCLASS()
class UZSNet : public UGameInstanceSubsystem {
 GENERATED_BODY()
public:
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 virtual void Deinitialize() override;

 static UZSNet* Get(const UObject* Ctx);
 // True in any networked game (host or guest).
 static bool IsOnline(const UObject* Ctx);

 // Creates a session, then reopens the map as a listen server. bTeams: Blue against Red with
 // bots filling empty slots, and money (ZSNetMatch.h); otherwise free-for-all.
 void Host(bool bTeams=true,bool bComp=false);
 bool bHostTeams=true;
 bool bHostComp=false;  // Competitive rounds (ZSNetMatch::bComp)
 // Opens Steam's invite-a-friend window (Shift+Tab overlay) for the current game.
 void Invite();
 // Looks for a Zero Strike game (Steam lobbies or LAN) and joins the first one with room.
 void Join();
 // Ends the session and goes back to a solo game.
 void Leave();

 // One line for the menu: what's happening ("Hosting...", "Joined", an error).
 FText StatusText() const {return FText::FromString(Status);}
 bool IsBusy() const {return bBusy;}
 FString ServiceName() const;  // "Steam", "LAN" ...

 // Kill feed (newest last). The HUD draws entries younger than FeedSeconds.
 struct FFeed {FString Line; double At=0;};
 void AddFeed(const FString& Line);
 const TArray<FFeed>& Feed() const {return FeedLines;}
 // Team pings (AZSRunner::ServerPing): where, what (0 enemy here, 1 go here, 2 need help), who.
 struct FPing {FVector At=FVector::ZeroVector; uint8 Kind=0; FString Who; double Time=0;};
 void AddPing(const FVector& At,uint8 Kind,const FString& Who);
 const TArray<FPing>& Pings() const {return PingList;}
 static constexpr double PingSeconds=5;
 static const TCHAR* PingName(uint8 Kind){return Kind==1?TEXT("GO HERE"):Kind==2?TEXT("NEED HELP"):TEXT("ENEMY HERE");}
 static constexpr double FeedSeconds=6;

 static constexpr int32 MaxPlayers=4;  // the host plus three friends
 static const FName GameKey;           // session setting that marks a Zero Strike game

private:
 IOnlineSessionPtr Sessions() const;
 void CreateNow();
 void OnCreated(FName Name,bool bOk);
 void OnFound(bool bOk);
 void OnJoined(FName Name,EOnJoinSessionCompleteResult::Type Result);
 void OnDestroyed(FName Name,bool bOk);
 void OnInviteAccepted(const bool bOk,const int32 ControllerId,FUniqueNetIdPtr UserId,const FOnlineSessionSearchResult& Invite);
 void OnNetworkFailure(UWorld* World,UNetDriver* Driver,ENetworkFailure::Type Kind,const FString& Error);
 void OnTravelFailure(UWorld* World,ETravelFailure::Type Kind,const FString& Error);
 void JoinResult(const FOnlineSessionSearchResult& Result);
 void BackToSolo();
 void SetStatus(const FString& S){Status=S;}

 TSharedPtr<FOnlineSessionSearch> Search;
 FDelegateHandle CreateHandle, FindHandle, JoinHandle, DestroyHandle, InviteHandle, FailureHandle, TravelHandle;
 // What to do once an old session is destroyed: 0 nothing, 1 host, 2 go solo.
 int32 AfterDestroy=0;
 bool bBusy=false;
 FString Status;
 TArray<FFeed> FeedLines;
 TArray<FPing> PingList;
};
