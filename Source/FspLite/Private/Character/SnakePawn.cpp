#include "Character/SnakePawn.h"

#include "Camera/CameraComponent.h"
#include "Core/FspLiteLog.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Game/FspLiteGameState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Player/FspPlayerController.h"
#include "UObject/ConstructorHelpers.h"

ASnakePawn::ASnakePawn()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	AActor::SetReplicateMovement(false);
	SetNetUpdateFrequency(5.0f);

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	HeadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadMesh"));
	HeadMesh->SetupAttachment(SceneRoot);
	HeadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeadMesh->SetRelativeScale3D(FVector(0.8f, 0.6f, 0.4f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(
		TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		HeadMesh->SetStaticMesh(SphereMesh.Object);
	}

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(SceneRoot);
	CameraBoom->TargetArmLength = 1400.0f;
	CameraBoom->SetRelativeRotation(FRotator(-65.0f, 0.0f, 0.0f));
	CameraBoom->bDoCollisionTest = false;
	CameraBoom->bUsePawnControlRotation = false;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 10.0f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;

	static ConstructorHelpers::FObjectFinder<UInputMappingContext> MappingContextFinder(
		TEXT("/Game/Character/Input/IMC_Snake.IMC_Snake"));
	static ConstructorHelpers::FObjectFinder<UInputAction> MoveActionFinder(
		TEXT("/Game/Character/Input/IA_Move.IA_Move"));
	static ConstructorHelpers::FObjectFinder<UInputAction> LookActionFinder(
		TEXT("/Game/Character/Input/IA_Look.IA_Look"));
	static ConstructorHelpers::FObjectFinder<UInputAction> BoostActionFinder(
		TEXT("/Game/Character/Input/IA_Boost.IA_Boost"));
	static ConstructorHelpers::FClassFinder<AActor> BodySegmentClassFinder(
		TEXT("/Game/Character/BP_SnakeBody"));
	checkf(MappingContextFinder.Succeeded(), TEXT("IMC_Snake is required by ASnakePawn."));
	checkf(MoveActionFinder.Succeeded(), TEXT("IA_Move is required by ASnakePawn."));
	checkf(LookActionFinder.Succeeded(), TEXT("IA_Look is required by ASnakePawn."));
	checkf(BoostActionFinder.Succeeded(), TEXT("IA_Boost is required by ASnakePawn."));
	DefaultMappingContext = MappingContextFinder.Object;
	MoveAction = MoveActionFinder.Object;
	LookAction = LookActionFinder.Object;
	BoostAction = BoostActionFinder.Object;
	BodySegmentClass = BodySegmentClassFinder.Class;
}
void ASnakePawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ASnakePawn, SimulationState, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ASnakePawn, BodySegmentCount, COND_InitialOnly);
}
void ASnakePawn::BeginPlay()
{
	Super::BeginPlay();

	/// 初始化量化状态 + 首次表现层对齐
	PresentationHeight = GetActorLocation().Z;
	if (HasAuthority())
	{
		BodySegmentCount = InitialBodySegmentCount;
		SimulationState.Location = FSimpleSnakeMovement::QuantizeLocation(GetActorLocation());
		SimulationState.PreviousLocation = SimulationState.Location;
		SimulationState.Yaw = FSimpleSnakeMovement::QuantizeYaw(GetActorRotation().Yaw);
		SimulationState.PreviousYaw = SimulationState.Yaw;
		if (const AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>())
		{
			SimulationState.Frame = FrameGameState->GetAuthoritativeFrame(); //和 GameState 的帧号对齐
		}
	}
	UpdatePresentationTarget(true);
	InitializeBody();
	UpdateAlivePresentationState();
}

void ASnakePawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (AActor* BodySegment : BodySegmentActors)
	{
		if (IsValid(BodySegment))
		{
			BodySegment->Destroy();
		}
	}
	BodySegmentActors.Reset();
	Super::EndPlay(EndPlayReason);
}

void ASnakePawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EnhancedInput)
	{
		UE_LOG(LogFspLite, Error, TEXT("SnakePawn requires an EnhancedInputComponent."));
		return;
	}

	EnhancedInput->BindAction(MoveAction,ETriggerEvent::Triggered,this,&ThisClass::HandleTurnInput);
	EnhancedInput->BindAction(MoveAction,ETriggerEvent::Completed,this,&ThisClass::HandleTurnInputCompleted);
	EnhancedInput->BindAction(LookAction,ETriggerEvent::Triggered,this,&ThisClass::HandleLookInput);
	EnhancedInput->BindAction(BoostAction,ETriggerEvent::Started,this,&ThisClass::HandleBoostInput);
	ApplyInputMappingContext();
}
void ASnakePawn::ApplyInputMappingContext()
{
	const APlayerController* PlayerController = Cast<APlayerController>(GetController());
	const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!InputSubsystem || !DefaultMappingContext)
	{
		return;
	}

	InputSubsystem->RemoveMappingContext(DefaultMappingContext);
	InputSubsystem->AddMappingContext(DefaultMappingContext, 0);
}
void ASnakePawn::HandleTurnInput(const FInputActionValue& Value)
{
	const float TurnInput = FMath::Clamp(Value.Get<float>(), -1.0f, 1.0f);
	SubmitTurnInput(static_cast<int16>(FMath::RoundToInt(TurnInput * MAX_int16)));
}
void ASnakePawn::HandleTurnInputCompleted(const FInputActionValue& Value)
{
	SubmitTurnInput(0);
}
void ASnakePawn::HandleLookInput(const FInputActionValue& Value)
{
	const FVector2D LookInput = Value.Get<FVector2D>();
	FRotator CameraRotation = CameraBoom->GetRelativeRotation();
	CameraRotation.Yaw += LookInput.X * CameraLookSensitivity;
	CameraRotation.Pitch = FMath::Clamp(
		CameraRotation.Pitch + LookInput.Y * CameraLookSensitivity,
		MinimumCameraPitch,
		MaximumCameraPitch);
	CameraRotation.Roll = 0.0f;
	CameraBoom->SetRelativeRotation(CameraRotation);
}

void ASnakePawn::HandleBoostInput(const FInputActionValue& Value)
{
	if (AFspPlayerController* FrameController = Cast<AFspPlayerController>(GetController()))
	{
		FrameController->RequestBoost();
	}
}

void ASnakePawn::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);

	///插值完成则跳过
	if (PresentationAlpha >= 1.0f)
	{
		return;
	}

	///推进插值进度
	PresentationAlpha = FMath::Min(
		1.0f,
		PresentationAlpha + DeltaTime * (HasAuthority()
			? FspLiteSimulation::ServerFrameRate
			: FspLiteSimulation::LogicFrameRate));
	
	///头部位置和朝向插值，平滑渲染
	const FVector Location = FMath::Lerp(
		PresentationStartLocation,
		PresentationTargetLocation,
		PresentationAlpha);
	const float YawDelta = FMath::FindDeltaAngleDegrees(
		PresentationStartYaw,
		PresentationTargetYaw);
	const float Yaw = PresentationStartYaw + YawDelta * PresentationAlpha;
	SetActorLocationAndRotation(Location, FRotator(0.0f, Yaw, 0.0f));

	/// 每节身体插值渲染
	for (int32 Index = 0; Index < BodySegmentActors.Num(); ++Index)
	{
		AActor* BodySegment = BodySegmentActors[Index];
		if (!IsValid(BodySegment) || !BodyPresentationTargetLocations.IsValidIndex(Index))
		{
			continue;
		}
		const FVector BodyLocation = FMath::Lerp(
			BodyPresentationStartLocations[Index],
			BodyPresentationTargetLocations[Index],
			PresentationAlpha);
		const float BodyYawDelta = FMath::FindDeltaAngleDegrees(
			BodyPresentationStartYaws[Index],
			BodyPresentationTargetYaws[Index]);
		BodySegment->SetActorLocationAndRotation(
			BodyLocation,
			FRotator(0.0f, BodyPresentationStartYaws[Index] + BodyYawDelta * PresentationAlpha, 0.0f));
	}
}

void ASnakePawn::PawnClientRestart()
{
	Super::PawnClientRestart();
	ApplyInputMappingContext();
}



void ASnakePawn::ApplySimulationFrame(
	const int64 Frame,
	const int16 QuantizedTurnInput,
	const bool bBoostRequested)
{
	///执行过的帧丢弃
	if (Frame <= SimulationState.Frame)
	{
		return;
	}
	///发生跳帧 log警告
	if (Frame != SimulationState.Frame + 1)
	{
		UE_LOG(
			LogFspLite,
			Warning,
			TEXT("Snake %s cannot execute frame %lld after frame %lld."),
			*GetName(),
			Frame,
			SimulationState.Frame);
		return;
	}

	///改变当前帧状态和历史帧状态
	const int32 BoostSpeedMultiplierPercent = FMath::Max(
		100,
		FMath::RoundToInt(BoostSpeedMultiplier * 100.0f));
	const int32 BoostDurationLogicFrames = FMath::Max(
		0,
		FMath::RoundToInt(BoostDurationSeconds * FspLiteSimulation::LogicFrameRate));
	const int32 BodySegmentCost = FMath::Max(0, BoostBodySegmentCost);
	const bool bCanStartBoost = bBoostRequested
		&& SimulationState.bAlive
		&& SimulationState.BoostFramesRemaining <= 0
		&& BoostDurationLogicFrames > 0
		&& BodySegmentCount >= BodySegmentCost;
	if (bCanStartBoost)
	{
		BodySegmentCount -= BodySegmentCost;
		RemoveExcessBodySegmentActors();
	}
	FSimpleSnakeMovement::Step(
		SimulationState,
		QuantizedTurnInput,
		bCanStartBoost,
		BoostSpeedMultiplierPercent,
		BoostDurationLogicFrames);
	if (SimulationState.bAlive)
	{
		BodyTrail.AddHeadSample(SimulationState.Location);
		BodyTrail.TrimHistory(GetMaximumTrailHistoryDistance());
		UpdatePresentationTarget(false);
		UpdateBodyPresentationTargets(false);
	}
}

void ASnakePawn::AddBodySegments(const int32 SegmentCount)
{
	if (!SimulationState.bAlive || SegmentCount <= 0)
	{
		return;
	}
	BodySegmentCount = FMath::Clamp(
		BodySegmentCount + SegmentCount,
		0,
		MaximumBodySegmentCount);
	EnsureBodySegmentActors();
	UpdateBodyPresentationTargets(false);
}

void ASnakePawn::GetBodySimulationLocations(TArray<FIntPoint>& OutLocations) const
{
	OutLocations.Reset();
	if (!SimulationState.bAlive)
	{
		return;
	}

	OutLocations.Reserve(BodySegmentCount);
	for (int32 Index = 0; Index < BodySegmentCount; ++Index)
	{
		const float DistanceCentimeters = HeadToFirstBodyDistance + Index * BodySegmentSpacing;
		FIntPoint Location;
		float UnusedYaw = 0.0f;
		if (BodyTrail.SampleDistanceBehindHead(
			FMath::RoundToInt64(DistanceCentimeters * FspLiteSimulation::PositionUnitsPerCentimeter),
			Location,
			UnusedYaw))
		{
			OutLocations.Add(Location);
		}
	}
}

void ASnakePawn::Kill(const int64 LogicFrame, const int64 RespawnLogicFrame)
{
	if (!SimulationState.bAlive)
	{
		return;
	}

	SimulationState.bAlive = false;
	SimulationState.RespawnLogicFrame = FMath::Max(LogicFrame, RespawnLogicFrame);
	UpdateAlivePresentationState();
}

void ASnakePawn::RespawnAt(
	const int64 LogicFrame,
	const FIntPoint Location,
	const int32 Yaw,
	const float Height)
{
	SimulationState.Frame = LogicFrame;
	SimulationState.PreviousLocation = Location;
	SimulationState.Location = Location;
	SimulationState.PreviousYaw = Yaw;
	SimulationState.Yaw = Yaw;
	SimulationState.bAlive = true;
	SimulationState.RespawnLogicFrame = INDEX_NONE;
	SimulationState.BoostFramesRemaining = 0;
	PresentationHeight = Height;

	BodySegmentCount = FMath::Clamp(InitialBodySegmentCount, 0, MaximumBodySegmentCount);
	BodyTrail.Reset(
		SimulationState.Location,
		SimulationState.Yaw,
		GetMaximumTrailHistoryDistance());
	RemoveExcessBodySegmentActors();
	EnsureBodySegmentActors();
	UpdatePresentationTarget(true);
	UpdateBodyPresentationTargets(true);
	UpdateAlivePresentationState();
}

void ASnakePawn::SubmitTurnInput(const int16 QuantizedTurnInput)
{
	if (!IsLocallyControlled())
	{
		return;
	}
	if (AFspPlayerController* FrameController = Cast<AFspPlayerController>(GetController()))
	{
		FrameController->SetLocalTurnInput(QuantizedTurnInput);
	}
}

void ASnakePawn::OnRep_SimulationState(const FSimpleSnakeSimulationState& PreviousState)
{
	if (SimulationState.Frame < PreviousState.Frame)
	{
		SimulationState = PreviousState;
		return;
	}
	UpdatePresentationTarget(false);
	if (HasActorBegunPlay())
	{
		UpdateAlivePresentationState();
	}
}

void ASnakePawn::UpdatePresentationTarget(const bool bSnap)
{
	//把量化整数位置转回厘米单位的世界坐标
	const FVector NewTarget = FSimpleSnakeMovement::DequantizeLocation(
		SimulationState.Location,
		PresentationHeight);
	//量化朝向转回浮点度数
	const float NewTargetYaw = FSimpleSnakeMovement::DequantizeYaw(SimulationState.Yaw);
	
	///瞬移到目标位置，不做插值
	if (bSnap)
	{
		PresentationStartLocation = NewTarget;
		PresentationTargetLocation = NewTarget;
		PresentationStartYaw = NewTargetYaw;
		PresentationTargetYaw = NewTargetYaw;
		PresentationAlpha = 1.0f;
		SetActorLocationAndRotation(NewTarget, FRotator(0.0f, NewTargetYaw, 0.0f));
		return;
	}

	PresentationStartLocation = GetActorLocation();
	PresentationTargetLocation = NewTarget;
	PresentationStartYaw = GetActorRotation().Yaw;
	PresentationTargetYaw = NewTargetYaw;
	PresentationAlpha = 0.0f;
}

void ASnakePawn::InitializeBody()
{
	BodySegmentCount = FMath::Clamp(
		BodySegmentCount > 0 ? BodySegmentCount : InitialBodySegmentCount,
		0,
		MaximumBodySegmentCount);
	BodyTrail.Reset(
		SimulationState.Location,
		SimulationState.Yaw,
		GetMaximumTrailHistoryDistance());
	EnsureBodySegmentActors();
	UpdateBodyPresentationTargets(true);
}

void ASnakePawn::UpdateAlivePresentationState()
{
	const bool bShouldHide = !SimulationState.bAlive;
	SetActorHiddenInGame(bShouldHide);
	for (AActor* BodySegment : BodySegmentActors)
	{
		if (IsValid(BodySegment))
		{
			BodySegment->SetActorHiddenInGame(bShouldHide);
		}
	}
}

void ASnakePawn::RemoveExcessBodySegmentActors()
{
	while (BodySegmentActors.Num() > BodySegmentCount)
	{
		AActor* BodySegment = BodySegmentActors.Pop(EAllowShrinking::No);
		if (IsValid(BodySegment))
		{
			BodySegment->Destroy();
		}
	}
	BodyPresentationStartLocations.SetNum(BodySegmentActors.Num());
	BodyPresentationTargetLocations.SetNum(BodySegmentActors.Num());
	BodyPresentationStartYaws.SetNum(BodySegmentActors.Num());
	BodyPresentationTargetYaws.SetNum(BodySegmentActors.Num());
}

void ASnakePawn::EnsureBodySegmentActors()
{
	if (!BodySegmentClass || !GetWorld())
	{
		return;
	}

	while (BodySegmentActors.Num() < BodySegmentCount)
	{
		const FTransform SpawnTransform(GetActorRotation(), GetActorLocation());
		AActor* BodySegment = GetWorld()->SpawnActorDeferred<AActor>(
			BodySegmentClass,
			SpawnTransform,
			this,
			nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!BodySegment)
		{
			break;
		}
		BodySegment->SetReplicates(false);
		BodySegment->SetActorEnableCollision(false);
		BodySegment->SetActorTickEnabled(false);
		UGameplayStatics::FinishSpawningActor(BodySegment, SpawnTransform);
		BodySegment->SetActorEnableCollision(false);
		BodySegment->SetActorTickEnabled(false);
		BodySegment->SetActorHiddenInGame(!SimulationState.bAlive);
		BodySegmentActors.Add(BodySegment);
	}

	BodyPresentationStartLocations.SetNum(BodySegmentActors.Num());
	BodyPresentationTargetLocations.SetNum(BodySegmentActors.Num());
	BodyPresentationStartYaws.SetNum(BodySegmentActors.Num());
	BodyPresentationTargetYaws.SetNum(BodySegmentActors.Num());
}

void ASnakePawn::UpdateBodyPresentationTargets(const bool bSnap)
{
	for (int32 Index = 0; Index < BodySegmentActors.Num(); ++Index)
	{
		AActor* BodySegment = BodySegmentActors[Index];
		if (!IsValid(BodySegment))
		{
			continue;
		}

		// 第 N(0-x) 节身体的采样点查询距离
		const float DistanceCentimeters = HeadToFirstBodyDistance + Index * BodySegmentSpacing;
		FIntPoint QuantizedLocation; // 每节身体的位置
		float TargetYaw = 0.0f;  // 每节身体的朝向
		if (!BodyTrail.SampleDistanceBehindHead(
			FMath::RoundToInt64(DistanceCentimeters * FspLiteSimulation::PositionUnitsPerCentimeter),
			QuantizedLocation,
			TargetYaw))
		{
			continue; // 如果无对应采样点则不生成
		}
		const FVector TargetLocation = FSimpleSnakeMovement::DequantizeLocation(
			QuantizedLocation,
			PresentationHeight);
		
		/// 记录插值起点和终点
		if (bSnap)
		{
			BodyPresentationStartLocations[Index] = TargetLocation;
			BodyPresentationStartYaws[Index] = TargetYaw;
			BodySegment->SetActorLocationAndRotation(TargetLocation, FRotator(0.0f, TargetYaw, 0.0f));
		}
		else
		{
			// 当前身体位置
			BodyPresentationStartLocations[Index] = BodySegment->GetActorLocation();
			BodyPresentationStartYaws[Index] = BodySegment->GetActorRotation().Yaw;
		}
		// 采样点身体位置
		BodyPresentationTargetLocations[Index] = TargetLocation;
		BodyPresentationTargetYaws[Index] = TargetYaw;
	}
}

int64 ASnakePawn::GetMaximumTrailHistoryDistance() const
{
	const float MaximumDistance = HeadToFirstBodyDistance
		+ FMath::Max(0, MaximumBodySegmentCount - 1) * BodySegmentSpacing
		+ BodySegmentSpacing;
	return FMath::RoundToInt64(MaximumDistance * FspLiteSimulation::PositionUnitsPerCentimeter);
}

void ASnakePawn::OnRep_BodySegmentCount()
{
	BodySegmentCount = FMath::Clamp(BodySegmentCount, 0, MaximumBodySegmentCount);
	if (HasActorBegunPlay())
	{
		EnsureBodySegmentActors();
		UpdateBodyPresentationTargets(true);
	}
}
