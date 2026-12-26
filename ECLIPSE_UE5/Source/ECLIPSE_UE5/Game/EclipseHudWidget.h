#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "EclipseHudWidget.generated.h"

class AEclipseCombatDirector;

/** 안내 문구, 체력, 개발용 탑뷰. 전투 세션을 읽기만 한다. WBP_CombatTopView의 부모로 쓸 수 있다. */
UCLASS()
class UEclipseHudWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY() TObjectPtr<AEclipseCombatDirector> Director;
	bool bShowTopView = false;

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
		FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	void PaintTopView(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer) const;
};
