#include "Game/FspLiteGameState.h"

#include "Character/SnakePawn.h"
#include "Core/FspLiteLog.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"
#include "Gameplay/SimpleSnakeGameplay.h"
#include "Movement/SimpleSnakeMovement.h"
#include "Net/UnrealNetwork.h"
#include "Player/FspPlayerController.h"
#include "UObject/ConstructorHelpers.h"
#include "Kismet/GameplayStatics.h"
#include "World/FspFoodSpawnArea.h"
#include "World/FspWorldBounds.h"

AFspLiteGameState::AFspLiteGameState()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics; //物理模拟之前 Tick，保证本帧的位置更新能被物理/碰撞看到
	bReplicates = true;
	SetNetUpdateFrequency(10.0f);

	// 生成食物的默认类
	static ConstructorHelpers::FClassFinder<AActor> FoodClassFinder(
		TEXT("/Game/Character/BP_Food"));
	FoodActorClass = FoodClassFinder.Class;
}

void AFspLiteGameState::BeginPlay()
{
	Super::BeginPlay();
	InitializeFoodRuntime();
	InitializeFoodSpawnRegions();
	InitializeRespawnStarts();
	InitializeWorldBounds();
	ApplyGeneratedFoodSnapshot();
	if (HasAuthority() && NextFoodSpawnLogicFrame <= 0)
	{
		NextFoodSpawnLogicFrame = GetAuthoritativeFrame()
			+ FSimpleSnakeFoodRules::GetSpawnIntervalFrames(
				FoodSpawnIntervalSeconds,
				FspLiteSimulation::LogicFrameRate);
	}
}

void AFspLiteGameState::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bFrameSimulationActive)
	{
		return;
	}
	/// 使用 Accumulator 将非线性增加的 deltaseconds 累加并切割成等宽的模拟帧
	/// 所以每个渲染帧（每个Tick）推进的模拟帧不一定相同
	if (HasAuthority())
	{
		TickServer(DeltaSeconds);
	}
	else
	{
		TickClient(DeltaSeconds);
	}
}

void AFspLiteGameState::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AFspLiteGameState, AuthoritativeServerFrame);
	DOREPLIFETIME(AFspLiteGameState, bFrameSimulationActive);
	DOREPLIFETIME(AFspLiteGameState, MatchEndTimeSeconds);
	DOREPLIFETIME_CONDITION(AFspLiteGameState, ConsumedFoodNames, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AFspLiteGameState, GeneratedFoodSnapshot, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AFspLiteGameState, NextFoodSpawnLogicFrame, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AFspLiteGameState, FoodSpawnSequence, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AFspLiteGameState, RespawnSequence, COND_InitialOnly);
}

int64 AFspLiteGameState::GetAuthoritativeFrame() const 
{
	return AuthoritativeServerFrame * FspLiteSimulation::ClientFrameRateMultiple; 
}

int64 AFspLiteGameState::GetInputReferenceServerFrame() const
{
	return HasAuthority()
		? AuthoritativeServerFrame //服务器参考帧 = 服务器自己刚步进到的帧号
		: FMath::Max( //客户端参考帧 = 服务器最新广播给我的帧号（客户端已知的服务器进度）
			AuthoritativeServerFrame,
			ClientFrameBuffer.GetLatestReceivedServerFrame());
}

void AFspLiteGameState::SubmitInputPacket(AFspPlayerController& Controller,const FFspInputPacket& Packet)
{
	if (!HasAuthority())
	{
		return; //只有服务器可以处理输入包
	}
	ASnakePawn* Snake = Controller.GetPawn<ASnakePawn>();
	if (Snake)
	{
		ServerInputBuffer.SubmitInputPacket(*Snake, Packet, AuthoritativeServerFrame);
	}
}

void AFspLiteGameState::ReceiveFrameBatch(const FFspFrameBatch& Batch)
{
	if (HasAuthority())
	{
		return;
	}

	const bool bWasInitialized = ClientFrameBuffer.IsInitialized(); //入队前客户端帧缓冲器是否已初始化
	ClientFrameBuffer.QueueFrameBatch(Batch);
	if (!bWasInitialized && ClientFrameBuffer.IsInitialized()) //首帧初始化对齐
	{
		LastExecutedLogicFrame =
			(ClientFrameBuffer.GetNextServerFrame() - 1)
			* FspLiteSimulation::ClientFrameRateMultiple;
		ClientAccumulator = 0.0;
	}
}

FFspFrameBatch AFspLiteGameState::BuildFrameHistory(
	const int64 FirstNeededServerFrame) const
{
	FFspFrameBatch Batch;
	Batch.LatestServerFrame = AuthoritativeServerFrame;
	for (const FFspServerFrame& Frame : ServerFrameHistory)
	{
		if (Frame.ServerFrame >= FirstNeededServerFrame)
		{
			Batch.Frames.Add(Frame);
		}
	}
	return Batch;
}

void AFspLiteGameState::SetFrameSimulationActive(const bool bActive)
{
	if (HasAuthority())
	{
		bFrameSimulationActive = bActive;
	}
}

void AFspLiteGameState::SetMatchEndTimeSeconds(const float EndTimeSeconds)
{
	if (HasAuthority())
	{
		MatchEndTimeSeconds = EndTimeSeconds;
	}
}

void AFspLiteGameState::TickServer(const float DeltaSeconds)
{
	constexpr double ServerStep = 1.0 / FspLiteSimulation::ServerFrameRate;
	ServerAccumulator = FMath::Min(
		ServerAccumulator + static_cast<double>(DeltaSeconds),
		ServerStep * FspLiteSimulation::MaxFramesPerTick); //防止卡顿后一次性补太多帧导致服务器卡死
	
	int32 AdvancedFrames = 0;
	//按帧率步进，最多步进 `MaxFramesPerTick(8)` 帧
	while (ServerAccumulator >= ServerStep
		&& AdvancedFrames < FspLiteSimulation::MaxFramesPerTick)
	{
		ServerAccumulator -= ServerStep;
		AdvanceServerFrame();
		++AdvancedFrames;
	}
}
void AFspLiteGameState::AdvanceServerFrame()
{
	TArray<ASnakePawn*> Snakes;
	GetSortedSnakes(Snakes); //遍历场景所有 SnakePawn，按 PlayerId 排序

	//定帧 + 取输入
	int32 MissingInputCount = 0;
	const FFspServerFrame Frame = ServerInputBuffer.FinalizeFrame(
		++AuthoritativeServerFrame,
		Snakes,
		MissingInputCount);
	TotalMissingInputCount += MissingInputCount;

	//执行逻辑帧
	const int64 FirstLogicFrame = FspLiteSimulation::GetFirstLogicFrame(Frame.ServerFrame);
	// 插空帧（第二个逻辑帧复用第一帧的输入状态）
	for (int32 SubFrame = 0;
		SubFrame < FspLiteSimulation::ClientFrameRateMultiple;
		++SubFrame)
	{
		ExecuteLogicFrame(FirstLogicFrame + SubFrame, Frame.Inputs);
	}

	//缓存帧历史
	ServerFrameHistory.Add(Frame);
	if (ServerFrameHistory.Num() > FspLiteSimulation::MaxServerFrameHistory) //只缓存一定数量
	{
		ServerFrameHistory.RemoveAt(
			0,
			ServerFrameHistory.Num() - FspLiteSimulation::MaxServerFrameHistory,
			EAllowShrinking::No);
	}
	
	//广播冗余帧
	BroadcastRecentFrames();
	
	//每秒输出服务器日志
	if (AuthoritativeServerFrame % FspLiteSimulation::ServerFrameRate == 0)
	{
		UE_LOG(
			LogFspLite,
			Display,
			TEXT("FSP serverFrame=%lld logicFrame=%lld players=%d missingInputs=%d"),
			AuthoritativeServerFrame,
			LastExecutedLogicFrame,
			Snakes.Num(),
			TotalMissingInputCount);
	}
}

void AFspLiteGameState::TickClient(const float DeltaSeconds)
{
	//还没收到任何帧批次时不回放
	if (!ClientFrameBuffer.IsInitialized())
	{
		return;
	}

	///追帧加速（队列积压帧数 >4时以 1.25 倍速回放追帧）
	const double LogicStep = 1.0 / FspLiteSimulation::LogicFrameRate;
	const bool bShouldCatchUp = ClientFrameBuffer.Num() > 4;
	const double PlaybackRate = bShouldCatchUp ? 1.25 : 1.0;
	ClientAccumulator = FMath::Min(
		ClientAccumulator + static_cast<double>(DeltaSeconds) * PlaybackRate,
		LogicStep * FspLiteSimulation::MaxFramesPerTick);

	int32 AdvancedFrames = 0;
	while (ClientAccumulator >= LogicStep
		&& AdvancedFrames < FspLiteSimulation::MaxFramesPerTick)
	{
		if (!bHasActiveClientFrame)
		{
			if (!ClientFrameBuffer.PopNextFrame(ActiveClientFrame))
			{
				ClientAccumulator = FMath::Min(ClientAccumulator, LogicStep);
				RequestMissingFrameHistory(DeltaSeconds);
				break;
			}
			ActiveClientSubFrame = 0;
			bHasActiveClientFrame = true;
			MissingFrameSeconds = 0.0;
		}

		const int64 LogicFrame = FspLiteSimulation::GetFirstLogicFrame(ActiveClientFrame.ServerFrame) + ActiveClientSubFrame;
		ExecuteLogicFrame(LogicFrame, ActiveClientFrame.Inputs);
		if (LogicFrame % FspLiteSimulation::LogicFrameRate == 0)
		{
			UE_LOG(
				LogFspLite,
				Display,
				TEXT("FSP client logicFrame=%lld latestServerFrame=%lld queuedServerFrames=%d"),
				LogicFrame,
				ClientFrameBuffer.GetLatestReceivedServerFrame(),
				ClientFrameBuffer.Num());
		}
		++ActiveClientSubFrame;
		if (ActiveClientSubFrame >= FspLiteSimulation::ClientFrameRateMultiple)
		{
			ActiveClientFrame = FFspServerFrame();
			ActiveClientSubFrame = 0;
			bHasActiveClientFrame = false;
		}

		ClientAccumulator -= LogicStep;
		++AdvancedFrames;
	}
}

void AFspLiteGameState::ExecuteLogicFrame(
	const int64 LogicFrame,
	const TArray<FFspPlayerFrameInput>& Inputs)
{
	//客户端中每个player根据对应帧输入先模拟移动
	for (const FFspPlayerFrameInput& Input : Inputs)
	{
		if (Input.Snake)
		{
			Input.Snake->ApplySimulationFrame(
				LogicFrame,
				Input.QuantizedTurnInput,
				Input.bBoostRequested);
		}
	}
	
	/// 检查是否所有玩家都执行到同一个逻辑帧
	TArray<ASnakePawn*> SortedSnakes;
	GetSortedSnakes(SortedSnakes);
	bool bSharedGameplayFrameReady = true;
	for (const ASnakePawn* Snake : SortedSnakes)
	{
		if (Snake->GetSimulationFrame() != LogicFrame)
		{
			bSharedGameplayFrameReady = false;
			break;
		}
	}
	
	if (bSharedGameplayFrameReady)
	{
		ProcessSnakeCollisions(LogicFrame, SortedSnakes);
		ProcessFoodSpawning(LogicFrame, SortedSnakes);
		ProcessFoodConsumption(SortedSnakes);
		ProcessSnakeRespawns(LogicFrame, SortedSnakes);
	}
	LastExecutedLogicFrame = LogicFrame;
}

void AFspLiteGameState::BroadcastRecentFrames()
{
	FFspFrameBatch Batch;
	Batch.LatestServerFrame = AuthoritativeServerFrame;
	const int32 FirstHistoryIndex = FMath::Max( //最近8帧的起始序号
		0,
		ServerFrameHistory.Num() - FspLiteSimulation::FrameBroadcastRedundancy);
	
	for (int32 Index = FirstHistoryIndex; Index < ServerFrameHistory.Num(); ++Index)
	{
		Batch.Frames.Add(ServerFrameHistory[Index]);
	}

	for (TActorIterator<AFspPlayerController> It(GetWorld()); It; ++It)
	{
		It->SendFrameBatch(Batch);
	}
}

void AFspLiteGameState::RequestMissingFrameHistory(const float DeltaSeconds)
{
	MissingFrameSeconds += DeltaSeconds;
	if (MissingFrameSeconds < 1.0)
	{
		return;
	}
	MissingFrameSeconds = 0.0;

	for (TActorIterator<AFspPlayerController> It(GetWorld()); It; ++It)
	{
		if (It->IsLocalController())
		{
			It->RequestFrameHistory(ClientFrameBuffer.GetNextServerFrame());
			break;
		}
	}
}

void AFspLiteGameState::GetSortedSnakes(TArray<ASnakePawn*>& OutSnakes) const
{
	OutSnakes.Reset();
	for (TActorIterator<ASnakePawn> It(GetWorld()); It; ++It)
	{
		OutSnakes.Add(*It);
	}
	OutSnakes.Sort([](const ASnakePawn& Left, const ASnakePawn& Right)
	{
		const APlayerState* LeftPlayerState = Left.GetPlayerState();
		const APlayerState* RightPlayerState = Right.GetPlayerState();
		const int32 LeftId = LeftPlayerState ? LeftPlayerState->GetPlayerId() : Left.GetUniqueID();
		const int32 RightId = RightPlayerState ? RightPlayerState->GetPlayerId() : Right.GetUniqueID();
		return LeftId < RightId;
	});
}

void AFspLiteGameState::InitializeRespawnStarts()
{
	if (bRespawnStartsInitialized || !GetWorld())
	{
		return;
	}

	RespawnStarts.Reset();
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		const APlayerStart* PlayerStart = *It;
		const FVector StartLocation = PlayerStart->GetActorLocation();
		auto& [StableName, Location, Yaw, Height] = RespawnStarts.AddDefaulted_GetRef();
		StableName = PlayerStart->GetFName();
		Location = FSimpleSnakeMovement::QuantizeLocation(StartLocation);
		Yaw = FSimpleSnakeMovement::QuantizeYaw(PlayerStart->GetActorRotation().Yaw);
		Height = StartLocation.Z;
	}
	RespawnStarts.Sort([](const FFspRespawnStart& Left, const FFspRespawnStart& Right)
	{
		return Left.StableName.LexicalLess(Right.StableName);
	});
	bRespawnStartsInitialized = true;
}
void AFspLiteGameState::InitializeWorldBounds()
{
	if (bWorldBoundsInitialized || !GetWorld())
	{
		return;
	}

	WorldBounds.Reset();
	for (TActorIterator<AFspWorldBounds> It(GetWorld()); It; ++It)
	{
		WorldBounds.Add(It->BuildQuantizedBounds());
	}
	WorldBounds.Sort([](const FQuantizedSnakeWorldBounds& Left, const FQuantizedSnakeWorldBounds& Right)
	{
		return Left.StableName.LexicalLess(Right.StableName);
	});
	bWorldBoundsInitialized = true;
}

void AFspLiteGameState::ProcessSnakeCollisions(
	const int64 LogicFrame,
	const TArray<ASnakePawn*>& SortedSnakes)
{
	InitializeWorldBounds();
	const int64 HeadRadius = FMath::RoundToInt64(
		HeadCollisionRadius * FspLiteSimulation::PositionUnitsPerCentimeter);
	const int64 BodyRadius = FMath::RoundToInt64(
		BodyCollisionRadius * FspLiteSimulation::PositionUnitsPerCentimeter);
	TArray<TArray<FIntPoint>> BodyLocations;
	BodyLocations.SetNum(SortedSnakes.Num());
	TArray<FName> DeathReasons;
	DeathReasons.Init(NAME_None, SortedSnakes.Num());

	///获取每个玩家的每节身体量化位置
	for (int32 Index = 0; Index < SortedSnakes.Num(); ++Index)
	{
		if (SortedSnakes[Index] && SortedSnakes[Index]->IsAlive())
		{
			SortedSnakes[Index]->GetBodySimulationLocations(BodyLocations[Index]);
		}
	}

	/// 记录每个玩家死亡原因
	auto RecordDeath = [&DeathReasons](const int32 Index, const FName Reason)
	{
		if (DeathReasons.IsValidIndex(Index) && DeathReasons[Index].IsNone())
		{
			DeathReasons[Index] = Reason;
		}
	};

	static const FName SelfBodyReason(TEXT("SelfBody"));
	static const FName OtherHeadReason(TEXT("OtherHead"));
	static const FName OtherBodyReason(TEXT("OtherBody"));
	static const FName WorldBoundsReason(TEXT("WorldBounds"));
	// 先处理碰到世界边界的死亡
	if (!WorldBounds.IsEmpty())
	{
		for (int32 Index = 0; Index < SortedSnakes.Num(); ++Index)
		{
			const ASnakePawn* Snake = SortedSnakes[Index];
			if (!Snake || !Snake->IsAlive())
			{
				continue;
			}

			bool bInsideAnyBounds = false;
			for (const FQuantizedSnakeWorldBounds& Bounds : WorldBounds)
			{
				if (FSimpleSnakeWorldBoundsRules::ContainsHead(
					Snake->GetSimulationLocation(), HeadRadius, Bounds))
				{
					bInsideAnyBounds = true;
					break;
				}
			}
			if (!bInsideAnyBounds)
			{
				RecordDeath(Index, WorldBoundsReason);
			}
		}
	}

	/// 判断是否碰到自身身体
	for (int32 Index = 0; Index < SortedSnakes.Num(); ++Index)
	{
		const ASnakePawn* Snake = SortedSnakes[Index];
		if (Snake && Snake->IsAlive()
			&& FSimpleSnakeCollisionRules::HasSelfBodyCollision(
				Snake->GetSimulationLocation(),
				BodyLocations[Index],
				SelfCollisionIgnoreBodySegments,
				HeadRadius,
				BodyRadius,
				SelfCollisionRadiusScale))
		{
			RecordDeath(Index, SelfBodyReason);
		}
	}

	/// 判断是否碰到其他蛇的头部
	for (int32 FirstIndex = 0; FirstIndex < SortedSnakes.Num(); ++FirstIndex)
	{
		const ASnakePawn* FirstSnake = SortedSnakes[FirstIndex];
		if (!FirstSnake || !FirstSnake->IsAlive())
		{
			continue;
		}
		for (int32 SecondIndex = FirstIndex + 1; SecondIndex < SortedSnakes.Num(); ++SecondIndex)
		{
			const ASnakePawn* SecondSnake = SortedSnakes[SecondIndex];
			if (SecondSnake && SecondSnake->IsAlive()
				&& FSimpleSnakeCollisionRules::DoCirclesOverlap(
					FirstSnake->GetSimulationLocation(),
					HeadRadius,
					SecondSnake->GetSimulationLocation(),
					HeadRadius))
			{
				RecordDeath(FirstIndex, OtherHeadReason);
				RecordDeath(SecondIndex, OtherHeadReason);
			}
		}
	}

	/// 判断是否碰到其他蛇的身体
	for (int32 SnakeIndex = 0; SnakeIndex < SortedSnakes.Num(); ++SnakeIndex)
	{
		const ASnakePawn* Snake = SortedSnakes[SnakeIndex];
		if (!Snake || !Snake->IsAlive())
		{
			continue;
		}
		for (int32 OtherIndex = 0; OtherIndex < SortedSnakes.Num(); ++OtherIndex)
		{
			if (SnakeIndex == OtherIndex || !SortedSnakes[OtherIndex] || !SortedSnakes[OtherIndex]->IsAlive())
			{
				continue;
			}
			for (const FIntPoint OtherBodyLocation : BodyLocations[OtherIndex])
			{
				if (FSimpleSnakeCollisionRules::DoCirclesOverlap(
					Snake->GetSimulationLocation(),
					HeadRadius,
					OtherBodyLocation,
					BodyRadius))
				{
					RecordDeath(SnakeIndex, OtherBodyReason);
					break;
				}
			}
		}
	}

	const int64 RespawnDelayFrames = FMath::Max<int64>(
		0,
		FMath::RoundToInt64(RespawnDelaySeconds * FspLiteSimulation::LogicFrameRate));
	for (int32 Index = 0; Index < SortedSnakes.Num(); ++Index)
	{
		ASnakePawn* Snake = SortedSnakes[Index];
		if (!Snake || DeathReasons[Index].IsNone())
		{
			continue;
		}
		Snake->Kill(LogicFrame, LogicFrame + RespawnDelayFrames);
		if (HasAuthority())
		{
			UE_LOG(LogFspLite, Display, TEXT("Snake %s died reason=%s logicFrame=%lld"),
				*Snake->GetName(), *DeathReasons[Index].ToString(), LogicFrame);
		}
	}
}

void AFspLiteGameState::ProcessSnakeRespawns(
	const int64 LogicFrame,
	const TArray<ASnakePawn*>& SortedSnakes)
{
	InitializeRespawnStarts();
	for (ASnakePawn* Snake : SortedSnakes)
	{
		if (!Snake || Snake->IsAlive())
		{
			continue;
		}
		/// 确认重生帧
		const int64 RespawnLogicFrame = Snake->GetRespawnLogicFrame();
		if (RespawnLogicFrame != INDEX_NONE && LogicFrame < RespawnLogicFrame)
		{
			continue;
		}

		/// 确认重生点和重生时状态
		FIntPoint RespawnLocation = Snake->GetSimulationLocation();
		int32 RespawnYaw = Snake->GetSimulationYaw();
		float RespawnHeight = Snake->GetSimulationHeight();
		const int32 RespawnStartIndex = FSimpleSnakeCollisionRules::SelectRespawnIndex(
			static_cast<uint32>(RespawnRandomSeed),
			RespawnSequence,
			RespawnStarts.Num());
		++RespawnSequence;
		
		if (RespawnStarts.IsValidIndex(RespawnStartIndex))
		{
			const FFspRespawnStart& Start = RespawnStarts[RespawnStartIndex];
			RespawnLocation = Start.Location;
			RespawnYaw = Start.Yaw;
			RespawnHeight = Start.Height;
		}
		else if (!bLoggedMissingRespawnStarts)
		{
			bLoggedMissingRespawnStarts = true;
			if (HasAuthority())
			{
				UE_LOG(LogFspLite, Error, TEXT("No PlayerStart found; respawning at the death location."));
			}
		}

		Snake->RespawnAt(LogicFrame, RespawnLocation, RespawnYaw, RespawnHeight);
		if (HasAuthority())
		{
			UE_LOG(LogFspLite, Warning, TEXT("Snake %s respawned logicFrame=%lld startIndex=%d"),
				*Snake->GetName(), LogicFrame, RespawnStartIndex);
		}
	}
}

void AFspLiteGameState::InitializeFoodRuntime()
{
	if (bFoodRuntimeInitialized || !FoodActorClass || !GetWorld())
	{
		return;
	}

	FoodRuntimeStates.Reset();
	/// 筛选出 food 实例后构建 FFspFoodRuntimeState
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* FoodActor = *It;
		if (!FoodActor->IsA(FoodActorClass))
		{
			continue;
		}
		FFspFoodRuntimeState& Food = FoodRuntimeStates.AddDefaulted_GetRef();
		Food.Actor = FoodActor;
		Food.StableName = FoodActor->GetFName();
		Food.QuantizedLocation = FSimpleSnakeMovement::QuantizeLocation(FoodActor->GetActorLocation());
		Food.bConsumed = ConsumedFoodNames.Contains(Food.StableName);

		FoodActor->SetActorTickEnabled(false);
		FoodActor->SetActorEnableCollision(false);
		FoodActor->SetActorHiddenInGame(Food.bConsumed);
	}

	/// 按 StableName 排序，保证生成的食物顺序稳定
	FoodRuntimeStates.Sort([](const FFspFoodRuntimeState& Left, const FFspFoodRuntimeState& Right)
	{
		return Left.StableName.LexicalLess(Right.StableName);
	});
	bFoodRuntimeInitialized = true;
}

void AFspLiteGameState::InitializeFoodSpawnRegions()
{
	if (bFoodSpawnRegionsInitialized || !GetWorld())
	{
		return;
	}

	FoodSpawnRegions.Reset();
	for (TActorIterator<AFspFoodSpawnArea> It(GetWorld()); It; ++It)
	{
		FoodSpawnRegions.Add(It->BuildQuantizedRegion());
	}
	FoodSpawnRegions.Sort([](
		const FQuantizedFoodSpawnRegion& Left,
		const FQuantizedFoodSpawnRegion& Right)
	{
		return Left.Priority != Right.Priority
			? Left.Priority < Right.Priority
			: Left.StableName.LexicalLess(Right.StableName);
	});

	if (FoodSpawnRegions.IsEmpty())
	{
		FQuantizedFoodSpawnRegion& Region = FoodSpawnRegions.AddDefaulted_GetRef();
		Region.Center = FSimpleSnakeMovement::QuantizeLocation(DefaultFoodSpawnCenter);
		Region.HalfExtentX = FMath::RoundToInt(
			DefaultFoodSpawnHalfExtent.X * FspLiteSimulation::PositionUnitsPerCentimeter);
		Region.HalfExtentY = FMath::RoundToInt(
			DefaultFoodSpawnHalfExtent.Y * FspLiteSimulation::PositionUnitsPerCentimeter);
		Region.HeightUnits = FMath::RoundToInt(
			DefaultFoodSpawnCenter.Z * FspLiteSimulation::PositionUnitsPerCentimeter);
		Region.StableName = TEXT("DefaultFoodSpawnRegion");
	}
	bFoodSpawnRegionsInitialized = true;
}

void AFspLiteGameState::ProcessFoodSpawning(
	const int64 LogicFrame,
	const TArray<ASnakePawn*>& SortedSnakes)
{
	InitializeFoodSpawnRegions();
	const int64 IntervalFrames = FSimpleSnakeFoodRules::GetSpawnIntervalFrames(
		FoodSpawnIntervalSeconds,
		FspLiteSimulation::LogicFrameRate);
	if (NextFoodSpawnLogicFrame <= 0)
	{
		NextFoodSpawnLogicFrame = LogicFrame + IntervalFrames;
		return;
	}

	while (LogicFrame >= NextFoodSpawnLogicFrame)
	{
		TrySpawnGeneratedFood(SortedSnakes);
		++FoodSpawnSequence;
		NextFoodSpawnLogicFrame += IntervalFrames;
	}
}

bool AFspLiteGameState::TrySpawnGeneratedFood(const TArray<ASnakePawn*>& SortedSnakes)
{
	int32 GeneratedFoodCount = 0;
	int32 FreeSlot = INDEX_NONE;
	TArray<FIntPoint> ActiveFoodLocations;
	for (const FFspFoodRuntimeState& Food : FoodRuntimeStates)
	{
		// 复用 自动生成且已被吃掉的 食物槽位
		if (Food.bGenerated)
		{
			++GeneratedFoodCount;
			if (Food.bConsumed && FreeSlot == INDEX_NONE)
			{
				FreeSlot = Food.GeneratedSlot;
			}
		}

		// 收集未被吃掉的食物位置，避免生成在已有食物上
		if (!Food.bConsumed && Food.Actor.IsValid())
		{
			ActiveFoodLocations.Add(Food.QuantizedLocation);
		}
	}

	/// 如果没有空闲槽位，且已生成的食物数量达到上限，则不再生成新食物
	if (FreeSlot == INDEX_NONE)
	{
		if (GeneratedFoodCount >= MaximumGeneratedFoodCount)
		{
			return false;
		}
		FreeSlot = GeneratedFoodCount;
	}

	/// 收集所有蛇的量化位置，避免新食物生成在蛇身上
	TArray<FIntPoint> SnakeLocations;
	SnakeLocations.Reserve(SortedSnakes.Num());
	for (const ASnakePawn* Snake : SortedSnakes)
	{
		if (Snake && Snake->IsAlive())
		{
			SnakeLocations.Add(Snake->GetSimulationLocation());
		}
	}


	const int64 MinimumFoodDistance = FMath::RoundToInt64(
		MinimumGeneratedFoodSpacing * FspLiteSimulation::PositionUnitsPerCentimeter);
	const int64 MinimumSnakeDistance = FMath::RoundToInt64(
		MinimumSnakeSpawnDistance * FspLiteSimulation::PositionUnitsPerCentimeter);

	/// N次随机采样
	for (int32 Attempt = 0; Attempt < FoodSpawnCandidateAttempts; ++Attempt)
	{
		FIntPoint Candidate;
		int32 RegionIndex = INDEX_NONE;

		/// 确定性随机：种子 + 序号 + 尝试次数 → 位置
		if (!FSimpleSnakeFoodRules::SampleSpawnLocation(
			static_cast<uint32>(FoodSpawnRandomSeed),
			FoodSpawnSequence,
			Attempt,
			FoodSpawnRegions,
			Candidate,
			RegionIndex))
		{
			return false;
		}
		if (!FSimpleSnakeFoodRules::IsLocationClear(
			Candidate,
			ActiveFoodLocations,
			MinimumFoodDistance)
			|| !FSimpleSnakeFoodRules::IsLocationClear(
				Candidate,
				SnakeLocations,
				MinimumSnakeDistance))
		{
			continue;
		}

		FFspFoodRuntimeState* Food = FindOrCreateGeneratedFoodSlot(
			FreeSlot,
			Candidate,
			FoodSpawnRegions[RegionIndex].HeightUnits);
		if (!Food)
		{
			return false;
		}
		ActivateGeneratedFood(
			*Food,
			Candidate,
			FoodSpawnRegions[RegionIndex].HeightUnits);
		RebuildGeneratedFoodSnapshot();
		UE_LOG(
			LogFspLite,
			Display,
			TEXT("Food spawned sequence=%d slot=%d location=(%.2f, %.2f) authority=%d"),
			FoodSpawnSequence,
			FreeSlot,
			static_cast<double>(Candidate.X) / FspLiteSimulation::PositionUnitsPerCentimeter,
			static_cast<double>(Candidate.Y) / FspLiteSimulation::PositionUnitsPerCentimeter,
			HasAuthority() ? 1 : 0);
		return true;
	}
	return false;
}

FFspFoodRuntimeState* AFspLiteGameState::FindOrCreateGeneratedFoodSlot(
	const int32 Slot,
	const FIntPoint Location,
	const int32 HeightUnits)
{
	for (FFspFoodRuntimeState& Food : FoodRuntimeStates)
	{
		if (Food.bGenerated && Food.GeneratedSlot == Slot)
		{
			return &Food;
		}
	}
	if (!FoodActorClass || !GetWorld())
	{
		return nullptr;
	}

	const FVector SpawnLocation(
		static_cast<double>(Location.X) / FspLiteSimulation::PositionUnitsPerCentimeter,
		static_cast<double>(Location.Y) / FspLiteSimulation::PositionUnitsPerCentimeter,
		static_cast<double>(HeightUnits) / FspLiteSimulation::PositionUnitsPerCentimeter);
	const FTransform SpawnTransform(FRotator::ZeroRotator, SpawnLocation);
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = this;
	SpawnParameters.Name = FName(*FString::Printf(TEXT("GeneratedFood_%d"), Slot));
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParameters.bDeferConstruction = true;
	AActor* FoodActor = GetWorld()->SpawnActor<AActor>(FoodActorClass, SpawnTransform, SpawnParameters);
	if (!FoodActor)
	{
		return nullptr;
	}
	FoodActor->SetReplicates(false);
	FoodActor->SetActorEnableCollision(false);
	FoodActor->SetActorTickEnabled(false);
	UGameplayStatics::FinishSpawningActor(FoodActor, SpawnTransform);
	FoodActor->SetActorEnableCollision(false);
	FoodActor->SetActorTickEnabled(false);

	FFspFoodRuntimeState& Food = FoodRuntimeStates.AddDefaulted_GetRef();
	Food.Actor = FoodActor;
	Food.StableName = SpawnParameters.Name;
	Food.GeneratedSlot = Slot;
	Food.bGenerated = true;
	Food.bConsumed = true;
	return &Food;
}

void AFspLiteGameState::ActivateGeneratedFood(
	FFspFoodRuntimeState& Food,
	const FIntPoint Location,
	const int32 HeightUnits)
{
	Food.QuantizedLocation = Location;
	Food.bConsumed = false;
	if (AActor* FoodActor = Food.Actor.Get())
	{
		const FVector WorldLocation(
			static_cast<double>(Location.X) / FspLiteSimulation::PositionUnitsPerCentimeter,
			static_cast<double>(Location.Y) / FspLiteSimulation::PositionUnitsPerCentimeter,
			static_cast<double>(HeightUnits) / FspLiteSimulation::PositionUnitsPerCentimeter);
		FoodActor->SetActorLocation(WorldLocation, false, nullptr, ETeleportType::TeleportPhysics);
		FoodActor->SetActorEnableCollision(false);
		FoodActor->SetActorHiddenInGame(false);
	}
}

void AFspLiteGameState::RebuildGeneratedFoodSnapshot()
{
	GeneratedFoodSnapshot.Reset();
	for (const FFspFoodRuntimeState& Food : FoodRuntimeStates)
	{
		if (!Food.bGenerated || Food.bConsumed || !Food.Actor.IsValid())
		{
			continue;
		}
		FFspGeneratedFoodSnapshot& Snapshot = GeneratedFoodSnapshot.AddDefaulted_GetRef();
		Snapshot.Slot = Food.GeneratedSlot;
		Snapshot.Location = Food.QuantizedLocation;
		Snapshot.HeightUnits = FMath::RoundToInt(
			Food.Actor->GetActorLocation().Z * FspLiteSimulation::PositionUnitsPerCentimeter);
	}
	GeneratedFoodSnapshot.Sort([](
		const FFspGeneratedFoodSnapshot& Left,
		const FFspGeneratedFoodSnapshot& Right)
	{
		return Left.Slot < Right.Slot;
	});
}

void AFspLiteGameState::ApplyGeneratedFoodSnapshot()
{
	if (!bFoodRuntimeInitialized)
	{
		return;
	}
	for (FFspFoodRuntimeState& Food : FoodRuntimeStates)
	{
		if (Food.bGenerated)
		{
			Food.bConsumed = true;
			if (AActor* FoodActor = Food.Actor.Get())
			{
				FoodActor->SetActorHiddenInGame(true);
			}
		}
	}
	for (const FFspGeneratedFoodSnapshot& Snapshot : GeneratedFoodSnapshot)
	{
		if (FFspFoodRuntimeState* Food = FindOrCreateGeneratedFoodSlot(
			Snapshot.Slot,
			Snapshot.Location,
			Snapshot.HeightUnits))
		{
			ActivateGeneratedFood(
				*Food,
				Snapshot.Location,
				Snapshot.HeightUnits);
		}
	}
}

void AFspLiteGameState::ProcessFoodConsumption(const TArray<ASnakePawn*>& SortedSnakes)
{
	InitializeFoodRuntime();
	if (SortedSnakes.IsEmpty())
	{
		return;
	}

	TArray<ASnakePawn*> LiveSnakes;
	TArray<FIntPoint> HeadLocations;
	LiveSnakes.Reserve(SortedSnakes.Num());
	HeadLocations.Reserve(SortedSnakes.Num());
	for (ASnakePawn* Snake : SortedSnakes)
	{
		if (Snake && Snake->IsAlive())
		{
			LiveSnakes.Add(Snake);
			HeadLocations.Add(Snake->GetSimulationLocation());
		}
	}
	if (LiveSnakes.IsEmpty())
	{
		return;
	}
	const int64 QuantizedRadius = FMath::RoundToInt64(
		FoodConsumeRadius * FspLiteSimulation::PositionUnitsPerCentimeter);

	for (FFspFoodRuntimeState& Food : FoodRuntimeStates)
	{
		if (Food.bConsumed || !Food.Actor.IsValid())
		{
			continue;
		}
		const int32 ConsumerIndex = FSimpleSnakeFoodRules::FindFirstConsumer(
			HeadLocations,
			Food.QuantizedLocation,
			QuantizedRadius);
		if (ConsumerIndex != INDEX_NONE)
		{
			LiveSnakes[ConsumerIndex]->AddBodySegments(BodySegmentsPerFood);
			ConsumeFood(Food);
		}
	}
}

void AFspLiteGameState::ConsumeFood(FFspFoodRuntimeState& Food)
{
	Food.bConsumed = true;
	if (!Food.bGenerated)
	{
		ConsumedFoodNames.AddUnique(Food.StableName);
	}
	if (AActor* FoodActor = Food.Actor.Get())
	{
		FoodActor->SetActorEnableCollision(false);
		FoodActor->SetActorHiddenInGame(true);
	}
	if (Food.bGenerated)
	{
		RebuildGeneratedFoodSnapshot();
	}
}

void AFspLiteGameState::OnRep_GeneratedFoodSnapshot()
{
	if (HasActorBegunPlay())
	{
		ApplyGeneratedFoodSnapshot();
	}
}

void AFspLiteGameState::OnRep_ConsumedFoodNames()
{
	if (!HasActorBegunPlay())
	{
		return;
	}
	InitializeFoodRuntime();
	for (FFspFoodRuntimeState& Food : FoodRuntimeStates)
	{
		if (Food.bGenerated)
		{
			continue;
		}
		Food.bConsumed = ConsumedFoodNames.Contains(Food.StableName);
		if (AActor* FoodActor = Food.Actor.Get())
		{
			FoodActor->SetActorHiddenInGame(Food.bConsumed);
		}
	}
}
