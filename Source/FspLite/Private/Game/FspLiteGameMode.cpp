#include "Game/FspLiteGameMode.h"

#include "Character/SnakePawn.h"
#include "Core/FspLiteLog.h"
#include "Engine/World.h"
#include "Game/FspLiteGameState.h"
#include "Player/FspPlayerController.h"

AFspLiteGameMode::AFspLiteGameMode()
{
	DefaultPawnClass = ASnakePawn::StaticClass();
	GameStateClass = AFspLiteGameState::StaticClass();
	PlayerControllerClass = AFspPlayerController::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
}

void AFspLiteGameMode::BeginPlay()
{
	Super::BeginPlay();
	MatchStartTimeSeconds = GetWorld()->GetTimeSeconds();
	if (AFspLiteGameState* FrameGameState = GetGameState<AFspLiteGameState>())
	{
		FrameGameState->SetMatchEndTimeSeconds(MatchStartTimeSeconds + MatchDurationSeconds);
	}
}

void AFspLiteGameMode::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bMatchFinished || GetWorld()->GetTimeSeconds() < MatchStartTimeSeconds + MatchDurationSeconds)
	{
		return;
	}

	bMatchFinished = true;
	if (AFspLiteGameState* FrameGameState = GetGameState<AFspLiteGameState>())
	{
		FrameGameState->SetFrameSimulationActive(false);
	}
	UE_LOG(LogFspLite, Display, TEXT("Match duration reached after %.1f seconds."), MatchDurationSeconds);
}
