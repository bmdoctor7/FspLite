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

	// The Host stays in the lobby until the first remote player joins.
	UPROPERTY(EditDefaultsOnly, Category = "Session", meta = (ClampMin = "1"))
	int32 MinimumPlayersToStart = 2;

private:
	bool bTravelStarted = false;
};
