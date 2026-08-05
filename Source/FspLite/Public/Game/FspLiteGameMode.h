#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "FspLiteGameMode.generated.h"

UCLASS()
class FSPLITE_API AFspLiteGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AFspLiteGameMode();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	int32 GetSessionPublicConnections() const { return SessionPublicConnections; }
	float GetMatchDurationSeconds() const { return MatchDurationSeconds; }

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Session", meta = (ClampMin = "2"))
	int32 SessionPublicConnections = 4; // 对话默认最大连接数

	UPROPERTY(EditDefaultsOnly, Category = "Match", meta = (ClampMin = "1.0"))
	float MatchDurationSeconds = 300.0f;

private:
	float MatchStartTimeSeconds = 0.0f;
	bool bMatchFinished = false;
};
