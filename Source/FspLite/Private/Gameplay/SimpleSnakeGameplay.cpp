#include "Gameplay/SimpleSnakeGameplay.h"

#include "Math/RandomStream.h"
#include "Movement/SimpleSnakeMovement.h"

#pragma region 工具函数
namespace
{
//整数除法四舍五入到最近整数
int64 DivideRoundNearest(const int64 Numerator, const int64 Denominator)
{
	check(Denominator > 0);
	if (Numerator >= 0)
	{
		return (Numerator + Denominator / 2) / Denominator;
	}
	return -((-Numerator + Denominator / 2) / Denominator);
}
	
// 获取两节身体间距离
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

// 将三个输入（随机种子 + 生成序号 + 尝试次数）混合为伪随机值
uint32 MixSpawnSeed(const uint32 Seed, const int32 SpawnSequence, const int32 Attempt)
{
	uint32 Value = Seed
		^ (static_cast<uint32>(SpawnSequence) * 0x9e3779b9u)
		^ (static_cast<uint32>(Attempt + 1) * 0x85ebca6bu);
	///哈希算法
	Value ^= Value >> 16;
	Value *= 0x7feb352du;
	Value ^= Value >> 15;
	Value *= 0x846ca68bu;
	Value ^= Value >> 16;
	return Value;
}

uint32 MixRespawnSeed(const uint32 Seed, const int32 RespawnSequence)
{
	uint32 Value = Seed ^ (static_cast<uint32>(RespawnSequence + 1) * 0x9e3779b9u);
	Value ^= Value >> 16;
	Value *= 0x7feb352du;
	Value ^= Value >> 15;
	Value *= 0x846ca68bu;
	Value ^= Value >> 16;
	return Value;
}
}
#pragma endregion 工具函数

#pragma region 拖尾链操作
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

	///初始化时生成两个采样点：一个在头部正后方 最大身体长度 距离处（模拟"尾巴"），一个是头部本身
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
	/// 头部无位置变化不添加采样点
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

	//当前实际里程
	const int64 MinimumDistance = Samples.Last().DistanceFromStart - MaximumHistoryDistance;
	
	//当前实际里程 > 最大采样里程时： 逐一删除末尾采样点
	int32 RemoveCount = 0;
	while (RemoveCount + 1 < Samples.Num() && Samples[RemoveCount + 1].DistanceFromStart < MinimumDistance)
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

	//采样位置
	const int64 TargetDistance = Samples.Last().DistanceFromStart - FMath::Max<int64>(0, DistanceBehindHead);
	
	//从尾巴开始找 该位置在哪一段（两个边界点）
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
	{ //目标位置刚好就是 Older 的位置
		OutLocation = Older.Location;
	}
	else
	{ //目标位置在 Older 和 Newer 之间
		const int64 DistanceIntoSegment = TargetDistance - Older.DistanceFromStart;
		OutLocation.X = InterpolateCoordinate(Older.Location.X, Newer.Location.X, DistanceIntoSegment, SegmentDistance);
		OutLocation.Y = InterpolateCoordinate(Older.Location.Y, Newer.Location.Y, DistanceIntoSegment, SegmentDistance);
	}

	// 用 Newer - Older 算方向
	const int64 DirectionX = static_cast<int64>(Newer.Location.X) - Older.Location.X;
	const int64 DirectionY = static_cast<int64>(Newer.Location.Y) - Older.Location.Y;
	OutYawDegrees = FMath::RadiansToDegrees(FMath::Atan2(
		static_cast<double>(DirectionY),
		static_cast<double>(DirectionX)));
	return true;
}
#pragma endregion 拖尾链操作

#pragma region 食物规则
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

	// 1. 用 MixSpawnSeed 混合种子 → 创建确定性随机流
	FRandomStream RandomStream(static_cast<int32>(MixSpawnSeed(RandomSeed, SpawnSequence, Attempt)));
	// 2. 随机选一个区域
	OutRegionIndex = RandomStream.RandRange(0, SortedRegions.Num() - 1);
	const FQuantizedFoodSpawnRegion& Region = SortedRegions[OutRegionIndex];
	
	// 3. 在区域内随机采样局部坐标
	const int32 LocalX = RandomStream.RandRange(-Region.HalfExtentX, Region.HalfExtentX);
	const int32 LocalY = RandomStream.RandRange(-Region.HalfExtentY, Region.HalfExtentY);
	// 4. 局部坐标 → 世界坐标（考虑区域旋转）
	const int64 WorldDeltaX = static_cast<int64>(LocalX) * Region.AxisX.X
		+ static_cast<int64>(LocalY) * Region.AxisY.X;
	const int64 WorldDeltaY = static_cast<int64>(LocalX) * Region.AxisX.Y
		+ static_cast<int64>(LocalY) * Region.AxisY.Y;
	// 5. 除以 RegionAxisScale 回到量化坐标单位 + 加上区域中心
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
#pragma endregion 食物规则

bool FSimpleSnakeCollisionRules::DoCirclesOverlap(
	const FIntPoint FirstLocation,
	const int64 FirstRadius,
	const FIntPoint SecondLocation,
	const int64 SecondRadius)
{
	const int64 DeltaX = static_cast<int64>(FirstLocation.X) - SecondLocation.X;
	const int64 DeltaY = static_cast<int64>(FirstLocation.Y) - SecondLocation.Y;
	const int64 CombinedRadius = FMath::Max<int64>(0, FirstRadius) + FMath::Max<int64>(0, SecondRadius);
	return DeltaX * DeltaX + DeltaY * DeltaY <= CombinedRadius * CombinedRadius;
}

bool FSimpleSnakeCollisionRules::HasSelfBodyCollision(
	const FIntPoint HeadLocation,
	const TArray<FIntPoint>& BodyLocations,
	const int32 IgnoredBodySegmentCount,
	const int64 HeadRadius,
	const int64 BodyRadius,
	const float RadiusScale)
{
	const int32 FirstTestedSegment = FMath::Clamp(IgnoredBodySegmentCount, 0, BodyLocations.Num());
	const float ClampedRadiusScale = FMath::Max(0.0f, RadiusScale);
	const int64 ScaledHeadRadius = FMath::RoundToInt64(
		ClampedRadiusScale * FMath::Max<int64>(0, HeadRadius));
	const int64 ScaledBodyRadius = FMath::RoundToInt64(
		ClampedRadiusScale * FMath::Max<int64>(0, BodyRadius));
	for (int32 Index = FirstTestedSegment; Index < BodyLocations.Num(); ++Index)
	{
		if (DoCirclesOverlap(HeadLocation, ScaledHeadRadius, BodyLocations[Index], ScaledBodyRadius))
		{
			return true;
		}
	}
	return false;
}

int32 FSimpleSnakeCollisionRules::SelectRespawnIndex(
	const uint32 RandomSeed,
	const int32 RespawnSequence,
	const int32 NumRespawnStarts)
{
	if (NumRespawnStarts <= 0)
	{
		return INDEX_NONE;
	}
	const FRandomStream RandomStream(static_cast<int32>(MixRespawnSeed(RandomSeed, RespawnSequence)));
	return RandomStream.RandRange(0, NumRespawnStarts - 1);
}

bool FSimpleSnakeWorldBoundsRules::ContainsHead(
	const FIntPoint HeadLocation,
	const int64 HeadRadius,
	const FQuantizedSnakeWorldBounds& Bounds)
{
	const int64 DeltaX = static_cast<int64>(HeadLocation.X) - Bounds.Center.X;
	const int64 DeltaY = static_cast<int64>(HeadLocation.Y) - Bounds.Center.Y;
	/// 把世界坐标投影到边界的局部坐标系
	const int64 LocalX = DivideRoundNearest(
		DeltaX * Bounds.AxisX.X + DeltaY * Bounds.AxisX.Y,
		FSimpleSnakeFoodRules::RegionAxisScale);
	const int64 LocalY = DivideRoundNearest(
		DeltaX * Bounds.AxisY.X + DeltaY * Bounds.AxisY.Y,
		FSimpleSnakeFoodRules::RegionAxisScale);
	const int64 ClampedHeadRadius = FMath::Max<int64>(0, HeadRadius);
	return FMath::Abs(LocalX) + ClampedHeadRadius <= Bounds.HalfExtentX
		&& FMath::Abs(LocalY) + ClampedHeadRadius <= Bounds.HalfExtentY;
}
