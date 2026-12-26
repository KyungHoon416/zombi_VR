#include "Game/EclipseWalker.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

AEclipseWalker::AEclipseWalker()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	auto Joint = [this](const TCHAR* Name, FVector Location)
	{
		USceneComponent* J = CreateDefaultSubobject<USceneComponent>(Name);
		J->SetupAttachment(Root);
		J->SetRelativeLocation(Location);
		return J;
	};
	LeftShoulder = Joint(TEXT("LeftShoulder"), FVector(0, -24, 138));
	RightShoulder = Joint(TEXT("RightShoulder"), FVector(0, 24, 138));
	LeftHip = Joint(TEXT("LeftHip"), FVector(0, -10, 80));
	RightHip = Joint(TEXT("RightHip"), FVector(0, 10, 80));

	// 기본 도형은 한 변 또는 지름이 100cm
	AddPart(TEXT("Torso"), Cube.Object, Root, FVector(0, 0, 112), FVector(0.22, 0.38, 0.62));
	Head = AddPart(TEXT("Head"), Sphere.Object, Root, FVector(0, 0, 157), FVector(0.25));
	AddPart(TEXT("FrontMark"), Cube.Object, Root, FVector(14, 0, 157), FVector(0.08, 0.06, 0.06));
	AddPart(TEXT("LeftArm"), Cube.Object, LeftShoulder, FVector(0, 0, -30), FVector(0.09, 0.09, 0.62));
	AddPart(TEXT("RightArm"), Cube.Object, RightShoulder, FVector(0, 0, -30), FVector(0.09, 0.09, 0.62));
	AddPart(TEXT("LeftLeg"), Cube.Object, LeftHip, FVector(0, 0, -40), FVector(0.12, 0.12, 0.80));
	AddPart(TEXT("RightLeg"), Cube.Object, RightHip, FVector(0, 0, -40), FVector(0.12, 0.12, 0.80));
}

UStaticMeshComponent* AEclipseWalker::AddPart(const TCHAR* Name, UStaticMesh* Mesh, USceneComponent* Parent, FVector Location, FVector Scale)
{
	UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Part->SetupAttachment(Parent);
	Part->SetStaticMesh(Mesh);
	Part->SetRelativeLocation(Location);
	Part->SetRelativeScale3D(Scale);
	// 사격 광선용. 몸을 밀어내는 충돌은 Rapier만 계산한다.
	Part->SetSimulatePhysics(false);
	Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Part->SetCollisionResponseToAllChannels(ECR_Ignore);
	Part->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	return Part;
}

bool AEclipseWalker::IsHead(const UPrimitiveComponent* Component) const
{
	return Component == Head;
}

void AEclipseWalker::Apply(const FVector& Foot, const FRotator& Facing, EEclipseWalkerState NewState, float Progress, float StrideMeters)
{
	SetActorLocationAndRotation(Foot, Facing);
	if (State != NewState)
	{
		State = NewState;
		OnStateChanged(NewState);
	}
	if (State == EEclipseWalkerState::Dead)
	{
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
		return;
	}

	// 한 걸음 약 0.45m. 실제 이동이 없으면 다리도 멈춘다
	const float Leg = FMath::Sin(StrideMeters / 0.45f * PI) * 28.f;
	LeftHip->SetRelativeRotation(FRotator(Leg, 0, 0));
	RightHip->SetRelativeRotation(FRotator(-Leg, 0, 0));

	float LeftArm = 60.f, RightArm = 60.f; // 앞으로 든 팔
	if (State == EEclipseWalkerState::Aim)
	{
		RightArm = FMath::Lerp(60.f, 160.f, Progress);
	}
	else if (State == EEclipseWalkerState::Swipe)
	{
		RightArm = FMath::Lerp(160.f, 20.f, FMath::Min(1.f, Progress * 2.f));
	}
	LeftShoulder->SetRelativeRotation(FRotator(LeftArm, 0, 0));
	RightShoulder->SetRelativeRotation(FRotator(RightArm, 0, 0));
}
