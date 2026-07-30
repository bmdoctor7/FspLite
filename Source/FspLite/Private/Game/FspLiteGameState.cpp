#include "Game/FspLiteGameState.h"

#include "Character/SnakePawn.h"
#include "Core/FspLiteLog.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "Movement/SimpleSnakeMovement.h"
#include "Net/UnrealNetwork.h"
#include "Player/FspPlayerController.h"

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
		TickServer(DeltaSeconds);
	}
	else
	{
		TickClient(DeltaSeconds);
	}
}

void AFspLiteGameState::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AFspLiteGameState, AuthoritativeServerFrame);
}

int64 AFspLiteGameState::GetAuthoritativeFrame() const
{
	return AuthoritativeServerFrame * FspLiteSimulation::ClientFrameRateMultiple;
}

int64 AFspLiteGameState::GetInputReferenceServerFrame() const
{
	return HasAuthority()
		? AuthoritativeServerFrame
		: FMath::Max(
			AuthoritativeServerFrame,
			ClientFrameBuffer.GetLatestReceivedServerFrame());
}

void AFspLiteGameState::SubmitInputPacket(
	AFspPlayerController& Controller,
	const FFspInputPacket& Packet)
{
	if (!HasAuthority())
	{
		return;
	}
	ASnakePawn* Snake = Controller.GetPawn<ASnakePawn>();
	if (Snake)
	{
		ServerInputBuffer.SubmitInputPacket(*Snake, Packet, AuthoritativeServerFrame);
	}
}

void AFspLiteGameState::ReceiveFrameBatch(const FFspFrameBatch& Batch)
{
	if (HasAuthority())
	{
		return;
	}

	const bool bWasInitialized = ClientFrameBuffer.IsInitialized();
	ClientFrameBuffer.QueueFrameBatch(Batch);
	if (!bWasInitialized && ClientFrameBuffer.IsInitialized())
	{
		LastExecutedLogicFrame =
			(ClientFrameBuffer.GetNextServerFrame() - 1)
			* FspLiteSimulation::ClientFrameRateMultiple;
		ClientAccumulator = 0.0;
	}
}

FFspFrameBatch AFspLiteGameState::BuildFrameHistory(
	const int64 FirstNeededServerFrame) const
{
	FFspFrameBatch Batch;
	Batch.LatestServerFrame = AuthoritativeServerFrame;
	for (const FFspServerFrame& Frame : ServerFrameHistory)
	{
		if (Frame.ServerFrame >= FirstNeededServerFrame)
		{
			Batch.Frames.Add(Frame);
		}
	}
	return Batch;
}

void AFspLiteGameState::TickServer(const float DeltaSeconds)
{
	const double ServerStep = 1.0 / FspLiteSimulation::ServerFrameRate;
	ServerAccumulator = FMath::Min(
		ServerAccumulator + static_cast<double>(DeltaSeconds),
		ServerStep * FspLiteSimulation::MaxFramesPerTick);
	int32 AdvancedFrames = 0;
	while (ServerAccumulator >= ServerStep
		&& AdvancedFrames < FspLiteSimulation::MaxFramesPerTick)
	{
		ServerAccumulator -= ServerStep;
		AdvanceServerFrame();
		++AdvancedFrames;
	}
}

void AFspLiteGameState::AdvanceServerFrame()
{
	TArray<ASnakePawn*> Snakes;
	GetSortedSnakes(Snakes);

	int32 MissingInputCount = 0;
	const FFspServerFrame Frame = ServerInputBuffer.FinalizeFrame(
		++AuthoritativeServerFrame,
		Snakes,
		MissingInputCount);
	TotalMissingInputCount += MissingInputCount;

	const int64 FirstLogicFrame =
		FspLiteSimulation::GetFirstLogicFrame(Frame.ServerFrame);
	// The second logic step is the diagram's inserted empty frame: it reuses the same VKey state.
	for (int32 SubFrame = 0;
		SubFrame < FspLiteSimulation::ClientFrameRateMultiple;
		++SubFrame)
	{
		ExecuteLogicFrame(FirstLogicFrame + SubFrame, Frame.Inputs);
	}

	ServerFrameHistory.Add(Frame);
	if (ServerFrameHistory.Num() > FspLiteSimulation::MaxServerFrameHistory)
	{
		ServerFrameHistory.RemoveAt(
			0,
			ServerFrameHistory.Num() - FspLiteSimulation::MaxServerFrameHistory,
			EAllowShrinking::No);
	}
	BroadcastRecentFrames();
	if (AuthoritativeServerFrame % FspLiteSimulation::ServerFrameRate == 0)
	{
		UE_LOG(
			LogFspLite,
			Display,
			TEXT("FSP serverFrame=%lld logicFrame=%lld players=%d missingInputs=%d"),
			AuthoritativeServerFrame,
			LastExecutedLogicFrame,
			Snakes.Num(),
			TotalMissingInputCount);
	}
}

void AFspLiteGameState::TickClient(const float DeltaSeconds)
{
	if (!ClientFrameBuffer.IsInitialized())
	{
		return;
	}

	const double LogicStep = 1.0 / FspLiteSimulation::LogicFrameRate;
	const bool bShouldCatchUp = ClientFrameBuffer.Num() > 4;
	const double PlaybackRate = bShouldCatchUp ? 1.25 : 1.0;
	ClientAccumulator = FMath::Min(
		ClientAccumulator + static_cast<double>(DeltaSeconds) * PlaybackRate,
		LogicStep * FspLiteSimulation::MaxFramesPerTick);

	int32 AdvancedFrames = 0;
	while (ClientAccumulator >= LogicStep
		&& AdvancedFrames < FspLiteSimulation::MaxFramesPerTick)
	{
		if (!bHasActiveClientFrame)
		{
			if (!ClientFrameBuffer.PopNextFrame(ActiveClientFrame))
			{
				ClientAccumulator = FMath::Min(ClientAccumulator, LogicStep);
				RequestMissingFrameHistory(DeltaSeconds);
				break;
			}
			ActiveClientSubFrame = 0;
			bHasActiveClientFrame = true;
			MissingFrameSeconds = 0.0;
		}

		const int64 LogicFrame =
			FspLiteSimulation::GetFirstLogicFrame(ActiveClientFrame.ServerFrame)
			+ ActiveClientSubFrame;
		ExecuteLogicFrame(LogicFrame, ActiveClientFrame.Inputs);
		if (LogicFrame % FspLiteSimulation::LogicFrameRate == 0)
		{
			UE_LOG(
				LogFspLite,
				Display,
				TEXT("FSP client logicFrame=%lld latestServerFrame=%lld queuedServerFrames=%d"),
				LogicFrame,
				ClientFrameBuffer.GetLatestReceivedServerFrame(),
				ClientFrameBuffer.Num());
		}
		++ActiveClientSubFrame;
		if (ActiveClientSubFrame >= FspLiteSimulation::ClientFrameRateMultiple)
		{
			ActiveClientFrame = FFspServerFrame();
			ActiveClientSubFrame = 0;
			bHasActiveClientFrame = false;
		}

		ClientAccumulator -= LogicStep;
		++AdvancedFrames;
	}
}

void AFspLiteGameState::ExecuteLogicFrame(
	const int64 LogicFrame,
	const TArray<FFspPlayerFrameInput>& Inputs)
{
	for (const FFspPlayerFrameInput& Input : Inputs)
	{
		if (Input.Snake)
		{
			Input.Snake->ApplySimulationFrame(LogicFrame, Input.QuantizedTurnInput);
		}
	}
	LastExecutedLogicFrame = LogicFrame;
}

void AFspLiteGameState::BroadcastRecentFrames()
{
	FFspFrameBatch Batch;
	Batch.LatestServerFrame = AuthoritativeServerFrame;
	const int32 FirstHistoryIndex = FMath::Max(
		0,
		ServerFrameHistory.Num() - FspLiteSimulation::FrameBroadcastRedundancy);
	for (int32 Index = FirstHistoryIndex; Index < ServerFrameHistory.Num(); ++Index)
	{
		Batch.Frames.Add(ServerFrameHistory[Index]);
	}

	for (TActorIterator<AFspPlayerController> It(GetWorld()); It; ++It)
	{
		It->SendFrameBatch(Batch);
	}
}

void AFspLiteGameState::RequestMissingFrameHistory(const float DeltaSeconds)
{
	MissingFrameSeconds += DeltaSeconds;
	if (MissingFrameSeconds < 1.0)
	{
		return;
	}
	MissingFrameSeconds = 0.0;

	for (TActorIterator<AFspPlayerController> It(GetWorld()); It; ++It)
	{
		if (It->IsLocalController())
		{
			It->RequestFrameHistory(ClientFrameBuffer.GetNextServerFrame());
			break;
		}
	}
}

void AFspLiteGameState::GetSortedSnakes(TArray<ASnakePawn*>& OutSnakes) const
{
	OutSnakes.Reset();
	for (TActorIterator<ASnakePawn> It(GetWorld()); It; ++It)
	{
		OutSnakes.Add(*It);
	}
	OutSnakes.Sort([](const ASnakePawn& Left, const ASnakePawn& Right)
	{
		const APlayerState* LeftPlayerState = Left.GetPlayerState();
		const APlayerState* RightPlayerState = Right.GetPlayerState();
		const int32 LeftId = LeftPlayerState ? LeftPlayerState->GetPlayerId() : Left.GetUniqueID();
		const int32 RightId = RightPlayerState ? RightPlayerState->GetPlayerId() : Right.GetUniqueID();
		return LeftId < RightId;
	});
}
