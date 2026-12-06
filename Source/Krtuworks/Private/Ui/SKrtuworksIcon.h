#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

/** The line icons of the announcement screens, drawn from their 24-unit outlines (the same shapes as the web screens). */
enum class EKrtuworksIcon : uint8
{
	Close,
	Previous,
	Next,
	OpensPage,
	Offline,
	Gone,
	Megaphone
};

class SKrtuworksIcon : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SKrtuworksIcon)
		: _Icon(EKrtuworksIcon::Close)
		, _Size(20.0f)
		, _Color(FLinearColor::White)
	{
	}
	SLATE_ARGUMENT(EKrtuworksIcon, Icon)
	SLATE_ARGUMENT(float, Size)
	SLATE_ARGUMENT(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Size, Size); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	EKrtuworksIcon Icon = EKrtuworksIcon::Close;
	float Size = 20.0f;
	FLinearColor Color = FLinearColor::White;
};
