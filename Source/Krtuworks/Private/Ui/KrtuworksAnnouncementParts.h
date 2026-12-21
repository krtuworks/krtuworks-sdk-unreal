#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCore/Types.h"
#include "KrtuworksSettings.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SWidget.h"

#include <string>

class FKrtuworksAnnouncementPictures;

/** The small pieces both announcement screens are built from; every colour and corner comes from the theme. */
namespace KrtuworksAnnouncementParts
{
	TSharedRef<FSlateBrush> MakeBrush(const FLinearColor& Fill, float Radius, const FLinearColor& Outline = FLinearColor::Transparent, float OutlineWidth = 0.0f);

	/** An https button opens in the browser; a deep link is the game's to follow. */
	void OpenTarget(const krtu::AnnouncementAction& Action);

	/** The month and day, as the web screens show it ("Dec 4"). */
	FString ShortDate(const std::string& Iso);

	/** Text with the web screens' one-and-a-half line spacing (bodies, list rows, dates). */
	TSharedRef<SWidget> SpacedText(const FKrtuworksUiTheme& Theme, const FString& Text, int32 Size, const FLinearColor& Color, bool bBold = false);

	bool IsDark(const FKrtuworksUiTheme& Theme);

	/** The current dot, the unread dot and the focus ring: the accent on dark, the text colour on light. */
	FLinearColor Mark(const FKrtuworksUiTheme& Theme);

	FLinearColor DotOff(const FKrtuworksUiTheme& Theme);

	FLinearColor WithAlpha(const FLinearColor& Color, float Alpha);

	/** A controller glyph: a pill in the text colour, or in the accent's ink on an accent button. */
	TSharedRef<SWidget> Glyph(const FKrtuworksUiTheme& Theme, const FString& Text, bool bOnAccent = false);

	/** The line that says a page went away: a soft danger band with its mark. */
	TSharedRef<SWidget> Problem(const FKrtuworksUiTheme& Theme, const FString& Text);

	/** A thin rule between the parts of a box. */
	TSharedRef<SWidget> Rule(const FKrtuworksUiTheme& Theme);

	/** The picture of an announcement at `Width`, no taller than `MaxHeight()`: the picture covers the box. */
	TSharedRef<SWidget> PictureBox(const FKrtuworksUiTheme& Theme, const krtu::AnnouncementItem& Item, const TSharedPtr<FKrtuworksAnnouncementPictures>& Pictures, float Width,
		const TFunction<float()>& MaxHeight, const FVector4& Radii);

	/** An announcement button's label marks: the controller's A before it, the "opens a page" mark after a web link. */
	TSharedPtr<SWidget> ButtonLeading(const FKrtuworksUiTheme& Theme, bool bPad, const FString& Label);
	TSharedPtr<SWidget> ButtonTrailing(const FKrtuworksUiTheme& Theme, const krtu::AnnouncementButton& Button, bool bOff);

	/** One-shot focus on the next frame, once the rebuilt widget has joined the window's layout. */
	void FocusNextFrame(const TWeakPtr<SWidget>& Target);
}
