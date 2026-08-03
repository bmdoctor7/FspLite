#pragma once

#include "CoreMinimal.h"

struct FSPLITE_API FSimpleSnakeTrailSample
{
	FIntPoint Location = FIntPoint::ZeroValue;
	int64 DistanceFromStart = 0;
};

struct FSPLITE_API FQuantizedFoodSpawnRegion
{
	FIntPoint Center = FIntPoint::ZeroValue;
	FIntPoint AxisX = FIntPoint(1000000, 0);
	FIntPoint AxisY = FIntPoint(0, 1000000);
	int32 HalfExtentX = 0;
	int32 HalfExtentY = 0;
	int32 HeightUnits = 0;
	int32 Priority = 0;
	FName StableName;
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
	inline static constexpr int32 RegionAxisScale = 1000000;

	static int32 FindFirstConsumer(
		const TArray<FIntPoint>& SortedHeadLocations,
		FIntPoint FoodLocation,
		int64 ConsumeRadius);
	static int64 GetSpawnIntervalFrames(float IntervalSeconds, int32 LogicFrameRate);
	static bool SampleSpawnLocation(
		uint32 RandomSeed,
		int32 SpawnSequence,
		int32 Attempt,
		const TArray<FQuantizedFoodSpawnRegion>& SortedRegions,
		FIntPoint& OutLocation,
		int32& OutRegionIndex);
	static bool IsLocationClear(
		FIntPoint Candidate,
		const TArray<FIntPoint>& OccupiedLocations,
		int64 MinimumDistance);
};
