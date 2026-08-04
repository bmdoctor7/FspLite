#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Gameplay/SimpleSnakeGameplay.h"
#include "FspWorldBounds.generated.h"

class UBoxComponent;

UCLASS()
class FSPLITE_API AFspWorldBounds : public AActor
{
	GENERATED_BODY()

public:
	AFspWorldBounds();

	FQuantizedSnakeWorldBounds BuildQuantizedBounds() const; // 预处理量化边界数据

private:
	UPROPERTY(VisibleAnywhere, Category = "World Bounds")
	TObjectPtr<UBoxComponent> Bounds;
};
