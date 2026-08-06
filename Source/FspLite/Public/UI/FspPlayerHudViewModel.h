#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "FspPlayerHudViewModel.generated.h"

class AFspLiteGameState;
class ASnakePawn;

UCLASS(BlueprintType)
class FSPLITE_API UFspPlayerHudViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void UpdateFromGameplay(
		const ASnakePawn* Snake,
		const AFspLiteGameState* GameState,
		float CurrentServerTimeSeconds);

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Snake HUD")
	int32 BodySegmentCount = 0;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Snake HUD")
	FText BodySegmentCountText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Snake HUD")
	FText RemainingMatchTimeText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Snake HUD", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BoostProgress = 0.0f;
};
