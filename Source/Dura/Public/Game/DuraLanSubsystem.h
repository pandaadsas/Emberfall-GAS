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
template <typename ItemType> class SListView;

UCLASS()
class DURA_API UDuraLanSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    void Host();
    void Join(const FString& Address);
    void Leave();

private:
    enum class EState { Idle, Hosting, Joining, InMatch, Returning };
    struct FDiscovery;

    struct FRoom
    {
        FGuid Id;
        FString Address;
        int32 Players = 0;
    };

    void OnMapLoaded(UWorld* World);
    void OnNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type FailureType, const FString& Error);
    void OnTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& Error);
    void SetLanFrameRateLimit(bool bEnabled);
    void ConnectToRoom(const FString& Address);
    void StartAdvertising(UWorld* World);
    void RefreshRooms();
    void StopDiscovery();
    void PollDiscovery();
    bool SendRoomQuery();
    TSharedRef<SWidget> BuildRoomBrowser();
    void ShowPanel(bool bInMatch);
    void RemovePanel();
    FText GetHostAddress(UWorld* World) const;

    EState State = EState::Idle;
    bool bHasLanFrameRateLimit = false;
    bool bBrowsingRooms = false;
    FText Status;
    FText RoomSearchStatus;
    FString LastAddress;
    TSharedPtr<FDiscovery> Discovery;
    FTimerHandle DiscoveryTimer;
    TArray<TSharedPtr<FRoom>> Rooms;
    TSharedPtr<SListView<TSharedPtr<FRoom>>> RoomList;
    TWeakObjectPtr<UGameViewportClient> PanelViewport;
    TSharedPtr<SWidget> Panel;
};
