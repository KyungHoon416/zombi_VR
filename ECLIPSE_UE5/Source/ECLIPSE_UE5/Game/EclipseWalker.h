#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EclipseWalker.generated.h"

class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EEclipseWalkerState : uint8 { Notice, Walk, Aim, Swipe, Recover, Dead };

/**
 * 물리 결과를 보여 주기만 하는 시험용 저폴리 워커. 스스로 움직이거나 피해를 주지 않는다.
 * 액터 원점은 발바닥이고 +X가 앞이다. 최종 모델은 BP_Walker에서 메시를 바꿔 넣는다.
 */
UCLASS(Blueprintable)
class AEclipseWalker : public AActor
{
	GENERATED_BODY()

public:
	AEclipseWalker();

	/** Progress는 현재 상태의 진행도 0..1, StrideMeters는 충돌 후 실제 이동 거리. */
	void Apply(const FVector& Foot, const FRotator& Facing, EEclipseWalkerState NewState, float Progress, float StrideMeters);

	bool IsHead(const UPrimitiveComponent* Component) const;

	UFUNCTION(BlueprintImplementableEvent, Category = "Eclipse")
	void OnStateChanged(EEclipseWalkerState NewState);

	uint32 WalkerId = 0;

private:
	UStaticMeshComponent* AddPart(const TCHAR* Name, UStaticMesh* Mesh, USceneComponent* Parent, FVector Location, FVector Scale);

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<USceneComponent> LeftShoulder;
	UPROPERTY() TObjectPtr<USceneComponent> RightShoulder;
	UPROPERTY() TObjectPtr<USceneComponent> LeftHip;
	UPROPERTY() TObjectPtr<USceneComponent> RightHip;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Head;

	EEclipseWalkerState State = EEclipseWalkerState::Notice;
};
