#include "Game/FspLiteGameState.h"

#include "Character/SnakePawn.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "Movement/SimpleSnakeMovement.h"
#include "Net/UnrealNetwork.h"

AFspLiteGameState::AFspLiteGameState()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	bReplicates = true;
	SetNetUpdateFrequency(10.0f);
}

void AFspLiteGameState::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority())
	{
		const double FixedStep = 1.0 / FspLiteSimulation::LogicFrameRate;
		AccumulatedSeconds = FMath::Min(
			AccumulatedSeconds + static_cast<double>(DeltaSeconds),
			FixedStep * FspLiteSimulation::MaxFramesPerTick);
		int32 AdvancedFrames = 0;
		while (AccumulatedSeconds >= FixedStep
			&& AdvancedFrames < FspLiteSimulation::MaxFramesPerTick)
		{
			AccumulatedSeconds -= FixedStep;
			AdvanceServerFrame();
			++AdvancedFrames;
		}
		return;
	}

	TickClientFrames(DeltaSeconds);
}

void AFspLiteGameState::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AFspLiteGameState, AuthoritativeFrame);
}

void AFspLiteGameState::AdvanceServerFrame()
{
	FSimpleFrameCommandSet FrameSet;
	FrameSet.Frame = ++AuthoritativeFrame;

	TArray<ASnakePawn*> Snakes;
	for (TActorIterator<ASnakePawn> It(GetWorld()); It; ++It)
	{
		Snakes.Add(*It);
	}
	Snakes.Sort([](const ASnakePawn& Left, const ASnakePawn& Right)
	{
		const APlayerState* LeftPlayerState = Left.GetPlayerState();
		const APlayerState* RightPlayerState = Right.GetPlayerState();
		const int32 LeftId = LeftPlayerState ? LeftPlayerState->GetPlayerId() : Left.GetUniqueID();
		const int32 RightId = RightPlayerState ? RightPlayerState->GetPlayerId() : Right.GetUniqueID();
		return LeftId < RightId;
	});

	FrameSet.Commands.Reserve(Snakes.Num());
	for (ASnakePawn* Snake : Snakes)
	{
		FSimpleSnakeFrameCommand& Command = FrameSet.Commands.AddDefaulted_GetRef();
		Command.Snake = Snake;
		Command.QuantizedTurnInput = Snake->GetServerTurnInput();
	}

	ExecuteFrame(FrameSet);
	LastExecutedFrame = FrameSet.Frame;
	ServerFrameHistory.Add(FrameSet);
	if (ServerFrameHistory.Num() > FspLiteSimulation::FrameBroadcastRedundancy)
	{
		ServerFrameHistory.RemoveAt(
			0,
			ServerFrameHistory.Num() - FspLiteSimulation::FrameBroadcastRedundancy,
			EAllowShrinking::No);
	}

	FSimpleFrameBatch Batch;
	Batch.LatestServerFrame = AuthoritativeFrame;
	Batch.Frames = ServerFrameHistory;
	MulticastFrameBatch(Batch);
}

void AFspLiteGameState::ExecuteFrame(const FSimpleFrameCommandSet& FrameSet)
{
	for (const FSimpleSnakeFrameCommand& Command : FrameSet.Commands)
	{
		if (Command.Snake)
		{
			Command.Snake->ApplySimulationFrame(FrameSet.Frame, Command.QuantizedTurnInput);
		}
	}
}

void AFspLiteGameState::TickClientFrames(const float DeltaSeconds)
{
	if (!bClientClockInitialized)
	{
		return;
	}

	const double FixedStep = 1.0 / FspLiteSimulation::LogicFrameRate;
	AccumulatedSeconds = FMath::Min(
		AccumulatedSeconds + static_cast<double>(DeltaSeconds),
		FixedStep * FspLiteSimulation::MaxFramesPerTick);
	int32 AdvancedFrames = 0;
	while (AccumulatedSeconds >= FixedStep
		&& AdvancedFrames < FspLiteSimulation::MaxFramesPerTick)
	{
		const int64 NextFrame = LastExecutedFrame + 1;
		FSimpleFrameCommandSet* FrameSet = PendingClientFrames.Find(NextFrame);
		if (!FrameSet)
		{
			AccumulatedSeconds = FMath::Min(AccumulatedSeconds, FixedStep);
			break;
		}

		ExecuteFrame(*FrameSet);
		PendingClientFrames.Remove(NextFrame);
		LastExecutedFrame = NextFrame;
		AccumulatedSeconds -= FixedStep;
		++AdvancedFrames;
	}
}

void AFspLiteGameState::QueueFrameBatch(const FSimpleFrameBatch& Batch)
{
	int64 EarliestFrame = MAX_int64;
	for (const FSimpleFrameCommandSet& FrameSet : Batch.Frames)
	{
		if (FrameSet.Frame > LastExecutedFrame)
		{
			PendingClientFrames.FindOrAdd(FrameSet.Frame) = FrameSet;
			EarliestFrame = FMath::Min(EarliestFrame, FrameSet.Frame);
		}
	}

	if (!bClientClockInitialized && EarliestFrame != MAX_int64)
	{
		LastExecutedFrame = EarliestFrame - 1;
		AccumulatedSeconds = 0.0;
		bClientClockInitialized = true;
	}
}

void AFspLiteGameState::MulticastFrameBatch_Implementation(const FSimpleFrameBatch& Batch)
{
	if (!HasAuthority())
	{
		QueueFrameBatch(Batch);
	}
}
