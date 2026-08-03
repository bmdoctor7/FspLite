#include "Gameplay/SimpleSnakeGameplay.h"

#include "Movement/SimpleSnakeMovement.h"

namespace
{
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
