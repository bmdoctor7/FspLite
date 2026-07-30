#include "FrameSync/SimpleFrameBuffers.h"

#include "Character/SnakePawn.h"
#include "Movement/SimpleSnakeMovement.h"

int32 FFspServerFrameBuffer::SubmitInputPacket(
	ASnakePawn& Snake,
	const FFspInputPacket& Packet,
	const int64 CurrentServerFrame)
{
	int32 AcceptedCount = 0;
	const int64 LastAcceptedFrame =
		CurrentServerFrame + FspLiteSimulation::MaxInputLeadServerFrames;
	const TWeakObjectPtr<ASnakePawn> SnakeKey(&Snake);
	for (const FFspVKey& VKey : Packet.VKeys)
	{
		if (VKey.TargetServerFrame <= CurrentServerFrame
			|| VKey.TargetServerFrame > LastAcceptedFrame)
		{
			continue;
		}

		PendingInputsByFrame.FindOrAdd(VKey.TargetServerFrame).Add(
			SnakeKey,
			VKey.QuantizedTurnInput);
		++AcceptedCount;
	}
	return AcceptedCount;
}

FFspServerFrame FFspServerFrameBuffer::FinalizeFrame(
	const int64 ServerFrame,
	const TArray<ASnakePawn*>& Snakes,
	int32& OutMissingInputCount)
{
	FFspServerFrame Result;
	Result.ServerFrame = ServerFrame;
	Result.Inputs.Reserve(Snakes.Num());
	OutMissingInputCount = 0;

	const TMap<TWeakObjectPtr<ASnakePawn>, int16>* FrameInputs =
		PendingInputsByFrame.Find(ServerFrame);
	for (ASnakePawn* Snake : Snakes)
	{
		if (!Snake)
		{
			continue;
		}

		const TWeakObjectPtr<ASnakePawn> SnakeKey(Snake);
		int16 Input = 0;
		if (FrameInputs)
		{
			if (const int16* SubmittedInput = FrameInputs->Find(SnakeKey))
			{
				Input = *SubmittedInput;
			}
			else
			{
				// A missing VKey reuses the last confirmed input so one delayed player cannot stall the room.
				Input = LastInputBySnake.FindRef(SnakeKey);
				++OutMissingInputCount;
			}
		}
		else
		{
			Input = LastInputBySnake.FindRef(SnakeKey);
			++OutMissingInputCount;
		}

		LastInputBySnake.Add(SnakeKey, Input);
		FFspPlayerFrameInput& FrameInput = Result.Inputs.AddDefaulted_GetRef();
		FrameInput.Snake = Snake;
		FrameInput.QuantizedTurnInput = Input;
	}

	for (auto It = PendingInputsByFrame.CreateIterator(); It; ++It)
	{
		if (It.Key() <= ServerFrame)
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = LastInputBySnake.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	return Result;
}

void FFspServerFrameBuffer::Reset()
{
	PendingInputsByFrame.Reset();
	LastInputBySnake.Reset();
}

void FFspClientFrameBuffer::QueueFrameBatch(const FFspFrameBatch& Batch)
{
	int64 EarliestQueuedFrame = MAX_int64;
	for (const FFspServerFrame& Frame : Batch.Frames)
	{
		if (Frame.ServerFrame <= 0
			|| (bInitialized && Frame.ServerFrame < NextServerFrame))
		{
			continue;
		}

		PendingFrames.FindOrAdd(Frame.ServerFrame) = Frame;
		EarliestQueuedFrame = FMath::Min(EarliestQueuedFrame, Frame.ServerFrame);
	}
	LatestReceivedServerFrame = FMath::Max(
		LatestReceivedServerFrame,
		Batch.LatestServerFrame);

	if (!bInitialized && EarliestQueuedFrame != MAX_int64)
	{
		// Joining clients start from the oldest redundant frame carried by their first packet.
		NextServerFrame = EarliestQueuedFrame;
		bInitialized = true;
	}
}

bool FFspClientFrameBuffer::PopNextFrame(FFspServerFrame& OutFrame)
{
	if (!bInitialized)
	{
		return false;
	}
	FFspServerFrame* Frame = PendingFrames.Find(NextServerFrame);
	if (!Frame)
	{
		return false;
	}

	OutFrame = MoveTemp(*Frame);
	PendingFrames.Remove(NextServerFrame);
	++NextServerFrame;
	return true;
}

void FFspClientFrameBuffer::Reset()
{
	PendingFrames.Reset();
	NextServerFrame = 0;
	LatestReceivedServerFrame = 0;
	bInitialized = false;
}
