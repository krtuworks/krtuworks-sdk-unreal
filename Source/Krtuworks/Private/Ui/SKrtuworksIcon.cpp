#include "SKrtuworksIcon.h"

#include "Rendering/DrawElements.h"

namespace
{
	struct FOutline
	{
		/** The stroke width, in the same 24 units as the points. */
		float Width;
		TArray<TArray<FVector2f>> Strokes;
	};

	FOutline OutlineOf(EKrtuworksIcon Icon)
	{
		switch (Icon)
		{
			case EKrtuworksIcon::Close:
				return {2.2f, {
					{{6.00f, 6.00f}, {18.00f, 18.00f}},
					{{18.00f, 6.00f}, {6.00f, 18.00f}},
				}};
			case EKrtuworksIcon::Previous:
				return {2.2f, {
					{{15.00f, 5.00f}, {8.00f, 12.00f}, {15.00f, 19.00f}},
				}};
			case EKrtuworksIcon::Next:
				return {2.2f, {
					{{9.00f, 5.00f}, {16.00f, 12.00f}, {9.00f, 19.00f}},
				}};
			case EKrtuworksIcon::OpensPage:
				return {2.0f, {
					{{14.00f, 5.00f}, {19.00f, 5.00f}, {19.00f, 10.00f}},
					{{19.00f, 5.00f}, {11.00f, 13.00f}},
					{{17.00f, 14.00f}, {17.00f, 18.00f}, {16.92f, 18.38f}, {16.71f, 18.71f}, {16.38f, 18.92f}, {16.00f, 19.00f}, {6.00f, 19.00f}, {5.62f, 18.92f}, {5.29f, 18.71f}, {5.08f, 18.38f}, {5.00f, 18.00f}, {5.00f, 8.00f}, {5.08f, 7.62f}, {5.29f, 7.29f}, {5.62f, 7.08f}, {6.00f, 7.00f}, {10.00f, 7.00f}},
				}};
			case EKrtuworksIcon::Offline:
				return {2.0f, {
					{{3.00f, 3.00f}, {21.00f, 21.00f}},
					{{8.50f, 8.60f}, {8.27f, 8.77f}, {8.04f, 8.96f}, {7.83f, 9.15f}, {7.63f, 9.36f}, {7.43f, 9.58f}, {7.25f, 9.80f}, {7.07f, 10.03f}, {6.91f, 10.27f}, {6.76f, 10.52f}, {6.63f, 10.78f}, {6.50f, 11.04f}, {6.39f, 11.31f}, {6.29f, 11.58f}, {6.21f, 11.86f}, {6.13f, 12.14f}, {6.08f, 12.42f}, {6.03f, 12.71f}, {6.00f, 13.00f}, {5.08f, 13.33f}, {4.26f, 13.88f}, {3.61f, 14.61f}, {3.15f, 15.47f}, {2.91f, 16.42f}, {2.91f, 17.40f}, {3.15f, 18.35f}, {3.62f, 19.22f}, {4.28f, 19.94f}, {5.10f, 20.48f}, {6.02f, 20.81f}, {7.00f, 20.90f}, {17.50f, 20.90f}},
					{{12.00f, 6.00f}, {12.44f, 6.02f}, {12.88f, 6.07f}, {13.32f, 6.15f}, {13.75f, 6.27f}, {14.16f, 6.42f}, {14.57f, 6.59f}, {14.96f, 6.80f}, {15.34f, 7.04f}, {15.69f, 7.30f}, {16.03f, 7.59f}, {16.35f, 7.90f}, {16.64f, 8.23f}, {16.90f, 8.59f}, {17.14f, 8.96f}, {17.35f, 9.35f}, {17.53f, 9.76f}, {17.68f, 10.17f}, {17.80f, 10.60f}, {18.26f, 10.76f}, {18.70f, 10.97f}, {19.12f, 11.23f}, {19.50f, 11.54f}, {19.85f, 11.88f}, {20.17f, 12.26f}, {20.43f, 12.67f}, {20.66f, 13.10f}, {20.83f, 13.56f}, {20.95f, 14.04f}, {21.02f, 14.52f}, {21.04f, 15.01f}, {21.00f, 15.50f}, {20.99f, 15.87f}, {20.94f, 16.23f}, {20.87f, 16.58f}, {20.77f, 16.91f}, {20.65f, 17.23f}, {20.49f, 17.54f}, {20.31f, 17.83f}, {20.10f, 18.10f}},
				}};
			case EKrtuworksIcon::Gone:
				return {2.0f, {
					{{21.00f, 12.00f}, {20.89f, 13.41f}, {20.56f, 14.78f}, {20.02f, 16.09f}, {19.28f, 17.29f}, {18.36f, 18.36f}, {17.29f, 19.28f}, {16.09f, 20.02f}, {14.78f, 20.56f}, {13.41f, 20.89f}, {12.00f, 21.00f}, {10.59f, 20.89f}, {9.22f, 20.56f}, {7.91f, 20.02f}, {6.71f, 19.28f}, {5.64f, 18.36f}, {4.72f, 17.29f}, {3.98f, 16.09f}, {3.44f, 14.78f}, {3.11f, 13.41f}, {3.00f, 12.00f}, {3.11f, 10.59f}, {3.44f, 9.22f}, {3.98f, 7.91f}, {4.72f, 6.71f}, {5.64f, 5.64f}, {6.71f, 4.72f}, {7.91f, 3.98f}, {9.22f, 3.44f}, {10.59f, 3.11f}, {12.00f, 3.00f}, {13.41f, 3.11f}, {14.78f, 3.44f}, {16.09f, 3.98f}, {17.29f, 4.72f}, {18.36f, 5.64f}, {19.28f, 6.71f}, {20.02f, 7.91f}, {20.56f, 9.22f}, {20.89f, 10.59f}, {21.00f, 12.00f}},
					{{12.00f, 7.50f}, {12.00f, 13.00f}},
					{{12.60f, 16.50f}, {12.52f, 16.80f}, {12.30f, 17.02f}, {12.00f, 17.10f}, {11.70f, 17.02f}, {11.48f, 16.80f}, {11.40f, 16.50f}, {11.48f, 16.20f}, {11.70f, 15.98f}, {12.00f, 15.90f}, {12.30f, 15.98f}, {12.52f, 16.20f}, {12.60f, 16.50f}},
				}};
			case EKrtuworksIcon::Megaphone:
				return {1.8f, {
					{{4.00f, 10.00f}, {4.00f, 14.00f}, {7.00f, 14.00f}, {14.00f, 18.00f}, {14.00f, 6.00f}, {7.00f, 10.00f}, {4.00f, 10.00f}, {4.00f, 10.00f}},
					{{17.00f, 9.00f}, {17.40f, 9.40f}, {17.73f, 9.86f}, {18.00f, 10.35f}, {18.20f, 10.88f}, {18.31f, 11.44f}, {18.35f, 12.00f}, {18.31f, 12.56f}, {18.20f, 13.12f}, {18.00f, 13.65f}, {17.73f, 14.14f}, {17.40f, 14.60f}, {17.00f, 15.00f}},
				}};
		}
		return {0.0f, {}};
	}
}

void SKrtuworksIcon::Construct(const FArguments& InArgs)
{
	Icon = InArgs._Icon;
	Size = InArgs._Size;
	Color = InArgs._Color;
}

int32 SKrtuworksIcon::OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool) const
{
	const FVector2f Local = AllottedGeometry.GetLocalSize();
	const float Unit = FMath::Min(Local.X, Local.Y) / 24.0f;
	const FVector2f Origin((Local.X - 24.0f * Unit) * 0.5f, (Local.Y - 24.0f * Unit) * 0.5f);
	const FOutline Outline = OutlineOf(Icon);
	const FLinearColor Tint = Color * InWidgetStyle.GetColorAndOpacityTint();
	for (const TArray<FVector2f>& Stroke : Outline.Strokes)
	{
		TArray<FVector2f> Points;
		Points.Reserve(Stroke.Num());
		for (const FVector2f& Point : Stroke)
		{
			Points.Add(Origin + Point * Unit);
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Tint, true, Outline.Width * Unit);
	}
	return LayerId;
}
