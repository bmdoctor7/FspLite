#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectPtr.h"
#include "SimpleFrameSyncTypes.generated.h"

class ASnakePawn;

//逻辑输入（输入对应的服务器帧、输入序列）
USTRUCT() 
struct FSPLITE_API FFspVKey
{
	GENERATED_BODY()

	UPROPERTY()
	int64 TargetServerFrame = 0;

	UPROPERTY()
	int16 QuantizedTurnInput = 0;

	// A one-frame trigger. It must not be repeated when the server fills a missing input.
	UPROPERTY()
	bool bBoostRequested = false;
};

//输入包（多个逻辑输入）
USTRUCT() 
struct FSPLITE_API FFspInputPacket
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FFspVKey> VKeys;
};

//玩家帧输入（玩家指针、输入序列）
USTRUCT() 
struct FSPLITE_API FFspPlayerFrameInput 
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<ASnakePawn> Snake = nullptr;

	UPROPERTY()
	int16 QuantizedTurnInput = 0;

	UPROPERTY()
	bool bBoostRequested = false;
};

//服务器帧（所有玩家帧输入、帧号）
USTRUCT() 
struct FSPLITE_API FFspServerFrame
{
	GENERATED_BODY()

	UPROPERTY()
	int64 ServerFrame = 0;

	UPROPERTY()
	TArray<FFspPlayerFrameInput> Inputs;
};

//服务器帧包（多个服务器帧、最大帧号）
USTRUCT() 
struct FSPLITE_API FFspFrameBatch
{
	GENERATED_BODY()

	UPROPERTY()
	int64 LatestServerFrame = 0;

	UPROPERTY()
	TArray<FFspServerFrame> Frames;
};
