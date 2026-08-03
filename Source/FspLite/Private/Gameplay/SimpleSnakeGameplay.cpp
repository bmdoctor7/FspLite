#include "Gameplay/SimpleSnakeGameplay.h"

#include "Movement/SimpleSnakeMovement.h"

namespace
{
int64 DivideRoundNearest(const int64 Numerator, const int64 Denominator)
{
	check(Denominator > 0);
	if (Numerator >= 0)
	{
		return (Numerator + Denominator / 2) / Denominator;
	}
	return -((-Numerator + Denominator / 2) / Denominator);
}

int64 GetSegmentLength(const FIntPoint& Start, const FIntPoint& End)
{
	const int64 DeltaX = static_cast<int64>(End.X) - Start.X;
	const int64 DeltaY = static_cast<int64>(End.Y) - Start.Y;
	return FMath::RoundToInt64(FMath::Sqrt(static_cast<double>(DeltaX * DeltaX + DeltaY * DeltaY)));
}

int32 InterpolateCoordinate(const int32 Start, const int32 End, const int64 Numerator, const int64 Denominator)
{
	check(Denominator > 0);
	const double Alpha = static_cast<double>(Numerator) / Denominator;
	return FMath::RoundToInt(FMath::Lerp(static_cast<double>(Start), static_cast<double>(End), Alpha));
}

uint32 MixSpawnSeed(const uint32 Seed, const int32 SpawnSequence, const int32 Attempt)
{
	uint32 Value = Seed
		^ (static_cast<uint32>(SpawnSequence) * 0x9e3779b9u)
		^ (static_cast<uint32>(Attempt + 1) * 0x85ebca6bu);
	Value ^= Value >> 16;
	Value *= 0x7feb352du;
	Value ^= Value >> 15;
	Value *= 0x846ca68bu;
	Value ^= Value >> 16;
	return Value;
}
}

void FSimpleSnakeTrail::Reset(
	const FIntPoint HeadLocation,
	const int32 QuantizedYaw,
	const int64 InitialHistoryDistance)
{
	Samples.Reset();
	const double YawRadians = FMath::DegreesToRadians(
		FSimpleSnakeMovement::DequantizeYaw(QuantizedYaw));
	double SinYaw = 0.0;
	double CosYaw = 0.0;
	FMath::SinCos(&SinYaw, &CosYaw, YawRadians);

	const FIntPoint TailLocation(
		HeadLocation.X - FMath::RoundToInt64(CosYaw * InitialHistoryDistance),
		HeadLocation.Y - FMath::RoundToInt64(SinYaw * InitialHistoryDistance));
	Samples.Add({TailLocation, 0});
	Samples.Add({HeadLocation, GetSegmentLength(TailLocation, HeadLocation)});
}

void FSimpleSnakeTrail::AddHeadSample(const FIntPoint HeadLocation)
{
	if (Samples.IsEmpty())
	{
		Samples.Add({HeadLocation, 0});
		return;
	}
	if (Samples.Last().Location == HeadLocation)
	{
		return;
	}

	Samples.Add({
		HeadLocation,
		Samples.Last().DistanceFromStart + GetSegmentLength(Samples.Last().Location, HeadLocation)});
}

void FSimpleSnakeTrail::TrimHistory(const int64 MaximumHistoryDistance)
{
	if (Samples.Num() < 3)
	{
		return;
	}

	const int64 MinimumDistance = Samples.Last().DistanceFromStart - MaximumHistoryDistance;
	int32 RemoveCount = 0;
	while (RemoveCount + 1 < Samples.Num()
		&& Samples[RemoveCount + 1].DistanceFromStart < MinimumDistance)
	{
		++RemoveCount;
	}
	if (RemoveCount > 0)
	{
		Samples.RemoveAt(0, RemoveCount, EAllowShrinking::No);
	}
}

bool FSimpleSnakeTrail::SampleDistanceBehindHead(
	const int64 DistanceBehindHead,
	FIntPoint& OutLocation,
	float& OutYawDegrees) const
{
	if (Samples.Num() < 2)
	{
		return false;
	}

	const int64 TargetDistance = Samples.Last().DistanceFromStart - FMath::Max<int64>(0, DistanceBehindHead);
	int32 NewerSampleIndex = 1;
	while (NewerSampleIndex < Samples.Num()
		&& Samples[NewerSampleIndex].DistanceFromStart < TargetDistance)
	{
		++NewerSampleIndex;
	}
	NewerSampleIndex = FMath::Min(NewerSampleIndex, Samples.Num() - 1);

	const FSimpleSnakeTrailSample& Older = Samples[NewerSampleIndex - 1];
	const FSimpleSnakeTrailSample& Newer = Samples[NewerSampleIndex];
	const int64 SegmentDistance = Newer.DistanceFromStart - Older.DistanceFromStart;
	if (TargetDistance <= Older.DistanceFromStart || SegmentDistance <= 0)
	{
		OutLocation = Older.Location;
	}
	else
	{
		const int64 DistanceIntoSegment = TargetDistance - Older.DistanceFromStart;
		OutLocation.X = InterpolateCoordinate(Older.Location.X, Newer.Location.X, DistanceIntoSegment, SegmentDistance);
		OutLocation.Y = InterpolateCoordinate(Older.Location.Y, Newer.Location.Y, DistanceIntoSegment, SegmentDistance);
	}

	const int64 DirectionX = static_cast<int64>(Newer.Location.X) - Older.Location.X;
	const int64 DirectionY = static_cast<int64>(Newer.Location.Y) - Older.Location.Y;
	OutYawDegrees = FMath::RadiansToDegrees(FMath::Atan2(
		static_cast<double>(DirectionY),
		static_cast<double>(DirectionX)));
	return true;
}

int32 FSimpleSnakeFoodRules::FindFirstConsumer(
	const TArray<FIntPoint>& SortedHeadLocations,
	const FIntPoint FoodLocation,
	const int64 ConsumeRadius)
{
	const int64 RadiusSquared = ConsumeRadius * ConsumeRadius;
	for (int32 Index = 0; Index < SortedHeadLocations.Num(); ++Index)
	{
		const int64 DeltaX = static_cast<int64>(SortedHeadLocations[Index].X) - FoodLocation.X;
		const int64 DeltaY = static_cast<int64>(SortedHeadLocations[Index].Y) - FoodLocation.Y;
		if (DeltaX * DeltaX + DeltaY * DeltaY <= RadiusSquared)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

int64 FSimpleSnakeFoodRules::GetSpawnIntervalFrames(
	const float IntervalSeconds,
	const int32 LogicFrameRate)
{
	return FMath::Max<int64>(1, FMath::RoundToInt64(IntervalSeconds * LogicFrameRate));
}

bool FSimpleSnakeFoodRules::SampleSpawnLocation(
	const uint32 RandomSeed,
	const int32 SpawnSequence,
	const int32 Attempt,
	const TArray<FQuantizedFoodSpawnRegion>& SortedRegions,
	FIntPoint& OutLocation,
	int32& OutRegionIndex)
{
	if (SortedRegions.IsEmpty())
	{
		return false;
	}

	FRandomStream RandomStream(static_cast<int32>(MixSpawnSeed(RandomSeed, SpawnSequence, Attempt)));
	OutRegionIndex = RandomStream.RandRange(0, SortedRegions.Num() - 1);
	const FQuantizedFoodSpawnRegion& Region = SortedRegions[OutRegionIndex];
	const int32 LocalX = RandomStream.RandRange(-Region.HalfExtentX, Region.HalfExtentX);
	const int32 LocalY = RandomStream.RandRange(-Region.HalfExtentY, Region.HalfExtentY);
	const int64 WorldDeltaX = static_cast<int64>(LocalX) * Region.AxisX.X
		+ static_cast<int64>(LocalY) * Region.AxisY.X;
	const int64 WorldDeltaY = static_cast<int64>(LocalX) * Region.AxisX.Y
		+ static_cast<int64>(LocalY) * Region.AxisY.Y;
	OutLocation.X = Region.Center.X + static_cast<int32>(
		DivideRoundNearest(WorldDeltaX, RegionAxisScale));
	OutLocation.Y = Region.Center.Y + static_cast<int32>(
		DivideRoundNearest(WorldDeltaY, RegionAxisScale));
	return true;
}

bool FSimpleSnakeFoodRules::IsLocationClear(
	const FIntPoint Candidate,
	const TArray<FIntPoint>& OccupiedLocations,
	const int64 MinimumDistance)
{
	const int64 MinimumDistanceSquared = MinimumDistance * MinimumDistance;
	for (const FIntPoint Occupied : OccupiedLocations)
	{
		const int64 DeltaX = static_cast<int64>(Candidate.X) - Occupied.X;
		const int64 DeltaY = static_cast<int64>(Candidate.Y) - Occupied.Y;
		if (DeltaX * DeltaX + DeltaY * DeltaY < MinimumDistanceSquared)
		{
			return false;
		}
	}
	return true;
}
