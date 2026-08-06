#include "Player/FspPlayerController.h"

#include "Core/FspLiteLog.h"
#include "Engine/World.h"
#include "Game/FspLiteGameMode.h"
#include "Game/FspLiteGameState.h"
#include "Character/SnakePawn.h"
#include "Movement/SimpleSnakeMovement.h"
#include "Menu.h"
#include "MVVMSubsystem.h"
#include "UI/FspPlayerHudViewModel.h"
#include "Blueprint/UserWidget.h"
#include "View/MVVMView.h"
#include "UObject/ConstructorHelpers.h"

AFspPlayerController::AFspPlayerController()
{
	PrimaryActorTick.bCanEverTick = true;
	static ConstructorHelpers::FClassFinder<UMenu> SessionMenuFinder(
		TEXT("/MultiPlayerSession/WBP_Menu"));
	SessionMenuClass = SessionMenuFinder.Class;
	PlayerHudClass = TSoftClassPtr<UUserWidget>(
		FSoftObjectPath(TEXT("/Game/Character/UI/WBP_SnakeUI.WBP_SnakeUI_C")));
}

void AFspPlayerController::BeginPlay()
{
	Super::BeginPlay();
	ShowSessionMenuOnMainMenu();
	ShowPlayerHudOnGameplayMap();
}

void AFspPlayerController::ShowSessionMenuOnMainMenu()
{
	if (!IsLocalController() || SessionMenu || !GetWorld()
		|| !GetWorld()->GetMapName().EndsWith(TEXT("MainMenu")))
	{
		return;
	}
	if (!SessionMenuClass)
	{
		UE_LOG(LogFspLite, Error, TEXT("Session menu class /MultiPlayerSession/WBP_Menu is unavailable."));
		return;
	}

	int32 NumPublicConnections = 4;
	if (const AFspLiteGameMode* FspGameMode = GetWorld()->GetAuthGameMode<AFspLiteGameMode>())
	{
		NumPublicConnections = FspGameMode->GetSessionPublicConnections();
	}

	SessionMenu = CreateWidget<UMenu>(this, SessionMenuClass);
	if (SessionMenu)
	{
		SessionMenu->MenuSetup(
			NumPublicConnections,
			TEXT("FspLite"),
			TEXT("/Game/Scene/Lobby?game=/Script/FspLite.FspLobbyGameMode"));
		UE_LOG(LogFspLite, Display, TEXT("Session menu ready for %d public connections."), NumPublicConnections);
	}
	else
	{
		UE_LOG(LogFspLite, Error, TEXT("Failed to create the session menu widget."));
	}
}

void AFspPlayerController::ShowPlayerHudOnGameplayMap()
{
	if (bPlayerHudSetupAttempted || PlayerHud || !IsLocalController() || !GetWorld()
		|| GetWorld()->GetMapName().EndsWith(TEXT("MainMenu"))
		|| GetWorld()->GetMapName().EndsWith(TEXT("Lobby"))
		|| !GetPawn())
	{
		return;
	}
	bPlayerHudSetupAttempted = true;
	UClass* HudClass = PlayerHudClass.LoadSynchronous();
	if (!HudClass)
	{
		UE_LOG(LogFspLite, Error, TEXT("Player HUD class /Game/Character/UI/WBP_SnakeUI is unavailable."));
		return;
	}

	PlayerHudViewModel = NewObject<UFspPlayerHudViewModel>(this);
	PlayerHud = CreateWidget<UUserWidget>(this, HudClass);
	if (!PlayerHud || !PlayerHudViewModel)
	{
		UE_LOG(LogFspLite, Error, TEXT("Failed to create the player HUD or its MVVM viewmodel."));
		return;
	}

	if (UMVVMView* View = UMVVMSubsystem::GetViewFromUserWidget(PlayerHud))
	{
		if (!View->SetViewModel(TEXT("PlayerHUD"), PlayerHudViewModel))
		{
			UE_LOG(LogFspLite, Warning,
				TEXT("WBP_SnakeUI has no settable MVVM source named PlayerHUD."));
		}
	}
	else
	{
		UE_LOG(LogFspLite, Warning,
			TEXT("WBP_SnakeUI has no MVVM View extension. Add the PlayerHUD source and bindings in the widget designer."));
	}
	PlayerHud->AddToViewport(0);
}

void AFspPlayerController::UpdatePlayerHud()
{
	if (!PlayerHudViewModel || !GetWorld())
	{
		return;
	}
	const AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>();
	PlayerHudViewModel->UpdateFromGameplay(
		GetPawn<ASnakePawn>(),
		FrameGameState,
		FrameGameState
			? static_cast<float>(FrameGameState->GetServerWorldTimeSeconds())
			: GetWorld()->GetTimeSeconds());
}

void AFspPlayerController::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ShowPlayerHudOnGameplayMap();
	UpdatePlayerHud();
	GenerateAndSendInput(DeltaSeconds);
}

void AFspPlayerController::SetLocalTurnInput(const int16 QuantizedTurnInput)
{
	if (IsLocalController())
	{
		LocalTurnInput = QuantizedTurnInput;
	}
}

void AFspPlayerController::RequestBoost()
{
	if (IsLocalController())
	{
		bBoostRequested = true;
	}
}

void AFspPlayerController::SendFrameBatch(const FFspFrameBatch& Batch)
{
	if (HasAuthority() && !IsLocalController())
	{
		ClientReceiveFrameBatch(Batch);
	}
}

void AFspPlayerController::RequestFrameHistory(const int64 FirstNeededServerFrame)
{
	if (IsLocalController() && GetNetMode() == NM_Client)
	{
		ServerRequestFrameHistory(FMath::Max<int64>(1, FirstNeededServerFrame));
	}
}

void AFspPlayerController::GenerateAndSendInput(const float DeltaSeconds)
{
	if (!IsLocalController())
	{
		return; //只让“当前机器拥有的那个 PlayerController”负责生成和发送输入。
	}

	AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>();
	if (!FrameGameState || !FrameGameState->IsFrameSimulationActive() || !GetPawn())
	{
		return; //是否可安全继续处理输入
	}

	///获取要执行的帧号（服务器分发）
	const int64 ReferenceFrame = FrameGameState->GetInputReferenceServerFrame();
	
	///冗余帧（参考帧 + 输入延迟窗口：客户端预测产生2帧）
	const int64 DesiredTargetFrame = FMath::Max<int64>(
		1,
		ReferenceFrame + FspLiteSimulation::InputDelayServerFrames + 1);
	
	///若客户端无任何输入
	if (LastGeneratedTargetFrame == 0 && ReferenceFrame > 0)
	{
		LastGeneratedTargetFrame = ReferenceFrame; //首帧初始化
	}
	
	/*
	 * 补齐无输入的帧（如果玩家在帧 5 到帧 10 之间无输入，那么帧 6~10 的 FFspVKey 都会填同一个 LocalTurnInput 值）
	 * 提前预测玩家未来几帧的输入不变（每次输入后有0中止所以相当于预测后续无输入）
	 */
	bool bGeneratedInput = false;
	bool bBoostAssigned = false;
	for (int64 TargetFrame = LastGeneratedTargetFrame + 1;TargetFrame <= DesiredTargetFrame;++TargetFrame)
	{
		FFspVKey& VKey = LocalInputHistory.FindOrAdd(TargetFrame);
		VKey.TargetServerFrame = TargetFrame;
		VKey.QuantizedTurnInput = LocalTurnInput;
		VKey.bBoostRequested = bBoostRequested && !bBoostAssigned;
		if (VKey.bBoostRequested)
		{
			bBoostAssigned = true;
		}
		bGeneratedInput = true; //有新生成帧才发包
	}
	if (bBoostAssigned)
	{
		bBoostRequested = false;
	}
	LastGeneratedTargetFrame = FMath::Max(LastGeneratedTargetFrame, DesiredTargetFrame);

	///节流 —— 按服务器帧率限制发包频率
	InputSendAccumulator += DeltaSeconds;
	const double SendInterval = 1.0 / FspLiteSimulation::ServerFrameRate;
	if (!bGeneratedInput && InputSendAccumulator < SendInterval)
	{
		return; //有新输入 or 超过发包间隔才发包
	}
	InputSendAccumulator = 0.0;

	FFspInputPacket Packet;
	const int64 FirstFrame = FMath::Max<int64>( //只发最近一段有效输入
		1,
		LastGeneratedTargetFrame - FspLiteSimulation::InputRedundancy + 1);
	//未来要用的输入先缓存
	for (int64 Frame = FirstFrame; Frame <= LastGeneratedTargetFrame; ++Frame)
	{
		if (const FFspVKey* VKey = LocalInputHistory.Find(Frame))
		{
			Packet.VKeys.Add(*VKey);
		}
	}
	
	//发包
	if (!Packet.VKeys.IsEmpty())
	{
		SendInputPacket(Packet);
	}

	// 清理过期的输入历史（服务器已经处理过的帧的输入）
	const int64 FirstFrameToKeep = FMath::Max<int64>(1, ReferenceFrame - 2);
	for (auto It = LocalInputHistory.CreateIterator(); It; ++It)
	{
		if (It.Key() < FirstFrameToKeep)
		{
			It.RemoveCurrent();
		}
	}
}

void AFspPlayerController::SendInputPacket(const FFspInputPacket& Packet)
{
	if (HasAuthority()) //服务器端直接调用
	{
		if (AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>())
		{
			FrameGameState->SubmitInputPacket(*this, Packet);
		}
		return;
	}
	ServerSubmitInputPacket(Packet); //客户端通过RPC发给服务器
}

#pragma region 通讯模块

void AFspPlayerController::ServerSubmitInputPacket_Implementation(const FFspInputPacket& Packet)
{
	if (AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>())
	{
		FrameGameState->SubmitInputPacket(*this, Packet);
	}
}
void AFspPlayerController::ServerRequestFrameHistory_Implementation(const int64 FirstNeededServerFrame)
{
	if (const AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>())
	{
		ClientReceiveFrameHistory(FrameGameState->BuildFrameHistory(FirstNeededServerFrame));
	}
}

void AFspPlayerController::ClientReceiveFrameBatch_Implementation(const FFspFrameBatch& Batch)
{
	if (AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>())
	{
		FrameGameState->ReceiveFrameBatch(Batch);
	}
}
void AFspPlayerController::ClientReceiveFrameHistory_Implementation(const FFspFrameBatch& Batch)
{
	if (AFspLiteGameState* FrameGameState = GetWorld()->GetGameState<AFspLiteGameState>())
	{
		FrameGameState->ReceiveFrameBatch(Batch);
	}
}
#pragma endregion
