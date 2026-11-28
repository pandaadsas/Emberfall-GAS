// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "GasValidatorSubsystem.h"
#include "SGasValidatorPanel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuraValidatorCachedScanTest, "Dura.Editor.Validator.OpensWithCachedScan",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDuraValidatorCachedScanTest::RunTest(const FString& Parameters)
{
    UGasValidatorSubsystem* Subsystem = GEditor->GetEditorSubsystem<UGasValidatorSubsystem>();
    if (!TestNotNull(TEXT("GAS validator subsystem"), Subsystem))
    {
        return false;
    }

    Subsystem->StartScan();
    if (!TestTrue(TEXT("The scan produced a cached result"), Subsystem->GetLastResult().ScannedAssetCount > 0))
    {
        return false;
    }

    const TSharedRef<SGasValidatorPanel> Panel = SNew(SGasValidatorPanel);
    return true;
}

#endif
