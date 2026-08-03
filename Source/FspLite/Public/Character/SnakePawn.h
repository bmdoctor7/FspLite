#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Movement/SimpleSnakeMovement.h"
#include "SnakePawn.generated.h"

class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class USceneComponent;
class USpringArmComponent;
class UStaticMeshComponent;
struct FInputActionValue;

UCLASS()
class FSPLITE_API ASnakePawn : public APawn
{
	GENERATED_BODY()

public:
	ASnakePawn();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void PawnClientRestart() override; ///玩家 重连 or 重新Possess 时重新应用输入映射
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	
	void ApplySimulationFrame(int64 Frame, int16 QuantizedTurnInput); //推进一个逻辑帧（逻辑与表现层接口）

protected:
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
	void ApplyInputMappingContext();
	void HandleTurnInput(const FInputActionValue& Value);
	void HandleTurnInputCompleted(const FInputActionValue& Value);
	void HandleLookInput(const FInputActionValue& Value);
	void SubmitTurnInput(int16 QuantizedTurnInput);
	void UpdatePresentationTarget(bool bSnap);
	
	///组件
	UPROPERTY(VisibleAnywhere, Category = "Snake|Components")
	TObjectPtr<USceneComponent> SceneRoot;
	UPROPERTY(VisibleAnywhere, Category = "Snake|Components")
	TObjectPtr<UStaticMeshComponent> HeadMesh;
	UPROPERTY(VisibleAnywhere, Category = "Snake|Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;
	UPROPERTY(VisibleAnywhere, Category = "Snake|Camera")
	TObjectPtr<UCameraComponent> Camera;

	//输入资产
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Input")
	TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Input")
	TObjectPtr<UInputAction> LookAction;

	///镜头参数
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Camera", meta = (ClampMin = "0.01"))
	float CameraLookSensitivity = 1.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Camera", meta = (ClampMin = "-89.0", ClampMax = "89.0"))
	float MinimumCameraPitch = -80.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Snake|Camera", meta = (ClampMin = "-89.0", ClampMax = "89.0"))
	float MaximumCameraPitch = -10.0f;

	//帧同步核心状态（每次变化都RPC更新位置）
	UPROPERTY(ReplicatedUsing = OnRep_SimulationState)
	FSimpleSnakeSimulationState SimulationState;
	UFUNCTION()
	void OnRep_SimulationState(const FSimpleSnakeSimulationState& PreviousState); //只在pawn初始化时调用，避免中途加入追帧

	///表现层插值状态（渲染需要平滑——所以每收到一个新逻辑帧，就把"当前实际位置"设为插值起点、"逻辑帧目标位置"设为插值终点，`Tick` 里用 `PresentationAlpha` 做 Lerp 平滑过渡）
	float PresentationHeight = 0.0f;
	float PresentationAlpha = 1.0f;
	FVector PresentationStartLocation = FVector::ZeroVector;
	FVector PresentationTargetLocation = FVector::ZeroVector;
	float PresentationStartYaw = 0.0f;
	float PresentationTargetYaw = 0.0f;
};
