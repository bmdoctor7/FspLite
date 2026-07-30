#include "Game/FspLiteGameMode.h"

#include "Character/SnakePawn.h"
#include "Game/FspLiteGameState.h"
#include "Player/FspPlayerController.h"

AFspLiteGameMode::AFspLiteGameMode()
{
	DefaultPawnClass = ASnakePawn::StaticClass();
	GameStateClass = AFspLiteGameState::StaticClass();
	PlayerControllerClass = AFspPlayerController::StaticClass();
}
