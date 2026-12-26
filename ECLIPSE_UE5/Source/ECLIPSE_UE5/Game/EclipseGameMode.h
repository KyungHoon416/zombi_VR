#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "EclipseGameMode.generated.h"

/** 휴대폰 카메라. 기기에서는 AR 추적이, 에디터에서는 모의 입력이 위치를 정한다. */
UCLASS()
class AEclipsePhonePawn : public APawn
{
	GENERATED_BODY()

public:
	AEclipsePhonePawn();

	UPROPERTY(VisibleAnywhere, Category = "Eclipse")
	TObjectPtr<class UCameraComponent> Camera;
};

/** 빈 맵에서도 플레이할 수 있게 조명과 전투 관리자를 만든다. */
UCLASS()
class AEclipseGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AEclipseGameMode();
	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;
};
