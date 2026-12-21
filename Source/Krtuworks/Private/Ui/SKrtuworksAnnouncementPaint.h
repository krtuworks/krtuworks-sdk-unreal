#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

class FKrtuworksAnnouncementPictures;

/**
 * A picture that covers its box (cut to the box's shape, centred) with rounded corners: the window's top corners follow
 * the card, the section's pictures and thumbnails are rounded all round. The raised colour while the picture loads.
 */
class SKrtuworksAnnouncementPicture : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SKrtuworksAnnouncementPicture) {}
	SLATE_ARGUMENT(TSharedPtr<FKrtuworksAnnouncementPictures>, Pictures)
	SLATE_ARGUMENT(FString, Id)
	/** Top left, top right, bottom right, bottom left. */
	SLATE_ARGUMENT(FVector4, Radii)
	SLATE_ARGUMENT(FLinearColor, Placeholder)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle&, bool) const override;

private:
	TSharedPtr<FKrtuworksAnnouncementPictures> Pictures;
	FString Id;
	FVector4 Radii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
	FLinearColor Placeholder = FLinearColor::Transparent;
};

/** The soft shadow under a card: rounded layers that fade outwards, a little lower than the card. */
class SKrtuworksCardShadow : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SKrtuworksCardShadow) {}
	SLATE_ARGUMENT(float, Radius)
	SLATE_ARGUMENT(float, Strength)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle&, bool) const override;

private:
	float Radius = 0.0f;
	float Strength = 0.5f;
};
