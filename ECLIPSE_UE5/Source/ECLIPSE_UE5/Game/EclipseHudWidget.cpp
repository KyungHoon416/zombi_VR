#include "Game/EclipseHudWidget.h"

#include "Game/EclipseCombatDirector.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	const FLinearColor Blue(0.05f, 0.30f, 1.f), Red(0.9f, 0.08f, 0.06f), Green(0.1f, 0.9f, 0.5f);

	void DrawLabel(const FGeometry& G, FSlateWindowElementList& Out, int32 Layer, FVector2D At, const FString& Text, int32 Size, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeText(Out, Layer, G.ToPaintGeometry(FVector2D(900, 60), FSlateLayoutTransform(At)), Text,
			FCoreStyle::GetDefaultFontStyle("Bold", Size), ESlateDrawEffect::None, Color);
	}

	void DrawPath(const FGeometry& G, FSlateWindowElementList& Out, int32 Layer, const TArray<FVector2D>& Points, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, 2.f);
	}

	TArray<FVector2D> Arc(FVector2D Center, float Radius, float From, float To)
	{
		TArray<FVector2D> Points;
		for (int32 I = 0; I <= 32; ++I)
		{
			const float A = FMath::Lerp(From, To, I / 32.f);
			Points.Add(Center + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radius);
		}
		return Points;
	}

	TArray<FVector2D> Sector(FVector2D Center, float Radius, float Yaw, float Half)
	{
		TArray<FVector2D> Points = Arc(Center, Radius, Yaw - Half, Yaw + Half);
		Points.Insert(Center, 0);
		Points.Add(Center);
		return Points;
	}
}

int32 UEclipseHudWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
	FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	Layer = Super::NativePaint(Args, Geometry, Culling, Out, Layer, Style, bParentEnabled) + 1;
	if (!IsValid(Director))
	{
		return Layer;
	}
	const Eclipse::CombatSession& S = Director->GetSession();
	FString Message;
	switch (S.Phase())
	{
	case Eclipse::SessionPhase::NoFloor:
		Message = Director->HasFloorCandidate() ? TEXT("비어 있는 바닥이 맞으면 화면을 누르세요")
			: TEXT("밝은 곳에서 휴대폰으로 바닥을 천천히 비춰 주세요");
		break;
	case Eclipse::SessionPhase::AwaitConfirm: Message = TEXT("화면을 누르면 시작합니다"); break;
	case Eclipse::SessionPhase::TrackingLost: Message = TEXT("위치를 다시 찾고 있습니다. 잠시 멈춰 주변을 비춰 주세요"); break;
	case Eclipse::SessionPhase::AwaitReconfirm: Message = TEXT("위치를 찾았습니다. 주변이 비었으면 화면을 눌러 계속하세요"); break;
	case Eclipse::SessionPhase::Failed: Message = TEXT("전투를 진행할 수 없습니다. 앱을 다시 실행해 주세요"); break;
	case Eclipse::SessionPhase::Running:
		if (S.PlayerHealth() <= 0) Message = TEXT("쓰러졌습니다");
		else if (S.GapHeld()) Message = TEXT("위치를 맞추는 중입니다");
		break;
	}
	const FVector2D Size = Geometry.GetLocalSize();
	DrawLabel(Geometry, Out, Layer, FVector2D(40, Size.Y - 90), Message, 20, FLinearColor::White);
	DrawLabel(Geometry, Out, Layer, FVector2D(40, 40), FString::Printf(TEXT("HP %d"), S.PlayerHealth()), 22, FLinearColor::White);
	if (Director->IsMockInput())
	{
		DrawLabel(Geometry, Out, Layer, FVector2D(40, 80), TEXT("모의 입력 (실측 아님)"), 14, FLinearColor::Yellow);
	}
	DrawPath(Geometry, Out, Layer, Arc(Size * 0.5, 6.f, 0, 2 * PI), FLinearColor::White);
	if (bShowTopView)
	{
		PaintTopView(Geometry, Out, Layer + 1);
	}
	return Layer + 1;
}

void UEclipseHudWidget::PaintTopView(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer) const
{
	const Eclipse::CombatSession& S = Director->GetSession();
	const FVector2D Size = Geometry.GetLocalSize();
	const FVector2D Origin(Size.X * 0.5, Size.Y * 0.6);
	const float Scale = Size.Y * 0.11f; // 1m
	// 플레이어를 가운데 두고 앵커 +X를 위로 그린다
	auto Map = [&](Eclipse::Vec2 P)
	{
		const Eclipse::Vec2 D = P - S.PlayerPosition();
		return Origin + FVector2D(D.Z, -D.X) * Scale;
	};
	auto MapYaw = [](float Yaw) { return Yaw - PI * 0.5f; };

	const Eclipse::SessionConfig& C = S.Config();
	DrawPath(Geometry, Out, Layer, Arc(Map(S.PlayerPosition()), C.Player.Shape.Radius * Scale, 0, 2 * PI), Blue);
	DrawPath(Geometry, Out, Layer, Sector(Map(S.PhonePosition()), 2.5f * Scale, MapYaw(Director->GetCameraYaw()), C.HalfFovH), Blue.CopyWithNewOpacity(0.5f));
	const FVector2D Phone = Map(S.PhonePosition());
	DrawPath(Geometry, Out, Layer, {Phone + FVector2D(0, -7), Phone + FVector2D(7, 0), Phone + FVector2D(0, 7), Phone + FVector2D(-7, 0), Phone + FVector2D(0, -7)}, Green);

	float Y = 130;
	DrawLabel(Geometry, Out, Layer, FVector2D(40, Y), FString::Printf(TEXT("휴대폰과 몸 간격 %.2f m   step %llu"), S.Gap(), S.StepNumber()), 14, Green);
	for (const Eclipse::Walker& W : S.Walkers())
	{
		if (W.State == Eclipse::WalkerState::Dead)
		{
			continue;
		}
		const FVector2D At = Map(W.Position);
		DrawPath(Geometry, Out, Layer, Arc(At, W.Config.Shape.Radius * Scale, 0, 2 * PI), Red);
		DrawPath(Geometry, Out, Layer, Sector(At, W.Config.StrikeDistance * Scale, MapYaw(W.Yaw), W.Config.StrikeAngle), Red.CopyWithNewOpacity(0.5f));
		if (W.PlayerContact.Touching)
		{
			DrawPath(Geometry, Out, Layer, Arc(Map(Eclipse::Ground(W.PlayerContact.Point)), 4.f, 0, 2 * PI), FLinearColor::Yellow);
		}
		Y += 26;
		DrawLabel(Geometry, Out, Layer, FVector2D(40, Y), FString::Printf(TEXT("#%u %s  %.2f m  HP %d"), W.Id,
			ANSI_TO_TCHAR(Eclipse::ToString(W.State)), W.Sense.Distance, W.Health), 14, Red);
	}
}
