#pragma once

#include "CoreMinimal.h"
#include "SimpleFrameSyncTypes.generated.h"

class ASnakePawn;

USTRUCT()
struct FSPLITE_API FFspVKey
{
	GENERATED_BODY()

	UPROPERTY()
	int64 TargetServerFrame = 0;

	UPROPERTY()
	int16 QuantizedTurnInput = 0;
};

USTRUCT()
struct FSPLITE_API FFspInputPacket
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FFspVKey> VKeys;
};

USTRUCT()
struct FSPLITE_API FFspPlayerFrameInput
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<ASnakePawn> Snake = nullptr;

	UPROPERTY()
	int16 QuantizedTurnInput = 0;
};

USTRUCT()
struct FSPLITE_API FFspServerFrame
{
	GENERATED_BODY()

	UPROPERTY()
	int64 ServerFrame = 0;

	UPROPERTY()
	TArray<FFspPlayerFrameInput> Inputs;
};

USTRUCT()
struct FSPLITE_API FFspFrameBatch
{
	GENERATED_BODY()

	UPROPERTY()
	int64 LatestServerFrame = 0;

	UPROPERTY()
	TArray<FFspServerFrame> Frames;
};
