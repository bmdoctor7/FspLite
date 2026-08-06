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

int32 NormalizeYaw(const int64 Yaw)
{
	constexpr int32 FullRotation = 360 * FspLiteSimulation::YawUnitsPerDegree;
	int64 Result = Yaw % FullRotation;
	if (Result < 0)
	{
		Result += FullRotation;
	}
	return static_cast<int32>(Result);
}

int32 AddChecked(const int32 Value, const int64 Delta)
{
	const int64 Result = static_cast<int64>(Value) + Delta;
	checkf(Result >= MIN_int32 && Result <= MAX_int32, TEXT("Snake position exceeded the quantized range."));
	return static_cast<int32>(Result);
}
}

void FSimpleSnakeMovement::Step(
	FSimpleSnakeSimulationState& State,
	const int16 QuantizedTurnInput,
	const bool bBoostRequested,
	const int32 BoostSpeedMultiplierPercent,
	const int32 BoostDurationLogicFrames)
{
	State.PreviousLocation = State.Location;
	State.PreviousYaw = State.Yaw;
	++State.Frame;
	if (!State.bAlive)
	{
		return;
	}

	/// 计算转向增量并更新Yaw
	const int64 TurnDenominator = static_cast<int64>(MAX_int16) * FspLiteSimulation::LogicFrameRate;
	const int64 TurnNumerator = static_cast<int64>(QuantizedTurnInput) * FspLiteSimulation::TurnRate;
	State.Yaw = NormalizeYaw(State.Yaw + DivideRoundNearest(TurnNumerator, TurnDenominator));

	if (bBoostRequested && State.BoostFramesRemaining <= 0)
	{
		State.BoostFramesRemaining = FMath::Max(0, BoostDurationLogicFrames);
	}

	///根据 Yaw 计算移动方向
	int64 MoveDistance = DivideRoundNearest(
		FspLiteSimulation::MoveSpeed,
		FspLiteSimulation::LogicFrameRate);
	if (State.BoostFramesRemaining > 0)
	{
		MoveDistance = DivideRoundNearest(
			MoveDistance * FMath::Max(100, BoostSpeedMultiplierPercent),
			100);
		--State.BoostFramesRemaining;
	}
	const double YawRadians = FMath::DegreesToRadians(DequantizeYaw(State.Yaw));
	double SinYaw = 0.0;
	double CosYaw = 0.0;
	FMath::SinCos(&SinYaw, &CosYaw, YawRadians);
	State.Location.X = AddChecked(State.Location.X, FMath::RoundToInt64(CosYaw * MoveDistance));
	State.Location.Y = AddChecked(State.Location.Y, FMath::RoundToInt64(SinYaw * MoveDistance));
}

int32 FSimpleSnakeMovement::QuantizeYaw(const float YawDegrees)
{
	return NormalizeYaw(FMath::RoundToInt64(YawDegrees * FspLiteSimulation::YawUnitsPerDegree));
}

float FSimpleSnakeMovement::DequantizeYaw(const int32 QuantizedYaw)
{
	return static_cast<float>(QuantizedYaw) / FspLiteSimulation::YawUnitsPerDegree;
}

FIntPoint FSimpleSnakeMovement::QuantizeLocation(const FVector& Location)
{
	return FIntPoint(
		FMath::RoundToInt(Location.X * FspLiteSimulation::PositionUnitsPerCentimeter),
		FMath::RoundToInt(Location.Y * FspLiteSimulation::PositionUnitsPerCentimeter));
}

FVector FSimpleSnakeMovement::DequantizeLocation(const FIntPoint& Location, const float Height)
{
	return FVector(
		static_cast<double>(Location.X) / FspLiteSimulation::PositionUnitsPerCentimeter,
		static_cast<double>(Location.Y) / FspLiteSimulation::PositionUnitsPerCentimeter,
		Height);
}
