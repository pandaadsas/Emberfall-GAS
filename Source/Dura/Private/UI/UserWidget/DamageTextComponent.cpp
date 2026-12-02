// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License


#include "UI/UserWidget/DamageTextComponent.h"
#include "Blueprint/UserWidget.h"

void UDamageTextComponent::SetRecycleCallback(FRecycle Callback)
{
    Recycle = MoveTemp(Callback);
}

void UDamageTextComponent::SetPooled(bool bPooled)
{
    if (bPooled)
    {
        bTickBeforePooling = IsComponentTickEnabled();
        if (UUserWidget* PopupWidget = GetUserWidgetObject())
        {
            PopupWidget->StopAllAnimations();
        }
    }

    SetVisibility(!bPooled);
    SetComponentTickEnabled(!bPooled && bTickBeforePooling);
}

void UDamageTextComponent::DestroyComponent(bool bPromoteChildren)
{
    // The existing Blueprint ends each popup with DestroyComponent.
    if (!bPromoteChildren && Recycle.IsBound() && Recycle.Execute(*this))
    {
        return;
    }

    Recycle.Unbind();
    Super::DestroyComponent(bPromoteChildren);
}

