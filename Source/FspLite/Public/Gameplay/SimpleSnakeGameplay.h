#pragma once

#include "CoreMinimal.h"

struct FSPLITE_API FSimpleSnakeTrailSample
{
	FIntPoint Location = FIntPoint::ZeroValue;
	int64 DistanceFromStart = 0;
};

class FSPLITE_API FSimpleSnakeTrail
{
public:
	void Reset(FIntPoint HeadLocation, int32 QuantizedYaw, int64 InitialHistoryDistance);
	void AddHeadSample(FIntPoint HeadLocation);
	void TrimHistory(int64 MaximumHistoryDistance);
	bool SampleDistanceBehindHead(
		int64 DistanceBehindHead,
		FIntPoint& OutLocation,
		float& OutYawDegrees) const;

	int32 Num() const { return Samples.Num(); }

private:
	TArray<FSimpleSnakeTrailSample> Samples;
};

class FSPLITE_API FSimpleSnakeFoodRules
{
public:
	static int32 FindFirstConsumer(
		const TArray<FIntPoint>& SortedHeadLocations,
		FIntPoint FoodLocation,
		int64 ConsumeRadius);
};
