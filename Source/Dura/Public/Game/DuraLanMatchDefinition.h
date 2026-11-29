// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "DuraLanMatchDefinition.generated.h"

class ADuraEnemy;
class UWorld;

USTRUCT(BlueprintType)
struct FDuraLanEnemySpawn
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Encounter", meta=(AssetBundles="Match"))
    TSoftClassPtr<ADuraEnemy> EnemyClass;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Encounter")
    FVector Offset = FVector::ZeroVector;
};

UCLASS(BlueprintType)
class DURA_API UDuraLanMatchDefinition : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    static const FPrimaryAssetType AssetType;
    static constexpr int32 MaxSupportedPlayers = 5;

    virtual FPrimaryAssetId GetPrimaryAssetId() const override;
    bool IsPlayable() const;

#if WITH_EDITOR
    virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Match")
    FText DisplayName;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Match", meta=(ToolTip="Stable identifier used in LAN discovery. Assign a new GUID when creating a different match."))
    FGuid MatchId;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Match", meta=(AssetBundles="Match"))
    TSoftObjectPtr<UWorld> Map;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Match", meta=(ClampMin="1", ClampMax="5"))
    int32 MaxPlayers = 2;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Encounter", meta=(ClampMin="1", ClampMax="5"))
    int32 EncounterMinPlayers = 2;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Encounter")
    TArray<FDuraLanEnemySpawn> Encounter;
};
