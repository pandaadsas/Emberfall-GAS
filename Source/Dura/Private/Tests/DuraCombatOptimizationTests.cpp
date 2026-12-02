// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/DuraAbilitySystemLibrary.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "UI/UserWidget/DamageTextComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuraRadialTargetTest, "Dura.Runtime.GAS.RadialTargetScale",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDuraRadialTargetTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Test world"), World))
    {
        return false;
    }
    ON_SCOPE_EXIT { World->DestroyWorld(false); };

    const auto AddBox = [World](const FVector& Location, ECollisionChannel ObjectType)
    {
        AActor* Actor = World->SpawnActor<AActor>();
        UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
        Actor->SetRootComponent(Box);
        Box->SetBoxExtent(FVector(20.f));
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetCollisionObjectType(ObjectType);
        Box->SetCollisionResponseToAllChannels(ECR_Ignore);
        Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        Box->SetWorldLocation(Location);
        Box->RegisterComponent();
        return Actor;
    };

    AActor* Target = AddBox(FVector(150, 0, 0), ECC_Pawn);
    const auto Scale = [Target](const AActor* Source = nullptr)
    {
        return UDuraAbilitySystemLibrary::GetRadialDamageScale(*Target, Source, FVector::ZeroVector, 100.f, 200.f);
    };

    TestTrue(TEXT("Falloff uses the closest visible collision impact"), FMath::IsNearlyEqual(Scale(), 0.7f, 0.02f));
    TestEqual(TEXT("The source does not hit itself"), Scale(Target), 0.f);

    AActor* Wall = AddBox(FVector(70, 0, 0), ECC_WorldStatic);
    TestEqual(TEXT("An opaque wall blocks radial damage"), Scale(), 0.f);
    TestTrue(TEXT("The damage causer can be ignored by the visibility trace"), FMath::IsNearlyEqual(Scale(Wall), 0.7f, 0.02f));
    Wall->Destroy();

    Target->SetActorLocation(FVector(85, 0, 0));
    TestEqual(TEXT("Hits inside the inner radius receive full damage"), Scale(), 1.f);
    Target->SetActorLocation(FVector(250, 0, 0));
    TestEqual(TEXT("Targets outside the outer radius receive no damage"), Scale(), 0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuraDamageTextRecycleTest, "Dura.Runtime.UI.DamageTextRecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDuraDamageTextRecycleTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Test world"), World))
    {
        return false;
    }
    ON_SCOPE_EXIT { World->DestroyWorld(false); };

    AActor* Owner = World->SpawnActor<AActor>();
    UDamageTextComponent* Component = NewObject<UDamageTextComponent>(Owner);
    Component->RegisterComponent();
    bool bAcceptRecycle = true;
    Component->SetRecycleCallback(UDamageTextComponent::FRecycle::CreateLambda(
        [&bAcceptRecycle](UDamageTextComponent& Popup)
        {
            if (bAcceptRecycle)
            {
                Popup.SetPooled(true);
            }
            return bAcceptRecycle;
        }));

    Component->K2_DestroyComponent(Component);
    TestTrue(TEXT("Blueprint completion keeps a reusable component registered"), Component->IsRegistered());
    TestFalse(TEXT("An idle component is hidden"), Component->IsVisible());
    TestFalse(TEXT("An idle component does not tick"), Component->IsComponentTickEnabled());

    Component->SetPooled(false);
    TestTrue(TEXT("Reuse shows the same component"), Component->IsVisible());

    bAcceptRecycle = false;
    Component->K2_DestroyComponent(Component);
    TestFalse(TEXT("A component rejected by the pool is unregistered"), Component->IsRegistered());
    return true;
}

#endif
