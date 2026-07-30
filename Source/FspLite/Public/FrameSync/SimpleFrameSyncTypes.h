#pragma once

#include "CoreMinimal.h"
#include "SimpleFrameSyncTypes.generated.h"

class ASnakePawn;

USTRUCT()
struct FSPLITE_API FSimpleSnakeFrameCommand
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<ASnakePawn> Snake = nullptr;

	UPROPERTY()
	int16 QuantizedTurnInput = 0;
};

USTRUCT()
struct FSPLITE_API FSimpleFrameCommandSet
{
	GENERATED_BODY()

	UPROPERTY()
	int64 Frame = 0;

	UPROPERTY()
	TArray<FSimpleSnakeFrameCommand> Commands;
};

USTRUCT()
struct FSPLITE_API FSimpleFrameBatch
{
	GENERATED_BODY()

	UPROPERTY()
	int64 LatestServerFrame = 0;

	UPROPERTY()
	TArray<FSimpleFrameCommandSet> Frames;
};
