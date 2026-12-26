#include "Game/EclipseCombatDirector.h"

#include "ARBlueprintLibrary.h"
#include "ARSessionConfig.h"
#include "ARTrackable.h"
#include "Blueprint/UserWidget.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Game/EclipseHudWidget.h"
#include "Game/EclipseWalker.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "InputCoreTypes.h"
#include "Misc/CoreDelegates.h"

DEFINE_LOG_CATEGORY_STATIC(LogEclipse, Log, All);

namespace
{
	Eclipse::UeVec ToCore(const FVector& V) { return {V.X, V.Y, V.Z}; }
	FVector FromCore(const Eclipse::UeVec& V) { return FVector(V.X, V.Y, V.Z); }
	FQuat FromCore(const Eclipse::UeQuat& Q) { return FQuat(Q.X, Q.Y, Q.Z, Q.W); }
}

AEclipseCombatDirector::AEclipseCombatDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	// 카메라와 AR 포즈가 갱신된 뒤에 읽는다
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	WalkerClass = AEclipseWalker::StaticClass();
	HudClass = UEclipseHudWidget::StaticClass();
}

void AEclipseCombatDirector::BeginPlay()
{
	Super::BeginPlay();
	Session = MakeUnique<Eclipse::CombatSession>();
	Session->OnStrike = [this](const Eclipse::StrikeEvent& E)
	{
		const FName Result(ANSI_TO_TCHAR(Eclipse::ToString(E.Result)));
		UE_LOG(LogEclipse, Log, TEXT("step=%llu walker=%u attack=%u result=%s distance=%.3f angle=%.3f hp=%d"),
			E.Step, E.WalkerId, E.AttackId, *Result.ToString(), E.Distance, E.AngleError, E.HealthAfter);
		OnStrike.Broadcast(E.Result == Eclipse::StrikeResult::Hit, Result, E.HealthAfter);
	};

	bMock = !UARBlueprintLibrary::IsSessionTypeSupported(EARSessionType::World);
	if (!bMock)
	{
		UARBlueprintLibrary::StartARSession(NewObject<UARSessionConfig>(this));
	}
	UE_LOG(LogEclipse, Log, TEXT("input=%s"), bMock ? TEXT("MOCK") : TEXT("AR"));

	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		Hud = CreateWidget<UEclipseHudWidget>(PC, HudClass);
		if (Hud)
		{
			Hud->Director = this;
			Hud->SetVisibility(ESlateVisibility::HitTestInvisible);
			Hud->AddToViewport();
		}
	}
	BackgroundHandle = FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddUObject(this, &AEclipseCombatDirector::OnBackground);
}

void AEclipseCombatDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(BackgroundHandle);
	if (Hud)
	{
		Hud->RemoveFromParent();
		Hud = nullptr;
	}
	if (!bMock)
	{
		UARBlueprintLibrary::StopARSession();
	}
	Session.Reset(); // Rapier 월드도 여기서 해제된다
	Super::EndPlay(Reason);
}

void AEclipseCombatDirector::OnBackground()
{
	if (Session)
	{
		Session->Suspend();
	}
}

void AEclipseCombatDirector::UpdateMock(APlayerController* PC, float DeltaSeconds)
{
	APawn* Pawn = PC->GetPawn();
	if (!Pawn)
	{
		return;
	}
	float MouseX = 0, MouseY = 0;
	PC->GetInputMouseDelta(MouseX, MouseY);
	FRotator R = Pawn->GetActorRotation();
	R.Yaw += MouseX * 2.f;
	R.Pitch = FMath::Clamp(R.Pitch + MouseY * 2.f, -80.f, 80.f);

	const FRotator Flat(0, R.Yaw, 0);
	auto Axis = [PC](const FKey& Plus, const FKey& Minus)
	{
		return float(PC->IsInputKeyDown(Plus)) - float(PC->IsInputKeyDown(Minus));
	};
	const FVector Move = Flat.RotateVector(FVector(Axis(EKeys::W, EKeys::S), Axis(EKeys::D, EKeys::A), 0)).GetClampedToMaxSize(1.f);
	Pawn->SetActorLocationAndRotation(Pawn->GetActorLocation() + Move * 100.f * DeltaSeconds, R);

	if (PC->WasInputKeyJustPressed(EKeys::T))
	{
		bMockTracking = !bMockTracking;
	}
	bFloorCandidate = true;
	const FVector Ahead = Flat.RotateVector(FVector(100, 0, 0));
	CandidateLocation = FVector(Pawn->GetActorLocation().X + Ahead.X, Pawn->GetActorLocation().Y + Ahead.Y, 0);
}

void AEclipseCombatDirector::UpdateFloor(const FVector& CameraLocation)
{
	if (bFloorConfirmed)
	{
		// ARKit/ARCore는 평면을 더 큰 평면으로 합치기도 한다
		while (FloorPlane && FloorPlane->GetSubsumedBy())
		{
			const double Before = FloorPlane->GetLocalToWorldTransform().GetLocation().Z;
			FloorPlane = FloorPlane->GetSubsumedBy();
			PlaneZAtConfirm += FloorPlane->GetLocalToWorldTransform().GetLocation().Z - Before;
		}
		if (FloorPlane && FloorPlane->GetTrackingState() == EARTrackingState::Tracking)
		{
			// 높이 보정은 앵커 한 곳에만 적용한다
			Anchor.Position.Z = AnchorZAtConfirm + (FloorPlane->GetLocalToWorldTransform().GetLocation().Z - PlaneZAtConfirm);
		}
		return;
	}

	bFloorCandidate = false;
	CandidatePlane = nullptr;
	int32 SizeX = 0, SizeY = 0;
	GetWorld()->GetFirstPlayerController()->GetViewportSize(SizeX, SizeY);
	const TArray<FARTraceResult> Hits = UARBlueprintLibrary::LineTraceTrackedObjects(FVector2D(SizeX * 0.5, SizeY * 0.5), false, false, true, true);
	for (const FARTraceResult& Hit : Hits)
	{
		UARPlaneGeometry* Plane = Cast<UARPlaneGeometry>(Hit.GetTrackedGeometry());
		const FVector At = Hit.GetLocalToWorldTransform().GetLocation();
		if (Plane && Plane->GetOrientation() == EARPlaneOrientation::Horizontal
			&& FMath::Min(Plane->GetExtent().X, Plane->GetExtent().Y) >= MinFloorExtent
			&& CameraLocation.Z - At.Z >= MinFloorDepth)
		{
			CandidatePlane = Plane;
			CandidateLocation = At;
			bFloorCandidate = true;
			return;
		}
	}
}

void AEclipseCombatDirector::ConfirmFloor()
{
	if (!bFloorCandidate)
	{
		return;
	}
	FVector CameraLocation;
	FRotator CameraRotation;
	GetWorld()->GetFirstPlayerController()->GetPlayerViewPoint(CameraLocation, CameraRotation);

	// 원점은 사용자 발밑, +X는 확인할 때 바라본 방향
	const FQuat Q = FRotator(0, CameraRotation.Yaw, 0).Quaternion();
	Anchor.Position = {CameraLocation.X, CameraLocation.Y, CandidateLocation.Z};
	Anchor.Rotation = {Q.X, Q.Y, Q.Z, Q.W};
	FloorPlane = CandidatePlane;
	AnchorZAtConfirm = CandidateLocation.Z;
	PlaneZAtConfirm = FloorPlane ? FloorPlane->GetLocalToWorldTransform().GetLocation().Z : 0;
	bFloorConfirmed = true;
	bConfirmPending = true;
	RestartCombat();
}

void AEclipseCombatDirector::RestartCombat()
{
	for (AEclipseWalker* W : WalkerActors)
	{
		if (IsValid(W))
		{
			W->Destroy();
		}
	}
	WalkerActors.Reset();

	Eclipse::WalkerSpawn Spawn;
	Spawn.At = {3.05f, 0.f};
	Spawn.Yaw = Eclipse::KPi;
	Session->Restart({Spawn});
	for (const Eclipse::Walker& W : Session->Walkers())
	{
		AEclipseWalker* Actor = GetWorld()->SpawnActor<AEclipseWalker>(WalkerClass);
		if (Actor)
		{
			Actor->WalkerId = W.Id;
		}
		WalkerActors.Add(Actor);
	}
	SyncWalkers(1.f);
}

Eclipse::ArInput AEclipseCombatDirector::ReadInput()
{
	FVector Location;
	FRotator Rotation;
	GetWorld()->GetFirstPlayerController()->GetPlayerViewPoint(Location, Rotation);

	Anchor.UnitsPerMeter = GetWorld()->GetWorldSettings()->WorldToMeters;
	Eclipse::ArInput I;
	I.FloorConfirmed = bFloorConfirmed;
	I.ScaleValid = Anchor.ScaleValid();
	I.PositionTracked = bMock ? bMockTracking
		: UARBlueprintLibrary::GetARSessionStatus().Status == EARSessionStatus::Running
			&& UARBlueprintLibrary::GetTrackingQuality() == EARTrackingQuality::OrientationAndPosition;
	if (I.ScaleValid)
	{
		const FRotationMatrix Axes(Rotation);
		I.CameraPosition = Anchor.PointToLocal(ToCore(Location));
		I.CameraForward = Anchor.DirToLocal(ToCore(Axes.GetScaledAxis(EAxis::X)));
		I.CameraRight = Anchor.DirToLocal(ToCore(Axes.GetScaledAxis(EAxis::Y)));
		I.CameraUp = Anchor.DirToLocal(ToCore(Axes.GetScaledAxis(EAxis::Z)));
		CameraYaw = std::atan2(I.CameraForward.Z, I.CameraForward.X);
	}
	return I;
}

void AEclipseCombatDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !Session)
	{
		return;
	}
	if (bMock)
	{
		UpdateMock(PC, DeltaSeconds);
	}
	else
	{
		FVector Location;
		FRotator Rotation;
		PC->GetPlayerViewPoint(Location, Rotation);
		UpdateFloor(Location);
	}

	Session->Frame(DeltaSeconds, ReadInput());
	if (bConfirmPending && Session->Phase() == Eclipse::SessionPhase::AwaitConfirm)
	{
		// 바닥을 확인한 탭이 시작 확인을 겸한다
		bConfirmPending = !Session->Confirm();
	}
	SyncWalkers(Session->RenderAlpha());

	const EEclipsePhase Phase = static_cast<EEclipsePhase>(Session->Phase());
	if (Phase != LastPhase)
	{
		LastPhase = Phase;
		if (Phase == EEclipsePhase::Failed)
		{
			UE_LOG(LogEclipse, Error, TEXT("Rapier 오류 %d. 전투를 멈춥니다."), Session->PhysicsError());
		}
		OnPhaseChanged.Broadcast(Phase);
	}

	if (PC->WasInputKeyJustPressed(EKeys::LeftMouseButton) || PC->WasInputKeyJustPressed(EKeys::TouchKeys[0])
		|| PC->WasInputKeyJustPressed(EKeys::SpaceBar))
	{
		PrimaryAction();
	}
	if (PC->WasInputKeyJustPressed(EKeys::R) && bFloorConfirmed)
	{
		RestartCombat();
	}
#if !UE_BUILD_SHIPPING
	if (Hud && (PC->WasInputKeyJustPressed(EKeys::Tab) || PC->WasInputKeyJustPressed(EKeys::TouchKeys[2])))
	{
		Hud->bShowTopView = !Hud->bShowTopView;
	}
#endif
}

void AEclipseCombatDirector::PrimaryAction()
{
	switch (Session->Phase())
	{
	case Eclipse::SessionPhase::NoFloor:
		if (!bFloorConfirmed)
		{
			ConfirmFloor();
		}
		break;
	case Eclipse::SessionPhase::AwaitConfirm:
	case Eclipse::SessionPhase::AwaitReconfirm:
		Session->Confirm();
		break;
	case Eclipse::SessionPhase::Running:
		Fire();
		break;
	default:
		break;
	}
}

void AEclipseCombatDirector::Fire()
{
	if (!Session->CanFire())
	{
		return;
	}
	SyncWalkers(1.f); // 보간 위치가 아니라 최신 물리 위치로 판정한다
	FVector From;
	FRotator Rotation;
	GetWorld()->GetFirstPlayerController()->GetPlayerViewPoint(From, Rotation);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EclipseFire), false);
	Params.AddIgnoredActor(GetWorld()->GetFirstPlayerController()->GetPawn());
	if (GetWorld()->LineTraceSingleByChannel(Hit, From, From + Rotation.Vector() * 3000.0, ECC_Visibility, Params))
	{
		if (const AEclipseWalker* W = Cast<AEclipseWalker>(Hit.GetActor()))
		{
			Session->DamageWalker(W->WalkerId, W->IsHead(Hit.GetComponent()) ? 50 : 25);
		}
	}
}

void AEclipseCombatDirector::SyncWalkers(float Alpha)
{
	const std::vector<Eclipse::Walker>& Walkers = Session->Walkers();
	for (int32 I = 0; I < WalkerActors.Num() && I < int32(Walkers.size()); ++I)
	{
		if (!IsValid(WalkerActors[I]))
		{
			continue;
		}
		const Eclipse::Walker& W = Walkers[I];
		const Eclipse::Vec2 P = W.PreviousPosition + (W.Position - W.PreviousPosition) * Alpha;
		int32 Total = 1;
		if (W.State == Eclipse::WalkerState::Aim) Total = W.Config.AimSteps;
		if (W.State == Eclipse::WalkerState::Swipe) Total = W.Config.SwipeSteps;
		// 앵커 로컬 UE에서 +X가 앞, 요는 X에서 Y로 돈다. 코어의 X에서 Z로 도는 요와 같다.
		const FQuat Facing = FromCore(Anchor.Rotation) * FQuat(FVector::UpVector, W.Yaw);
		WalkerActors[I]->Apply(FromCore(Anchor.PointToWorld({P.X, 0.f, P.Z})), Facing.Rotator(),
			static_cast<EEclipseWalkerState>(W.State), float(W.StateSteps) / Total, W.Stride);
	}
}
