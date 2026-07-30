#pragma once

#include "CoreMinimal.h"
#include "FrameSync/SimpleFrameSyncTypes.h"
#include "GameFramework/PlayerController.h"
#include "FspPlayerController.generated.h"

UCLASS()
class FSPLITE_API AFspPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AFspPlayerController();

	virtual void Tick(float DeltaSeconds) override;

	void SetLocalTurnInput(int16 QuantizedTurnInput);
	void SendFrameBatch(const FFspFrameBatch& Batch);
	void RequestFrameHistory(int64 FirstNeededServerFrame);

private:
	void GenerateAndSendInput(float DeltaSeconds);
	void SendInputPacket(const FFspInputPacket& Packet);

	UFUNCTION(Server, Unreliable)
	void ServerSubmitInputPacket(const FFspInputPacket& Packet);

	UFUNCTION(Client, Unreliable)
	void ClientReceiveFrameBatch(const FFspFrameBatch& Batch);

	UFUNCTION(Server, Reliable)
	void ServerRequestFrameHistory(int64 FirstNeededServerFrame);

	UFUNCTION(Client, Reliable)
	void ClientReceiveFrameHistory(const FFspFrameBatch& Batch);

	TMap<int64, FFspVKey> LocalInputHistory;
	int64 LastGeneratedTargetFrame = 0;
	int16 LocalTurnInput = 0;
	double InputSendAccumulator = 0.0;
};
