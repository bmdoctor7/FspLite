#include "Game/FspLobbyGameMode.h"

#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "MultiPlayerSessionSubsystem.h"
#include "Engine/GameInstance.h"

void AFspLobbyGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (bTravelStarted || !GameState)
	{
		return;
	}

	UMultiPlayerSessionSubsystem* SessionSubsystem = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMultiPlayerSessionSubsystem>()
		: nullptr;
	if (!SessionSubsystem || SessionSubsystem->DesiredNumPublicConnections <= 0)
	{
		return;
	}

	if (GameState->PlayerArray.Num() < SessionSubsystem->DesiredNumPublicConnections)
	{
		return;
	}

	bTravelStarted = true;
	bUseSeamlessTravel = true;
	// Absolute travel prevents the Lobby's ?game= URL option from overriding NewMap's GameMode.
	GetWorld()->ServerTravel(FString::Printf(TEXT("%s?listen"), *GameMapPath), true);
}
