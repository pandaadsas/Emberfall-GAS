// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License


#include "DuraAssetManager.h"
#include "DuraGameplayTags.h"
#include "Game/DuraLanMatchDefinition.h"
#include "Game/DuraLanMatchFeatureAction.h"


UDuraAssetManager& UDuraAssetManager::Get()
{
	check(GEngine);

	UDuraAssetManager* DuraAssetManager = Cast<UDuraAssetManager>(GEngine->AssetManager);
	return *DuraAssetManager;
}

const UDuraLanMatchDefinition* UDuraAssetManager::LoadLanMatchDefinition(FName Name) const
{
    if (const UDuraLanMatchFeatureAction* Action = FindFeatureMatch(Name))
    {
        return Action->GetMatch();
    }

    const FPrimaryAssetId Id(UDuraLanMatchDefinition::AssetType, Name);
    const FSoftObjectPath Path = GetPrimaryAssetPath(Id);
    if (!Path.GetLongPackageName().StartsWith(TEXT("/Game/"))) return nullptr;

    const UDuraLanMatchDefinition* Definition = Cast<UDuraLanMatchDefinition>(Path.TryLoad());
    return Definition && Definition->IsPlayable() ? Definition : nullptr;
}

UDuraLanMatchFeatureAction* UDuraAssetManager::FindFeatureMatch(FName MatchName) const
{
    return ActiveFeatureMatches.FindRef(MatchName).Get();
}

bool UDuraAssetManager::RegisterFeatureMatch(UDuraLanMatchFeatureAction& Action)
{
    const UDuraLanMatchDefinition* Match = Action.GetMatch();
    if (!Match || !Match->IsPlayable() || GetPrimaryAssetPath(Match->GetPrimaryAssetId()) != FSoftObjectPath(Match))
    {
        return false;
    }
    if (const UDuraLanMatchFeatureAction* Existing = FindFeatureMatch(Match->GetFName()))
    {
        return Existing == &Action;
    }
    ActiveFeatureMatches.Add(Match->GetFName(), &Action);
    return true;
}

void UDuraAssetManager::UnregisterFeatureMatch(UDuraLanMatchFeatureAction& Action)
{
    if (const UDuraLanMatchDefinition* Match = Action.GetMatch(); Match && FindFeatureMatch(Match->GetFName()) == &Action)
    {
        ActiveFeatureMatches.Remove(Match->GetFName());
    }
}

void UDuraAssetManager::StartInitialLoading()
{
    // Game Feature registration can load abilities during the base asset scan.
    FDuraGameplayTags::InitializeNativeGameplayTags();
    Super::StartInitialLoading();
}
