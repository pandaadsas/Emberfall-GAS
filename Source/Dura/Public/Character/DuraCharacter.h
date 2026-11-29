// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#pragma once

#include "CoreMinimal.h"
#include "Character/DuraCharacterBase.h"
#include "Interaction/PlayerInterface.h"
#include "DuraCharacter.generated.h"

class UNiagaraComponent;
class UCameraComponent;
class USpringArmComponent;
class UDuraAbilitySet;
/**
 * 
 */
UCLASS()
class DURA_API ADuraCharacter : public ADuraCharacterBase, public IPlayerInterface
{
	GENERATED_BODY()
	
public:
	ADuraCharacter();

    // 玩家接口
    virtual void AddToXP_Implementation(int32 InXP) override;
    virtual void LevelUp_Implementation() override;
    virtual int32 GetXP_Implementation() const override;
    virtual int32 FindLevelForXP_Implementation(int32 InXP) const override;

    virtual int32 GetAttributePointsReward_Implementation(int32 Level) const override;
    virtual int32 GetSpellPointsReward_Implementation(int32 Level) const override; 
    virtual void AddToPlayerLevel_Implementation(int32 InPlayerLevel) override;
    virtual void AddToAttributePoints_Implementation(int32 InAttributePoints) override;
    virtual void AddToSpellPoints_Implementation(int32 InSpellPoints) override;

    virtual int32 GetAttributePoints_Implementation() const override;
    virtual int32 GetSpellPoints_Implementation() const override;

    virtual void ShowMagicCircle_Implementation(UMaterialInterface* DecalMaterial) override;
    virtual void HideMagicCircle_Implementation() override;

    virtual void SaveProgress_Implementation(const FName& CheckPointTag) override;
    // 玩家接口结束

    //战斗接口 

    virtual int32 GetPlayerLevel_Implementation() const override;
    virtual void Die(const FVector& DeathImpulse) override;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
    float DeathTime = 5.f;

    FTimerHandle DeathTimer;
    //战斗接口结束

    virtual void OnRep_Stunned() override;
    virtual void OnRep_Burned() override;

    void LoadProgress();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
    TObjectPtr<UNiagaraComponent> LevelUpNiagaraComponent;
protected:
	virtual void PossessedBy(AController* NewController) override;
    virtual void UnPossessed() override;
	virtual void OnRep_PlayerState() override;
	virtual void OnRep_Controller() override;
	
private:
    UPROPERTY(EditDefaultsOnly, Category = "Abilities")
    TObjectPtr<UDuraAbilitySet> StartupAbilitySet;

    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UCameraComponent> TopDownCameraComponent;

    UPROPERTY(VisibleAnywhere)
    TObjectPtr<USpringArmComponent> CameraBoom;

	virtual void InitAbilityActorInfo() override;
	void TryInitializeOverlay();

    UFUNCTION(NetMulticast, Reliable)
    void MulticastLevelUpParticles() const;
};
