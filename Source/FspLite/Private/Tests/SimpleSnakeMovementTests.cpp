#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Movement/SimpleSnakeMovement.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSimpleSnakeFixedFrameMovementTest,
	"FspLite.Movement.FixedFrame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimpleSnakeFixedFrameMovementTest::RunTest(const FString& Parameters)
{
	FSimpleSnakeSimulationState State;
	for (int32 Frame = 0; Frame < FspLiteSimulation::LogicFrameRate; ++Frame)
	{
		FSimpleSnakeMovement::Step(State, 0);
	}

	const int32 DistancePerFrame = FMath::RoundToInt(
		static_cast<double>(FspLiteSimulation::MoveSpeed)
		/ FspLiteSimulation::LogicFrameRate);
	TestEqual(
		TEXT("One second advances the expected number of frames"),
		State.Frame,
		static_cast<int64>(FspLiteSimulation::LogicFrameRate));
	TestEqual(
		TEXT("Neutral input moves forward by the fixed distance"),
		State.Location.X,
		DistancePerFrame * FspLiteSimulation::LogicFrameRate);
	TestEqual(TEXT("Neutral input does not move sideways"), State.Location.Y, 0);
	TestEqual(TEXT("Neutral input does not turn"), State.Yaw, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSimpleSnakeDeterminismTest,
	"FspLite.Movement.DeterministicReplay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimpleSnakeDeterminismTest::RunTest(const FString& Parameters)
{
	FSimpleSnakeSimulationState FirstRun;
	FSimpleSnakeSimulationState SecondRun;
	for (int32 Frame = 0; Frame < 180; ++Frame)
	{
		const int16 Input = static_cast<int16>(
			((Frame / FspLiteSimulation::LogicFrameRate) % 3 - 1) * MAX_int16);
		FSimpleSnakeMovement::Step(FirstRun, Input);
		FSimpleSnakeMovement::Step(SecondRun, Input);
	}

	TestTrue(TEXT("The same frame inputs reproduce the same state"), FirstRun == SecondRun);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSimpleSnakeBoostDurationTest,
	"FspLite.Movement.BoostDuration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimpleSnakeBoostDurationTest::RunTest(const FString& Parameters)
{
	FSimpleSnakeSimulationState State;
	const int32 NormalDistancePerFrame = FMath::RoundToInt(
		static_cast<double>(FspLiteSimulation::MoveSpeed)
		/ FspLiteSimulation::LogicFrameRate);
	const int32 BoostDistancePerFrame = FMath::RoundToInt(
		static_cast<double>(NormalDistancePerFrame) * 2.0);

	for (int32 Frame = 0; Frame < 120; ++Frame)
	{
		FSimpleSnakeMovement::Step(State, 0, Frame == 0, 200, 120);
	}

	TestEqual(TEXT("Boost lasts for the configured 120 logic frames"), State.Frame, static_cast<int64>(120));
	TestEqual(TEXT("Boost moves at twice the normal fixed-frame distance"), State.Location.X, BoostDistancePerFrame * 120);
	TestEqual(TEXT("Boost timer expires after the configured duration"), State.BoostFramesRemaining, 0);

	FSimpleSnakeMovement::Step(State, 0);
	TestEqual(TEXT("Movement returns to normal speed after boost"), State.Location.X, BoostDistancePerFrame * 120 + NormalDistancePerFrame);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSimpleSnakeDeadStateTest,
	"FspLite.Movement.DeadStateDoesNotAdvance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimpleSnakeDeadStateTest::RunTest(const FString& Parameters)
{
	FSimpleSnakeSimulationState State;
	State.Location = FIntPoint(100, 200);
	State.Yaw = 90000;
	State.bAlive = false;
	FSimpleSnakeMovement::Step(State, MAX_int16);

	TestEqual(TEXT("A dead snake still advances its simulation frame"), State.Frame, static_cast<int64>(1));
	TestEqual(TEXT("A dead snake remains at its death location"), State.Location, FIntPoint(100, 200));
	TestEqual(TEXT("A dead snake does not accept turn input"), State.Yaw, 90000);
	return true;
}

#endif
