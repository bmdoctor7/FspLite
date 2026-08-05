#include "Game/FspLobbyGameMode.h"

#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"

void AFspLobbyGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (bTravelStarted || !GameState)
	{
		return;
	}

	if (GameState->PlayerArray.Num() < MinimumPlayersToStart)
	{
		return;
	}

	bTravelStarted = true;
	bUseSeamlessTravel = true;
	// Absolute travel prevents the Lobby's ?game= URL option from overriding NewMap's GameMode.
	GetWorld()->ServerTravel(FString::Printf(TEXT("%s?listen"), *GameMapPath), true);
}
