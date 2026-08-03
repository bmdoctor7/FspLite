#include "World/FspFoodSpawnArea.h"

#include "Components/BoxComponent.h"
#include "Movement/SimpleSnakeMovement.h"

AFspFoodSpawnArea::AFspFoodSpawnArea()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;

	SpawnBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("SpawnBounds"));
	SetRootComponent(SpawnBounds);
	SpawnBounds->SetBoxExtent(FVector(2000.0, 2000.0, 10.0));
	SpawnBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SpawnBounds->SetGenerateOverlapEvents(false);
}

FQuantizedFoodSpawnRegion AFspFoodSpawnArea::BuildQuantizedRegion() const
{
	FQuantizedFoodSpawnRegion Region;
	Region.Center = FSimpleSnakeMovement::QuantizeLocation(SpawnBounds->GetComponentLocation());
	Region.HeightUnits = FMath::RoundToInt(
		SpawnBounds->GetComponentLocation().Z * FspLiteSimulation::PositionUnitsPerCentimeter);
	Region.Priority = Priority;
	Region.StableName = GetFName();

	const FVector AxisX = SpawnBounds->GetComponentTransform().GetUnitAxis(EAxis::X);
	const FVector AxisY = SpawnBounds->GetComponentTransform().GetUnitAxis(EAxis::Y);
	Region.AxisX = FIntPoint(
		FMath::RoundToInt(AxisX.X * FSimpleSnakeFoodRules::RegionAxisScale),
		FMath::RoundToInt(AxisX.Y * FSimpleSnakeFoodRules::RegionAxisScale));
	Region.AxisY = FIntPoint(
		FMath::RoundToInt(AxisY.X * FSimpleSnakeFoodRules::RegionAxisScale),
		FMath::RoundToInt(AxisY.Y * FSimpleSnakeFoodRules::RegionAxisScale));

	const FVector Extent = SpawnBounds->GetScaledBoxExtent();
	Region.HalfExtentX = FMath::RoundToInt(
		Extent.X * FspLiteSimulation::PositionUnitsPerCentimeter);
	Region.HalfExtentY = FMath::RoundToInt(
		Extent.Y * FspLiteSimulation::PositionUnitsPerCentimeter);
	return Region;
}
