#include "UI/FspPlayerHudViewModel.h"

#include "Character/SnakePawn.h"
#include "Game/FspLiteGameState.h"

namespace
{
	// 秒单位转换为标准时间格式
FText FormatRemainingMatchTime(const float RemainingSeconds)
{
	const int32 TotalSeconds = FMath::Max(0, FMath::CeilToInt(RemainingSeconds));
	const int32 Minutes = TotalSeconds / 60;
	const int32 Seconds = TotalSeconds % 60;
	return FText::FromString(FString::Printf(TEXT("%02d:%02d"), Minutes, Seconds));
}
}

void UFspPlayerHudViewModel::UpdateFromGameplay(
	const ASnakePawn* Snake,
	const AFspLiteGameState* GameState,
	const float CurrentServerTimeSeconds)
{
	const int32 NewBodySegmentCount = Snake ? FMath::Max(0, Snake->GetBodySegmentCount()) : 0;
	UE_MVVM_SET_PROPERTY_VALUE(BodySegmentCount, NewBodySegmentCount);
	UE_MVVM_SET_PROPERTY_VALUE(
		BodySegmentCountText,
		FText::AsNumber(NewBodySegmentCount));

	const float RemainingSeconds = GameState
		? FMath::Max(0.0f, GameState->GetMatchEndTimeSeconds() - CurrentServerTimeSeconds)
		: 0.0f;
	UE_MVVM_SET_PROPERTY_VALUE(
		RemainingMatchTimeText,
		FormatRemainingMatchTime(RemainingSeconds));

	float NewBoostProgress = 0.0f;
	if (Snake)
	{
		const int32 RemainingFrames = Snake->GetBoostFramesRemaining();
		const int32 TotalFrames = Snake->GetBoostDurationLogicFrames();
		if (RemainingFrames > 0)
		{
			const int32 FirstVisibleRemainingFrame = FMath::Max(1, TotalFrames - 1);
			const int32 VisibleFrameRange = FMath::Max(1, FirstVisibleRemainingFrame - 1);
			NewBoostProgress = FMath::Clamp(
				static_cast<float>(FirstVisibleRemainingFrame - RemainingFrames)
					/ static_cast<float>(VisibleFrameRange),
				0.0f,
				1.0f);
		}
	}
	UE_MVVM_SET_PROPERTY_VALUE(BoostProgress, NewBoostProgress);
}
