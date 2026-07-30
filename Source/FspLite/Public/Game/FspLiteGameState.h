#pragma once

#include "CoreMinimal.h"
#include "FrameSync/SimpleFrameSyncTypes.h"
#include "GameFramework/GameStateBase.h"
#include "FspLiteGameState.generated.h"

UCLASS()
class FSPLITE_API AFspLiteGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AFspLiteGameState();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	int64 GetAuthoritativeFrame() const { return AuthoritativeFrame; }

private:
	void AdvanceServerFrame();
	void ExecuteFrame(const FSimpleFrameCommandSet& FrameSet);
	void TickClientFrames(float DeltaSeconds);
	void QueueFrameBatch(const FSimpleFrameBatch& Batch);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastFrameBatch(const FSimpleFrameBatch& Batch);

	UPROPERTY(Replicated)
	int64 AuthoritativeFrame = 0;

	double AccumulatedSeconds = 0.0;
	int64 LastExecutedFrame = 0;
	bool bClientClockInitialized = false;
	TMap<int64, FSimpleFrameCommandSet> PendingClientFrames;
	TArray<FSimpleFrameCommandSet> ServerFrameHistory;
};
