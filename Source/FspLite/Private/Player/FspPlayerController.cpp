#include "Player/FspPlayerController.h"

#include "Game/FspLiteGameState.h"
#include "Movement/SimpleSnakeMovement.h"

AFspPlayerController::AFspPlayerController()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AFspPlayerController::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	GenerateAndSendInput(DeltaSeconds);
}

void AFspPlayerController::SetLocalTurnInput(const int16 QuantizedTurnInput)
{
	if (IsLocalController())
	{
		LocalTurnInput = QuantizedTurnInput;
	}
}

void AFspPlayerController::SendFrameBatch(const FFspFrameBatch& Batch)
{
	if (HasAuthority() && !IsLocalController())
	{
		ClientReceiveFrameBatch(Batch);
	}
}

void AFspPlayerController::RequestFrameHistory(const int64 FirstNeededServerFrame)
{
	if (IsLocalController() && GetNetMode() == NM_Client)
	{
		ServerRequestFrameHistory(FMath::Max<int64>(1, FirstNeededServerFrame));
	}
}

void AFspPlayerController::GenerateAndSendInput(const float DeltaSeconds)
{
	if (!IsLocalController())
	{
		return;
	}

	AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>();
	if (!FrameGameState || !GetPawn())
	{
		return;
	}

	const int64 ReferenceFrame = FrameGameState->GetInputReferenceServerFrame();
	const int64 DesiredTargetFrame = FMath::Max<int64>(
		1,
		ReferenceFrame + FspLiteSimulation::InputDelayServerFrames + 1);
	if (LastGeneratedTargetFrame == 0 && ReferenceFrame > 0)
	{
		LastGeneratedTargetFrame = ReferenceFrame;
	}

	bool bGeneratedInput = false;
	for (int64 TargetFrame = LastGeneratedTargetFrame + 1;
		TargetFrame <= DesiredTargetFrame;
		++TargetFrame)
	{
		FFspVKey& VKey = LocalInputHistory.FindOrAdd(TargetFrame);
		VKey.TargetServerFrame = TargetFrame;
		VKey.QuantizedTurnInput = LocalTurnInput;
		bGeneratedInput = true;
	}
	LastGeneratedTargetFrame = FMath::Max(LastGeneratedTargetFrame, DesiredTargetFrame);

	InputSendAccumulator += DeltaSeconds;
	const double SendInterval = 1.0 / FspLiteSimulation::ServerFrameRate;
	if (!bGeneratedInput && InputSendAccumulator < SendInterval)
	{
		return;
	}
	InputSendAccumulator = 0.0;

	FFspInputPacket Packet;
	const int64 FirstFrame = FMath::Max<int64>(
		1,
		LastGeneratedTargetFrame - FspLiteSimulation::InputRedundancy + 1);
	for (int64 Frame = FirstFrame; Frame <= LastGeneratedTargetFrame; ++Frame)
	{
		if (const FFspVKey* VKey = LocalInputHistory.Find(Frame))
		{
			Packet.VKeys.Add(*VKey);
		}
	}
	if (!Packet.VKeys.IsEmpty())
	{
		SendInputPacket(Packet);
	}

	const int64 FirstFrameToKeep = FMath::Max<int64>(1, ReferenceFrame - 2);
	for (auto It = LocalInputHistory.CreateIterator(); It; ++It)
	{
		if (It.Key() < FirstFrameToKeep)
		{
			It.RemoveCurrent();
		}
	}
}

void AFspPlayerController::SendInputPacket(const FFspInputPacket& Packet)
{
	if (HasAuthority())
	{
		if (AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>())
		{
			FrameGameState->SubmitInputPacket(*this, Packet);
		}
		return;
	}
	ServerSubmitInputPacket(Packet);
}

void AFspPlayerController::ServerSubmitInputPacket_Implementation(const FFspInputPacket& Packet)
{
	if (AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>())
	{
		FrameGameState->SubmitInputPacket(*this, Packet);
	}
}

void AFspPlayerController::ClientReceiveFrameBatch_Implementation(const FFspFrameBatch& Batch)
{
	if (AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>())
	{
		FrameGameState->ReceiveFrameBatch(Batch);
	}
}

void AFspPlayerController::ServerRequestFrameHistory_Implementation(
	const int64 FirstNeededServerFrame)
{
	if (const AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>())
	{
		ClientReceiveFrameHistory(FrameGameState->BuildFrameHistory(FirstNeededServerFrame));
	}
}

void AFspPlayerController::ClientReceiveFrameHistory_Implementation(const FFspFrameBatch& Batch)
{
	if (AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>())
	{
		FrameGameState->ReceiveFrameBatch(Batch);
	}
}
