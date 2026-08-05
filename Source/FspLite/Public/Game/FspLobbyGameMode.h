#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "FspLobbyGameMode.generated.h"

UCLASS()
class FSPLITE_API AFspLobbyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	virtual void PostLogin(APlayerController* NewPlayer) override;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Session")
	FString GameMapPath = TEXT("/Game/Scene/NewMap");

private:
	bool bTravelStarted = false;
};
