// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#include "Game/DuraLanMatchFeatureAction.h"

#include "AbilitySystem/Data/DuraAbilitySet.h"
#include "AbilitySystem/DuraAbilitySystemComponent.h"
#include "Dura/DuraLogChannels.h"
#include "DuraAssetManager.h"
#include "Game/DuraLanMatchDefinition.h"
#include "GameFeatureData.h"
#include "Misc/DataValidation.h"
#include "Misc/PackageName.h"

FString UDuraLanMatchFeatureAction::GetFeatureName() const
{
    FString Name;
    if (const UGameFeatureData* Data = GetTypedOuter<UGameFeatureData>())
    {
        Data->GetPluginName(Name);
    }
    return Name;
}

void UDuraLanMatchFeatureAction::OnGameFeatureActivating(FGameFeatureActivatingContext& Context)
{
    if (UDuraAssetManager::Get().RegisterFeatureMatch(*this))
    {
        UE_LOG(LogDura, Display, TEXT("LAN feature registered match %s"), *Match->GetName());
    }
    else
    {
        UE_LOG(LogDura, Error, TEXT("LAN feature could not register match %s"), *GetNameSafe(Match.Get()));
    }
}

void UDuraLanMatchFeatureAction::OnGameFeatureDeactivating(FGameFeatureDeactivatingContext& Context)
{
    UDuraAssetManager::Get().UnregisterFeatureMatch(*this);
    RemoveMatchAbilities(nullptr);
    UE_LOG(LogDura, Display, TEXT("LAN feature unregistered match %s"), *GetNameSafe(Match.Get()));
}

void UDuraLanMatchFeatureAction::GrantPlayerAbilities(UDuraAbilitySystemComponent& ASC)
{
    if (!PlayerAbilities || !ASC.IsOwnerActorAuthoritative() || Grants.Contains(&ASC)) return;

    TArray<FGameplayAbilitySpecHandle> Handles = ASC.GrantAbilitySet(*PlayerAbilities, PlayerAbilities);
    if (!Handles.IsEmpty())
    {
        ASC.ActivateEquippedPassives();
        UE_LOG(LogDura, Display, TEXT("LAN feature granted %d temporary abilities to %s"),
            Handles.Num(), *GetNameSafe(ASC.GetOwnerActor()));
        Grants.Add(&ASC, MoveTemp(Handles));
    }
}

void UDuraLanMatchFeatureAction::RemovePlayerAbilities(UDuraAbilitySystemComponent& ASC)
{
    TArray<FGameplayAbilitySpecHandle> Handles;
    if (Grants.RemoveAndCopyValue(&ASC, Handles))
    {
        const int32 Removed = ASC.RemoveAbilitySet(Handles, PlayerAbilities);
        UE_LOG(LogDura, Display, TEXT("LAN feature removed %d temporary abilities from %s"),
            Removed, *GetNameSafe(ASC.GetOwnerActor()));
    }
}

void UDuraLanMatchFeatureAction::RemoveMatchAbilities(const UWorld* World)
{
    TArray<TWeakObjectPtr<UDuraAbilitySystemComponent>> Players;
    Grants.GenerateKeyArray(Players);
    for (const TWeakObjectPtr<UDuraAbilitySystemComponent>& Player : Players)
    {
        if (!Player.IsValid())
        {
            Grants.Remove(Player);
        }
        else if (!World || Player->GetWorld() == World)
        {
            RemovePlayerAbilities(*Player.Get());
        }
    }
}

#if WITH_EDITOR
EDataValidationResult UDuraLanMatchFeatureAction::IsDataValid(FDataValidationContext& Context) const
{
    if (!Match || !Match->IsPlayable() || !PlayerAbilities
        || FPackageName::GetPackageMountPoint(Match->GetPackage()->GetName()) != FName(*GetFeatureName()))
    {
        Context.AddError(NSLOCTEXT("DuraLanFeature", "InvalidAction",
            "Assign a playable LAN match in this plugin and a player ability set."));
        return EDataValidationResult::Invalid;
    }
    return EDataValidationResult::Valid;
}
#endif
