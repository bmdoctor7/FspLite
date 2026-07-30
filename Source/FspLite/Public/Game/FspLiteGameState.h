#pragma once

#include "CoreMinimal.h"
#include "FrameSync/SimpleFrameBuffers.h"
#include "GameFramework/GameStateBase.h"
#include "FspLiteGameState.generated.h"

class AFspPlayerController;

UCLASS()
class FSPLITE_API AFspLiteGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AFspLiteGameState();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	int64 GetAuthoritativeFrame() const;
	int64 GetInputReferenceServerFrame() const;
	void SubmitInputPacket(AFspPlayerController& Controller, const FFspInputPacket& Packet);
	void ReceiveFrameBatch(const FFspFrameBatch& Batch);
	FFspFrameBatch BuildFrameHistory(int64 FirstNeededServerFrame) const;

private:
	void TickServer(float DeltaSeconds);
	void AdvanceServerFrame();
	void TickClient(float DeltaSeconds);
	void ExecuteLogicFrame(int64 LogicFrame, const TArray<FFspPlayerFrameInput>& Inputs);
	void BroadcastRecentFrames();
	void RequestMissingFrameHistory(float DeltaSeconds);
	void GetSortedSnakes(TArray<class ASnakePawn*>& OutSnakes) const;

	UPROPERTY(Replicated)
	int64 AuthoritativeServerFrame = 0;

	FFspServerFrameBuffer ServerInputBuffer;
	FFspClientFrameBuffer ClientFrameBuffer;
	TArray<FFspServerFrame> ServerFrameHistory;
	FFspServerFrame ActiveClientFrame;
	double ServerAccumulator = 0.0;
	double ClientAccumulator = 0.0;
	double MissingFrameSeconds = 0.0;
	int64 LastExecutedLogicFrame = 0;
	int32 ActiveClientSubFrame = 0;
	int32 TotalMissingInputCount = 0;
	bool bHasActiveClientFrame = false;
};
