// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License


#include "UI/WidgetController/DuraOverlayWidgetController.h"
#include "AbilitySystem/DuraAttributeSet.h"
#include "AbilitySystem/DuraAbilitySystemComponent.h"
#include "Player/DuraPlayerState.h"
#include "AbilitySystem/Data/LevelUpInfo.h"
#include "DuraGameplayTags.h"



void UDuraOverlayWidgetController::BroadcastInitialValue()
{
	UDuraAttributeSet* AS = CastChecked<UDuraAttributeSet>(AttributeSet);

	OnHealthChanged.Broadcast(AS->GetHealth());
	OnMaxHealthChanged.Broadcast(AS->GetMaxHealth());

	OnManaChanged.Broadcast(AS->GetMana());
	OnMaxManaChanged.Broadcast(AS->GetMaxMana());

    if (const ADuraPlayerState* DuraPS = GetDuraPS())
    {
        OnXPChanged(DuraPS->GetXP());
    }
}

void UDuraOverlayWidgetController::BindCallbacksToDependencies()
{
    GetDuraPS()->OnXPChangedDelegate.AddUObject(this, &UDuraOverlayWidgetController::OnXPChanged);
    GetDuraPS()->OnLevelChangedDelegate.AddLambda([this](int32 NewLevel, bool bLevelUp)
    {
        OnPlayerLevelChangedDelegate.Broadcast(NewLevel, bLevelUp);
    });
    

	UDuraAttributeSet* AS = GetDuraAS();
    
	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(AS->GetHealthAttribute()).
		AddLambda([this](const FOnAttributeChangeData& Data){ OnHealthChanged.Broadcast(Data.NewValue);});

	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(AS->GetMaxHealthAttribute()).
		AddLambda([this](const FOnAttributeChangeData& Data) { OnMaxHealthChanged.Broadcast(Data.NewValue); });

	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(AS->GetManaAttribute()).
		AddLambda([this](const FOnAttributeChangeData& Data) { OnManaChanged.Broadcast(Data.NewValue); });

	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(AS->GetMaxManaAttribute()).
		AddLambda([this](const FOnAttributeChangeData& Data) { OnMaxManaChanged.Broadcast(Data.NewValue); });
    

    if(GetDuraASC())
    {
        GetDuraASC()->AbilityEquipped.AddUObject(this, &UDuraOverlayWidgetController::OnAbilityEquipped);

        if(GetDuraASC()->bStartupAbilitiesGiven)
        {
            BroadcastAbilityInfo();
        }
        else
        {
            GetDuraASC()->AbilitiesGivenDelegate.AddUObject(this, &UDuraOverlayWidgetController::BroadcastAbilityInfo);
        } 

        GetDuraASC()->EffectAssetTags.AddLambda(
		    [this](const FGameplayTagContainer& AssetTags)
		{
			for (const FGameplayTag& Tag : AssetTags)
			{
				FGameplayTag MessageTag = FGameplayTag::RequestGameplayTag(FName("Message"));
				if (Tag.MatchesTag(MessageTag) && MessageWidgetDataTable)
				{
					const FUIWidgetRow* Row = GetDataTableRowByTag<FUIWidgetRow>(MessageWidgetDataTable, Tag);
					// 数据表缺少对应 Message 行时静默跳过
					if(Row)
					{
						MessageWidgetRowDelegate.Broadcast(*Row);
					}
				}
			}
		}
	    );
    }  
}

void UDuraOverlayWidgetController::OnAbilityEquipped(const FGameplayTag& AbilityTag, const FGameplayTag& StatusTag, 
        const FGameplayTag& Slot, const FGameplayTag& PrevSlot) const
{
    const FDuraGameplayTags& GameplayTags = FDuraGameplayTags::Get();

    FDuraAbilityInfo LastSlotInfo;
    LastSlotInfo.StatusTag = GameplayTags.Abilities_Status_UnLocked;
    LastSlotInfo.InputTag = PrevSlot;
    LastSlotInfo.AbilityTag = GameplayTags.Abilities_None;
    //若 PrevSlot 是有效槽位则广播空信息（用于清空已装备技能的旧槽位显示）
    AbilityInfoDelegate.Broadcast(LastSlotInfo);

    const UAbilityInfo* Catalog = GetAbilityCatalog();
    if (!Catalog) return;
    FDuraAbilityInfo Info = Catalog->FindAbilityInfoForTag(AbilityTag);
    if (const FGameplayAbilitySpec* Spec = CastChecked<UDuraAbilitySystemComponent>(AbilitySystemComponent)->GetSpecFromAbilityTag(AbilityTag))
    {
        Info.AbilityLevel = Spec->Level;
    }
    Info.StatusTag = StatusTag;
    Info.InputTag = Slot;
    AbilityInfoDelegate.Broadcast(Info);
}

void UDuraOverlayWidgetController::OnXPChanged(int32 NewXP)
{
    const ADuraPlayerState* DuraPS = GetDuraPS();
    const ULevelUpInfo* LevelUpInfo = DuraPS ? DuraPS->LevelUpInfoDataAsset.Get() : nullptr;
    if (!LevelUpInfo || !LevelUpInfo->LevelUpInformation.IsValidIndex(1))
    {
        OnXPPercentChangedDelegate.Broadcast(0.f);
        return;
    }

    const TArray<FDuraLevelUpInfo>& Levels = LevelUpInfo->LevelUpInformation;
    const int32 Level = LevelUpInfo->FindLevelForXP(NewXP);
    if (Level == Levels.Num() - 1)
    {
        OnXPPercentChangedDelegate.Broadcast(1.f);
        return;
    }

    const float PreviousRequirement = Levels[Level - 1].LevelUpRequirement;
    const float NextRequirement = Levels[Level].LevelUpRequirement;
    const float Interval = NextRequirement - PreviousRequirement;
    const float XPBarPercent = Interval > 0.f
        ? FMath::Clamp((NewXP - PreviousRequirement) / Interval, 0.f, 1.f)
        : 0.f;
    OnXPPercentChangedDelegate.Broadcast(XPBarPercent);
}
