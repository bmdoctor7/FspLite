#pragma once

#include "CoreMinimal.h"
#include "Gameplay/SimpleSnakeGameplay.h"
#include "GameFramework/Pawn.h"
#include "Movement/SimpleSnakeMovement.h"
#include "SnakePawn.generated.h"

class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class USceneComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class AActor;
struct FInputActionValue;

UCLASS()
class FSPLITE_API ASnakePawn : public APawn
{
	GENERATED_BODY()

public:
	ASnakePawn();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	virtual void PawnClientRestart() override; ///玩家 重连 or 重新Possess 时重新应用输入映射
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	
	void ApplySimulationFrame(int64 Frame, int16 QuantizedTurnInput, bool bBoostRequested); //推进一个逻辑帧（逻辑与表现层唯一接口）
	void AddBodySegments(int32 SegmentCount);
	FIntPoint GetSimulationLocation() const { return SimulationState.Location; }
	int32 GetSimulationYaw() const { return SimulationState.Yaw; }
	int64 GetSimulationFrame() const { return SimulationState.Frame; }
	int32 GetBodySegmentCount() const { return BodySegmentCount; }
	int32 GetBoostFramesRemaining() const { return SimulationState.BoostFramesRemaining; }
	int32 GetBoostDurationLogicFrames() const
	{
		return FMath::Max(
			0,
			FMath::RoundToInt(BoostDurationSeconds * FspLiteSimulation::LogicFrameRate));
	}
	int64 GetRespawnLogicFrame() const { return SimulationState.RespawnLogicFrame; }
	float GetSimulationHeight() const { return PresentationHeight; }
	void GetBodySimulationLocations(TArray<FIntPoint>& OutLocations) const; // 返回每节身体的量化位置
	
	bool IsAlive() const { return SimulationState.bAlive; }
	void Kill(int64 LogicFrame, int64 RespawnLogicFrame); // 将玩家标记为死亡
	void RespawnAt(int64 LogicFrame, FIntPoint Location, int32 Yaw, float Height); // 在指定位置重生

protected:
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
	void ApplyInputMappingContext();
	void HandleTurnInput(const FInputActionValue& Value);
	void HandleTurnInputCompleted(const FInputActionValue& Value);
	void HandleLookInput(const FInputActionValue& Value);
	void HandleBoostInput(const FInputActionValue& Value);
	
	void SubmitTurnInput(int16 QuantizedTurnInput);
	void UpdatePresentationTarget(bool bSnap);
	void InitializeBody();
	void UpdateAlivePresentationState(); // 标记为死亡的玩家隐藏
	
	void EnsureBodySegmentActors(); //生成每一节身体的弱引用，限制身体长度
	void RemoveExcessBodySegmentActors(); // 重生后去除初始外的身体
	void UpdateBodyPresentationTargets(bool bSnap); //确定下一帧各节身体的位置，以便后续插值平滑渲染
	int64 GetMaximumTrailHistoryDistance() const;


	
	///组件
	UPROPERTY(VisibleAnywhere, Category = "Snake|Components")
	TObjectPtr<USceneComponent> SceneRoot;
	UPROPERTY(VisibleAnywhere, Category = "Snake|Components")
	TObjectPtr<UStaticMeshComponent> HeadMesh;
	UPROPERTY(VisibleAnywhere, Category = "Snake|Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;
	UPROPERTY(VisibleAnywhere, Category = "Snake|Camera")
	TObjectPtr<UCameraComponent> Camera;

	///输入资产
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Input")
	TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Input")
	TObjectPtr<UInputAction> LookAction;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Input")
	TObjectPtr<UInputAction> BoostAction;

	///镜头参数
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Camera", meta = (ClampMin = "0.01"))
	float CameraLookSensitivity = 1.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Camera", meta = (ClampMin = "-89.0", ClampMax = "89.0"))
	float MinimumCameraPitch = -80.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Camera", meta = (ClampMin = "-89.0", ClampMax = "89.0"))
	float MaximumCameraPitch = -10.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Snake|Boost", meta = (ClampMin = "1.0"))
	float BoostSpeedMultiplier = 2.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Boost", meta = (ClampMin = "0.0"))
	float BoostDurationSeconds = 2.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Boost", meta = (ClampMin = "0"))
	int32 BoostBodySegmentCost = 3;

	/**
	 * 身体参数
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Body")
	TSubclassOf<AActor> BodySegmentClass;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Body", meta = (ClampMin = "0"))
	int32 InitialBodySegmentCount = 3;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Body", meta = (ClampMin = "1"))
	int32 MaximumBodySegmentCount = 256;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Body", meta = (ClampMin = "0.0"))
	float HeadToFirstBodyDistance = 100.0f; //头部和第一节身体间距离
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Body", meta = (ClampMin = "1.0"))
	float BodySegmentSpacing = 52.0f;	    //身体间隔



	//帧同步核心状态（初始化时调用）
	UPROPERTY(ReplicatedUsing = OnRep_SimulationState)
	FSimpleSnakeSimulationState SimulationState;
	UFUNCTION()
	void OnRep_SimulationState(const FSimpleSnakeSimulationState& PreviousState); //避免中途加入追帧

	UPROPERTY(ReplicatedUsing = OnRep_BodySegmentCount)
	int32 BodySegmentCount = 3;
	UFUNCTION()
	void OnRep_BodySegmentCount();
	
	/**
	 * 头部表现层
	 * 表现层插值状态（渲染需要平滑——所以每收到一个新逻辑帧，就把"当前实际位置"设为插值起点、"逻辑帧目标位置"设为插值终点，`Tick` 里用 `PresentationAlpha` 做 Lerp 平滑过渡）
	 */
	float PresentationHeight = 0.0f;
	float PresentationAlpha = 1.0f;
	FVector PresentationStartLocation = FVector::ZeroVector;
	FVector PresentationTargetLocation = FVector::ZeroVector;
	float PresentationStartYaw = 0.0f;
	float PresentationTargetYaw = 0.0f;
	/**
	 * 身体表现层
	 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> BodySegmentActors;
	FSimpleSnakeTrail BodyTrail;
	TArray<FVector> BodyPresentationStartLocations;
	TArray<FVector> BodyPresentationTargetLocations;
	TArray<float> BodyPresentationStartYaws;
	TArray<float> BodyPresentationTargetYaws;
};
