// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#include "Game/DuraLanSubsystem.h"

#include "Dura/DuraLogChannels.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/DuraGameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "SocketSubsystem.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DuraLan"

namespace
{
    const FName LanMap(TEXT("/Game/Maps/Dungeon1"));
    constexpr int32 DefaultPort = 7777;
    constexpr float LanMaxFrameRate = 60.f;
    const FName LanFrameRateLimitTag(TEXT("Dura.Lan.FrameRateLimit"));

    bool IsMainMenu(UWorld* World)
    {
        return World && UGameplayStatics::GetCurrentLevelName(World) == TEXT("MainMenu");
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

    FAutoConsoleCommandWithWorld HostCommand(TEXT("Dura.Lan.Host"), TEXT("Host the LAN dungeon."),
        FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
        {
            if (UDuraLanSubsystem* LAN = GetLanSubsystem(World)) LAN->Host();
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
#endif
}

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

void UDuraLanSubsystem::Host()
{
    UWorld* World = GetWorld();
    if (State != EState::Idle || !IsMainMenu(World))
    {
        return;
    }

    State = EState::Hosting;
    SetLanFrameRateLimit(true);
    Status = LOCTEXT("Hosting", "正在创建房间…");
    const FString Options = FString::Printf(TEXT("listen?%s"), ADuraGameModeBase::LanMatchOption);
    UGameplayStatics::OpenLevel(World, LanMap, true, Options);
}

void UDuraLanSubsystem::Join(const FString& Address)
{
    UWorld* World = GetWorld();
    if (State != EState::Idle || !IsMainMenu(World))
    {
        return;
    }

    LastAddress = Address;
    FString HostAddress;
    if (!NormalizeAddress(Address, HostAddress))
    {
        Status = LOCTEXT("InvalidAddress", "请输入房主的 IPv4 地址，例如 192.168.1.20:7777。");
        return;
    }

    if (APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController(World))
    {
        State = EState::Joining;
        SetLanFrameRateLimit(true);
        Status = LOCTEXT("Connecting", "正在连接房主…");
        PC->ClientTravel(HostAddress, TRAVEL_Absolute);
    }
}

void UDuraLanSubsystem::Leave()
{
    if (State != EState::InMatch && State != EState::Joining)
    {
        return;
    }

    State = EState::Returning;
    Status = FText::GetEmpty();
    GetGameInstance()->ReturnToMainMenu();
}

void UDuraLanSubsystem::OnMapLoaded(UWorld* World)
{
    if (!World || World->GetGameInstance() != GetGameInstance() || World->WorldType != EWorldType::Game)
    {
        return;
    }

    RemovePanel();
    if (IsMainMenu(World))
    {
        SetLanFrameRateLimit(false);
        State = EState::Idle;
        ShowPanel(false);
        return;
    }

    if ((State == EState::Hosting && World->IsNetMode(NM_ListenServer))
        || (State == EState::Joining && World->IsNetMode(NM_Client)))
    {
        State = EState::InMatch;
        Status = World->IsNetMode(NM_ListenServer) ? GetHostAddress(World) : LOCTEXT("Joined", "已加入局域网对局");
        UE_LOG(LogDura, Display, TEXT("LAN match ready on %s (%s)"), *World->GetMapName(),
            World->IsNetMode(NM_ListenServer) ? TEXT("host") : TEXT("client"));
        ShowPanel(true);
    }
    else if (State == EState::Hosting)
    {
        State = EState::Returning;
        Status = LOCTEXT("HostFailed", "创建房间失败。请确认本机的游戏端口可用。");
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
        Status = FailureType == ENetworkFailure::PendingConnectionFailure
            ? LOCTEXT("JoinRefused", "加入失败。请确认房间有空位且两台电脑使用同一版本。")
            : LOCTEXT("ConnectionLost", "局域网连接失败或已断开。请检查房主地址和网络。");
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
        return WeakThis.IsValid() && WeakThis->State == EState::Idle;
    };

    TSharedRef<SVerticalBox> Content = SNew(SVerticalBox);
    if (!bInMatch)
    {
        const TSharedRef<SEditableTextBox> AddressBox = SNew(SEditableTextBox)
            .HintText(LOCTEXT("AddressHint", "房主 IPv4 地址"))
            .Text(FText::FromString(LastAddress))
            .IsEnabled_Lambda(IsIdle);

        Content->AddSlot().AutoHeight().Padding(0, 0, 0, 9)
        [
            SNew(STextBlock).Text(LOCTEXT("Title", "局域网双人"))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
        ];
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
                    if (WeakThis.IsValid()) WeakThis->Host();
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
    }

    Content->AddSlot().AutoHeight().Padding(0, bInMatch ? 0 : 6, 0, 0)
    [
        SNew(STextBlock).AutoWrapText(true).Text_Lambda(ReadStatus)
        .Visibility_Lambda([ReadStatus]()
        {
            return ReadStatus().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible;
        })
    ];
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

    Panel =
        SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(24, 28)
        [
            SNew(SBox).WidthOverride(264.f)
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
    PanelViewport.Reset();
}

#undef LOCTEXT_NAMESPACE
