#pragma once

#include "CoreMinimal.h"
#include "SimpleSnakeMovement.generated.h"


/**
 * 移动状态模拟
 * 每帧 MoveDistance ≈ MoveSpeed / LogicFrameRate
 */
namespace FspLiteSimulation
{
	inline constexpr int32 LogicFrameRate = 60; // 逻辑帧率
	inline constexpr int32 ServerFrameRate = 30; // 实际帧率
	inline constexpr int32 ClientFrameRateMultiple = LogicFrameRate / ServerFrameRate; //插帧倍率
	
	inline constexpr int32 PositionUnitsPerCentimeter = 100; //越大移动精度越高、可表示范围越小
	inline constexpr int32 YawUnitsPerDegree = 1000;
	inline constexpr int32 MoveSpeed = 400 * PositionUnitsPerCentimeter;
	inline constexpr int32 TurnRate = 120 * YawUnitsPerDegree;
	
	inline constexpr int32 FrameBroadcastRedundancy = 8;  // 每个帧批次广播冗余帧
	inline constexpr int32 InputRedundancy = 3;			  // 客户端冗余输入帧数
	inline constexpr int32 InputDelayServerFrames = 2;    // 输入延迟帧数（提前生成的输入帧数）
	inline constexpr int32 MaxInputLeadServerFrames = 60; // 客户端最多可提前生成的帧数
	inline constexpr int32 MaxServerFrameHistory = 120;   // 服务器最多缓存 120 帧历史
	inline constexpr int32 MaxFramesPerTick = 8;          // 单渲染帧(一次Tick)最大步进(AdvanceServerFrame)上限

	static_assert(LogicFrameRate % ServerFrameRate == 0);
	static_assert(PositionUnitsPerCentimeter > 0);
	static_assert(YawUnitsPerDegree > 0);
	static_assert(360 * YawUnitsPerDegree <= MAX_int32);
	static_assert(InputRedundancy >= 1);
	static_assert(MaxFramesPerTick >= 1);
	static_assert(MaxServerFrameHistory >= FrameBroadcastRedundancy);
	static_assert(MaxInputLeadServerFrames > InputDelayServerFrames);

	inline int64 GetFirstLogicFrame(const int64 ServerFrame)
	{
		return (ServerFrame - 1) * ClientFrameRateMultiple + 1;
	}
}

//玩家的模拟状态（帧号、位置朝向、上一帧位置朝向、）
USTRUCT()
struct FSPLITE_API FSimpleSnakeSimulationState
{
	GENERATED_BODY()

	UPROPERTY()
	int64 Frame = 0;

	UPROPERTY()
	FIntPoint PreviousLocation = FIntPoint::ZeroValue;

	UPROPERTY()
	FIntPoint Location = FIntPoint::ZeroValue;

	UPROPERTY()
	int32 PreviousYaw = 0;

	UPROPERTY()
	int32 Yaw = 0;

	// Death is part of the frame-simulated state so existing peers and late joiners
	// agree on whether this pawn should advance.
	UPROPERTY()
	bool bAlive = true;

	UPROPERTY()
	int64 RespawnLogicFrame = INDEX_NONE;

	UPROPERTY()
	int32 BoostFramesRemaining = 0;

	bool operator==(const FSimpleSnakeSimulationState& Other) const = default;
};

class FSPLITE_API FSimpleSnakeMovement
{
public:
	static void Step(
		FSimpleSnakeSimulationState& State,
		int16 QuantizedTurnInput,
		bool bBoostRequested = false,
		int32 BoostSpeedMultiplierPercent = 200,
		int32 BoostDurationLogicFrames = 120);
	static int32 QuantizeYaw(float YawDegrees); // 确定性量化角度
	static float DequantizeYaw(int32 QuantizedYaw); // 还原量化角度
	static FIntPoint QuantizeLocation(const FVector& Location);
	static FVector DequantizeLocation(const FIntPoint& Location, float Height);
};
