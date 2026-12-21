#include "SKrtuworksAnnouncementPaint.h"

#include "KrtuworksAnnouncementPictures.h"
#include "KrtuworksUiScale.h"
#include "Rendering/DrawElements.h"
#include "SKrtuworksParts.h"

using KrtuworksUiScale::U;

void SKrtuworksAnnouncementPicture::Construct(const FArguments& InArgs)
{
	Pictures = InArgs._Pictures;
	Id = InArgs._Id;
	Radii = InArgs._Radii;
	Placeholder = InArgs._Placeholder;
}

int32 SKrtuworksAnnouncementPicture::OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle&, bool) const
{
	const FSlateBrush* Source = Pictures.IsValid() ? Pictures->BrushOf(Id) : nullptr;
	const FVector2f Local = AllottedGeometry.GetLocalSize();
	FSlateBrush Brush;
	if (Source != nullptr && Source->GetResourceObject() != nullptr)
	{
		Brush = *Source;
		const FVector2f Image = Source->GetImageSize();
		if (Image.X > 0.0f && Image.Y > 0.0f && Local.X > 0.0f && Local.Y > 0.0f)
		{
			const float Cover = FMath::Max(Local.X / Image.X, Local.Y / Image.Y);
			const float SeenX = Local.X / (Image.X * Cover);
			const float SeenY = Local.Y / (Image.Y * Cover);
			Brush.SetUVRegion(FBox2f(FVector2f((1.0f - SeenX) * 0.5f, (1.0f - SeenY) * 0.5f), FVector2f((1.0f + SeenX) * 0.5f, (1.0f + SeenY) * 0.5f)));
		}
	}
	else
	{
		Brush = KrtuworksParts::Rounded(FLinearColor::White, 0.0f, FLinearColor::Transparent, 0.0f);
	}
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	// A brush's own colour is not applied by MakeBox: the picture goes in untinted, the placeholder as its colour.
	const bool bPicture = Source != nullptr && Source->GetResourceObject() != nullptr;
	const FLinearColor Tint = bPicture ? FLinearColor::White : Placeholder;
	// The edge blends the fill towards the outline colour even at width 0: the flat placeholder's outline is its
	// own fill (white, tinted like the rest), so its edge shows no lighter ring.
	Brush.OutlineSettings = FSlateBrushOutlineSettings(Radii, FSlateColor(bPicture ? FLinearColor::Transparent : FLinearColor::White), 0.0f);
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), &Brush, ESlateDrawEffect::None, Tint);
	return LayerId;
}

void SKrtuworksCardShadow::Construct(const FArguments& InArgs)
{
	Radius = InArgs._Radius;
	Strength = InArgs._Strength;
}

int32 SKrtuworksCardShadow::OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle&, bool) const
{
	constexpr int32 Layers = 16;
	const FVector2f Local = AllottedGeometry.GetLocalSize();
	const float Spread = U(40.0f);
	const float Drop = U(20.0f);
	for (int32 Layer = Layers; Layer >= 1; --Layer)
	{
		const float Grow = Spread * static_cast<float>(Layer) / Layers;
		const float Alpha = Strength / Layers * (1.0f - static_cast<float>(Layer - 1) / Layers);
		// A brush's own colour is not applied by MakeBox: the colour goes in as the tint.
		const FSlateBrush Brush = KrtuworksParts::Rounded(FLinearColor::White, Radius + Grow, FLinearColor::Transparent, 0.0f);
		const FVector2f Size(Local.X + 2.0f * Grow, Local.Y + 2.0f * Grow);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2f(-Grow, Drop - Grow))), &Brush, ESlateDrawEffect::None, FLinearColor(0.0f, 0.0f, 0.0f, Alpha));
	}
	return LayerId;
}
