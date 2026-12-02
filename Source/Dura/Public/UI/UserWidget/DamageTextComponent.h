// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#pragma once

#include "CoreMinimal.h"
#include "Components/WidgetComponent.h"
#include "DamageTextComponent.generated.h"

/**
 * 
 */
UCLASS()
class DURA_API UDamageTextComponent : public UWidgetComponent
{
	GENERATED_BODY()
	
public:
    DECLARE_DELEGATE_RetVal_OneParam(bool, FRecycle, UDamageTextComponent&);

    void SetRecycleCallback(FRecycle Callback);
    void SetPooled(bool bPooled);
    virtual void DestroyComponent(bool bPromoteChildren = false) override;

	UFUNCTION(BlueprintImplementableEvent, BlueprintCallable)
	void SetDamageText(float Damage, bool bBlockedHit, bool bCriticalHit);

private:
    FRecycle Recycle;
    bool bTickBeforePooling = true;
};
