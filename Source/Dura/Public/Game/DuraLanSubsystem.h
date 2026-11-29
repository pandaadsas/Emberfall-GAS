// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/TimerHandle.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "DuraLanSubsystem.generated.h"

class SWidget;
class UGameViewportClient;
class UNetDriver;
namespace UE::GameFeatures { struct FResult; }
template <typename ItemType> class SListView;

UCLASS(Config=Game)
class DURA_API UDuraLanSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    void Host(FName MatchName = NAME_None);
    void FindRooms();
    void Join(const FString& Address);
    void Leave();
    void SetDungeon2Enabled(bool bEnabled);

private:
    enum class EState { Idle, Hosting, Joining, InMatch, Returning };
    struct FDiscovery;

    struct FMatchOption
    {
        FName Name;
        FGuid Id;
        FText DisplayName;
        FString MapName;
    };

    struct FRoom
    {
        FGuid Id;
        FString Address;
        int32 Players = 0;
        int32 MaxPlayers = 0;
        TSharedPtr<FMatchOption> Match;
    };

    void OnMapLoaded(UWorld* World);
    void OnNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type FailureType, const FString& Error);
    void OnTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& Error);
    void SetLanFrameRateLimit(bool bEnabled);
    void ConnectToRoom(const FString& Address);
    void OnDungeon2FeatureChanged(const UE::GameFeatures::FResult& Result, bool bEnabled);
    void StartAdvertising(UWorld* World);
    void RefreshRooms();
    void StopDiscovery();
    void PollDiscovery();
    bool SendRoomQuery();
    TSharedRef<SWidget> BuildRoomBrowser();
    static TArray<TSharedPtr<FMatchOption>> GetMatchOptions();
    void ShowPanel(bool bInMatch);
    void RemovePanel();
    FText GetHostAddress(UWorld* World) const;

    EState State = EState::Idle;
    bool bHasLanFrameRateLimit = false;
    bool bBrowsingRooms = false;
    bool bChangingDungeon2Feature = false;
    FText Status;
    FText RoomSearchStatus;
    FString LastAddress;
    UPROPERTY(Config)
    FName DefaultMatch;
    FName SelectedHostMatch;
    TArray<TSharedPtr<FMatchOption>> HostOptions;
    TSharedPtr<FDiscovery> Discovery;
    FTimerHandle DiscoveryTimer;
    TArray<TSharedPtr<FRoom>> Rooms;
    TSharedPtr<SListView<TSharedPtr<FRoom>>> RoomList;
    TWeakObjectPtr<UGameViewportClient> PanelViewport;
    TSharedPtr<SWidget> Panel;
};
