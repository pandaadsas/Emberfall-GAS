// Copyright (c) 2026 panda | Emberfall 余烬陨落 | MIT License

#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetManager.h"
#include "DuraAssetManager.generated.h"

class UDuraLanMatchDefinition;
class UDuraLanMatchFeatureAction;

/**
 * 
 */
UCLASS()
class DURA_API UDuraAssetManager : public UAssetManager
{
	GENERATED_BODY()
public:
	static UDuraAssetManager& Get();
    const UDuraLanMatchDefinition* LoadLanMatchDefinition(FName Name) const;
    UDuraLanMatchFeatureAction* FindFeatureMatch(FName MatchName) const;
    bool RegisterFeatureMatch(UDuraLanMatchFeatureAction& Action);
    void UnregisterFeatureMatch(UDuraLanMatchFeatureAction& Action);

protected:

	virtual void StartInitialLoading() override;

private:
    TMap<FName, TWeakObjectPtr<UDuraLanMatchFeatureAction>> ActiveFeatureMatches;
};
