// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#include "Game/DuraLanSubsystem.h"

#include "Dura/DuraLogChannels.h"
#include "DuraAssetManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/DuraGameModeBase.h"
#include "Game/DuraLanMatchDefinition.h"
#include "GameFeaturePluginOperationResult.h"
#include "GameFeaturesSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/NetworkVersion.h"
#include "Misc/PackageName.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"

#define LOCTEXT_NAMESPACE "DuraLan"

namespace
{
    constexpr int32 DefaultPort = 7777;
    constexpr uint16 RoomDiscoveryPort = 17777;
    constexpr uint32 RoomProtocol = 0x44555202; // DUR followed by the protocol version.
    constexpr int32 RoomQuerySize = 12;
    constexpr int32 RoomReplySize = RoomQuerySize + 16 + 16 + 2 + 1 + 1;
    constexpr int32 MaxRooms = 64;
    constexpr float DiscoveryPollInterval = 0.05f;
    constexpr double SearchDuration = 1.2;
    constexpr double QueryRetryDelay = 0.4;
    constexpr float LanMaxFrameRate = 60.f;
    const FName LanFrameRateLimitTag(TEXT("Dura.Lan.FrameRateLimit"));
    constexpr TCHAR Dungeon2Feature[] = TEXT("DuraDungeon2");
    const FName Dungeon2Match(TEXT("DA_LanDungeon2"));

    bool IsMainMenu(UWorld* World)
    {
        return World && UGameplayStatics::GetCurrentLevelName(World) == TEXT("MainMenu");
    }

    bool IsDungeon2Enabled()
    {
        return UGameFeaturesSubsystem::Get().IsGameFeaturePluginActiveByName(Dungeon2Feature)
            && UDuraAssetManager::Get().FindFeatureMatch(Dungeon2Match);
    }

    TArray<uint8> MakeRoomQuery(uint32 Nonce)
    {
        TArray<uint8> Packet;
        FMemoryWriter Writer(Packet);
        Writer.SetByteSwapping(PLATFORM_LITTLE_ENDIAN);
        uint32 Protocol = RoomProtocol;
        uint32 NetworkVersion = FNetworkVersion::GetLocalNetworkVersion();
        Writer << Protocol << NetworkVersion << Nonce;
        return Packet;
    }

    FUniqueSocket OpenRoomSocket(uint16 Port)
    {
        ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
        if (!Sockets)
        {
            return nullptr;
        }

        FUniqueSocket Socket = Sockets->CreateUniqueSocket(NAME_DGram, TEXT("Dura LAN room discovery"), FNetworkProtocolTypes::IPv4);
        const TSharedRef<FInternetAddr> BindAddress = Sockets->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
        BindAddress->SetAnyAddress();
        BindAddress->SetPort(Port);
        if (!Socket || !Socket->SetNonBlocking() || (Port == 0 && !Socket->SetBroadcast()) || !Socket->Bind(*BindAddress))
        {
            UE_LOG(LogDura, Warning, TEXT("LAN discovery could not open UDP port %u: %s"), Port, Sockets->GetSocketError());
            return nullptr;
        }
        return Socket;
    }

    bool NormalizeAddress(const FString& Input, FString& Address)
    {
        const FString Trimmed = Input.TrimStartAndEnd();
        FString IP = Trimmed;
        FString PortText;
        int32 Port = DefaultPort;
        if (Trimmed.Split(TEXT(":"), &IP, &PortText)
            && (!LexTryParseString(Port, *PortText) || Port < 1 || Port > 65535))
        {
            return false;
        }

        FIPv4Address ParsedIP;
        if (!FIPv4Address::Parse(IP, ParsedIP) || ParsedIP == FIPv4Address::Any)
        {
            return false;
        }
        Address = FString::Printf(TEXT("%s:%d"), *ParsedIP.ToString(), Port);
        return true;
    }

#if !UE_BUILD_SHIPPING
    UDuraLanSubsystem* GetLanSubsystem(UWorld* World)
    {
        UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
        return Instance ? Instance->GetSubsystem<UDuraLanSubsystem>() : nullptr;
    }

    FAutoConsoleCommandWithWorldAndArgs HostCommand(TEXT("Dura.Lan.Host"), TEXT("Host the default LAN dungeon or pass its match asset name."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UDuraLanSubsystem* LAN = GetLanSubsystem(World); LAN && Args.Num() <= 1)
            {
                LAN->Host(Args.IsEmpty() ? NAME_None : FName(*Args[0]));
            }
        }));
    FAutoConsoleCommandWithWorld FindRoomsCommand(TEXT("Dura.Lan.FindRooms"), TEXT("Start a LAN room search and log its results."),
        FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
        {
            if (UDuraLanSubsystem* LAN = GetLanSubsystem(World)) LAN->FindRooms();
        }));
    FAutoConsoleCommandWithWorldAndArgs JoinCommand(TEXT("Dura.Lan.Join"), TEXT("Join a LAN room by IPv4 address."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UDuraLanSubsystem* LAN = GetLanSubsystem(World); LAN && Args.Num() == 1) LAN->Join(Args[0]);
        }));
    FAutoConsoleCommandWithWorld LeaveCommand(TEXT("Dura.Lan.Leave"), TEXT("Return from the LAN room to the main menu."),
        FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
        {
            if (UDuraLanSubsystem* LAN = GetLanSubsystem(World)) LAN->Leave();
        }));
    FAutoConsoleCommandWithWorldAndArgs Dungeon2Command(TEXT("Dura.Lan.Dungeon2"), TEXT("Enable (1) or disable (0) the Dungeon2 game feature in the main menu."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UDuraLanSubsystem* LAN = GetLanSubsystem(World); LAN && Args.Num() == 1
                && (Args[0] == TEXT("0") || Args[0] == TEXT("1")))
            {
                LAN->SetDungeon2Enabled(Args[0] == TEXT("1"));
            }
        }));
#endif
}

struct UDuraLanSubsystem::FDiscovery
{
    FUniqueSocket Socket;
    FGuid HostId;
    uint16 GamePort = 0;
    uint32 Nonce = 0;
    double SearchDeadline = 0.0;
    double RetryQueryAt = 0.0;
    TArray<TSharedPtr<FRoom>> FoundRooms;
    TArray<TSharedPtr<FMatchOption>> MatchOptions;
};

void UDuraLanSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UDuraLanSubsystem::OnMapLoaded);
    if (GEngine)
    {
        GEngine->OnNetworkFailure().AddUObject(this, &UDuraLanSubsystem::OnNetworkFailure);
        GEngine->OnTravelFailure().AddUObject(this, &UDuraLanSubsystem::OnTravelFailure);
    }
}

void UDuraLanSubsystem::Deinitialize()
{
    StopDiscovery();
    SetLanFrameRateLimit(false);
    RemovePanel();
    FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
    if (GEngine)
    {
        GEngine->OnNetworkFailure().RemoveAll(this);
        GEngine->OnTravelFailure().RemoveAll(this);
    }
    Super::Deinitialize();
}

void UDuraLanSubsystem::Host(FName MatchName)
{
    UWorld* World = GetWorld();
    if (State != EState::Idle || bChangingDungeon2Feature || !IsMainMenu(World))
    {
        return;
    }

    const UDuraLanMatchDefinition* Definition = UDuraAssetManager::Get().LoadLanMatchDefinition(MatchName.IsNone() ? DefaultMatch : MatchName);
    if (!Definition)
    {
        UE_LOG(LogDura, Display, TEXT("LAN match %s is unavailable"), *MatchName.ToString());
        Status = LOCTEXT("InvalidMatch", "未找到可用的联机地牢配置。");
        return;
    }

    State = EState::Hosting;
    StopDiscovery();
    SetLanFrameRateLimit(true);
    Status = LOCTEXT("Hosting", "正在创建房间…");
    const FString Options = FString::Printf(TEXT("listen?%s=%s"), ADuraGameModeBase::LanMatchOption, *Definition->GetName());
    UGameplayStatics::OpenLevelBySoftObjectPtr(World, Definition->Map, true, Options);
}

void UDuraLanSubsystem::SetDungeon2Enabled(bool bEnabled)
{
    if (State != EState::Idle || bChangingDungeon2Feature || !IsMainMenu(GetWorld()))
    {
        UE_LOG(LogDura, Display, TEXT("LAN Dungeon2 feature changes require the main menu and no active match"));
        return;
    }

    UGameFeaturesSubsystem& Features = UGameFeaturesSubsystem::Get();
    FString PluginURL;
    if (!Features.GetPluginURLByName(Dungeon2Feature, PluginURL))
    {
        Status = LOCTEXT("FeatureMissing", "未找到地牢二扩展。");
        UE_LOG(LogDura, Error, TEXT("LAN game feature %s is unavailable"), Dungeon2Feature);
        return;
    }

    bChangingDungeon2Feature = true;
    StopDiscovery();
    Status = bEnabled ? LOCTEXT("FeatureEnabling", "正在启用地牢二…") : LOCTEXT("FeatureDisabling", "正在停用地牢二…");
    const auto Complete = FGameFeaturePluginChangeStateComplete::CreateUObject(
        this, &UDuraLanSubsystem::OnDungeon2FeatureChanged, bEnabled);
    if (bEnabled)
    {
        Features.LoadAndActivateGameFeaturePlugin(PluginURL, Complete);
    }
    else
    {
        Features.DeactivateGameFeaturePlugin(PluginURL, Complete);
    }
}

void UDuraLanSubsystem::OnDungeon2FeatureChanged(const UE::GameFeatures::FResult& Result, bool bEnabled)
{
    bChangingDungeon2Feature = false;
    if (Result.HasError() || IsDungeon2Enabled() != bEnabled)
    {
        Status = LOCTEXT("FeatureChangeFailed", "地牢二扩展切换失败。");
        UE_LOG(LogDura, Error, TEXT("LAN Dungeon2 feature change failed: %s"), *Result.GetError());
        return;
    }

    Status = bEnabled ? LOCTEXT("FeatureEnabled", "已启用地牢二。") : LOCTEXT("FeatureDisabled", "已停用地牢二。");
    UE_LOG(LogDura, Display, TEXT("LAN Dungeon2 feature is %s"), bEnabled ? TEXT("active") : TEXT("inactive"));
    if (IsMainMenu(GetWorld()))
    {
        RemovePanel();
        ShowPanel(false);
        if (bBrowsingRooms)
        {
            RefreshRooms();
        }
    }
}

void UDuraLanSubsystem::FindRooms()
{
    if (State != EState::Idle || bChangingDungeon2Feature || !IsMainMenu(GetWorld()))
    {
        return;
    }

    if (!bBrowsingRooms)
    {
        bBrowsingRooms = true;
        RemovePanel();
        ShowPanel(false);
    }
    RefreshRooms();
}

void UDuraLanSubsystem::Join(const FString& Address)
{
    UWorld* World = GetWorld();
    if (State != EState::Idle || bChangingDungeon2Feature || !IsMainMenu(World))
    {
        return;
    }

    LastAddress = Address;
    FString NormalizedAddress;
    if (!NormalizeAddress(Address, NormalizedAddress))
    {
        Status = LOCTEXT("InvalidAddress", "请输入房主的 IPv4 地址，例如 192.168.1.20:7777。");
        return;
    }

    ConnectToRoom(NormalizedAddress);
}

void UDuraLanSubsystem::ConnectToRoom(const FString& Address)
{
    UWorld* World = GetWorld();
    if (State != EState::Idle || bChangingDungeon2Feature || !IsMainMenu(World))
    {
        return;
    }

    if (APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController(World))
    {
        StopDiscovery();
        State = EState::Joining;
        SetLanFrameRateLimit(true);
        Status = LOCTEXT("Connecting", "正在连接房主…");
        const FString JoinURL = IsDungeon2Enabled()
            ? FString::Printf(TEXT("%s?%s=%s"), *Address, ADuraGameModeBase::LanFeatureOption, Dungeon2Feature) : Address;
        PC->ClientTravel(JoinURL, TRAVEL_Absolute);
    }
    else
    {
        Status = LOCTEXT("JoinNoController", "当前无法连接。请稍后重试。");
    }
}

void UDuraLanSubsystem::Leave()
{
    if (State != EState::InMatch && State != EState::Joining)
    {
        return;
    }

    State = EState::Returning;
    StopDiscovery();
    Status = FText::GetEmpty();
    GetGameInstance()->ReturnToMainMenu();
}

void UDuraLanSubsystem::OnMapLoaded(UWorld* World)
{
    if (!World || World->GetGameInstance() != GetGameInstance() || World->WorldType != EWorldType::Game)
    {
        return;
    }

    StopDiscovery();
    RemovePanel();
    if (IsMainMenu(World))
    {
        SetLanFrameRateLimit(false);
        State = EState::Idle;
        ShowPanel(false);
        if (bBrowsingRooms && Status.IsEmpty())
        {
            RefreshRooms();
        }
        return;
    }

    const ADuraGameModeBase* GameMode = World->GetAuthGameMode<ADuraGameModeBase>();
    const bool bHostReady = World->IsNetMode(NM_ListenServer) && GameMode && GameMode->GetLanMatchDefinition();
    if ((State == EState::Hosting && bHostReady)
        || (State == EState::Joining && World->IsNetMode(NM_Client)))
    {
        State = EState::InMatch;
        Status = World->IsNetMode(NM_ListenServer) ? GetHostAddress(World) : LOCTEXT("Joined", "已加入局域网对局");
        if (World->IsNetMode(NM_ListenServer))
        {
            StartAdvertising(World);
        }
        UE_LOG(LogDura, Display, TEXT("LAN match ready on %s (%s)"), *World->GetMapName(),
            World->IsNetMode(NM_ListenServer) ? TEXT("host") : TEXT("client"));
        ShowPanel(true);
    }
    else if (State == EState::Hosting)
    {
        State = EState::Returning;
        Status = LOCTEXT("HostFailed", "创建房间失败。请确认地牢配置和游戏端口可用。");
        GetGameInstance()->ReturnToMainMenu();
    }
    else
    {
        SetLanFrameRateLimit(false);
        State = EState::Idle;
    }
}

void UDuraLanSubsystem::OnNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type FailureType, const FString& Error)
{
    const FWorldContext* Context = GetGameInstance()->GetWorldContext();
    const bool bOwnPendingDriver = Driver && Context && Context->PendingNetGame
        && Context->PendingNetGame->GetNetDriver() == Driver;
    if ((!World || World->GetGameInstance() != GetGameInstance()) && !bOwnPendingDriver)
    {
        return;
    }

    if (State == EState::Hosting || State == EState::Joining || State == EState::InMatch)
    {
        StopDiscovery();
        Status = FailureType == ENetworkFailure::PendingConnectionFailure
            ? LOCTEXT("JoinRefused", "加入失败。请确认房间有空位且两台电脑使用同一版本。")
            : LOCTEXT("ConnectionLost", "局域网连接失败或已断开。请检查房主地址和网络。");
        if (Error.Contains(ADuraGameModeBase::LanFeatureRequiredError))
        {
            Status = LOCTEXT("JoinFeatureRequired", "请先启用地牢二，再加入此房间。");
        }
        SetLanFrameRateLimit(false);
        State = EState::Idle;
    }
}

void UDuraLanSubsystem::OnTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& Error)
{
    if (World && World->GetGameInstance() == GetGameInstance()
        && (State == EState::Hosting || State == EState::Joining))
    {
        Status = LOCTEXT("TravelFailed", "无法进入联机关卡。请确认两台电脑使用同一版本。");
        SetLanFrameRateLimit(false);
        State = EState::Idle;
    }
}

void UDuraLanSubsystem::SetLanFrameRateLimit(bool bEnabled)
{
    if (bEnabled == bHasLanFrameRateLimit)
    {
        return;
    }

    IConsoleVariable* MaxFPS = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"));
    if (!MaxFPS)
    {
        return;
    }

    if (!bEnabled)
    {
        MaxFPS->Unset(ECVF_SetByTemp, LanFrameRateLimitTag);
        bHasLanFrameRateLimit = false;
        return;
    }

    const UWorld* World = GetWorld();
    if (!World || World->WorldType != EWorldType::Game)
    {
        return;
    }

    // Leave GPU time for the listen server when another game window has focus.
    const float CurrentLimit = MaxFPS->GetFloat();
    if (CurrentLimit <= 0.f || CurrentLimit > LanMaxFrameRate)
    {
        MaxFPS->Set(LanMaxFrameRate, ECVF_SetByTemp, LanFrameRateLimitTag);
        bHasLanFrameRateLimit = true;
    }
}

void UDuraLanSubsystem::StartAdvertising(UWorld* World)
{
    UNetDriver* Driver = World->GetNetDriver();
    const TSharedPtr<const FInternetAddr> Address = Driver ? Driver->GetLocalAddr() : nullptr;
    const int32 Port = Address ? Address->GetPort() : 0;
    FUniqueSocket Socket = Port > 0 && Port <= MAX_uint16 ? OpenRoomSocket(RoomDiscoveryPort) : nullptr;
    if (!Socket)
    {
        Status = FText::Format(LOCTEXT("AdvertiseFailed", "无法在房间列表显示。可通过 IPv4 加入。\n{0}"), Status);
        return;
    }

    Discovery = MakeShared<FDiscovery>();
    Discovery->Socket = MoveTemp(Socket);
    Discovery->HostId = FGuid::NewGuid();
    Discovery->GamePort = static_cast<uint16>(Port);
    GetGameInstance()->GetTimerManager().SetTimer(DiscoveryTimer, this, &UDuraLanSubsystem::PollDiscovery, DiscoveryPollInterval, true);
    UE_LOG(LogDura, Display, TEXT("LAN discovery listening on UDP %u for game port %d"), RoomDiscoveryPort, Port);
}

void UDuraLanSubsystem::RefreshRooms()
{
    if (State != EState::Idle || !bBrowsingRooms || Discovery)
    {
        return;
    }

    if (RoomList)
    {
        RoomList->ClearSelection();
        RoomList->RequestListRefresh();
    }
    Rooms.Reset();
    Status = FText::GetEmpty();
    RoomSearchStatus = LOCTEXT("Searching", "正在搜索局域网房间…");

    Discovery = MakeShared<FDiscovery>();
    Discovery->MatchOptions = GetMatchOptions();
    Discovery->Socket = OpenRoomSocket(0);
    Discovery->Nonce = FGuid::NewGuid().A;
    if (!Discovery->Socket || !SendRoomQuery())
    {
        StopDiscovery();
        RoomSearchStatus = LOCTEXT("SearchFailed", "搜索失败。请检查网络后刷新，也可返回后通过 IPv4 加入。");
        return;
    }

    const double Now = FPlatformTime::Seconds();
    Discovery->SearchDeadline = Now + SearchDuration;
    Discovery->RetryQueryAt = Now + QueryRetryDelay;
    GetGameInstance()->GetTimerManager().SetTimer(DiscoveryTimer, this, &UDuraLanSubsystem::PollDiscovery, DiscoveryPollInterval, true);
}

void UDuraLanSubsystem::StopDiscovery()
{
    if (DiscoveryTimer.IsValid())
    {
        GetGameInstance()->GetTimerManager().ClearTimer(DiscoveryTimer);
    }
    Discovery.Reset();
}

bool UDuraLanSubsystem::SendRoomQuery()
{
    ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
    const TSharedRef<FInternetAddr> Destination = Sockets->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
    Destination->SetBroadcastAddress();
    Destination->SetPort(RoomDiscoveryPort);

    const TArray<uint8> Packet = MakeRoomQuery(Discovery->Nonce);
    int32 Sent = 0;
    const bool bBroadcastSent = Discovery->Socket->SendTo(Packet.GetData(), Packet.Num(), Sent, *Destination) && Sent == Packet.Num();

    // Loopback makes local dual-instance play independent of adapter broadcast behavior.
    Destination->SetLoopbackAddress();
    Destination->SetPort(RoomDiscoveryPort);
    const bool bLoopbackSent = Discovery->Socket->SendTo(Packet.GetData(), Packet.Num(), Sent, *Destination) && Sent == Packet.Num();
    return bBroadcastSent || bLoopbackSent;
}

void UDuraLanSubsystem::PollDiscovery()
{
    if (!Discovery)
    {
        return;
    }

    const bool bHosting = Discovery->HostId.IsValid();
    UWorld* World = GetWorld();
    ADuraGameModeBase* GameMode = bHosting && World ? Cast<ADuraGameModeBase>(World->GetAuthGameMode()) : nullptr;
    const UDuraLanMatchDefinition* Definition = GameMode ? GameMode->GetLanMatchDefinition() : nullptr;
    if (bHosting && !Definition)
    {
        StopDiscovery();
        return;
    }

    ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
    const TSharedRef<FInternetAddr> Sender = Sockets->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
    const uint32 LocalNetworkVersion = FNetworkVersion::GetLocalNetworkVersion();
    for (int32 Index = 0; Index < 64; ++Index)
    {
        uint8 Buffer[RoomReplySize + 1];
        int32 BytesRead = 0;
        if (!Discovery->Socket->RecvFrom(Buffer, sizeof(Buffer), BytesRead, *Sender))
        {
            break;
        }
        if (BytesRead != (bHosting ? RoomQuerySize : RoomReplySize))
        {
            continue;
        }

        FMemoryReaderView Reader(MakeArrayView(Buffer, BytesRead));
        Reader.SetByteSwapping(PLATFORM_LITTLE_ENDIAN);
        uint32 Protocol = 0;
        uint32 NetworkVersion = 0;
        uint32 Nonce = 0;
        Reader << Protocol << NetworkVersion << Nonce;
        if (Protocol != RoomProtocol || NetworkVersion != LocalNetworkVersion)
        {
            continue;
        }

        if (bHosting)
        {
            TArray<uint8> Reply(Buffer, BytesRead);
            FMemoryWriter Writer(Reply);
            Writer.SetByteSwapping(PLATFORM_LITTLE_ENDIAN);
            Writer.Seek(Reply.Num());
            FGuid MatchId = Definition->MatchId;
            uint8 Capacity = static_cast<uint8>(Definition->MaxPlayers);
            uint8 Players = static_cast<uint8>(FMath::Clamp(GameMode->GetNumPlayers(), 1, Definition->MaxPlayers));
            Writer << Discovery->HostId << MatchId << Discovery->GamePort << Players << Capacity;
            int32 Sent = 0;
            Discovery->Socket->SendTo(Reply.GetData(), Reply.Num(), Sent, *Sender);
            continue;
        }

        if (Sender->GetPort() != RoomDiscoveryPort || Nonce != Discovery->Nonce)
        {
            continue;
        }
        FGuid Id;
        FGuid MatchId;
        uint16 Port = 0;
        uint8 Players = 0;
        uint8 Capacity = 0;
        Reader << Id << MatchId << Port << Players << Capacity;
        if (Reader.IsError() || !Id.IsValid() || Port == 0 || Players == 0 || Players > Capacity
            || Capacity > UDuraLanMatchDefinition::MaxSupportedPlayers)
        {
            continue;
        }

        const TSharedPtr<FMatchOption>* Match = Discovery->MatchOptions.FindByPredicate(
            [&MatchId](const TSharedPtr<FMatchOption>& Candidate) { return Candidate->Id == MatchId; });
        if (!Match)
        {
            continue;
        }

        const FString IP = Sender->ToString(false);
        const FString Address = FString::Printf(TEXT("%s:%u"), *IP, Port);
        TArray<TSharedPtr<FRoom>>& FoundRooms = Discovery->FoundRooms;
        TSharedPtr<FRoom>* Existing = FoundRooms.FindByPredicate([&Id](const TSharedPtr<FRoom>& Room) { return Room->Id == Id; });
        if (Existing)
        {
            // Prefer the local route for a host that also replied through a broadcast adapter.
            if (IP.StartsWith(TEXT("127.")))
            {
                (*Existing)->Address = Address;
            }
            (*Existing)->Players = Players;
            (*Existing)->MaxPlayers = Capacity;
            (*Existing)->Match = *Match;
        }
        else if (FoundRooms.Num() < MaxRooms)
        {
            FoundRooms.Add(MakeShared<FRoom>(FRoom{Id, Address, Players, Capacity, *Match}));
        }
    }

    if (bHosting)
    {
        return;
    }

    const double Now = FPlatformTime::Seconds();
    if (Now >= Discovery->SearchDeadline)
    {
        Rooms = MoveTemp(Discovery->FoundRooms);
        StopDiscovery();
        Rooms.Sort([](const TSharedPtr<FRoom>& A, const TSharedPtr<FRoom>& B) { return A->Address < B->Address; });
        RoomSearchStatus = Rooms.IsEmpty() ? LOCTEXT("NoRooms", "没有找到房间。请确认房主已创建房间后刷新。") : FText::GetEmpty();
        if (RoomList)
        {
            RoomList->RequestListRefresh();
        }
        UE_LOG(LogDura, Display, TEXT("LAN room search completed: %d room(s)"), Rooms.Num());
        for (const TSharedPtr<FRoom>& Room : Rooms)
        {
            UE_LOG(LogDura, Display, TEXT("LAN room %s [%s]: %d/%d players"),
                *Room->Address, *Room->Match->MapName, Room->Players, Room->MaxPlayers);
        }
    }
    else if (Now >= Discovery->RetryQueryAt)
    {
        SendRoomQuery();
        Discovery->RetryQueryAt = Now + QueryRetryDelay;
    }
}

FText UDuraLanSubsystem::GetHostAddress(UWorld* World) const
{
    UNetDriver* Driver = World->GetNetDriver();
    const TSharedPtr<const FInternetAddr> LocalAddress = Driver ? Driver->GetLocalAddr() : nullptr;
    const int32 Port = LocalAddress ? LocalAddress->GetPort() : DefaultPort;
    ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
    TArray<TSharedPtr<FInternetAddr>> Adapters;
    if (Sockets)
    {
        Sockets->GetLocalAdapterAddresses(Adapters);
    }

    TArray<FString> Addresses;
    for (const TSharedPtr<FInternetAddr>& Adapter : Adapters)
    {
        FIPv4Address IPv4;
        if (Adapter && FIPv4Address::Parse(Adapter->ToString(false), IPv4)
            && IPv4 != FIPv4Address::Any && IPv4.A != 127 && IPv4.A != 169)
        {
            Addresses.AddUnique(FString::Printf(TEXT("%s:%d"), *IPv4.ToString(), Port));
        }
    }

    if (Addresses.IsEmpty())
    {
        return FText::Format(LOCTEXT("Port", "房间已开启 · UDP {0}"), FText::AsNumber(Port, &FNumberFormattingOptions::DefaultNoGrouping()));
    }
    return FText::Format(LOCTEXT("HostAddress", "房主地址：{0}"), FText::FromString(FString::Join(Addresses, TEXT("\n"))));
}

TArray<TSharedPtr<UDuraLanSubsystem::FMatchOption>> UDuraLanSubsystem::GetMatchOptions()
{
    const UDuraAssetManager& AssetManager = UDuraAssetManager::Get();
    TArray<FPrimaryAssetId> Ids;
    AssetManager.GetPrimaryAssetIdList(UDuraLanMatchDefinition::AssetType, Ids);
    Ids.Sort([](const FPrimaryAssetId& A, const FPrimaryAssetId& B) { return A.PrimaryAssetName.LexicalLess(B.PrimaryAssetName); });

    TArray<TSharedPtr<FMatchOption>> Options;
    for (const FPrimaryAssetId& Id : Ids)
    {
        if (const UDuraLanMatchDefinition* Definition = AssetManager.LoadLanMatchDefinition(Id.PrimaryAssetName))
        {
            Options.Add(MakeShared<FMatchOption>(FMatchOption{Id.PrimaryAssetName, Definition->MatchId,
                Definition->DisplayName, FPackageName::GetShortName(Definition->Map.ToSoftObjectPath().GetLongPackageName())}));
        }
    }
    return Options;
}

TSharedRef<SWidget> UDuraLanSubsystem::BuildRoomBrowser()
{
    const TWeakObjectPtr<UDuraLanSubsystem> WeakThis(this);
    const auto IsIdle = [WeakThis]()
    {
        return WeakThis.IsValid() && WeakThis->State == EState::Idle && !WeakThis->bChangingDungeon2Feature;
    };
    const auto GetSelection = [WeakThis]() -> TSharedPtr<FRoom>
    {
        if (!WeakThis.IsValid() || !WeakThis->RoomList)
        {
            return nullptr;
        }
        const TArray<TSharedPtr<FRoom>> Selection = WeakThis->RoomList->GetSelectedItems();
        return Selection.IsEmpty() ? nullptr : Selection[0];
    };
    const auto RoomColumns = [](const TSharedRef<SWidget>& Name, const TSharedRef<SWidget>& Map, const TSharedRef<SWidget>& Players)
    {
        return SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(2.f).Padding(8, 0, 6, 0)[Name]
            + SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 6, 0)[Map]
            + SHorizontalBox::Slot().FillWidth(1.f)[Players];
    };

    RoomList = SNew(SListView<TSharedPtr<FRoom>>)
        .ListItemsSource(&Rooms)
        .SelectionMode(ESelectionMode::Single)
        .IsEnabled_Lambda(IsIdle)
        .OnGenerateRow_Lambda([RoomColumns](TSharedPtr<FRoom> Room, const TSharedRef<STableViewBase>& Owner)
        {
            const FText PlayerCount = FText::Format(LOCTEXT("PlayerCount", "{0}/{1}"), Room->Players, Room->MaxPlayers);
            const FText Capacity = Room->Players >= Room->MaxPlayers
                ? FText::Format(LOCTEXT("FullCapacity", "{0} 满员"), PlayerCount) : PlayerCount;
            return SNew(STableRow<TSharedPtr<FRoom>>, Owner)
            .Padding(FMargin(0, 8))
            [
                RoomColumns(
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(Room->Match->DisplayName)]
                    + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Room->Address))],
                    SNew(STextBlock).Text(FText::FromString(Room->Match->MapName)),
                    SNew(STextBlock).Text(Capacity))
            ];
        });

    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
        [
            SNew(STextBlock).Text(LOCTEXT("FindRoomsTitle", "查找房间"))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 19))
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
        [
            RoomColumns(SNew(STextBlock).Text(LOCTEXT("RoomColumn", "房间")),
                SNew(STextBlock).Text(LOCTEXT("MapColumn", "地图")),
                SNew(STextBlock).Text(LOCTEXT("PlayersColumn", "人数")))
        ]
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(SBox).HeightOverride(180.f)[RoomList.ToSharedRef()]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 6)
        [
            SNew(STextBlock).AutoWrapText(true).Text_Lambda([WeakThis]()
            {
                if (!WeakThis.IsValid())
                {
                    return FText::GetEmpty();
                }
                return WeakThis->Status.IsEmpty() ? WeakThis->RoomSearchStatus : WeakThis->Status;
            })
        ]
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
            [
                SNew(SButton).Text(LOCTEXT("BackFromBrowser", "返回"))
                .IsEnabled_Lambda(IsIdle)
                .OnClicked_Lambda([WeakThis]()
                {
                    if (WeakThis.IsValid())
                    {
                        WeakThis->StopDiscovery();
                        WeakThis->bBrowsingRooms = false;
                        WeakThis->Status = FText::GetEmpty();
                        WeakThis->RemovePanel();
                        WeakThis->ShowPanel(false);
                    }
                    return FReply::Handled();
                })
            ]
            + SHorizontalBox::Slot().AutoWidth()
            [
                SNew(SButton).Text(LOCTEXT("RefreshRooms", "刷新"))
                .IsEnabled_Lambda([IsIdle, WeakThis]() { return IsIdle() && !WeakThis->Discovery; })
                .OnClicked_Lambda([WeakThis]()
                {
                    if (WeakThis.IsValid()) WeakThis->RefreshRooms();
                    return FReply::Handled();
                })
            ]
            + SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right)
            [
                SNew(SButton).Text(LOCTEXT("JoinSelected", "加入选中房间"))
                .IsEnabled_Lambda([IsIdle, GetSelection]()
                {
                    const TSharedPtr<FRoom> Room = GetSelection();
                    return IsIdle() && Room && Room->Players < Room->MaxPlayers;
                })
                .OnClicked_Lambda([WeakThis, GetSelection]()
                {
                    const TSharedPtr<FRoom> Room = GetSelection();
                    if (WeakThis.IsValid() && Room && Room->Players < Room->MaxPlayers)
                    {
                        UE_LOG(LogDura, Display, TEXT("Joining LAN room from browser: %s"), *Room->Address);
                        WeakThis->ConnectToRoom(Room->Address);
                    }
                    return FReply::Handled();
                })
            ]
        ];
}

void UDuraLanSubsystem::ShowPanel(bool bInMatch)
{
    UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
    if (!Viewport || !FSlateApplication::IsInitialized())
    {
        return;
    }

    const TWeakObjectPtr<UDuraLanSubsystem> WeakThis(this);
    const auto ReadStatus = [WeakThis]()
    {
        return WeakThis.IsValid() ? WeakThis->Status : FText::GetEmpty();
    };
    const auto IsIdle = [WeakThis]()
    {
        return WeakThis.IsValid() && WeakThis->State == EState::Idle && !WeakThis->bChangingDungeon2Feature;
    };

    const bool bShowBrowser = !bInMatch && bBrowsingRooms;
    TSharedRef<SVerticalBox> Content = SNew(SVerticalBox);
    if (bShowBrowser)
    {
        Content->AddSlot().AutoHeight()[BuildRoomBrowser()];
    }
    else if (!bInMatch)
    {
        HostOptions = GetMatchOptions();
        if (SelectedHostMatch.IsNone())
        {
            SelectedHostMatch = DefaultMatch;
        }
        const auto GetSelectedMatch = [WeakThis]() -> TSharedPtr<FMatchOption>
        {
            if (WeakThis.IsValid())
            {
                const TSharedPtr<FMatchOption>* Match = WeakThis->HostOptions.FindByPredicate(
                    [WeakThis](const TSharedPtr<FMatchOption>& Option) { return Option->Name == WeakThis->SelectedHostMatch; });
                if (Match)
                {
                    return *Match;
                }
            }
            return nullptr;
        };
        if (!GetSelectedMatch() && !HostOptions.IsEmpty())
        {
            SelectedHostMatch = HostOptions[0]->Name;
        }

        const TSharedRef<SEditableTextBox> AddressBox = SNew(SEditableTextBox)
            .HintText(LOCTEXT("AddressHint", "房主 IPv4 地址"))
            .Text(FText::FromString(LastAddress))
            .IsEnabled_Lambda(IsIdle);

        Content->AddSlot().AutoHeight().Padding(0, 0, 0, 9)
        [
            SNew(STextBlock).Text(LOCTEXT("Title", "局域网双人"))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
        ];
        Content->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
        [
            SNew(SButton)
            .Text_Lambda([]()
            {
                return IsDungeon2Enabled() ? LOCTEXT("DisableDungeon2", "停用地牢二扩展") : LOCTEXT("EnableDungeon2", "启用地牢二扩展");
            })
            .IsEnabled_Lambda(IsIdle)
            .OnClicked_Lambda([WeakThis]()
            {
                if (WeakThis.IsValid()) WeakThis->SetDungeon2Enabled(!IsDungeon2Enabled());
                return FReply::Handled();
            })
        ];
        if (HostOptions.Num() > 1)
        {
            Content->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
            [
                SNew(SComboBox<TSharedPtr<FMatchOption>>)
                .OptionsSource(&HostOptions)
                .InitiallySelectedItem(GetSelectedMatch())
                .IsEnabled_Lambda(IsIdle)
                .OnGenerateWidget_Lambda([](TSharedPtr<FMatchOption> Match)
                {
                    return SNew(STextBlock).Text(Match->DisplayName);
                })
                .OnSelectionChanged_Lambda([WeakThis](TSharedPtr<FMatchOption> Match, ESelectInfo::Type)
                {
                    if (WeakThis.IsValid() && Match)
                    {
                        WeakThis->SelectedHostMatch = Match->Name;
                    }
                })
                [
                    SNew(STextBlock).Text_Lambda([GetSelectedMatch]()
                    {
                        const TSharedPtr<FMatchOption> Match = GetSelectedMatch();
                        return Match ? Match->DisplayName : FText::GetEmpty();
                    })
                ]
            ];
        }
        Content->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[AddressBox];
        Content->AddSlot().AutoHeight()
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0)
            [
                SNew(SButton).Text(LOCTEXT("HostButton", "创建房间"))
                .IsEnabled_Lambda(IsIdle)
                .OnClicked_Lambda([WeakThis]()
                {
                    if (WeakThis.IsValid()) WeakThis->Host(WeakThis->SelectedHostMatch);
                    return FReply::Handled();
                })
            ]
            + SHorizontalBox::Slot().FillWidth(1).Padding(4, 0, 0, 0)
            [
                SNew(SButton).Text(LOCTEXT("JoinButton", "加入房间"))
                .IsEnabled_Lambda(IsIdle)
                .OnClicked_Lambda([WeakThis, AddressBox]()
                {
                    if (WeakThis.IsValid()) WeakThis->Join(AddressBox->GetText().ToString());
                    return FReply::Handled();
                })
            ]
        ];
        Content->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
        [
            SNew(SButton).Text(LOCTEXT("FindRoomsButton", "查找房间"))
            .IsEnabled_Lambda(IsIdle)
            .OnClicked_Lambda([WeakThis, AddressBox]()
            {
                if (WeakThis.IsValid())
                {
                    WeakThis->LastAddress = AddressBox->GetText().ToString();
                    WeakThis->FindRooms();
                }
                return FReply::Handled();
            })
        ];
    }

    if (!bShowBrowser)
    {
        Content->AddSlot().AutoHeight().Padding(0, bInMatch ? 0 : 6, 0, 0)
        [
            SNew(STextBlock).AutoWrapText(true).Text_Lambda(ReadStatus)
            .Visibility_Lambda([ReadStatus]()
            {
                return ReadStatus().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible;
            })
        ];
    }
    Content->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
    [
        SNew(SButton).Text(bInMatch ? LOCTEXT("LeaveButton", "离开对局") : LOCTEXT("CancelJoin", "取消连接"))
        .Visibility_Lambda([WeakThis, bInMatch]()
        {
            return bInMatch || (WeakThis.IsValid() && WeakThis->State == EState::Joining)
                ? EVisibility::Visible : EVisibility::Collapsed;
        })
        .OnClicked_Lambda([WeakThis]()
        {
            if (WeakThis.IsValid()) WeakThis->Leave();
            return FReply::Handled();
        })
    ];

    const TSharedRef<SOverlay> Overlay = SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible);
    if (bShowBrowser)
    {
        Overlay->AddSlot()
        [
            SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.64f))
        ];
    }
    Overlay->AddSlot().HAlign(bShowBrowser ? HAlign_Center : HAlign_Right)
        .VAlign(bShowBrowser ? VAlign_Center : VAlign_Top).Padding(24, 28)
        [
            SNew(SBox).WidthOverride(bShowBrowser ? 456.f : 264.f)
            [
                SNew(SBorder)
                .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                .BorderBackgroundColor(FLinearColor(0.026f, 0.019f, 0.016f, 0.94f))
                .Padding(12.f)
                [
                    Content
                ]
            ]
        ];
    Panel = Overlay;
    PanelViewport = Viewport;
    Viewport->AddViewportWidgetContent(Panel.ToSharedRef(), 50);
}

void UDuraLanSubsystem::RemovePanel()
{
    if (Panel && PanelViewport.IsValid())
    {
        PanelViewport->RemoveViewportWidgetContent(Panel.ToSharedRef());
    }
    Panel.Reset();
    RoomList.Reset();
    PanelViewport.Reset();
}

#undef LOCTEXT_NAMESPACE
