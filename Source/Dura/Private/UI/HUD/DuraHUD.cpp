// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License


#include "UI/HUD/DuraHUD.h"
#include "Player/DuraPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/UserWidget.h"
#include "UI/UserWidget/DuraUserWidget.h"
#include "UI/WidgetController/DuraOverlayWidgetController.h"
#include "AbilitySystemComponent.h"
#include "UI/WidgetController/AttributeMenuWidgetController.h"
#include "UI/WidgetController/SpellMenuWidgetController.h"

UDuraOverlayWidgetController* ADuraHUD::GetOverlayWidgetController(const FWidgetControllerParams& WCParams)
{
	if (OverlayWidgetController == nullptr)
	{
		OverlayWidgetController = NewObject<UDuraOverlayWidgetController>(this, OverlayWidgetControllerClass);
		OverlayWidgetController->SetWidgetControllerParams(WCParams);
		OverlayWidgetController->BindCallbacksToDependencies();
	}
	return OverlayWidgetController;
}

UAttributeMenuWidgetController* ADuraHUD::GetAttributeMenuWidgetController(const FWidgetControllerParams& WCParams)
{
	if (AttributeMenuWidgetController == nullptr)
	{
		AttributeMenuWidgetController = NewObject<UAttributeMenuWidgetController>(this, AttributeMenuWidgetControllerClass);
		AttributeMenuWidgetController->SetWidgetControllerParams(WCParams);
		AttributeMenuWidgetController->BindCallbacksToDependencies();
	}
	return AttributeMenuWidgetController;
}

USpellMenuWidgetController* ADuraHUD::GetSpellMenuWidgetController(const FWidgetControllerParams& WCParams)
{
    if (SpellMenuWidgetController == nullptr)
	{
		SpellMenuWidgetController = NewObject<USpellMenuWidgetController>(this, SpellMenuWidgetControllerClass);
		SpellMenuWidgetController->SetWidgetControllerParams(WCParams);
		SpellMenuWidgetController->BindCallbacksToDependencies();
	}
	return SpellMenuWidgetController;
}

void ADuraHUD::InitOverlay(APlayerController* PC, APlayerState* PS, UAbilitySystemComponent* ASC, UAttributeSet* AS)
{
    if (!IsValid(PC) || !PC->IsLocalController() || !PC->GetLocalPlayer() || !IsValid(PS) || !ASC || !AS)
    {
        return;
    }

    checkf(OverlayWidgetClass, TEXT("Overlay Widget Class uninitialized, please fill out BP_DuraHUD"));
    checkf(OverlayWidgetControllerClass, TEXT("Overlay Widget Controller Class uninitialized, please fill out BP_DuraHUD"));

    const FWidgetControllerParams Params(PC, PS, ASC, AS);
    UDuraOverlayWidgetController* Controller = GetOverlayWidgetController(Params);
    if (!IsValid(OverlayWidget))
    {
        OverlayWidget = CreateWidget<UDuraUserWidget>(PC, OverlayWidgetClass);
        if (!IsValid(OverlayWidget))
        {
            return;
        }
        OverlayWidget->SetWidgetController(Controller);
        OverlayWidget->AddToPlayerScreen();
    }
    Controller->BroadcastInitialValue();
}

void ADuraHUD::BeginPlay()
{
    Super::BeginPlay();

    APlayerController* PC = GetOwningPlayerController();
    ADuraPlayerState* PS = PC ? PC->GetPlayerState<ADuraPlayerState>() : nullptr;
    if (PS && PC->GetPawn())
    {
        InitOverlay(PC, PS, PS->GetAbilitySystemComponent(), PS->GetAttributeSet());
    }
}
