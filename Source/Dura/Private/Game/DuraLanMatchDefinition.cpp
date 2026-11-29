// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#include "Game/DuraLanMatchDefinition.h"

#include "Character/DuraEnemy.h"
#include "Misc/DataValidation.h"

#define LOCTEXT_NAMESPACE "DuraLanMatchDefinition"

const FPrimaryAssetType UDuraLanMatchDefinition::AssetType(TEXT("DuraLanMatchDefinition"));

FPrimaryAssetId UDuraLanMatchDefinition::GetPrimaryAssetId() const
{
    return FPrimaryAssetId(AssetType, GetFName());
}

bool UDuraLanMatchDefinition::IsPlayable() const
{
    return MatchId.IsValid() && !DisplayName.IsEmptyOrWhitespace() && !Map.IsNull()
        && MaxPlayers >= 1 && MaxPlayers <= MaxSupportedPlayers
        && EncounterMinPlayers >= 1 && EncounterMinPlayers <= MaxPlayers
        && !Encounter.ContainsByPredicate([](const FDuraLanEnemySpawn& Spawn) { return Spawn.EnemyClass.IsNull(); });
}

#if WITH_EDITOR
EDataValidationResult UDuraLanMatchDefinition::IsDataValid(FDataValidationContext& Context) const
{
    const EDataValidationResult BaseResult = Super::IsDataValid(Context);
    if (!IsPlayable())
    {
        Context.AddError(LOCTEXT("InvalidMatch", "Specify a match GUID, map, display name, valid player counts and enemy classes."));
        return EDataValidationResult::Invalid;
    }

    if (!Map.ToSoftObjectPath().TryLoad())
    {
        Context.AddError(LOCTEXT("MissingMap", "The map asset could not be loaded."));
        return EDataValidationResult::Invalid;
    }

    for (const FDuraLanEnemySpawn& Spawn : Encounter)
    {
        if (!Spawn.EnemyClass.LoadSynchronous())
        {
            Context.AddError(FText::Format(LOCTEXT("MissingEnemy", "The enemy class {0} could not be loaded."),
                FText::FromString(Spawn.EnemyClass.ToString())));
            return EDataValidationResult::Invalid;
        }
    }
    return BaseResult == EDataValidationResult::Invalid ? BaseResult : EDataValidationResult::Valid;
}
#endif

#undef LOCTEXT_NAMESPACE
