#include "Game/FspLiteGameMode.h"

#include "Character/SnakePawn.h"
#include "Game/FspLiteGameState.h"

AFspLiteGameMode::AFspLiteGameMode()
{
	DefaultPawnClass = ASnakePawn::StaticClass();
	GameStateClass = AFspLiteGameState::StaticClass();
}
