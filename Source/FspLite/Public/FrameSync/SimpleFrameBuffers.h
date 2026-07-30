#pragma once

#include "CoreMinimal.h"
#include "FrameSync/SimpleFrameSyncTypes.h"

class ASnakePawn;

class FSPLITE_API FFspServerFrameBuffer
{
public:
	int32 SubmitInputPacket(
		ASnakePawn& Snake,
		const FFspInputPacket& Packet,
		int64 CurrentServerFrame);
	FFspServerFrame FinalizeFrame(
		int64 ServerFrame,
		const TArray<ASnakePawn*>& Snakes,
		int32& OutMissingInputCount);
	void Reset();

private:
	TMap<int64, TMap<TWeakObjectPtr<ASnakePawn>, int16>> PendingInputsByFrame;
	TMap<TWeakObjectPtr<ASnakePawn>, int16> LastInputBySnake;
};

class FSPLITE_API FFspClientFrameBuffer
{
public:
	void QueueFrameBatch(const FFspFrameBatch& Batch);
	bool PopNextFrame(FFspServerFrame& OutFrame);
	void Reset();

	bool IsInitialized() const { return bInitialized; }
	int64 GetNextServerFrame() const { return NextServerFrame; }
	int64 GetLatestReceivedServerFrame() const { return LatestReceivedServerFrame; }
	int32 Num() const { return PendingFrames.Num(); }

private:
	TMap<int64, FFspServerFrame> PendingFrames;
	int64 NextServerFrame = 0;
	int64 LatestReceivedServerFrame = 0;
	bool bInitialized = false;
};
