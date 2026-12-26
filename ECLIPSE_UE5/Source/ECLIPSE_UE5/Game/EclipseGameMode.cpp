#include "Game/EclipseGameMode.h"

#include "Camera/CameraComponent.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/EclipseCombatDirector.h"
#include "GameFramework/PlayerController.h"

AEclipsePhonePawn::AEclipsePhonePawn()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetRootComponent());
	Camera->bLockToHmd = true; // AR 포즈를 따른다. 추적기가 없으면 영향이 없다
	AutoPossessAI = EAutoPossessAI::Disabled;
}

AEclipseGameMode::AEclipseGameMode()
{
	DefaultPawnClass = AEclipsePhonePawn::StaticClass();
}

void AEclipseGameMode::RestartPlayer(AController* NewPlayer)
{
	// 시작 지점이 없는 맵에서도 같은 위치에서 시작한다. AR에서는 추적 원점과 같아야 하므로 (0,0,0)이다.
	RestartPlayerAtTransform(NewPlayer, FTransform::Identity);
}

void AEclipseGameMode::StartPlay()
{
	Super::StartPlay();
	UWorld* World = GetWorld();
	if (!TActorIterator<ADirectionalLight>(World))
	{
		if (ADirectionalLight* Light = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-50, 30, 0)))
		{
			Light->SetMobility(EComponentMobility::Movable);
			Light->GetLightComponent()->SetIntensity(3.f);
		}
	}
	AEclipseCombatDirector* Director = nullptr;
	if (TActorIterator<AEclipseCombatDirector> It(World); It)
	{
		Director = *It;
	}
	else
	{
		Director = World->SpawnActor<AEclipseCombatDirector>();
	}

	if (Director && Director->IsMockInput())
	{
		// 에디터 모의 환경: 눈높이 145cm와 회색 바닥
		if (const APlayerController* PC = World->GetFirstPlayerController(); PC && PC->GetPawn())
		{
			PC->GetPawn()->SetActorLocation(FVector(0, 0, 145));
		}
		if (AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>())
		{
			Floor->SetMobility(EComponentMobility::Movable);
			Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
			Floor->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Floor->SetActorScale3D(FVector(20, 20, 1));
		}
	}
}
