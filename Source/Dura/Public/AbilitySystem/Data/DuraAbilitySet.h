// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "DuraAbilitySet.generated.h"

class UGameplayAbility;

USTRUCT()
struct FDuraAbilitySetEntry
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Ability")
    TSubclassOf<UGameplayAbility> Ability;

    UPROPERTY(EditAnywhere, Category = "Ability", meta = (ClampMin = "1"))
    int32 Level = 1;

    UPROPERTY(EditAnywhere, Category = "Ability", meta = (Categories = "InputTag"))
    FGameplayTag DefaultSlot;
};

UCLASS()
class DURA_API UDuraAbilitySet : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category = "Abilities")
    TArray<FDuraAbilitySetEntry> Abilities;

#if WITH_EDITOR
    virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
