#include "ZSNet.h"
#include "OnlineSubsystem.h"
#include "OnlineSessionSettings.h"
#include "Online/OnlineSessionNames.h"
#include "Interfaces/OnlineExternalUIInterface.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

const FName UZSNet::GameKey(TEXT("ZSGAME"));

namespace {
// The game's only map: the level is built at runtime on every machine (ZSArena).
const TCHAR* MapPath=TEXT("/Engine/Maps/Entry");
const TCHAR* GameValue=TEXT("ZEROSTRIKE");
}

void UZSNet::Initialize(FSubsystemCollectionBase& Collection){
 Super::Initialize(Collection);
 if(IOnlineSessionPtr S=Sessions())
  InviteHandle=S->AddOnSessionUserInviteAcceptedDelegate_Handle(
   FOnSessionUserInviteAcceptedDelegate::CreateUObject(this,&UZSNet::OnInviteAccepted));
 if(GEngine){
  FailureHandle=GEngine->OnNetworkFailure().AddUObject(this,&UZSNet::OnNetworkFailure);
  TravelHandle=GEngine->OnTravelFailure().AddUObject(this,&UZSNet::OnTravelFailure);
 }
}

void UZSNet::Deinitialize(){
 if(IOnlineSessionPtr S=Sessions()) S->ClearOnSessionUserInviteAcceptedDelegate_Handle(InviteHandle);
 if(GEngine){GEngine->OnNetworkFailure().Remove(FailureHandle); GEngine->OnTravelFailure().Remove(TravelHandle);}
 Super::Deinitialize();
}

UZSNet* UZSNet::Get(const UObject* Ctx){
 const UWorld* W=Ctx?Ctx->GetWorld():nullptr;
 UGameInstance* GI=W?W->GetGameInstance():nullptr;
 return GI?GI->GetSubsystem<UZSNet>():nullptr;
}

bool UZSNet::IsOnline(const UObject* Ctx){
 const UWorld* W=Ctx?Ctx->GetWorld():nullptr;
 return W&&W->GetNetMode()!=NM_Standalone;
}

IOnlineSessionPtr UZSNet::Sessions() const {
 IOnlineSubsystem* Oss=IOnlineSubsystem::Get();
 return Oss?Oss->GetSessionInterface():nullptr;
}

FString UZSNet::ServiceName() const {
 IOnlineSubsystem* Oss=IOnlineSubsystem::Get();
 if(!Oss) return TEXT("LAN");
 const FName N=Oss->GetSubsystemName();
 return N==TEXT("NULL")?FString(TEXT("LAN")):N.ToString();
}

void UZSNet::AddFeed(const FString& Line){
 const UWorld* W=GetWorld();
 UE_LOG(LogTemp,Display,TEXT("ZSFeed: %s"),*Line);  // kill feed and match events, for testing from the log
 FeedLines.Add({Line,W?W->GetTimeSeconds():0});
 if(FeedLines.Num()>6) FeedLines.RemoveAt(0);
}

// ---------------------------------------------------------------------------------------------
// Host

void UZSNet::Invite(){
 IOnlineSubsystem* Oss=IOnlineSubsystem::Get();
 IOnlineExternalUIPtr UI=Oss?Oss->GetExternalUIInterface():nullptr;
 if(!UI||!UI->ShowInviteUI(0,NAME_GameSession))
  SetStatus(TEXT("Steam's invite window isn't available. Friends can still join from your Steam profile or with JOIN FRIEND."));
}

void UZSNet::Host(bool bTeams,bool bComp){
 bHostTeams=bTeams||bComp;
 bHostComp=bComp;
 IOnlineSessionPtr S=Sessions();
 if(!S){SetStatus(TEXT("Online play isn't available (no online subsystem).")); return;}
 if(bBusy) return;
 bBusy=true;
 SetStatus(TEXT("Starting a game..."));
 // A session left over from an earlier game has to go first.
 if(S->GetNamedSession(NAME_GameSession)){
  AfterDestroy=1;
  DestroyHandle=S->AddOnDestroySessionCompleteDelegate_Handle(FOnDestroySessionCompleteDelegate::CreateUObject(this,&UZSNet::OnDestroyed));
  if(!S->DestroySession(NAME_GameSession)){S->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle); CreateNow();}
  return;
 }
 CreateNow();
}

void UZSNet::CreateNow(){
 IOnlineSessionPtr S=Sessions();
 if(!S){bBusy=false; return;}
 FOnlineSessionSettings Settings;
 Settings.bIsLANMatch=ServiceName()==TEXT("LAN");
 Settings.NumPublicConnections=MaxPlayers;
 Settings.bShouldAdvertise=true;
 Settings.bAllowJoinInProgress=true;
 Settings.bAllowInvites=true;
 Settings.bUsesPresence=true;           // shows in the Steam friends list, "Join game" works
 Settings.bAllowJoinViaPresence=true;
 Settings.bUseLobbiesIfAvailable=true;  // Steam lobbies
 Settings.Set(GameKey,FString(GameValue),EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
 CreateHandle=S->AddOnCreateSessionCompleteDelegate_Handle(FOnCreateSessionCompleteDelegate::CreateUObject(this,&UZSNet::OnCreated));
 if(!S->CreateSession(0,NAME_GameSession,Settings)){
  S->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
  bBusy=false;
  SetStatus(TEXT("Couldn't start a game. Is Steam running?"));
 }
}

void UZSNet::OnCreated(FName Name,bool bOk){
 if(IOnlineSessionPtr S=Sessions()) S->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
 bBusy=false;
 if(!bOk){SetStatus(TEXT("Couldn't start a game. Is Steam running?")); return;}
 SetStatus(FString::Printf(TEXT("Hosting on %s. Friends can join from the menu or your Steam profile."),*ServiceName()));
 FeedLines.Reset();
 // Reopen the map as a listen server: friends connect to this game.
 UGameplayStatics::OpenLevel(GetGameInstance(),FName(MapPath),true,TEXT("listen"));
}

// ---------------------------------------------------------------------------------------------
// Join

void UZSNet::Join(){
 IOnlineSessionPtr S=Sessions();
 if(!S){SetStatus(TEXT("Online play isn't available (no online subsystem).")); return;}
 if(bBusy) return;
 bBusy=true;
 SetStatus(TEXT("Looking for a game..."));
 Search=MakeShared<FOnlineSessionSearch>();
 Search->bIsLanQuery=ServiceName()==TEXT("LAN");
 // Steam's test app 480 is shared by many developers, so ask for plenty and keep only ours.
 Search->MaxSearchResults=200;
 Search->QuerySettings.Set(SEARCH_LOBBIES,true,EOnlineComparisonOp::Equals);
 Search->QuerySettings.Set(GameKey,FString(GameValue),EOnlineComparisonOp::Equals);
 FindHandle=S->AddOnFindSessionsCompleteDelegate_Handle(FOnFindSessionsCompleteDelegate::CreateUObject(this,&UZSNet::OnFound));
 if(!S->FindSessions(0,Search.ToSharedRef())){
  S->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
  bBusy=false;
  SetStatus(TEXT("Couldn't search for games. Is Steam running?"));
 }
}

void UZSNet::OnFound(bool bOk){
 if(IOnlineSessionPtr S=Sessions()) S->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
 if(!bOk||!Search.IsValid()){bBusy=false; SetStatus(TEXT("Search failed. Try again.")); return;}
 for(const FOnlineSessionSearchResult& R:Search->SearchResults){
  FString Value;
  if(!R.IsValid()||!R.Session.SessionSettings.Get(GameKey,Value)||Value!=GameValue) continue;
  if(R.Session.NumOpenPublicConnections<=0) continue;
  JoinResult(R);
  return;
 }
 bBusy=false;
 SetStatus(TEXT("No game found. Ask your friend to press HOST first, then try again."));
}

void UZSNet::JoinResult(const FOnlineSessionSearchResult& Result){
 IOnlineSessionPtr S=Sessions();
 if(!S){bBusy=false; return;}
 bBusy=true;
 SetStatus(FString::Printf(TEXT("Joining %s's game..."),*Result.Session.OwningUserName));
 // Leaving any old session first would need another round trip; Steam allows one lobby at a
 // time, so drop ours if we still have one.
 if(S->GetNamedSession(NAME_GameSession)) S->DestroySession(NAME_GameSession);
 JoinHandle=S->AddOnJoinSessionCompleteDelegate_Handle(FOnJoinSessionCompleteDelegate::CreateUObject(this,&UZSNet::OnJoined));
 if(!S->JoinSession(0,NAME_GameSession,Result)){
  S->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
  bBusy=false;
  SetStatus(TEXT("Couldn't join that game."));
 }
}

void UZSNet::OnJoined(FName Name,EOnJoinSessionCompleteResult::Type Result){
 IOnlineSessionPtr S=Sessions();
 if(S) S->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
 bBusy=false;
 FString Url;
 if(Result!=EOnJoinSessionCompleteResult::Success||!S||!S->GetResolvedConnectString(NAME_GameSession,Url)){
  SetStatus(Result==EOnJoinSessionCompleteResult::SessionIsFull?TEXT("That game is full."):TEXT("Couldn't join that game."));
  return;
 }
 UGameInstance* GI=GetGameInstance();
 APlayerController* PC=GI?GI->GetFirstLocalPlayerController():nullptr;
 if(!PC){SetStatus(TEXT("Couldn't join that game.")); return;}
 SetStatus(TEXT("Connecting..."));
 FeedLines.Reset();
 PC->ClientTravel(Url,TRAVEL_Absolute);
}

void UZSNet::OnInviteAccepted(const bool bOk,const int32 ControllerId,FUniqueNetIdPtr UserId,const FOnlineSessionSearchResult& Invite){
 // Accepting a Steam invite (or "Join game" in the friends list) lands here.
 if(!bOk||!Invite.IsValid()){SetStatus(TEXT("That invite didn't work.")); return;}
 JoinResult(Invite);
}

// ---------------------------------------------------------------------------------------------
// Leave

void UZSNet::Leave(){
 IOnlineSessionPtr S=Sessions();
 if(S&&S->GetNamedSession(NAME_GameSession)){
  AfterDestroy=2;
  DestroyHandle=S->AddOnDestroySessionCompleteDelegate_Handle(FOnDestroySessionCompleteDelegate::CreateUObject(this,&UZSNet::OnDestroyed));
  if(S->DestroySession(NAME_GameSession)) return;
  S->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
 }
 BackToSolo();
}

void UZSNet::OnDestroyed(FName Name,bool bOk){
 if(IOnlineSessionPtr S=Sessions()) S->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
 const int32 Next=AfterDestroy;
 AfterDestroy=0;
 if(Next==1) CreateNow();
 else if(Next==2) BackToSolo();
}

void UZSNet::BackToSolo(){
 bBusy=false;
 SetStatus(TEXT("Left the online game."));
 FeedLines.Reset();
 UGameplayStatics::OpenLevel(GetGameInstance(),FName(MapPath),true);
}

void UZSNet::OnTravelFailure(UWorld* World,ETravelFailure::Type Kind,const FString& Error){
 SetStatus(FString::Printf(TEXT("Couldn't reach that game: %s"),*Error));
 bBusy=false;
 if(IOnlineSessionPtr S=Sessions()) if(S->GetNamedSession(NAME_GameSession)) S->DestroySession(NAME_GameSession);
}

void UZSNet::OnNetworkFailure(UWorld* World,UNetDriver* Driver,ENetworkFailure::Type Kind,const FString& Error){
 // The host quit or the connection dropped: the engine sends us back to the default map (the
 // solo game, menu open) on its own; clear the session so HOST / JOIN work again.
 SetStatus(Kind==ENetworkFailure::ConnectionLost||Kind==ENetworkFailure::ConnectionTimeout
  ?FString(TEXT("The host left or the connection dropped. You're back in a solo game."))
  :FString::Printf(TEXT("Connection lost: %s"),*Error));
 bBusy=false;
 if(IOnlineSessionPtr S=Sessions()) if(S->GetNamedSession(NAME_GameSession)) S->DestroySession(NAME_GameSession);
}

void UZSNet::AddPing(const FVector& At,uint8 Kind,const FString& Who){
 const UWorld* W=GetGameInstance()?GetGameInstance()->GetWorld():nullptr;
 const double Now=W?W->GetTimeSeconds():0;
 PingList.RemoveAll([Now](const FPing& P){return Now-P.Time>PingSeconds||P.Time>Now;});
 // One live ping per person: a new one replaces theirs.
 PingList.RemoveAll([&Who](const FPing& P){return P.Who==Who;});
 FPing P; P.At=At; P.Kind=Kind; P.Who=Who; P.Time=Now;
 PingList.Add(P);
 AddFeed(FString::Printf(TEXT("%s:  %s"),*Who,PingName(Kind)));
}
