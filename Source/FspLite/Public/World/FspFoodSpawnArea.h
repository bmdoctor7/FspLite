#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Gameplay/SimpleSnakeGameplay.h"
#include "FspFoodSpawnArea.generated.h"

class UBoxComponent;

UCLASS()
class FSPLITE_API AFspFoodSpawnArea : public AActor
{
	GENERATED_BODY()

public:
	AFspFoodSpawnArea();

	FQuantizedFoodSpawnRegion BuildQuantizedRegion() const;

private:
	UPROPERTY(VisibleAnywhere, Category = "Food Spawn")
	TObjectPtr<UBoxComponent> SpawnBounds;

	UPROPERTY(EditAnywhere, Category = "Food Spawn")
	int32 Priority = 0;
};
