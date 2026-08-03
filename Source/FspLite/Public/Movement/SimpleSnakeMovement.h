#pragma once

#include "CoreMinimal.h"
#include "SimpleSnakeMovement.generated.h"

namespace FspLiteSimulation
{
	inline constexpr int32 LogicFrameRate = 60;
	inline constexpr int32 ServerFrameRate = 30;
	inline constexpr int32 ClientFrameRateMultiple = LogicFrameRate / ServerFrameRate; //插帧倍率
	inline constexpr int32 PositionUnitsPerCentimeter = 100;
	inline constexpr int32 YawUnitsPerDegree = 1000;
	inline constexpr int32 MoveSpeed = 400 * PositionUnitsPerCentimeter;
	inline constexpr int32 TurnRate = 120 * YawUnitsPerDegree;
	inline constexpr int32 FrameBroadcastRedundancy = 8;  // 每个帧批次广播最近 8 帧
	inline constexpr int32 InputRedundancy = 3;			  // 客户端冗余输入帧数
	inline constexpr int32 InputDelayServerFrames = 2;
	inline constexpr int32 MaxInputLeadServerFrames = 60; // 客户端最多超前 60 帧发输入
	inline constexpr int32 MaxServerFrameHistory = 120;   // 服务器最多缓存 120 帧历史
	inline constexpr int32 MaxFramesPerTick = 8;

	static_assert(LogicFrameRate % ServerFrameRate == 0);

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

	bool operator==(const FSimpleSnakeSimulationState& Other) const = default;
};

class FSPLITE_API FSimpleSnakeMovement
{
public:
	static void Step(FSimpleSnakeSimulationState& State, int16 QuantizedTurnInput);
	static int32 QuantizeYaw(float YawDegrees);
	static float DequantizeYaw(int32 QuantizedYaw);
	static FIntPoint QuantizeLocation(const FVector& Location);
	static FVector DequantizeLocation(const FIntPoint& Location, float Height);
};
