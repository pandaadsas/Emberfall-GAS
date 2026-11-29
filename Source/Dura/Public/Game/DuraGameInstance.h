// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "DuraGameInstance.generated.h"

class UAbilityInfo;

/**
 * 
 */
UCLASS()
class DURA_API UDuraGameInstance : public UGameInstance
{
	GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, Category = "Abilities")
    TObjectPtr<UAbilityInfo> AbilityCatalog;

#if WITH_EDITOR
    static const UAbilityInfo* GetDefaultAbilityCatalog();
#endif
    
    UPROPERTY()
    FName PlayerStartTag = FName();

    UPROPERTY()
    FString LoadSlotName = FString();

    UPROPERTY()
    int32 LoadSlotIndex = 0;
};
