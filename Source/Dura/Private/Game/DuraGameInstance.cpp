// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License


#include "Game/DuraGameInstance.h"

#if WITH_EDITOR
#include "GameMapsSettings.h"

const UAbilityInfo* UDuraGameInstance::GetDefaultAbilityCatalog()
{
    const UClass* InstanceClass = GetDefault<UGameMapsSettings>()->GameInstanceClass.TryLoadClass<UDuraGameInstance>();
    const UDuraGameInstance* Instance = InstanceClass ? InstanceClass->GetDefaultObject<UDuraGameInstance>() : nullptr;
    return Instance ? Instance->AbilityCatalog.Get() : nullptr;
}
#endif

