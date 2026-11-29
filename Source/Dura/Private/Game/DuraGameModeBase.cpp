// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License


#include "Game/DuraGameModeBase.h"
#include "UI/ViewModel/MVVM_LoadSlot.h"
#include "Kismet/GameplayStatics.h"
#include "Game/LoadScreenSaveGame.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerController.h"
#include "Game/DuraGameInstance.h"
#include "EngineUtils.h"
#include "Interaction/SaveInterface.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "Dura/DuraLogChannels.h"
#include "DuraAssetManager.h"
#include "Game/DuraLanMatchDefinition.h"
#include "Game/DuraLanMatchFeatureAction.h"
#include "AbilitySystem/DuraAbilitySystemComponent.h"
#include "GameFramework/Character.h"
#include "Character/DuraEnemy.h"
#include "Components/CapsuleComponent.h"
#include "NavigationSystem.h"
#include "Player/DuraPlayerState.h"
#include "TimerManager.h"

void ADuraGameModeBase::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    bLanMatch = UGameplayStatics::HasOption(Options, LanMatchOption);
    Super::InitGame(MapName, Options, ErrorMessage);
    if (bLanMatch)
    {
        const FString MatchName = UGameplayStatics::ParseOption(Options, LanMatchOption);
        const UDuraLanMatchDefinition* Definition = UDuraAssetManager::Get().LoadLanMatchDefinition(FName(*MatchName));
        if (Definition && Definition->Map.ToSoftObjectPath().GetLongPackageName() == GetWorld()->GetPackage()->GetName())
        {
            LanMatchDefinition = Definition;
            if (const UDuraLanMatchFeatureAction* Action = UDuraAssetManager::Get().FindFeatureMatch(Definition->GetFName()))
            {
                LanFeatureName = Action->GetFeatureName();
            }
            UE_LOG(LogDura, Display, TEXT("LAN match definition %s on %s: capacity %d, encounter at %d"),
                *MatchName, *MapName, Definition->MaxPlayers, Definition->EncounterMinPlayers);
        }
        else
        {
            UE_LOG(LogDura, Warning, TEXT("LAN match definition '%s' is missing or does not match %s"), *MatchName, *MapName);
        }
    }
}

void ADuraGameModeBase::PreLogin(const FString& Options, const FString& Address,
    const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
    if (bLanMatch && !LanMatchDefinition)
    {
        ErrorMessage = TEXT("LAN room is unavailable.");
        return;
    }
    if (LanMatchDefinition && GetNumPlayers() >= LanMatchDefinition->MaxPlayers)
    {
        ErrorMessage = FString::Printf(TEXT("LAN room is full (%d players)."), LanMatchDefinition->MaxPlayers);
        return;
    }
    if (!LanFeatureName.IsEmpty() && UGameplayStatics::ParseOption(Options, LanFeatureOption) != LanFeatureName)
    {
        ErrorMessage = LanFeatureRequiredError;
        return;
    }

    Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
}

void ADuraGameModeBase::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);

    if (LanMatchDefinition && !LanMatchDefinition->Encounter.IsEmpty() && !bLanEncounterSpawned
        && GetNumPlayers() >= LanMatchDefinition->EncounterMinPlayers)
    {
        GetWorldTimerManager().SetTimerForNextTick(this, &ADuraGameModeBase::SpawnLanEncounter);
    }
}

void ADuraGameModeBase::GrantLanFeatureAbilities(UDuraAbilitySystemComponent& ASC) const
{
    if (LanMatchDefinition)
    {
        if (UDuraLanMatchFeatureAction* Action = UDuraAssetManager::Get().FindFeatureMatch(LanMatchDefinition->GetFName()))
        {
            Action->GrantPlayerAbilities(ASC);
        }
    }
}

void ADuraGameModeBase::Logout(AController* Exiting)
{
    if (!LanFeatureName.IsEmpty() && LanMatchDefinition && Exiting)
    {
        UDuraLanMatchFeatureAction* Action = UDuraAssetManager::Get().FindFeatureMatch(LanMatchDefinition->GetFName());
        const ADuraPlayerState* State = Exiting->GetPlayerState<ADuraPlayerState>();
        if (Action && State)
        {
            if (UDuraAbilitySystemComponent* ASC = Cast<UDuraAbilitySystemComponent>(State->GetAbilitySystemComponent()))
            {
                Action->RemovePlayerAbilities(*ASC);
            }
        }
    }
    Super::Logout(Exiting);
}

void ADuraGameModeBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (!LanFeatureName.IsEmpty() && LanMatchDefinition)
    {
        if (UDuraLanMatchFeatureAction* Action = UDuraAssetManager::Get().FindFeatureMatch(LanMatchDefinition->GetFName()))
        {
            Action->RemoveMatchAbilities(GetWorld());
        }
    }
    Super::EndPlay(EndPlayReason);
}

void ADuraGameModeBase::SpawnLanEncounter()
{
    AActor* Start = LanStart.Get();
    UWorld* World = GetWorld();
    UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
    if (!LanMatchDefinition || bLanEncounterSpawned || GetNumPlayers() < LanMatchDefinition->EncounterMinPlayers || !Start || !Navigation)
    {
        return;
    }

    bLanEncounterSpawned = true;
    int32 SpawnedCount = 0;
    for (const FDuraLanEnemySpawn& Entry : LanMatchDefinition->Encounter)
    {
        UClass* EnemyClass = Entry.EnemyClass.LoadSynchronous();
        const FVector DesiredLocation = Start->GetActorTransform().TransformPositionNoScale(Entry.Offset);
        FNavLocation Ground;
        if (!EnemyClass || !Navigation->ProjectPointToNavigation(DesiredLocation, Ground, FVector(180.f, 180.f, 350.f)))
        {
            UE_LOG(LogDura, Warning, TEXT("Unable to place LAN enemy %s near %s"),
                *Entry.EnemyClass.ToString(), *DesiredLocation.ToCompactString());
            continue;
        }

        const ADuraEnemy* Defaults = EnemyClass->GetDefaultObject<ADuraEnemy>();
        const float GroundClearance = Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.f;
        const FVector SpawnLocation = Ground.Location + FVector(0.f, 0.f, GroundClearance);
        const FRotator Facing(0.f, (Start->GetActorLocation() - SpawnLocation).Rotation().Yaw, 0.f);
        FActorSpawnParameters Parameters;
        Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
        if (ADuraEnemy* Enemy = World->SpawnActor<ADuraEnemy>(EnemyClass, SpawnLocation, Facing, Parameters))
        {
            Enemy->SpawnDefaultController();
            ++SpawnedCount;
        }
    }

    UE_LOG(LogDura, Display, TEXT("LAN encounter ready with %d enemies"), SpawnedCount);
}

void ADuraGameModeBase::SaveSlotData(UMVVM_LoadSlot* LoadSlot, int32 SlotIndex)
{
    DeleteSlot(LoadSlot->GetLoadSlotName(), SlotIndex);

    USaveGame* SaveGame = UGameplayStatics::CreateSaveGameObject(LoadScreenSaveGameClass);
    ULoadScreenSaveGame* LoadScreenSaveGame = Cast<ULoadScreenSaveGame>(SaveGame);
    LoadScreenSaveGame->PlayerName = LoadSlot->GetPlayerName();
    LoadScreenSaveGame->SlotStatus = static_cast<ESaveSlotStatus>(LoadSlot->GetSlotStatus());
    LoadScreenSaveGame->MapName = LoadSlot->GetMapName();
    LoadScreenSaveGame->PlayerStartTag = LoadSlot->PlayerStartTag;
    LoadScreenSaveGame->MapAssetName = LoadSlot->MapAssetName;

    UGameplayStatics::SaveGameToSlot(LoadScreenSaveGame, LoadSlot->GetLoadSlotName(), SlotIndex);
}

ULoadScreenSaveGame* ADuraGameModeBase::GetOrCreateSaveSlotData(const FString& SlotName, int32 SlotIndex) const
{
    USaveGame* SaveGameObject = nullptr;
    if(UGameplayStatics::DoesSaveGameExist(SlotName, SlotIndex))
    {
        SaveGameObject = UGameplayStatics::LoadGameFromSlot(SlotName, SlotIndex);
    }
    else
    {
        SaveGameObject = UGameplayStatics::CreateSaveGameObject(LoadScreenSaveGameClass);
    }

    ULoadScreenSaveGame* res = Cast<ULoadScreenSaveGame>(SaveGameObject);
    return res;
}

void ADuraGameModeBase::DeleteSlot(const FString& SlotName, int32 SlotIndex)
{
    if(UGameplayStatics::DoesSaveGameExist(SlotName, SlotIndex))
    {
        UGameplayStatics::DeleteGameInSlot(SlotName, SlotIndex);
    }
}

ULoadScreenSaveGame* ADuraGameModeBase::RetrieveInGameSaveData()
{
    UDuraGameInstance* DuraGameInstance = GetGameInstance<UDuraGameInstance>();
    check(DuraGameInstance);

    const FString InGameLoadSlotName = DuraGameInstance->LoadSlotName;
    const int32 InGameLoadSlotIndex = DuraGameInstance->LoadSlotIndex;

    return GetOrCreateSaveSlotData(InGameLoadSlotName, InGameLoadSlotIndex);

}

void ADuraGameModeBase::SaveInGameProgressData(ULoadScreenSaveGame* SaveGame)
{
    UDuraGameInstance* DuraGameInstance = GetGameInstance<UDuraGameInstance>();
    const FString InGameLoadSlotName = DuraGameInstance->LoadSlotName;
    const int32 InGameLoadSlotIndex = DuraGameInstance->LoadSlotIndex;
    DuraGameInstance->PlayerStartTag = SaveGame->PlayerStartTag;

    UGameplayStatics::SaveGameToSlot(SaveGame, InGameLoadSlotName, InGameLoadSlotIndex);
}

void ADuraGameModeBase::SaveWorldState(UWorld* World, const FString& DestinationMapAssetName)
{
    FString WorldName = World->GetMapName();
    WorldName.RemoveFromStart(World->StreamingLevelsPrefix);

    UDuraGameInstance* DuraGameInstace = CastChecked<UDuraGameInstance>(GetGameInstance());
    if(ULoadScreenSaveGame* SaveData = GetOrCreateSaveSlotData(DuraGameInstace->LoadSlotName, DuraGameInstace->LoadSlotIndex))
    {
        if(DestinationMapAssetName != FString(""))
        {
            SaveData->MapAssetName = DestinationMapAssetName;
            SaveData->MapName = GetMapNameFromMapAssetName(DestinationMapAssetName);
        }

        if(!SaveData->HasMap(WorldName))
        {
            FSaveMap NewSaveMap;
            NewSaveMap.MapAssetName = WorldName;
            SaveData->SavedMaps.Add(NewSaveMap);
        }

        FSaveMap SavedMap = SaveData->GetSavedMapWithMapName(WorldName);
        SavedMap.SavedActors.Empty(); // clear it out, we'll fill it in with actors

        for (FActorIterator It(World); It; ++It)
        {
            AActor* Actor = *It;
            if(!IsValid(Actor) || !Actor->Implements<USaveInterface>()) continue;

            FSaveActor SavedActor;
            SavedActor.ActorName = Actor->GetFName();
            SavedActor.Transform = Actor->GetTransform();

            FMemoryWriter MemoryWriter(SavedActor.Bytes);

            FObjectAndNameAsStringProxyArchive Archive(MemoryWriter, true);
            Archive.ArIsSaveGame = true;
            Actor->Serialize(Archive);

            SavedMap.SavedActors.AddUnique(SavedActor);
        }

        for (FSaveMap& MapToReplace : SaveData->SavedMaps)
        {
            if(MapToReplace.MapAssetName == WorldName)
            {
                MapToReplace = SavedMap;
            }
        }

        UGameplayStatics::SaveGameToSlot(SaveData, DuraGameInstace->LoadSlotName, DuraGameInstace->LoadSlotIndex);
    }
}

void ADuraGameModeBase::LoadWorldState(UWorld* World)
{
    FString WorldName = World->GetMapName();
    WorldName.RemoveFromStart(World->StreamingLevelsPrefix);

    UDuraGameInstance* DuraGameInstace = CastChecked<UDuraGameInstance>(GetGameInstance());

    if(UGameplayStatics::DoesSaveGameExist(DuraGameInstace->LoadSlotName, DuraGameInstace->LoadSlotIndex))
    {
        ULoadScreenSaveGame* SaveGame = Cast<ULoadScreenSaveGame>(UGameplayStatics::LoadGameFromSlot(DuraGameInstace->LoadSlotName, DuraGameInstace->LoadSlotIndex));
        if(!SaveGame)
        {
            UE_LOG(LogDura, Error, TEXT("Failed to load slot"));
            return;
        }

        for (FActorIterator It(World); It; ++It)
        {
            AActor* Actor = *It;
            if(!IsValid(Actor) || !Actor->Implements<USaveInterface>()) continue;

            for (FSaveActor SavedActor : SaveGame->GetSavedMapWithMapName(WorldName).SavedActors)
            {
                if(SavedActor.ActorName == Actor->GetFName())
                {
                    if(ISaveInterface::Execute_ShouldLoadTransform(Actor))
                    {
                        Actor->SetActorTransform(SavedActor.Transform);
                    }

                    FMemoryReader MemoryReader(SavedActor.Bytes);
                    FObjectAndNameAsStringProxyArchive Archive(MemoryReader, true);
                    Archive.ArIsSaveGame = true;
                    Actor->Serialize(Archive); // converts binary bytes back into variables

                    ISaveInterface::Execute_LoadActor(Actor);
                }
            }
        }
    }
}

void ADuraGameModeBase::TravelToMap(UMVVM_LoadSlot* LoadSlot)
{
    // 槽位地图名未在 Maps 中注册时告警并放弃跳转，避免 FindChecked 断言崩溃
    if(!LoadSlot) return;
    if(const TSoftObjectPtr<UWorld>* WorldPtr = Maps.Find(LoadSlot->GetMapName()))
    {
        UGameplayStatics::OpenLevelBySoftObjectPtr(LoadSlot, *WorldPtr);
        return;
    }

    UE_LOG(LogDura, Warning, TEXT("TravelToMap: 地图 [%s] 未在 GameMode 的 Maps 中注册"), *LoadSlot->GetMapName());
}

FString ADuraGameModeBase::GetMapNameFromMapAssetName(const FString& MapAssetName) const
{
    for (const TTuple<FString, TSoftObjectPtr<UWorld>>& Map : Maps)
    {
        if(Map.Value.ToSoftObjectPath().GetAssetName() == MapAssetName)
        {
            return Map.Key;
        }
    }
    return FString();
}

void ADuraGameModeBase::PlayerDied(ACharacter* DeadCharacter)
{
    if (IsLanMatch())
    {
        AController* Controller = DeadCharacter ? DeadCharacter->GetController() : nullptr;
        if (IsValid(Controller))
        {
            Controller->UnPossess();
            DeadCharacter->Destroy();
            RestartPlayer(Controller);
        }
        return;
    }

    ULoadScreenSaveGame* SaveGame = RetrieveInGameSaveData();
    if(!IsValid(SaveGame)) return;

    UGameplayStatics::OpenLevel(DeadCharacter, FName(SaveGame->MapAssetName));
}

AActor* ADuraGameModeBase::ChoosePlayerStart_Implementation(AController* Player)
{
    if (IsLanMatch())
    {
        if (AActor* Start = LanStart.Get())
        {
            return Start;
        }

        for (TActorIterator<APlayerStart> Start(GetWorld()); Start; ++Start)
        {
            if (!DefaultPlayerStartTag.IsNone() && Start->PlayerStartTag == DefaultPlayerStartTag)
            {
                LanStart = *Start;
                return *Start;
            }
        }

        AActor* Start = Super::ChoosePlayerStart_Implementation(Player);
        LanStart = Start;
        return Start;
    }

    UDuraGameInstance* DuraGameInstance = GetGameInstance<UDuraGameInstance>();
    check(DuraGameInstance);

    TArray<AActor*> PlayerStarts;
    UGameplayStatics::GetAllActorsOfClass(GetWorld(), APlayerStart::StaticClass(), PlayerStarts);

    if(PlayerStarts.Num() > 0)
    {
         AActor* SelectedActor = PlayerStarts[0];
         for (AActor* Actor : PlayerStarts)
         {
            if(APlayerStart* ps = Cast<APlayerStart>(Actor))
            {
                if(ps->PlayerStartTag == DuraGameInstance->PlayerStartTag)
                {
                    SelectedActor = ps;
                    break;
                }
            }
         }
         return SelectedActor;
    }
    return nullptr;
}

APawn* ADuraGameModeBase::SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot)
{
    if (IsLanMatch() && IsValid(StartSpot))
    {
        if (const UClass* PawnClass = GetDefaultPawnClassForController(NewPlayer))
        {
            const APawn* PawnDefaults = PawnClass->GetDefaultObject<APawn>();
            const FRotator Rotation(0.f, StartSpot->GetActorRotation().Yaw, 0.f);
            const FVector Origin = StartSpot->GetActorLocation();
            const FVector Offsets[] = {
                FVector::ZeroVector, FVector(0.f, 160.f, 0.f), FVector(0.f, -160.f, 0.f),
                FVector(160.f, 0.f, 0.f), FVector(-160.f, 0.f, 0.f)
            };
            static_assert(UE_ARRAY_COUNT(Offsets) == UDuraLanMatchDefinition::MaxSupportedPlayers);
            for (const FVector& Offset : Offsets)
            {
                const FVector Location = Origin + Rotation.RotateVector(Offset);
                bool bNearAnotherPlayer = false;
                for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
                {
                    const APlayerController* PC = It->Get();
                    const APawn* OtherPawn = PC && PC != NewPlayer ? PC->GetPawn() : nullptr;
                    if (IsValid(OtherPawn) && FVector::DistSquared(OtherPawn->GetActorLocation(), Location) < FMath::Square(120.0))
                    {
                        bNearAnotherPlayer = true;
                        break;
                    }
                }
                if (!bNearAnotherPlayer && !GetWorld()->EncroachingBlockingGeometry(PawnDefaults, Location, Rotation))
                {
                    return SpawnDefaultPawnAtTransform(NewPlayer, FTransform(Rotation, Location));
                }
            }
        }
    }
    return Super::SpawnDefaultPawnFor_Implementation(NewPlayer, StartSpot);
}

void ADuraGameModeBase::BeginPlay()
{
    Super::BeginPlay();

    Maps.Add(DefaultMapName, DefaultMap);
}
