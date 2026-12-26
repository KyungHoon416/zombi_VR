#pragma once

#include "CoreMinimal.h"
#include "Core/EclCombat.h"
#include "GameFramework/Actor.h"
#include "Templates/UniquePtr.h"
#include "EclipseCombatDirector.generated.h"

class AEclipseWalker;
class UARPlaneGeometry;
class UEclipseHudWidget;

UENUM(BlueprintType)
enum class EEclipsePhase : uint8 { NoFloor, AwaitConfirm, Running, TrackingLost, AwaitReconfirm, Failed };

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FEclipsePhaseChanged, EEclipsePhase, Phase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FEclipseStrike, bool, bHit, FName, Result, int32, PlayerHealth);

/**
 * AR 포즈를 전투 코어에 넣고 결과를 액터에 옮긴다. 물리와 피해는 Eclipse::CombatSession만 계산한다.
 * AR을 쓸 수 없는 에디터에서는 WASD와 마우스로 휴대폰을 흉내 낸다. 이때는 실측이 아니다.
 */
UCLASS(Blueprintable)
class AEclipseCombatDirector : public AActor
{
	GENERATED_BODY()

public:
	AEclipseCombatDirector();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** 상황에 맞는 동작 하나: 바닥 확인, 복구 확인, 사격. */
	UFUNCTION(BlueprintCallable, Category = "Eclipse")
	void PrimaryAction();

	UFUNCTION(BlueprintCallable, Category = "Eclipse")
	void RestartCombat();

	UFUNCTION(BlueprintPure, Category = "Eclipse")
	bool IsMockInput() const { return bMock; }

	UPROPERTY(BlueprintAssignable, Category = "Eclipse")
	FEclipsePhaseChanged OnPhaseChanged;

	/** 연출용 알림. 여기서 피해를 다시 주지 않는다. */
	UPROPERTY(BlueprintAssignable, Category = "Eclipse")
	FEclipseStrike OnStrike;

	UPROPERTY(EditAnywhere, Category = "Eclipse")
	TSubclassOf<AEclipseWalker> WalkerClass;

	UPROPERTY(EditAnywhere, Category = "Eclipse")
	TSubclassOf<UEclipseHudWidget> HudClass;

	/** 바닥으로 인정할 최소 반폭 (cm). */
	UPROPERTY(EditAnywhere, Category = "Eclipse")
	float MinFloorExtent = 40.f;

	/** 카메라보다 이만큼 아래여야 바닥으로 본다 (cm). 테이블을 거른다. */
	UPROPERTY(EditAnywhere, Category = "Eclipse")
	float MinFloorDepth = 90.f;

	const Eclipse::CombatSession& GetSession() const { return *Session; }
	bool HasFloorCandidate() const { return bFloorCandidate; }
	float GetCameraYaw() const { return CameraYaw; }

private:
	void UpdateMock(class APlayerController* PC, float DeltaSeconds);
	void UpdateFloor(const FVector& CameraLocation);
	void ConfirmFloor();
	void Fire();
	void SyncWalkers(float Alpha);
	Eclipse::ArInput ReadInput();
	void OnBackground();

	UPROPERTY() TObjectPtr<UEclipseHudWidget> Hud;
	UPROPERTY() TArray<TObjectPtr<AEclipseWalker>> WalkerActors;
	UPROPERTY() TObjectPtr<UARPlaneGeometry> CandidatePlane;
	UPROPERTY() TObjectPtr<UARPlaneGeometry> FloorPlane;

	TUniquePtr<Eclipse::CombatSession> Session;
	Eclipse::AnchorSpace Anchor;
	FVector CandidateLocation = FVector::ZeroVector;
	FDelegateHandle BackgroundHandle;
	double PlaneZAtConfirm = 0, AnchorZAtConfirm = 0;
	float CameraYaw = 0;
	bool bMock = true;
	bool bMockTracking = true;
	bool bFloorCandidate = false;
	bool bFloorConfirmed = false;
	bool bConfirmPending = false;
	EEclipsePhase LastPhase = EEclipsePhase::NoFloor;
};
