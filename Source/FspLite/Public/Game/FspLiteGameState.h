#pragma once

#include "CoreMinimal.h"
#include "FrameSync/SimpleFrameBuffers.h"
#include "GameFramework/GameStateBase.h"
#include "Gameplay/SimpleSnakeGameplay.h"
#include "FspLiteGameState.generated.h"

class AFspPlayerController;
class AActor;

/**
 * @brief 食物运行时状态
 * 用于在游戏运行时跟踪每个食物的状态
 */
struct FFspFoodRuntimeState
{
	TWeakObjectPtr<AActor> Actor;
	FName StableName;  // 唯一标识符
	FIntPoint QuantizedLocation = FIntPoint::ZeroValue; //量化位置，确定后不变
	int32 GeneratedSlot = INDEX_NONE;
	bool bGenerated = false; // 区别手动还是自动生成的食物
	bool bConsumed = false;
};

/**
 * @brief 重生点
 * 用于在游戏运行时跟踪每个重生点的状态
 */
struct FFspRespawnStart
{
	FName StableName;
	FIntPoint Location = FIntPoint::ZeroValue;
	int32 Yaw = 0;
	float Height = 0.0f;
};

/**
 * @brief 生成食物快照
 * 用于在游戏运行时记录生成食物的状态，用于客户端中途加入时同步生成食物的状态
 */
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
	void SetFrameSimulationActive(bool bActive);
	bool IsFrameSimulationActive() const { return bFrameSimulationActive; }
	void SetMatchEndTimeSeconds(float EndTimeSeconds);
	float GetMatchEndTimeSeconds() const { return MatchEndTimeSeconds; }

private:
	void TickServer(float DeltaSeconds);
	void AdvanceServerFrame();
	void TickClient(float DeltaSeconds);
	void ExecuteLogicFrame(int64 LogicFrame, const TArray<FFspPlayerFrameInput>& Inputs); //执行逻辑帧对应逻辑
	void BroadcastRecentFrames();
	void RequestMissingFrameHistory(float DeltaSeconds); //客户端连续缺帧超 1 秒时，向服务器请求补帧
	void GetSortedSnakes(TArray<class ASnakePawn*>& OutSnakes) const;
	
	void InitializeRespawnStarts(); // 初始化重生点
	void InitializeWorldBounds(); // 初始化地图上所有的边界
	void ProcessSnakeCollisions(int64 LogicFrame, const TArray<class ASnakePawn*>& SortedSnakes); // 处理玩家碰撞
	void ProcessSnakeRespawns(int64 LogicFrame, const TArray<class ASnakePawn*>& SortedSnakes);   // 处理玩家重生

	void InitializeFoodRuntime(); //为已有的食物实例构建运行时状态
	void InitializeFoodSpawnRegions(); //初始化食物生成区域
	void ProcessFoodSpawning(int64 LogicFrame, const TArray<class ASnakePawn*>& SortedSnakes); //每帧检查是否需要生成食物
	void ProcessFoodConsumption(const TArray<class ASnakePawn*>& SortedSnakes); // 食物的碰撞检测
	void ConsumeFood(FFspFoodRuntimeState& Food); // 已消耗的食物隐藏其 Actor
	bool TrySpawnGeneratedFood(const TArray<class ASnakePawn*>& SortedSnakes); //尝试生成食物，返回是否成功
	FFspFoodRuntimeState* FindOrCreateGeneratedFoodSlot(int32 Slot,FIntPoint Location,int32 HeightUnits);
	void ActivateGeneratedFood(FFspFoodRuntimeState& Food,FIntPoint Location,int32 HeightUnits);
	void RebuildGeneratedFoodSnapshot();
	void ApplyGeneratedFoodSnapshot();


	/**
	 * @brief 碰撞参数设置
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Collision", meta = (ClampMin = "0.0"))
	float HeadCollisionRadius = 40.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Collision", meta = (ClampMin = "0.0"))
	float BodyCollisionRadius = 45.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Collision", meta = (ClampMin = "0"))
	int32 SelfCollisionIgnoreBodySegments = 2; // 忽略头部附近碰撞身体节数
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Collision", meta = (ClampMin = "0.0"))
	float SelfCollisionRadiusScale = 0.8f;

	/**
	 * 重生相关参数
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Respawn", meta = (ClampMin = "0.0"))
	float RespawnDelaySeconds = 1.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Respawn")
	int32 RespawnRandomSeed = 20260804;
	UPROPERTY(Replicated)
	int32 RespawnSequence = 0;
	TArray<FFspRespawnStart> RespawnStarts; // 存储多个重生点信息
	bool bRespawnStartsInitialized = false; // 是否已量化所有重生点信息
	bool bLoggedMissingRespawnStarts = false; // 保证缺少重生点时只输出一次日志
	TArray<FQuantizedSnakeWorldBounds> WorldBounds; // 存储多个地图边界信息
	bool bWorldBoundsInitialized = false; // 是否已量化所有地图边界信息

	/**
	 * @brief 食物相关设置
	 * 用于配置食物的各种参数
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food")
	TSubclassOf<AActor> FoodActorClass;	 // 食物 Actor 类
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food", meta = (ClampMin = "1.0"))
	float FoodConsumeRadius = 75.0f;  // 食物的碰撞检测半径
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food", meta = (ClampMin = "1"))
	int32 BodySegmentsPerFood = 3;  // 每个食物被吃掉后增加的蛇身段数

	/**
	 * @brief 食物生成相关设置
	 * 用于配置食物生成的各种参数
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn", meta = (ClampMin = "0.1"))
	float FoodSpawnIntervalSeconds = 3.0f; // 食物生成间隔时间，单位秒
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn", meta = (ClampMin = "1"))
	int32 MaximumGeneratedFoodCount = 32;  // 最大生成食物数量
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn", meta = (ClampMin = "1"))
	int32 FoodSpawnCandidateAttempts = 8;  // 每次生成食物时尝试的候选位置数量，越大越容易生成成功，但会增加服务器计算量
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn")
	int32 FoodSpawnRandomSeed = 20260803;  // 食物生成随机数种子，保证每次游戏生成的食物顺序一致
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn", meta = (ClampMin = "0.0"))
	float MinimumGeneratedFoodSpacing = 150.0f; // 生成食物与已有食物的最小间距，单位厘米，避免生成位置重叠
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn", meta = (ClampMin = "0.0"))
	float MinimumSnakeSpawnDistance = 200.0f;  // 食物生成时与蛇的最小间距，单位厘米，避免生成在蛇身附近
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn")
	FVector DefaultFoodSpawnCenter = FVector(0.0, 0.0, 50.0);  //默认食物生成区域的中心
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Food Spawn", meta = (ClampMin = "1.0"))
	FVector2D DefaultFoodSpawnHalfExtent = FVector2D(2000.0, 2000.0);
	
	// 网络同步和快照
	UPROPERTY(ReplicatedUsing = OnRep_ConsumedFoodNames)
	TArray<FName> ConsumedFoodNames;  // 已被吃掉的食物的稳定名称列表，客户端只在初始同步时使用，隐藏已被吃掉的食物
	UFUNCTION()
	void OnRep_ConsumedFoodNames();
	UPROPERTY(ReplicatedUsing = OnRep_GeneratedFoodSnapshot)
	TArray<FFspGeneratedFoodSnapshot> GeneratedFoodSnapshot; // 生成食物的快照，用于中途加入的客户端同步生成食物的状态
	UFUNCTION()
	void OnRep_GeneratedFoodSnapshot();
	UPROPERTY(Replicated)
	int64 NextFoodSpawnLogicFrame = 0;
	UPROPERTY(Replicated)
	int32 FoodSpawnSequence = 0;
	TArray<FFspFoodRuntimeState> FoodRuntimeStates; // 运行时已有食物状态列表，按 StableName 排序，保证生成的食物顺序稳定
	TArray<FQuantizedFoodSpawnRegion> FoodSpawnRegions;
	bool bFoodRuntimeInitialized = false;
	bool bFoodSpawnRegionsInitialized = false;

	/**
	 * @brief 帧相关
	 * 用于处理服务器和客户端的帧同步逻辑
	 */
	UPROPERTY(Replicated)
	int64 AuthoritativeServerFrame = 0; //权威当前步进帧
	UPROPERTY(Replicated)
	bool bFrameSimulationActive = true;
	UPROPERTY(Replicated)
	float MatchEndTimeSeconds = 0.0f;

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
