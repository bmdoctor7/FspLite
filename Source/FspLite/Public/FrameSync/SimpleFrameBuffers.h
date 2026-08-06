#pragma once

#include "CoreMinimal.h"
#include "FrameSync/SimpleFrameSyncTypes.h"

class ASnakePawn;

struct FFspBufferedInput
{
	int16 QuantizedTurnInput = 0;
	bool bBoostRequested = false;
};

/*
 * 服务器帧缓冲器
 * 收集客户端发来的输入，在服务器步进每帧时汇总
 */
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
	TMap<int64, TMap<TWeakObjectPtr<ASnakePawn>, FFspBufferedInput>> PendingInputsByFrame; //所有待处理输入
	TMap<TWeakObjectPtr<ASnakePawn>, FFspBufferedInput> LastInputBySnake; //每个玩家最近一次成功获取到的输入
};

/*
 * 客户端帧缓冲器
 * 接收服务器广播的帧批次，按帧号顺序逐帧弹出供客户端回放
 */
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
	int64 LatestReceivedServerFrame = 0; //客户端收到的最新帧号
	bool bInitialized = false;
};
