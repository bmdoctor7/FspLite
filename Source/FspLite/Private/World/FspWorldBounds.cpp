#include "World/FspWorldBounds.h"

#include "Components/BoxComponent.h"
#include "Movement/SimpleSnakeMovement.h"

AFspWorldBounds::AFspWorldBounds()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;

	Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds"));
	SetRootComponent(Bounds);
	Bounds->SetBoxExtent(FVector(2000.0, 2000.0, 10.0));
	Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bounds->SetGenerateOverlapEvents(false);
}

FQuantizedSnakeWorldBounds AFspWorldBounds::BuildQuantizedBounds() const
{
	FQuantizedSnakeWorldBounds QuantizedBounds;
	const FVector BoundsLocation = Bounds->GetComponentLocation();
	QuantizedBounds.Center = FSimpleSnakeMovement::QuantizeLocation(BoundsLocation);
	QuantizedBounds.StableName = GetFName();

	const FVector AxisX = Bounds->GetComponentTransform().GetUnitAxis(EAxis::X);
	const FVector AxisY = Bounds->GetComponentTransform().GetUnitAxis(EAxis::Y);
	QuantizedBounds.AxisX = FIntPoint(
		FMath::RoundToInt(AxisX.X * FSimpleSnakeFoodRules::RegionAxisScale),
		FMath::RoundToInt(AxisX.Y * FSimpleSnakeFoodRules::RegionAxisScale));
	QuantizedBounds.AxisY = FIntPoint(
		FMath::RoundToInt(AxisY.X * FSimpleSnakeFoodRules::RegionAxisScale),
		FMath::RoundToInt(AxisY.Y * FSimpleSnakeFoodRules::RegionAxisScale));

	const FVector Extent = Bounds->GetScaledBoxExtent();
	QuantizedBounds.HalfExtentX = FMath::RoundToInt(
		Extent.X * FspLiteSimulation::PositionUnitsPerCentimeter);
	QuantizedBounds.HalfExtentY = FMath::RoundToInt(
		Extent.Y * FspLiteSimulation::PositionUnitsPerCentimeter);
	return QuantizedBounds;
}
