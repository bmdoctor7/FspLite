#pragma once

#include "CoreMinimal.h"
#include "FrameSync/SimpleFrameBuffers.h"
#include "GameFramework/GameStateBase.h"
#include "FspLiteGameState.generated.h"

class AFspPlayerController;
class AActor;

struct FFspFoodRuntimeState
{
	TWeakObjectPtr<AActor> Actor;
	FName StableName;
	FIntPoint QuantizedLocation = FIntPoint::ZeroValue;
	bool bConsumed = false;
};

UCLASS()
class FSPLITE_API AFspLiteGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AFspLiteGameState();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	int64 GetAuthoritativeFrame() const; //1个服务器帧 = 2个逻辑帧
	int64 GetInputReferenceServerFrame() const; //获取输入参考帧
	void SubmitInputPacket(AFspPlayerController& Controller, const FFspInputPacket& Packet); //中转输入包
	void ReceiveFrameBatch(const FFspFrameBatch& Batch);
	FFspFrameBatch BuildFrameHistory(int64 FirstNeededServerFrame) const;

private:
	void TickServer(float DeltaSeconds);
	void AdvanceServerFrame();
	void TickClient(float DeltaSeconds);
	void ExecuteLogicFrame(int64 LogicFrame, const TArray<FFspPlayerFrameInput>& Inputs); //执行逻辑帧对应逻辑
	void BroadcastRecentFrames();
	void RequestMissingFrameHistory(float DeltaSeconds); //客户端连续缺帧超 1 秒时，向服务器请求补帧
	void GetSortedSnakes(TArray<class ASnakePawn*>& OutSnakes) const;
	void InitializeFoodRuntime();
	void ProcessFoodConsumption(const TArray<class ASnakePawn*>& SortedSnakes);
	void ConsumeFood(FFspFoodRuntimeState& Food);

	UFUNCTION()
	void OnRep_ConsumedFoodNames();

	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food")
	TSubclassOf<AActor> FoodActorClass;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food", meta = (ClampMin = "1.0"))
	float FoodConsumeRadius = 75.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food", meta = (ClampMin = "1"))
	int32 BodySegmentsPerFood = 3;
	// Existing peers consume deterministically; this initial snapshot repairs late joiners.
	UPROPERTY(ReplicatedUsing = OnRep_ConsumedFoodNames)
	TArray<FName> ConsumedFoodNames;
	TArray<FFspFoodRuntimeState> FoodRuntimeStates;
	bool bFoodRuntimeInitialized = false;

	UPROPERTY(Replicated)
	int64 AuthoritativeServerFrame = 0; //权威当前步进帧

	FFspServerFrameBuffer ServerInputBuffer; //服务端帧缓冲池
	FFspClientFrameBuffer ClientFrameBuffer; //客户端帧缓冲池
	TArray<FFspServerFrame> ServerFrameHistory; //服务器帧历史（缓存一定数量的服务器帧）
	FFspServerFrame ActiveClientFrame;
	double ServerAccumulator = 0.0;
	double ClientAccumulator = 0.0;
	//记录丢失的帧数
	double MissingFrameSeconds = 0.0;
	int64 LastExecutedLogicFrame = 0;
	int32 ActiveClientSubFrame = 0;
	int32 TotalMissingInputCount = 0;
	bool bHasActiveClientFrame = false;
};
