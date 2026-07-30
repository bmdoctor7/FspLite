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

#endif
