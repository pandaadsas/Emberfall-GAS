// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#pragma once

#include "GameFeatureAction.h"
#include "GameplayAbilitySpecHandle.h"
#include "DuraLanMatchFeatureAction.generated.h"

class UDuraAbilitySet;
class UDuraAbilitySystemComponent;
class UDuraLanMatchDefinition;

UCLASS(meta = (DisplayName = "Add Dura LAN Match"))
class UDuraLanMatchFeatureAction : public UGameFeatureAction
{
    GENERATED_BODY()

public:
    const UDuraLanMatchDefinition* GetMatch() const { return Match; }
    FString GetFeatureName() const;
    void GrantPlayerAbilities(UDuraAbilitySystemComponent& ASC);
    void RemovePlayerAbilities(UDuraAbilitySystemComponent& ASC);
    void RemoveMatchAbilities(const UWorld* World);

    virtual void OnGameFeatureActivating(FGameFeatureActivatingContext& Context) override;
    virtual void OnGameFeatureDeactivating(FGameFeatureDeactivatingContext& Context) override;

#if WITH_EDITOR
    virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

private:
    UPROPERTY(EditAnywhere, Category = "Match")
    TObjectPtr<UDuraLanMatchDefinition> Match;

    UPROPERTY(EditAnywhere, Category = "Match")
    TObjectPtr<UDuraAbilitySet> PlayerAbilities;

    TMap<TWeakObjectPtr<UDuraAbilitySystemComponent>, TArray<FGameplayAbilitySpecHandle>> Grants;
};
