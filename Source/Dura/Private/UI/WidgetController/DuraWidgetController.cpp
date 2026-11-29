// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License


#include "UI/WidgetController/DuraWidgetController.h"

#include "AbilitySystem/DuraAbilitySystemComponent.h"
#include "AbilitySystem/DuraAbilitySystemLibrary.h"
#include "AbilitySystem/DuraAttributeSet.h"
#include "Player/DuraPlayerState.h"
#include "Player/DuraPlayerController.h"

void UDuraWidgetController::SetWidgetControllerParams(const FWidgetControllerParams& WCParams)
{
	PlayerController = WCParams.PC;
	PlayerState = WCParams.PS;
	AbilitySystemComponent = WCParams.ASC;
	AttributeSet = WCParams.AS;
}

void UDuraWidgetController::BroadcastInitialValue()
{

}

void UDuraWidgetController::BindCallbacksToDependencies()
{

}

void UDuraWidgetController::BroadcastAbilityInfo()
{
    const UAbilityInfo* Catalog = GetAbilityCatalog();
    if (!Catalog || !GetDuraASC()->bStartupAbilitiesGiven) return;

    FForEachAbility BroadcastDelegate;
    BroadcastDelegate.BindLambda([this, Catalog](const FGameplayAbilitySpec& AbilitySpec)
    {
        FDuraAbilityInfo AbilityInfo = Catalog->FindAbilityInfoForTag(UDuraAbilitySystemComponent::GetAbilityTagFromSpec(AbilitySpec));
        if (!AbilityInfo.AbilityTag.IsValid()) return;
        AbilityInfo.InputTag = UDuraAbilitySystemComponent::GetSlotFromSpec(AbilitySpec);
        AbilityInfo.StatusTag = UDuraAbilitySystemComponent::GetStatusFromSpec(AbilitySpec);
        AbilityInfo.AbilityLevel = AbilitySpec.Level;
        AbilityInfoDelegate.Broadcast(AbilityInfo);
    });

    GetDuraASC()->ForEachAbility(BroadcastDelegate);
}

const UAbilityInfo* UDuraWidgetController::GetAbilityCatalog() const
{
    return UDuraAbilitySystemLibrary::GetAbilityInfo(PlayerState);
}

ADuraPlayerController* UDuraWidgetController::GetDuraPC()
{
    if(!DuraPlayerController)
    {
        DuraPlayerController = Cast<ADuraPlayerController>(PlayerController);
    }
    return DuraPlayerController;
}

ADuraPlayerState* UDuraWidgetController::GetDuraPS()
{
    if(!DuraPlayerState)
    {
        DuraPlayerState = Cast<ADuraPlayerState>(PlayerState);
    }
    return DuraPlayerState;
}

UDuraAbilitySystemComponent* UDuraWidgetController::GetDuraASC()
{
    if(!DuraAbilitySystemComponent)
    {
        DuraAbilitySystemComponent = Cast<UDuraAbilitySystemComponent>(AbilitySystemComponent);
    }
    return DuraAbilitySystemComponent;
}

UDuraAttributeSet* UDuraWidgetController::GetDuraAS()
{
    if(!DuraAttributeSet)
    {
        DuraAttributeSet = Cast<UDuraAttributeSet>(AttributeSet);
    }
    return DuraAttributeSet;
}
