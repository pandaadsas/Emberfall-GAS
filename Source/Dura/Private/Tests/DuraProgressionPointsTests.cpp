// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/DuraAbilitySystemComponent.h"
#include "Character/DuraCharacter.h"
#include "DuraGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Interaction/PlayerInterface.h"
#include "Misc/ScopeExit.h"
#include "Player/DuraPlayerState.h"
#include "UObject/Script.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuraProgressionPointsTest, "Dura.Runtime.GAS.ProgressionPoints",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDuraProgressionPointsTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Test world"), World))
    {
        return false;
    }
    ON_SCOPE_EXIT { World->DestroyWorld(false); };

    UClass* CharacterClass = LoadClass<ADuraCharacter>(nullptr,
        TEXT("/Game/Blueprints/Character/Dura/BP_DuraCharacter.BP_DuraCharacter_C"));
    if (!TestNotNull(TEXT("Player character blueprint class"), CharacterClass))
    {
        return false;
    }

    ADuraPlayerState* PlayerState = World->SpawnActor<ADuraPlayerState>();
    APlayerController* PlayerController = World->SpawnActor<APlayerController>();
    ADuraCharacter* Character = World->SpawnActor<ADuraCharacter>(CharacterClass);
    if (!TestNotNull(TEXT("Player state"), PlayerState)
        || !TestNotNull(TEXT("Player controller"), PlayerController)
        || !TestNotNull(TEXT("Character"), Character))
    {
        return false;
    }

    PlayerController->SetPlayerState(PlayerState);
    PlayerController->Possess(Character);
    UDuraAbilitySystemComponent* ASC = Cast<UDuraAbilitySystemComponent>(Character->GetAbilitySystemComponent());
    if (!TestNotNull(TEXT("Possession initialized the character's ASC"), ASC))
    {
        return false;
    }

    // This isolated world has not started play. Allow its actor events for the test.
    const FEditorScriptExecutionGuard ScriptExecution;
    TestTrue(TEXT("The pawn uses the test player state"), Character->GetPlayerState() == PlayerState);
    TestTrue(TEXT("The pawn implements the player interface"), Character->Implements<UPlayerInterface>());
    PlayerState->SetAttributePoints(1);
    TestEqual(TEXT("The pawn interface reads the live point balance"),
        IPlayerInterface::Execute_GetAttributePoints(Character), 1);
    IPlayerInterface::Execute_AddToAttributePoints(Character, -1);
    TestEqual(TEXT("The pawn interface changes the live point balance"), PlayerState->GetAttributePoints(), 0);

    PlayerState->SetAttributePoints(-1);
    PlayerState->SetSpellPoints(-2);
    TestEqual(TEXT("An old save cannot load a negative attribute point balance"), PlayerState->GetAttributePoints(), 0);
    TestEqual(TEXT("An old save cannot load a negative spell point balance"), PlayerState->GetSpellPoints(), 0);

    const FDuraGameplayTags& Tags = FDuraGameplayTags::Get();
    const FGameplayTag Strength = Tags.Attributes_Primary_Strength;
    int32 AttributeEvents = 0;
    ASC->GenericGameplayEventCallbacks.FindOrAdd(Strength).AddLambda(
        [&AttributeEvents](const FGameplayEventData*) { ++AttributeEvents; });
    ON_SCOPE_EXIT { ASC->GenericGameplayEventCallbacks.Remove(Strength); };

    PlayerState->SetAttributePoints(1);
    ASC->ServerUpgradeAttribute(Tags.Abilities_Status_Eligible);
    TestEqual(TEXT("A tag for a different system does not use a point"), PlayerState->GetAttributePoints(), 1);

    PlayerState->SetAttributePoints(1);
    ASC->ServerUpgradeAttribute(Strength);
    ASC->ServerUpgradeAttribute(Strength);
    TestEqual(TEXT("Two requests with one point trigger one attribute event"), AttributeEvents, 1);
    TestEqual(TEXT("Attribute points cannot go below zero"), PlayerState->GetAttributePoints(), 0);

    UClass* FireBoltClass = LoadClass<UGameplayAbility>(nullptr,
        TEXT("/Game/Blueprints/AbilitySystem/Dura/Abilities/Fire/FireBolt/GA_FireBolt.GA_FireBolt_C"));
    if (!TestNotNull(TEXT("Fire Bolt ability class"), FireBoltClass))
    {
        return false;
    }

    FGameplayAbilitySpec FireBolt(FireBoltClass, 1);
    FireBolt.GetDynamicSpecSourceTags().AddTag(Tags.Abilities_Status_Eligible);
    const FGameplayAbilitySpecHandle FireBoltHandle = ASC->GiveAbility(FireBolt);
    const FGameplayTag FireBoltTag = UDuraAbilitySystemComponent::GetAbilityTagFromSpec(FireBolt);
    if (!TestTrue(TEXT("Fire Bolt has a configured ability tag"), FireBoltTag.IsValid()))
    {
        return false;
    }

    PlayerState->SetSpellPoints(1);
    ASC->ServerSpendSpellPoint(FireBoltTag);
    ASC->ServerSpendSpellPoint(FireBoltTag);
    const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(FireBoltHandle);
    if (!TestNotNull(TEXT("Fire Bolt remains granted"), Spec))
    {
        return false;
    }

    TestEqual(TEXT("The point unlocks Fire Bolt"), UDuraAbilitySystemComponent::GetStatusFromSpec(*Spec),
        Tags.Abilities_Status_UnLocked);
    TestEqual(TEXT("Fire Bolt does not gain a free level from a second request"), Spec->Level, 1);
    TestEqual(TEXT("Spell points cannot go below zero"), PlayerState->GetSpellPoints(), 0);

    PlayerState->SetSpellPoints(1);
    ASC->ServerSpendSpellPoint(FireBoltTag);
    TestEqual(TEXT("A new point can level the unlocked ability"), Spec->Level, 2);
    TestEqual(TEXT("Leveling the ability uses the new point"), PlayerState->GetSpellPoints(), 0);
    return true;
}

#endif
