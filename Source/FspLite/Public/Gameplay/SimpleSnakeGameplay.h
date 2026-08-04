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

/**
 * @brief 世界边界
 */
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
	
	// 确认待生成的身体是否在已有采样点上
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

/**
 * @brief 玩家碰撞规则
 */
class FSPLITE_API FSimpleSnakeCollisionRules
{
public:
	/**
	 * @brief 检查两个圆是否重叠
	 * @param FirstLocation 第一个圆的中心位置
	 * @param FirstRadius 第一个圆的半径
	 * @param SecondLocation 第二个圆的中心位置
	 * @param SecondRadius 第二个圆的半径
	 * @return 如果两个圆重叠则返回true，否则返回false
	 */
	static bool DoCirclesOverlap(
		FIntPoint FirstLocation,
		int64 FirstRadius,
		FIntPoint SecondLocation,
		int64 SecondRadius);

	/**
	 * @brief 检查玩家头部是否与身体其他部分发生碰撞
	 * @param HeadLocation 头部位置
	 * @param BodyLocations 身体各节位置
	 * @param IgnoredBodySegmentCount 忽略的身体节段数量
	 * @param HeadRadius 头部半径
	 * @param BodyRadius 身体半径
	 * @param RadiusScale 半径缩放因子
	 * @return 如果发生碰撞则返回true，否则返回false
	 */
	static bool HasSelfBodyCollision(
		FIntPoint HeadLocation,
		const TArray<FIntPoint>& BodyLocations,
		int32 IgnoredBodySegmentCount,
		int64 HeadRadius,
		int64 BodyRadius,
		float RadiusScale);

	/**
	 * 选择重生点
	 * @param RandomSeed 随机种子
	 * @param RespawnSequence 重生序列
	 * @param NumRespawnStarts 重生点数量
	 * @return 选择的重生点索引
	 */
	static int32 SelectRespawnIndex(uint32 RandomSeed, int32 RespawnSequence, int32 NumRespawnStarts);
};

class FSPLITE_API FSimpleSnakeWorldBoundsRules
{
public:
	/**
	 * 检查头部是否在地图边界内
	 * @param HeadLocation 头部位置
	 * @param HeadRadius 头部半径
	 * @param Bounds 地图边界
	 * @return 如果头部在边界内则返回true，否则返回false
	 */
	static bool ContainsHead(
		FIntPoint HeadLocation,
		int64 HeadRadius,
		const FQuantizedSnakeWorldBounds& Bounds);
};
