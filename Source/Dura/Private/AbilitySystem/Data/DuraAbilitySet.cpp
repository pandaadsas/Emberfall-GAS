// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#include "AbilitySystem/Data/DuraAbilitySet.h"

#if WITH_EDITOR
#include "AbilitySystem/Data/AbilityInfo.h"
#include "AbilitySystem/DuraAbilitySystemComponent.h"
#include "DuraGameplayTags.h"
#include "Game/DuraGameInstance.h"
#include "Misc/DataValidation.h"

EDataValidationResult UDuraAbilitySet::IsDataValid(FDataValidationContext& Context) const
{
    const UAbilityInfo* Catalog = UDuraGameInstance::GetDefaultAbilityCatalog();
    if (!Catalog)
    {
        Context.AddError(NSLOCTEXT("DuraAbilitySet", "CatalogMissing", "The default game instance has no ability catalog."));
        return EDataValidationResult::Invalid;
    }

    const FDuraGameplayTags& Tags = FDuraGameplayTags::Get();
    const FGameplayTag InputRoot = FGameplayTag::RequestGameplayTag(TEXT("InputTag"));
    const FGameplayTag PassiveRoot = FGameplayTag::RequestGameplayTag(TEXT("InputTag.Passive"));
    TSet<FGameplayTag> AbilityTags;
    TSet<FGameplayTag> Slots;
    bool bValid = true;
    for (const FDuraAbilitySetEntry& Entry : Abilities)
    {
        const FGameplayTag Tag = UDuraAbilitySystemComponent::GetAbilityTagFromSpec(FGameplayAbilitySpec(Entry.Ability, Entry.Level));
        const FDuraAbilityInfo Info = Catalog->FindAbilityInfoForTag(Tag);
        if (!Entry.Ability || !Tag.IsValid() || Info.Ability != Entry.Ability || Entry.Level < 1
            || (Info.AbilityType != Tags.Abilities_Type_Offensive && Info.AbilityType != Tags.Abilities_Type_Passive)
            || AbilityTags.Contains(Tag))
        {
            Context.AddError(FText::Format(NSLOCTEXT("DuraAbilitySet", "InvalidAbility",
                "Ability {0} has an invalid class, catalog tag, or level, or is listed more than once."),
                FText::FromString(GetNameSafe(Entry.Ability.Get()))));
            bValid = false;
        }
        AbilityTags.Add(Tag);

        if (Entry.DefaultSlot.IsValid())
        {
            if (!Entry.DefaultSlot.MatchesTag(InputRoot) || Entry.DefaultSlot == InputRoot
                || Entry.DefaultSlot == PassiveRoot || Slots.Contains(Entry.DefaultSlot)
                || Entry.DefaultSlot.MatchesTag(PassiveRoot) != (Info.AbilityType == Tags.Abilities_Type_Passive))
            {
                Context.AddError(FText::Format(NSLOCTEXT("DuraAbilitySet", "InvalidSlot",
                    "Ability {0} has an invalid or conflicting default slot {1}."),
                    FText::FromString(GetNameSafe(Entry.Ability.Get())), FText::FromString(Entry.DefaultSlot.ToString())));
                bValid = false;
            }
            Slots.Add(Entry.DefaultSlot);
        }
    }
    return bValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}
#endif
