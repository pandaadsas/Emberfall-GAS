// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/Data/LevelUpInfo.h"
#include "AbilitySystem/DuraAbilitySystemComponent.h"
#include "Components/ProgressBar.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "Misc/ScopeExit.h"
#include "Player/DuraPlayerState.h"
#include "UI/WidgetController/DuraOverlayWidgetController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuraEffectNotificationTest, "Dura.Runtime.GAS.ReinitializingActorInfoNotifiesOnce",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDuraEffectNotificationTest::RunTest(const FString& Parameters)
{
    UDuraAbilitySystemComponent* ASC = NewObject<UDuraAbilitySystemComponent>();
    int32 Notifications = 0;
    const FDelegateHandle Handle = ASC->EffectAssetTags.AddLambda(
        [&Notifications](const FGameplayTagContainer&) { ++Notifications; });
    ON_SCOPE_EXIT { ASC->EffectAssetTags.Remove(Handle); };

    const FGameplayEffectSpec EffectSpec;
    ASC->AbilityActorInfoSet();
    ASC->OnGameplayEffectAppliedDelegateToSelf.Broadcast(ASC, EffectSpec, FActiveGameplayEffectHandle());
    TestEqual(TEXT("The initial effect notifies the UI once"), Notifications, 1);

    Notifications = 0;
    ASC->AbilityActorInfoSet();
    ASC->OnGameplayEffectAppliedDelegateToSelf.Broadcast(ASC, EffectSpec, FActiveGameplayEffectHandle());
    TestEqual(TEXT("The same ASC still notifies the UI once after reinitialization"), Notifications, 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuraXPProgressTest, "Dura.Runtime.UI.InitialAndMaxLevelXP",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDuraXPProgressTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Test world"), World))
    {
        return false;
    }
    ON_SCOPE_EXIT { World->DestroyWorld(false); };

    ADuraPlayerState* PlayerState = World->SpawnActor<ADuraPlayerState>();
    if (!TestNotNull(TEXT("Player state"), PlayerState))
    {
        return false;
    }

    PlayerState->LevelUpInfoDataAsset = NewObject<ULevelUpInfo>(PlayerState);
    auto& Levels = PlayerState->LevelUpInfoDataAsset->LevelUpInformation;
    Levels.SetNum(4);
    Levels[1].LevelUpRequirement = 100;
    Levels[2].LevelUpRequirement = 250;

    // Simulate XP already loaded before the HUD subscribes.
    PlayerState->SetXP(25);

    UDuraOverlayWidgetController* Controller = NewObject<UDuraOverlayWidgetController>();
    Controller->SetWidgetControllerParams(FWidgetControllerParams(
        nullptr, PlayerState, PlayerState->GetAbilitySystemComponent(), PlayerState->GetAttributeSet()));
    Controller->BindCallbacksToDependencies();

    UProgressBar* ProgressBar = NewObject<UProgressBar>();
    Controller->OnXPPercentChangedDelegate.AddDynamic(ProgressBar, &UProgressBar::SetPercent);
    Controller->BroadcastInitialValue();
    TestEqual(TEXT("The HUD initializes from existing XP"), ProgressBar->GetPercent(), 0.25f);

    PlayerState->SetXP(175);
    TestEqual(TEXT("XP uses the current level's threshold interval"), ProgressBar->GetPercent(), 0.5f);

    PlayerState->SetXP(250);
    TestEqual(TEXT("The HUD shows a full bar on reaching the maximum level"), ProgressBar->GetPercent(), 1.0f);

    PlayerState->SetXP(325);
    TestEqual(TEXT("Additional XP keeps the full bar at the maximum level"), ProgressBar->GetPercent(), 1.0f);
    return true;
}

#endif
