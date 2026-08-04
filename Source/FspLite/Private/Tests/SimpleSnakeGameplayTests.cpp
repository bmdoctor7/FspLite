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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSimpleSnakeFoodDeterministicSpawnTest,
	"FspLite.Gameplay.FoodDeterministicSpawn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimpleSnakeFoodDeterministicSpawnTest::RunTest(const FString& Parameters)
{
	FQuantizedFoodSpawnRegion Region;
	Region.Center = FIntPoint(10000, 20000);
	Region.AxisX = FIntPoint(0, FSimpleSnakeFoodRules::RegionAxisScale);
	Region.AxisY = FIntPoint(-FSimpleSnakeFoodRules::RegionAxisScale, 0);
	Region.HalfExtentX = 5000;
	Region.HalfExtentY = 3000;
	const TArray<FQuantizedFoodSpawnRegion> Regions = {Region};

	FIntPoint FirstLocation;
	FIntPoint ReplayLocation;
	int32 FirstRegion = INDEX_NONE;
	int32 ReplayRegion = INDEX_NONE;
	TestTrue(TEXT("A configured region can produce a spawn point"),
		FSimpleSnakeFoodRules::SampleSpawnLocation(
			12345, 7, 0, Regions, FirstLocation, FirstRegion));
	TestTrue(TEXT("The same seed and sequence can be replayed"),
		FSimpleSnakeFoodRules::SampleSpawnLocation(
			12345, 7, 0, Regions, ReplayLocation, ReplayRegion));
	TestEqual(TEXT("Spawn replay keeps the same region"), ReplayRegion, FirstRegion);
	TestEqual(TEXT("Spawn replay keeps the same location"), ReplayLocation, FirstLocation);
	TestTrue(TEXT("The sampled X remains inside the rotated region"),
		FMath::Abs(FirstLocation.X - Region.Center.X) <= Region.HalfExtentY);
	TestTrue(TEXT("The sampled Y remains inside the rotated region"),
		FMath::Abs(FirstLocation.Y - Region.Center.Y) <= Region.HalfExtentX);
	TestEqual(TEXT("Three seconds map to 180 logic frames"),
		FSimpleSnakeFoodRules::GetSpawnIntervalFrames(3.0f, 60),
		static_cast<int64>(180));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSimpleSnakeFoodSpawnClearanceTest,
	"FspLite.Gameplay.FoodSpawnClearance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimpleSnakeFoodSpawnClearanceTest::RunTest(const FString& Parameters)
{
	const TArray<FIntPoint> Occupied = {FIntPoint(100, 100)};
	TestFalse(TEXT("A candidate inside the minimum spacing is rejected"),
		FSimpleSnakeFoodRules::IsLocationClear(FIntPoint(130, 140), Occupied, 100));
	TestTrue(TEXT("A candidate outside the minimum spacing is accepted"),
		FSimpleSnakeFoodRules::IsLocationClear(FIntPoint(300, 100), Occupied, 100));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSimpleSnakeCollisionRulesTest,
	"FspLite.Gameplay.CollisionRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimpleSnakeCollisionRulesTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Heads that overlap both count as a collision"),
		FSimpleSnakeCollisionRules::DoCirclesOverlap(
			FIntPoint::ZeroValue, 400, FIntPoint(700, 0), 400));
	TestTrue(TEXT("A head can collide with another snake body"),
		FSimpleSnakeCollisionRules::DoCirclesOverlap(
			FIntPoint::ZeroValue, 400, FIntPoint(700, 0), 400));
	TestFalse(TEXT("Separated circles do not collide"),
		FSimpleSnakeCollisionRules::DoCirclesOverlap(
			FIntPoint::ZeroValue, 400, FIntPoint(801, 0), 400));

	const TArray<FIntPoint> BodyLocations = {
		FIntPoint(0, 0), FIntPoint(20, 0), FIntPoint(600, 0)};
	TestTrue(TEXT("Self collision checks body segments after the ignored lead-in"),
		FSimpleSnakeCollisionRules::HasSelfBodyCollision(
			FIntPoint::ZeroValue, BodyLocations, 2, 400, 400, 0.8f));
	TestFalse(TEXT("The first two nearby body segments are ignored"),
		FSimpleSnakeCollisionRules::HasSelfBodyCollision(
			FIntPoint::ZeroValue, BodyLocations, 3, 400, 400, 0.8f));

	const int32 FirstIndex = FSimpleSnakeCollisionRules::SelectRespawnIndex(12345, 7, 4);
	const int32 ReplayIndex = FSimpleSnakeCollisionRules::SelectRespawnIndex(12345, 7, 4);
	TestTrue(TEXT("A respawn index stays inside the configured starts"), FirstIndex >= 0 && FirstIndex < 4);
	TestEqual(TEXT("The same respawn seed and sequence replay identically"), ReplayIndex, FirstIndex);
	TestEqual(TEXT("No respawn start returns no index"),
		FSimpleSnakeCollisionRules::SelectRespawnIndex(12345, 7, 0), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSimpleSnakeWorldBoundsRulesTest,
	"FspLite.Gameplay.WorldBoundsRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimpleSnakeWorldBoundsRulesTest::RunTest(const FString& Parameters)
{
	FQuantizedSnakeWorldBounds Bounds;
	Bounds.HalfExtentX = 1000;
	Bounds.HalfExtentY = 500;
	TestTrue(TEXT("A head fully inside the configured bounds survives"),
		FSimpleSnakeWorldBoundsRules::ContainsHead(FIntPoint(900, 400), 100, Bounds));
	TestFalse(TEXT("Touching the X boundary kills the head"),
		FSimpleSnakeWorldBoundsRules::ContainsHead(FIntPoint(901, 0), 100, Bounds));
	TestFalse(TEXT("Touching the Y boundary kills the head"),
		FSimpleSnakeWorldBoundsRules::ContainsHead(FIntPoint(0, 401), 100, Bounds));

	Bounds.AxisX = FIntPoint(0, FSimpleSnakeFoodRules::RegionAxisScale);
	Bounds.AxisY = FIntPoint(-FSimpleSnakeFoodRules::RegionAxisScale, 0);
	TestTrue(TEXT("Rotated bounds use their local axes"),
		FSimpleSnakeWorldBoundsRules::ContainsHead(FIntPoint(-400, 900), 100, Bounds));
	TestFalse(TEXT("Rotated bounds still reject an outside head"),
		FSimpleSnakeWorldBoundsRules::ContainsHead(FIntPoint(-401, 0), 100, Bounds));
	return true;
}

#endif
