// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "DuraGameModeBase.generated.h"

class UCharacterClassInfo;
class UMVVM_LoadSlot;
class USaveGame;
class ULoadScreenSaveGame;
class ULootTiers;
class UDuraLanMatchDefinition;
class UDuraAbilitySystemComponent;
/**
 * 
 */
UCLASS(Config=Game)
class DURA_API ADuraGameModeBase : public AGameModeBase
{
	GENERATED_BODY()
	
public:
    static constexpr const TCHAR* LanMatchOption = TEXT("DuraLAN");
    static constexpr const TCHAR* LanFeatureOption = TEXT("DuraLanFeature");
    static constexpr const TCHAR* LanFeatureRequiredError = TEXT("Enable the matching LAN game feature before joining.");

    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void PreLogin(const FString& Options, const FString& Address,
        const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;

    virtual void PostLogin(APlayerController* NewPlayer) override;
    virtual void Logout(AController* Exiting) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    bool IsLanMatch() const { return bLanMatch; }
    const UDuraLanMatchDefinition* GetLanMatchDefinition() const { return LanMatchDefinition; }
    void GrantLanFeatureAbilities(UDuraAbilitySystemComponent& ASC) const;

    void SaveSlotData(UMVVM_LoadSlot* LoadSlot, int32 SlotIndex);

    //存在则加载，否则就创建新的
    ULoadScreenSaveGame* GetOrCreateSaveSlotData(const FString& SlotName, int32 SlotIndex) const;

    static void DeleteSlot(const FString& SlotName, int32 SlotIndex);

    ULoadScreenSaveGame* RetrieveInGameSaveData();

    void SaveInGameProgressData(ULoadScreenSaveGame* SaveGame);

    void SaveWorldState(UWorld* World, const FString& DestinationMapAssetName = FString(""));
    void LoadWorldState(UWorld* World);

    void TravelToMap(UMVVM_LoadSlot* LoadSlot);

    virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
    virtual APawn* SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot) override;

    FString GetMapNameFromMapAssetName(const FString& MapAssetName) const;

    void PlayerDied(ACharacter* DeadCharacter);

    UPROPERTY(EditDefaultsOnly, Category= "Character Class Defaults")
	TObjectPtr<UCharacterClassInfo> CharacterClassInfo;

    UPROPERTY(EditDefaultsOnly, Category= "LootTiers")
    TObjectPtr<ULootTiers> LootTiers;

    UPROPERTY(EditDefaultsOnly)
    TSubclassOf<USaveGame> LoadScreenSaveGameClass;

    UPROPERTY(EditDefaultsOnly)
    FString DefaultMapName;

    UPROPERTY(EditDefaultsOnly)
    TSoftObjectPtr<UWorld> DefaultMap;

    UPROPERTY(EditDefaultsOnly)
    FName DefaultPlayerStartTag;

    UPROPERTY(EditDefaultsOnly)
    TMap<FString, TSoftObjectPtr<UWorld>> Maps;

protected:
    virtual void BeginPlay() override;

private:
    void SpawnLanEncounter();

    UPROPERTY()
    TObjectPtr<const UDuraLanMatchDefinition> LanMatchDefinition;

    FString LanFeatureName;
    bool bLanMatch = false;
    bool bLanEncounterSpawned = false;
    TWeakObjectPtr<AActor> LanStart;
};
