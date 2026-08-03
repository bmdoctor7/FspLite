#include "Game/FspLiteGameState.h"

#include "Character/SnakePawn.h"
#include "Core/FspLiteLog.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "Gameplay/SimpleSnakeGameplay.h"
#include "Movement/SimpleSnakeMovement.h"
#include "Net/UnrealNetwork.h"
#include "Player/FspPlayerController.h"
#include "UObject/ConstructorHelpers.h"

AFspLiteGameState::AFspLiteGameState()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics; //物理模拟之前 Tick，保证本帧的位置更新能被物理/碰撞看到
	bReplicates = true;
	SetNetUpdateFrequency(10.0f);
	static ConstructorHelpers::FClassFinder<AActor> FoodClassFinder(
		TEXT("/Game/Character/BP_Food"));
	FoodActorClass = FoodClassFinder.Class;
}

void AFspLiteGameState::BeginPlay()
{
	Super::BeginPlay();
	InitializeFoodRuntime();
}

void AFspLiteGameState::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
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
	DOREPLIFETIME_CONDITION(AFspLiteGameState, ConsumedFoodNames, COND_InitialOnly);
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
	//客户端中每个player根据对应帧输入模拟
	for (const FFspPlayerFrameInput& Input : Inputs)
	{
		if (Input.Snake)
		{
			Input.Snake->ApplySimulationFrame(LogicFrame, Input.QuantizedTurnInput);
		}
	}
	TArray<ASnakePawn*> SortedSnakes;
	GetSortedSnakes(SortedSnakes);
	ProcessFoodConsumption(SortedSnakes);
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

void AFspLiteGameState::InitializeFoodRuntime()
{
	if (bFoodRuntimeInitialized || !FoodActorClass || !GetWorld())
	{
		return;
	}

	FoodRuntimeStates.Reset();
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
	FoodRuntimeStates.Sort([](const FFspFoodRuntimeState& Left, const FFspFoodRuntimeState& Right)
	{
		return Left.StableName.LexicalLess(Right.StableName);
	});
	bFoodRuntimeInitialized = true;
}

void AFspLiteGameState::ProcessFoodConsumption(const TArray<ASnakePawn*>& SortedSnakes)
{
	InitializeFoodRuntime();
	if (SortedSnakes.IsEmpty())
	{
		return;
	}

	TArray<FIntPoint> HeadLocations;
	HeadLocations.Reserve(SortedSnakes.Num());
	for (const ASnakePawn* Snake : SortedSnakes)
	{
		HeadLocations.Add(Snake->GetSimulationLocation());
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
			SortedSnakes[ConsumerIndex]->AddBodySegments(BodySegmentsPerFood);
			ConsumeFood(Food);
		}
	}
}

void AFspLiteGameState::ConsumeFood(FFspFoodRuntimeState& Food)
{
	Food.bConsumed = true;
	ConsumedFoodNames.AddUnique(Food.StableName);
	if (AActor* FoodActor = Food.Actor.Get())
	{
		FoodActor->SetActorEnableCollision(false);
		FoodActor->SetActorHiddenInGame(true);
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
		Food.bConsumed = ConsumedFoodNames.Contains(Food.StableName);
		if (AActor* FoodActor = Food.Actor.Get())
		{
			FoodActor->SetActorHiddenInGame(Food.bConsumed);
		}
	}
}
