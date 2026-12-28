#pragma once

#include "CoreMinimal.h"
#include "FrameSync/SimpleFrameSyncTypes.h"
#include "GameFramework/PlayerController.h"
#include "FspPlayerController.generated.h"

UCLASS()
class FSPLITE_API AFspPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AFspPlayerController();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void SetLocalTurnInput(int16 QuantizedTurnInput);
	void RequestBoost();
	void SendFrameBatch(const FFspFrameBatch& Batch);
	void RequestFrameHistory(int64 FirstNeededServerFrame);

private:
	void ShowSessionMenuOnMainMenu();
	void ShowPlayerHudOnGameplayMap();
	void UpdatePlayerHud();
	void GenerateAndSendInput(float DeltaSeconds);
	void SendInputPacket(const FFspInputPacket& Packet);

	/*
	 * 通讯模块
	 */
	UFUNCTION(Server, Unreliable)
	void ServerSubmitInputPacket(const FFspInputPacket& Packet); //客户端有输入时调用，服务器执行接收输入包
	UFUNCTION(Server, Reliable)
	void ServerRequestFrameHistory(int64 FirstNeededServerFrame); //客户端请求帧历史时服务器调用，发送客户端需要的帧历史
	UFUNCTION(Client, Unreliable)
	void ClientReceiveFrameBatch(const FFspFrameBatch& Batch); //服务器调用，特定客户端执行接收服务器帧包
	UFUNCTION(Client, Reliable)
	void ClientReceiveFrameHistory(const FFspFrameBatch& Batch); //服务器调用，特定客户端执行接收服务器帧包历史

	TMap<int64, FFspVKey> LocalInputHistory; //客户端的输入历史
	int64 LastGeneratedTargetFrame = 0; //最后一次执行的帧号
	int16 LocalTurnInput = 0; //当前帧确定性输入
	bool bBoostRequested = false;
	double InputSendAccumulator = 0.0;

	UPROPERTY(Transient)
	TObjectPtr<class UMenu> SessionMenu;
	TSubclassOf<class UMenu> SessionMenuClass;

	UPROPERTY(Transient)
	TObjectPtr<class UUserWidget> PlayerHud;
	UPROPERTY(Transient)
	TObjectPtr<class UFspPlayerHudViewModel> PlayerHudViewModel;
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSoftClassPtr<class UUserWidget> PlayerHudClass; // 先保存“路径/引用”，需要时再加载并创建实例。
	bool bPlayerHudSetupAttempted = false;
};
