#pragma once

#include "CoreMinimal.h"
#include "FrameSync/SimpleFrameBuffers.h"
#include "GameFramework/GameStateBase.h"
#include "Gameplay/SimpleSnakeGameplay.h"
#include "FspLiteGameState.generated.h"

class AFspPlayerController;
class AActor;

struct FFspFoodRuntimeState
{
	TWeakObjectPtr<AActor> Actor;
	FName StableName;
	FIntPoint QuantizedLocation = FIntPoint::ZeroValue;
	int32 GeneratedSlot = INDEX_NONE;
	bool bGenerated = false;
	bool bConsumed = false;
};

USTRUCT()
struct FFspGeneratedFoodSnapshot
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Slot = INDEX_NONE;

	UPROPERTY()
	FIntPoint Location = FIntPoint::ZeroValue;

	UPROPERTY()
	int32 HeightUnits = 0;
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
	void InitializeFoodSpawnRegions();
	void ProcessFoodSpawning(int64 LogicFrame, const TArray<class ASnakePawn*>& SortedSnakes);
	void ProcessFoodConsumption(const TArray<class ASnakePawn*>& SortedSnakes);
	void ConsumeFood(FFspFoodRuntimeState& Food);
	bool TrySpawnGeneratedFood(const TArray<class ASnakePawn*>& SortedSnakes);
	FFspFoodRuntimeState* FindOrCreateGeneratedFoodSlot(
		int32 Slot,
		FIntPoint Location,
		int32 HeightUnits);
	void ActivateGeneratedFood(
		FFspFoodRuntimeState& Food,
		FIntPoint Location,
		int32 HeightUnits);
	void RebuildGeneratedFoodSnapshot();
	void ApplyGeneratedFoodSnapshot();

	UFUNCTION()
	void OnRep_ConsumedFoodNames();
	UFUNCTION()
	void OnRep_GeneratedFoodSnapshot();

	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food")
	TSubclassOf<AActor> FoodActorClass;	 // 食物 Actor 类
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food", meta = (ClampMin = "1.0"))
	float FoodConsumeRadius = 75.0f;  // 食物的碰撞检测半径
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food", meta = (ClampMin = "1"))
	int32 BodySegmentsPerFood = 3;  // 每个食物被吃掉后增加的蛇身段数
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn", meta = (ClampMin = "0.1"))
	float FoodSpawnIntervalSeconds = 3.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn", meta = (ClampMin = "1"))
	int32 MaximumGeneratedFoodCount = 32;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn", meta = (ClampMin = "1"))
	int32 FoodSpawnCandidateAttempts = 8;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn")
	int32 FoodSpawnRandomSeed = 20260803;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn", meta = (ClampMin = "0.0"))
	float MinimumGeneratedFoodSpacing = 150.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn", meta = (ClampMin = "0.0"))
	float MinimumSnakeSpawnDistance = 200.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn")
	FVector DefaultFoodSpawnCenter = FVector(0.0, 0.0, 50.0);
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn", meta = (ClampMin = "1.0"))
	FVector2D DefaultFoodSpawnHalfExtent = FVector2D(2000.0, 2000.0);
	// Existing peers consume deterministically; this initial snapshot repairs late joiners.
	UPROPERTY(ReplicatedUsing = OnRep_ConsumedFoodNames)
	TArray<FName> ConsumedFoodNames;
	UPROPERTY(ReplicatedUsing = OnRep_GeneratedFoodSnapshot)
	TArray<FFspGeneratedFoodSnapshot> GeneratedFoodSnapshot;
	UPROPERTY(Replicated)
	int64 NextFoodSpawnLogicFrame = 0;
	UPROPERTY(Replicated)
	int32 FoodSpawnSequence = 0;
	TArray<FFspFoodRuntimeState> FoodRuntimeStates;
	TArray<FQuantizedFoodSpawnRegion> FoodSpawnRegions;
	bool bFoodRuntimeInitialized = false;
	bool bFoodSpawnRegionsInitialized = false;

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
