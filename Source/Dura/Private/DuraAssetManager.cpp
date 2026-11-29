// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License


#include "DuraAssetManager.h"
#include "DuraGameplayTags.h"
#include "Game/DuraLanMatchDefinition.h"


UDuraAssetManager& UDuraAssetManager::Get()
{
	check(GEngine);

	UDuraAssetManager* DuraAssetManager = Cast<UDuraAssetManager>(GEngine->AssetManager);
	return *DuraAssetManager;
}

const UDuraLanMatchDefinition* UDuraAssetManager::LoadLanMatchDefinition(FName Name) const
{
    const FPrimaryAssetId Id(UDuraLanMatchDefinition::AssetType, Name);
    const UDuraLanMatchDefinition* Definition = Cast<UDuraLanMatchDefinition>(GetPrimaryAssetPath(Id).TryLoad());
    return Definition && Definition->IsPlayable() ? Definition : nullptr;
}

void UDuraAssetManager::StartInitialLoading()
{
	Super::StartInitialLoading();

	FDuraGameplayTags::InitializeNativeGameplayTags();
}
