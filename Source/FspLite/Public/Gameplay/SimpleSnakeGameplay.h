#pragma once

#include "CoreMinimal.h"

/**
 * 拖尾采样点：
 * 头部位置 + 和最远尾部的距离
 */
struct FSPLITE_API FSimpleSnakeTrailSample
{
	FIntPoint Location = FIntPoint::ZeroValue; //（里程，角度）
	int64 DistanceFromStart = 0; //距离尾部的距离
};

/**
 * @brief 食物生成区域
 * 中心、长宽等 + 唯一标识符
 */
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

struct FSPLITE_API FQuantizedSnakeWorldBounds
{
	FIntPoint Center = FIntPoint::ZeroValue;
	FIntPoint AxisX = FIntPoint(1000000, 0);
	FIntPoint AxisY = FIntPoint(0, 1000000);
	int32 HalfExtentX = 0;
	int32 HalfExtentY = 0;
	FName StableName;
};


/**
 * @brief 拖尾链操作
 */
class FSPLITE_API FSimpleSnakeTrail
{
public:
	//初始化拖尾链
	void Reset(FIntPoint HeadLocation, int32 QuantizedYaw, int64 InitialHistoryDistance);

	// 每帧添加头部采样点（记录头部轨迹）
	void AddHeadSample(FIntPoint HeadLocation);

	// 修剪历史采样点，只保留一定数量的采样点（ ≈ MaximumTrailHistoryDistance / MoveDistance）
	void TrimHistory(int64 MaximumHistoryDistance);
	
	// 距离头部一定距离的身体在什么位置、朝哪个方向
	bool SampleDistanceBehindHead(
		int64 DistanceBehindHead,
		FIntPoint& OutLocation,
		float& OutYawDegrees) const;

	int32 Num() const { return Samples.Num(); }

private:
	TArray<FSimpleSnakeTrailSample> Samples;
};

/**
 * @brief 简单食物规则
 */
class FSPLITE_API FSimpleSnakeFoodRules
{
public:
	inline static constexpr int32 RegionAxisScale = 1000000;

	// 确定性选择食物消费者
	static int32 FindFirstConsumer(const TArray<FIntPoint>& SortedHeadLocations,FIntPoint FoodLocation,int64 ConsumeRadius);
	// 获取食物生成时间间隔
	static int64 GetSpawnIntervalFrames(float IntervalSeconds, int32 LogicFrameRate);

	// 确定性随机采样食物生成位置，判断是否可以生成
	static bool SampleSpawnLocation(
		uint32 RandomSeed,
		int32 SpawnSequence,
		int32 Attempt,
		const TArray<FQuantizedFoodSpawnRegion>& SortedRegions,
		FIntPoint& OutLocation,
		int32& OutRegionIndex);
	
	// 检测要生成食物的位置是否安全（不与现有物体重叠）
	static bool IsLocationClear(
		FIntPoint Candidate,
		const TArray<FIntPoint>& OccupiedLocations,
		int64 MinimumDistance);
};

class FSPLITE_API FSimpleSnakeCollisionRules
{
public:
	static bool DoCirclesOverlap(
		FIntPoint FirstLocation,
		int64 FirstRadius,
		FIntPoint SecondLocation,
		int64 SecondRadius);
	static bool HasSelfBodyCollision(
		FIntPoint HeadLocation,
		const TArray<FIntPoint>& BodyLocations,
		int32 IgnoredBodySegmentCount,
		int64 HeadRadius,
		int64 BodyRadius,
		float RadiusScale);
	static int32 SelectRespawnIndex(uint32 RandomSeed, int32 RespawnSequence, int32 NumRespawnStarts);
};

class FSPLITE_API FSimpleSnakeWorldBoundsRules
{
public:
	static bool ContainsHead(
		FIntPoint HeadLocation,
		int64 HeadRadius,
		const FQuantizedSnakeWorldBounds& Bounds);
};
