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

	FQuantizedSnakeWorldBounds BuildQuantizedBounds() const;

private:
	UPROPERTY(VisibleAnywhere, Category = "World Bounds")
	TObjectPtr<UBoxComponent> Bounds;
};
