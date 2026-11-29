// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License


#include "Character/DuraCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/DuraPlayerState.h"
#include "AbilitySystemComponent.h"
#include "Player/DuraPlayerController.h"
#include "UI/HUD/DuraHUD.h"
#include "AbilitySystem/DuraAbilitySystemComponent.h"
#include "AbilitySystem/Data/LevelUpInfo.h"
#include "NiagaraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "DuraGameplayTags.h"
#include "AbilitySystem/Debuff/DebuffNiagaraComponent.h"
#include "Game/DuraGameModeBase.h"
#include "Kismet/GameplayStatics.h"
#include "Game/DuraGameInstance.h"
#include "Game/LoadScreenSaveGame.h"
#include "AbilitySystem/DuraAttributeSet.h"
#include "AbilitySystem/DuraAbilitySystemLibrary.h"
#include "AbilitySystem/Data/AbilityInfo.h"
#include "AbilitySystem/Data/DuraAbilitySet.h"
#include "TimerManager.h"

ADuraCharacter::ADuraCharacter()
{
    CameraBoom = CreateDefaultSubobject<USpringArmComponent>("CameraBoom");
    CameraBoom->SetupAttachment(GetRootComponent());
    CameraBoom->SetUsingAbsoluteRotation(true);
    CameraBoom->bDoCollisionTest = false;

    TopDownCameraComponent = CreateDefaultSubobject<UCameraComponent>("TopDownCameraComponent");
    TopDownCameraComponent->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
    TopDownCameraComponent->bUsePawnControlRotation = false;

    LevelUpNiagaraComponent = CreateDefaultSubobject<UNiagaraComponent>("LevelUpNiagaraComponent");
    LevelUpNiagaraComponent->SetupAttachment(GetRootComponent());
    LevelUpNiagaraComponent->bAutoActivate = false;

	GetCharacterMovement()->bConstrainToPlane = true;
	GetCharacterMovement()->bSnapToPlaneAtStart = true;

	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 500.0f, 0.0f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	bUseControllerRotationYaw = true;

    CharacterClass = ECharacterClass::Elementalist;
}

void ADuraCharacter::ShowMagicCircle_Implementation(UMaterialInterface* DecalMaterial /*= nullptr*/)
{
    if (ADuraPlayerController* PlayerController = Cast<ADuraPlayerController>(GetController()))
	{
        PlayerController->ShowMagicCircle(DecalMaterial);
        PlayerController->bShowMouseCursor = false;
    }
}

void ADuraCharacter::HideMagicCircle_Implementation()
{
    if (ADuraPlayerController* PlayerController = Cast<ADuraPlayerController>(GetController()))
	{
        PlayerController->HideMagicCircle();
        PlayerController->bShowMouseCursor = true;
    }
}

void ADuraCharacter::SaveProgress_Implementation(const FName& CheckPointTag)
{
    // 存档数据只存在于服务器，客户端调用直接忽略
    if(!HasAuthority()) return;

    ADuraGameModeBase* DuraGameMode = Cast<ADuraGameModeBase>(UGameplayStatics::GetGameMode(this));
    if (DuraGameMode && !DuraGameMode->IsLanMatch())
    {
        ULoadScreenSaveGame* SaveData = DuraGameMode->RetrieveInGameSaveData();
        if(!SaveData) return;

        SaveData->PlayerStartTag = CheckPointTag;

        if(ADuraPlayerState* DuraPlayerState = Cast<ADuraPlayerState>(GetPlayerState()))
        {
            SaveData->PlayerLevel = DuraPlayerState->GetPlayerLevel();
            SaveData->XP = DuraPlayerState->GetXP();
            SaveData->SpellPoints = DuraPlayerState->GetSpellPoints();
            SaveData->AttributePoints = DuraPlayerState->GetAttributePoints();
        }

        SaveData->Strength = UDuraAttributeSet::GetStrengthAttribute().GetNumericValue(GetAttributeSet());
        SaveData->Intelligence = UDuraAttributeSet::GetIntelligenceAttribute().GetNumericValue(GetAttributeSet());
        SaveData->Resilience = UDuraAttributeSet::GetResilienceAttribute().GetNumericValue(GetAttributeSet());
        SaveData->Vigor = UDuraAttributeSet::GetVigorAttribute().GetNumericValue(GetAttributeSet());

        SaveData->bFirstTimeLoadIn = false;

        SaveData->SavedAbilities.Empty();
        UDuraAbilitySystemComponent* DuraASC = Cast<UDuraAbilitySystemComponent>(AbilitiesSystemComponent);
        const UAbilityInfo* Catalog = UDuraAbilitySystemLibrary::GetAbilityInfo(this);
        if (!Catalog || !DuraASC) return;

        FForEachAbility SaveAbilityDelegate;
        SaveAbilityDelegate.BindLambda([Catalog, &SaveData](const FGameplayAbilitySpec& AbilitySpec)
            {              
                const FGameplayTag AbilityTag = UDuraAbilitySystemComponent::GetAbilityTagFromSpec(AbilitySpec);
                const FDuraAbilityInfo AbilityInfo = Catalog->FindAbilityInfoForTag(AbilityTag);
                
                FSavedAbility SaveAbility;
                SaveAbility.GameplayAbilityClass = AbilityInfo.Ability;
                SaveAbility.AbilityLevel = AbilitySpec.Level;
                SaveAbility.AbilitySlot = UDuraAbilitySystemComponent::GetSlotFromSpec(AbilitySpec);
                SaveAbility.AbilityStatus = UDuraAbilitySystemComponent::GetStatusFromSpec(AbilitySpec);
                SaveAbility.AbilityTag = AbilityTag;
                SaveAbility.AbilityType = AbilityInfo.AbilityType;

                SaveData->SavedAbilities.AddUnique(SaveAbility);
            }
        );

        DuraASC->ForEachAbility(SaveAbilityDelegate);
        DuraGameMode->SaveInGameProgressData(SaveData);
    }
}

void ADuraCharacter::Die(const FVector& DeathImpulse)
{
    Super::Die(DeathImpulse);

    // 使用 WeakLambda：即使角色在死亡延迟期间被销毁，回调也不会访问失效的 this
    FTimerDelegate DeathTimerDelegate = FTimerDelegate::CreateWeakLambda(this, [this]()
    {
        if(ADuraGameModeBase* DuraGM = Cast<ADuraGameModeBase>(UGameplayStatics::GetGameMode(this)))
        {
            DuraGM->PlayerDied(this);
        }
    });

    GetWorldTimerManager().SetTimer(DeathTimer, DeathTimerDelegate, DeathTime, false);
    TopDownCameraComponent->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);


}

void ADuraCharacter::OnRep_Stunned()
{
    UDuraAbilitySystemComponent* DuraASC = Cast<UDuraAbilitySystemComponent>(AbilitiesSystemComponent);
    if(DuraASC)
    {
        FGameplayTagContainer BlockTags;
        BlockTags.AddTag(FDuraGameplayTags::Get().Player_Block_CursorTrace);
        BlockTags.AddTag(FDuraGameplayTags::Get().Player_Block_InputHeld);
        BlockTags.AddTag(FDuraGameplayTags::Get().Player_Block_InputPressed);
        BlockTags.AddTag(FDuraGameplayTags::Get().Player_Block_InputReleased);
        
        if(bIsStunned)
        {
            DuraASC->AddLooseGameplayTags(BlockTags);
            StunnedDebuffComponent->Activate();
        }
        else
        {
            DuraASC->RemoveLooseGameplayTags(BlockTags);
            StunnedDebuffComponent->Deactivate();
        }
    }
}

void ADuraCharacter::OnRep_Burned()
{
    if(bIsBurned)
    {
        BurnDebuffComponent->Activate();
    }
    else
    {
        BurnDebuffComponent->Deactivate();
    }
}


int32 ADuraCharacter::GetSpellPoints_Implementation() const
{
     ADuraPlayerState* DuraPlayerState = CastChecked<ADuraPlayerState>(GetPlayerState());
     return DuraPlayerState->GetSpellPoints();   
}

int32 ADuraCharacter::GetAttributePoints_Implementation() const
{
     ADuraPlayerState* DuraPlayerState = CastChecked<ADuraPlayerState>(GetPlayerState());
     return DuraPlayerState->GetAttributePoints();
}

void ADuraCharacter::AddToSpellPoints_Implementation(int32 InSpellPoints)
{
    ADuraPlayerState* DuraPlayerState = CastChecked<ADuraPlayerState>(GetPlayerState());
    DuraPlayerState->AddToSpellPoints(InSpellPoints);
}

void ADuraCharacter::AddToAttributePoints_Implementation(int32 InAttributePoints)
{
    ADuraPlayerState* DuraPlayerState = CastChecked<ADuraPlayerState>(GetPlayerState());
    DuraPlayerState->AddToAttributePoints(InAttributePoints);

}

void ADuraCharacter::AddToPlayerLevel_Implementation(int32 InPlayerLevel)
{
    ADuraPlayerState* DuraPlayerState = CastChecked<ADuraPlayerState>(GetPlayerState());
    DuraPlayerState->AddToLevel(InPlayerLevel);

    UDuraAbilitySystemComponent* DuraASC = CastChecked<UDuraAbilitySystemComponent>(GetAbilitySystemComponent());
    DuraASC->UpdateAbilityStatuses(DuraPlayerState->GetPlayerLevel());
}

void ADuraCharacter::AddToXP_Implementation(int32 InXP)
{
    ADuraPlayerState* DuraPlayerState = CastChecked<ADuraPlayerState>(GetPlayerState());
    DuraPlayerState->AddToXP(InXP);
}

void ADuraCharacter::LevelUp_Implementation()
{
    MulticastLevelUpParticles();
}

int32 ADuraCharacter::GetXP_Implementation() const
{
    ADuraPlayerState* DuraPlayerState = CastChecked<ADuraPlayerState>(GetPlayerState());
    return DuraPlayerState->GetXP();
}

int32 ADuraCharacter::FindLevelForXP_Implementation(int32 InXP) const
{
    ADuraPlayerState* DuraPlayerState = CastChecked<ADuraPlayerState>(GetPlayerState());
    if(!DuraPlayerState->LevelUpInfoDataAsset) return 1;
    return DuraPlayerState->LevelUpInfoDataAsset->FindLevelForXP(InXP);
}

int32 ADuraCharacter::GetAttributePointsReward_Implementation(int32 Level) const
{
    ADuraPlayerState* DuraPlayerState = CastChecked<ADuraPlayerState>(GetPlayerState());
    if(!DuraPlayerState->LevelUpInfoDataAsset || !DuraPlayerState->LevelUpInfoDataAsset->LevelUpInformation.IsValidIndex(Level)) return 0;
    return DuraPlayerState->LevelUpInfoDataAsset->LevelUpInformation[Level].AttributePointAward;
}

int32 ADuraCharacter::GetSpellPointsReward_Implementation(int32 Level) const
{
    ADuraPlayerState* DuraPlayerState = CastChecked<ADuraPlayerState>(GetPlayerState());
    if(!DuraPlayerState->LevelUpInfoDataAsset || !DuraPlayerState->LevelUpInfoDataAsset->LevelUpInformation.IsValidIndex(Level)) return 0;
    return DuraPlayerState->LevelUpInfoDataAsset->LevelUpInformation[Level].SpellPointAward;
}

void ADuraCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

    //服务器端, 初始化ASC
	InitAbilityActorInfo();
    ADuraGameModeBase* DuraGameMode = GetWorld()->GetAuthGameMode<ADuraGameModeBase>();
    if (DuraGameMode && DuraGameMode->IsLanMatch())
    {
        UDuraAbilitySystemComponent* DuraASC = CastChecked<UDuraAbilitySystemComponent>(AbilitiesSystemComponent);
        if (!DuraASC->bStartupAbilitiesGiven)
        {
            InitializeDefaultAttributes();
            DuraASC->InitializeStartupAbilities(StartupAbilitySet);
        }
        else
        {
            ApplyAttributeInitEffectToSelf(VitalInitEffectClass, 1.f);
            DuraASC->ActivateEquippedPassives();
        }
        DuraGameMode->GrantLanFeatureAbilities(*DuraASC);
        return;
    }

    LoadProgress();
    if (DuraGameMode)
    {
        DuraGameMode->LoadWorldState(GetWorld());
    }
}

void ADuraCharacter::UnPossessed()
{
    if (HasAuthority() && AbilitiesSystemComponent && AbilitiesSystemComponent->GetAvatarActor() == this)
    {
        AbilitiesSystemComponent->CancelAllAbilities();
    }
    Super::UnPossessed();
}

void ADuraCharacter::LoadProgress()
{
    ADuraGameModeBase* DuraGameMode = Cast<ADuraGameModeBase>(UGameplayStatics::GetGameMode(this));  
    if(DuraGameMode)
    {
        ULoadScreenSaveGame* SaveData = DuraGameMode->RetrieveInGameSaveData();
        if(!SaveData) return;

        if(SaveData->bFirstTimeLoadIn)
        {
            InitializeDefaultAttributes();
            CastChecked<UDuraAbilitySystemComponent>(AbilitiesSystemComponent)->InitializeStartupAbilities(StartupAbilitySet);
        }
        else
        {
            //从磁盘加载技能
            if(UDuraAbilitySystemComponent* DuraASC = Cast<UDuraAbilitySystemComponent>(AbilitiesSystemComponent))
            {
                DuraASC->AddCharacterAbilitiesFromSaveData(SaveData);
            }

            if(ADuraPlayerState* DuraPlayerState = Cast<ADuraPlayerState>(GetPlayerState()))
            {
                DuraPlayerState->SetLevel(SaveData->PlayerLevel);
                DuraPlayerState->SetXP(SaveData->XP);
                DuraPlayerState->SetAttributePoints(SaveData->AttributePoints);
                DuraPlayerState->SetSpellPoints(SaveData->SpellPoints);
            }

            UDuraAbilitySystemLibrary::InitializeDefaultAttributesFromSaveData(this, AbilitiesSystemComponent, SaveData);
        }
    }
}

void ADuraCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

    if (!HasAuthority() && GetPlayerState<ADuraPlayerState>())
    {
        //客户端, 初始化ASC
	    InitAbilityActorInfo();
    }
    
}

void ADuraCharacter::OnRep_Controller()
{
    Super::OnRep_Controller();

    if (IsLocallyControlled() && AbilitiesSystemComponent && AbilitiesSystemComponent->GetAvatarActor() == this)
    {
        AbilitiesSystemComponent->RefreshAbilityActorInfo();
        TryInitializeOverlay();
    }
}

int32 ADuraCharacter::GetPlayerLevel_Implementation() const
{
	ADuraPlayerState* playerState = GetPlayerState<ADuraPlayerState>();
	check(playerState);

	return playerState->GetPlayerLevel();
}

void ADuraCharacter::InitAbilityActorInfo()
{
	ADuraPlayerState* playerState = GetPlayerState<ADuraPlayerState>();
	check(playerState);

	AbilitiesSystemComponent = playerState->GetAbilitySystemComponent();
	AttributeSet = playerState->GetAttributeSet();
	check(AbilitiesSystemComponent);

	// OnRep_PlayerState 可能多次触发（重新 Possess 等），先解绑再注册避免回调堆积
	AbilitiesSystemComponent->RegisterGameplayTagEvent(FDuraGameplayTags::Get().Debuff_Stun, EGameplayTagEventType::NewOrRemoved).RemoveAll(this);
	AbilitiesSystemComponent->RegisterGameplayTagEvent(FDuraGameplayTags::Get().Debuff_Stun, EGameplayTagEventType::NewOrRemoved)
	.AddUObject(this, &ADuraCharacter::StunTagChanged);

	AbilitiesSystemComponent->InitAbilityActorInfo(playerState, this);
	OnASCRegistered.Broadcast(AbilitiesSystemComponent);

	CastChecked<UDuraAbilitySystemComponent>(AbilitiesSystemComponent)->AbilityActorInfoSet();

    TryInitializeOverlay();
}

void ADuraCharacter::TryInitializeOverlay()
{
    if (APlayerController* PC = Cast<APlayerController>(GetController()); PC && PC->IsLocalController())
    {
        if (ADuraHUD* HUD = Cast<ADuraHUD>(PC->GetHUD()))
        {
            HUD->InitOverlay(PC, GetPlayerState(), AbilitiesSystemComponent, AttributeSet);
        }
    }
}

void ADuraCharacter::MulticastLevelUpParticles_Implementation() const
{
    if(IsValid(LevelUpNiagaraComponent))
    {
        const FVector CameraLocation = TopDownCameraComponent->GetComponentLocation();
        const FVector NiagaraSystemLocation = LevelUpNiagaraComponent->GetComponentLocation();
        const FRotator ToCameraRotation = (CameraLocation - NiagaraSystemLocation).Rotation();

        LevelUpNiagaraComponent->SetWorldRotation(ToCameraRotation);
        LevelUpNiagaraComponent->Activate(true);
    }
}
