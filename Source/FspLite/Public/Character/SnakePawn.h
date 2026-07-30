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

	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	int16 GetServerTurnInput() const { return ServerTurnInput; }
	void ApplySimulationFrame(int64 Frame, int16 QuantizedTurnInput);

protected:
	virtual void BeginPlay() override;

private:
	void ApplyInputMappingContext();
	void HandleTurnInput(const FInputActionValue& Value);
	void HandleTurnInputCompleted(const FInputActionValue& Value);
	void HandleLookInput(const FInputActionValue& Value);
	void SubmitTurnInput(int16 QuantizedTurnInput);
	void UpdatePresentationTarget(bool bSnap);

	UFUNCTION(Server, Unreliable)
	void ServerSetTurnInput(int16 QuantizedTurnInput);

	UFUNCTION()
	void OnRep_SimulationState(FSimpleSnakeSimulationState PreviousState);

	UPROPERTY(VisibleAnywhere, Category = "Snake|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, Category = "Snake|Components")
	TObjectPtr<UStaticMeshComponent> HeadMesh;

	UPROPERTY(VisibleAnywhere, Category = "Snake|Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, Category = "Snake|Camera")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(EditDefaultsOnly, Category = "Snake|Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditDefaultsOnly, Category = "Snake|Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, Category = "Snake|Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, Category = "Snake|Camera", meta = (ClampMin = "0.01"))
	float CameraLookSensitivity = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Snake|Camera", meta = (ClampMin = "-89.0", ClampMax = "89.0"))
	float MinimumCameraPitch = -80.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Snake|Camera", meta = (ClampMin = "-89.0", ClampMax = "89.0"))
	float MaximumCameraPitch = -10.0f;

	UPROPERTY(ReplicatedUsing = OnRep_SimulationState)
	FSimpleSnakeSimulationState SimulationState;

	int16 ServerTurnInput = 0;
	float PresentationHeight = 0.0f;
	float PresentationAlpha = 1.0f;
	FVector PresentationStartLocation = FVector::ZeroVector;
	FVector PresentationTargetLocation = FVector::ZeroVector;
	float PresentationStartYaw = 0.0f;
	float PresentationTargetYaw = 0.0f;
};
