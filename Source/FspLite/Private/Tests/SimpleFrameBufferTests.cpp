#if WITH_DEV_AUTOMATION_TESTS

#include "FrameSync/SimpleFrameBuffers.h"
#include "Misc/AutomationTest.h"
#include "Movement/SimpleSnakeMovement.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFspClientFrameBufferTest,
	"FspLite.FrameSync.ClientFrameBuffer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFspClientFrameBufferTest::RunTest(const FString& Parameters)
{
	FFspClientFrameBuffer Buffer;
	FFspFrameBatch FirstBatch;
	FirstBatch.LatestServerFrame = 11;
	FirstBatch.Frames.AddDefaulted_GetRef().ServerFrame = 11;
	FirstBatch.Frames.AddDefaulted_GetRef().ServerFrame = 10;
	Buffer.QueueFrameBatch(FirstBatch);

	TestTrue(TEXT("The first batch initializes the buffer"), Buffer.IsInitialized());
	TestEqual(TEXT("The earliest received frame starts playback"), Buffer.GetNextServerFrame(), 10ll);

	FFspServerFrame Frame;
	TestTrue(TEXT("Frame 10 can be consumed"), Buffer.PopNextFrame(Frame));
	TestEqual(TEXT("Frame 10 is returned first"), Frame.ServerFrame, 10ll);

	FFspFrameBatch RedundantBatch;
	RedundantBatch.LatestServerFrame = 12;
	RedundantBatch.Frames.AddDefaulted_GetRef().ServerFrame = 10;
	RedundantBatch.Frames.AddDefaulted_GetRef().ServerFrame = 11;
	RedundantBatch.Frames.AddDefaulted_GetRef().ServerFrame = 12;
	Buffer.QueueFrameBatch(RedundantBatch);

	TestTrue(TEXT("The duplicate frame is ignored and frame 11 is consumed"), Buffer.PopNextFrame(Frame));
	TestEqual(TEXT("Frame 11 remains in sequence"), Frame.ServerFrame, 11ll);
	TestTrue(TEXT("Frame 12 can be recovered from the redundant batch"), Buffer.PopNextFrame(Frame));
	TestEqual(TEXT("Frame 12 remains in sequence"), Frame.ServerFrame, 12ll);
	TestFalse(TEXT("No frame is fabricated when the next frame is missing"), Buffer.PopNextFrame(Frame));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFspFrameRateMappingTest,
	"FspLite.FrameSync.FrameRateMapping",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFspFrameRateMappingTest::RunTest(const FString& Parameters)
{
	TestEqual(
		TEXT("One server frame expands to two client logic frames"),
		FspLiteSimulation::ClientFrameRateMultiple,
		2);
	TestEqual(
		TEXT("Server frame 1 begins at logic frame 1"),
		FspLiteSimulation::GetFirstLogicFrame(1),
		1ll);
	TestEqual(
		TEXT("Server frame 7 begins at logic frame 13"),
		FspLiteSimulation::GetFirstLogicFrame(7),
		13ll);
	return true;
}

#endif
