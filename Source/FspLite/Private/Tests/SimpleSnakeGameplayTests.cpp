#if WITH_DEV_AUTOMATION_TESTS

#include "Gameplay/SimpleSnakeGameplay.h"
#include "Misc/AutomationTest.h"
#include "Movement/SimpleSnakeMovement.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSimpleSnakeTrailSpacingTest,
	"FspLite.Gameplay.BodyTrailSpacing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimpleSnakeTrailSpacingTest::RunTest(const FString& Parameters)
{
	constexpr int32 UnitsPerCentimeter = FspLiteSimulation::PositionUnitsPerCentimeter;
	FSimpleSnakeTrail Trail;
	Trail.Reset(FIntPoint::ZeroValue, 0, 1000 * UnitsPerCentimeter);
	for (int32 X = 1; X <= 200; ++X)
	{
		Trail.AddHeadSample(FIntPoint(X * UnitsPerCentimeter, 0));
	}

	FIntPoint FirstBodyLocation;
	FIntPoint SecondBodyLocation;
	float FirstYaw = 0.0f;
	float SecondYaw = 0.0f;
	TestTrue(TEXT("The first body sample exists"), Trail.SampleDistanceBehindHead(
		100 * UnitsPerCentimeter, FirstBodyLocation, FirstYaw));
	TestTrue(TEXT("The second body sample exists"), Trail.SampleDistanceBehindHead(
		152 * UnitsPerCentimeter, SecondBodyLocation, SecondYaw));
	TestEqual(TEXT("Head-to-body distance follows the configured path distance"), FirstBodyLocation.X, 100 * UnitsPerCentimeter);
	TestEqual(TEXT("Adjacent body segments stay 52 cm apart"), FirstBodyLocation.X - SecondBodyLocation.X, 52 * UnitsPerCentimeter);
	TestEqual(TEXT("Straight trail faces forward"), FirstYaw, 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSimpleSnakeFoodDeterministicWinnerTest,
	"FspLite.Gameplay.FoodDeterministicWinner",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimpleSnakeFoodDeterministicWinnerTest::RunTest(const FString& Parameters)
{
	const TArray<FIntPoint> SortedHeads = {
		FIntPoint(100, 0),
		FIntPoint(-100, 0),
		FIntPoint(10000, 0)};
	TestEqual(
		TEXT("The first snake in stable order wins a contested food"),
		FSimpleSnakeFoodRules::FindFirstConsumer(SortedHeads, FIntPoint::ZeroValue, 200),
		0);
	TestEqual(
		TEXT("Food outside the consume radius has no winner"),
		FSimpleSnakeFoodRules::FindFirstConsumer(SortedHeads, FIntPoint::ZeroValue, 50),
		INDEX_NONE);
	return true;
}

#endif
