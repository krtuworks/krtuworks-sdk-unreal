#include "KrtuworksAnnouncementParts.h"

#include "Containers/Ticker.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformProcess.h"
#include "KrtuworksAnnouncementPictures.h"
#include "KrtuworksConvert.h"
#include "KrtuworksUiScale.h"
#include "Misc/DateTime.h"
#include "SKrtuworksAnnouncementPaint.h"
#include "SKrtuworksIcon.h"
#include "SKrtuworksParts.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using KrtuworksConvert::ToFString;
using KrtuworksUiScale::U;

namespace KrtuworksAnnouncementParts
{
	TSharedRef<FSlateBrush> MakeBrush(const FLinearColor& Fill, float Radius, const FLinearColor& Outline, float OutlineWidth)
	{
		return MakeShared<FSlateBrush>(KrtuworksParts::Rounded(Fill, Radius, Outline, OutlineWidth));
	}

	/** An https button opens in the browser; a deep link is the game's to follow. */
	void OpenTarget(const krtu::AnnouncementAction& Action)
	{
		if (Action.kind == "url" && Action.target.rfind("https://", 0) == 0)
		{
			FPlatformProcess::LaunchURL(*ToFString(Action.target), nullptr, nullptr);
		}
	}

	/** The month and day, as the web screens show it ("Dec 4"). */
	FString ShortDate(const std::string& Iso)
	{
		FDateTime Parsed;
		if (!FDateTime::ParseIso8601(*ToFString(Iso), Parsed))
		{
			return FString();
		}
		return FText::AsDateTime(Parsed, TEXT("MMM d")).ToString();
	}

	/** Text with the web screens' one-and-a-half line spacing (bodies, list rows, dates). */
	TSharedRef<SWidget> SpacedText(const FKrtuworksUiTheme& Theme, const FString& Text, int32 Size, const FLinearColor& Color, bool bBold)
	{
		return SNew(STextBlock).Text(FText::FromString(Text)).Font(KrtuworksParts::Font(Theme, Size, bBold)).ColorAndOpacity(FSlateColor(Color)).AutoWrapText(true).LineHeightPercentage(1.3f);
	}

	bool IsDark(const FKrtuworksUiTheme& Theme)
	{
		return Theme.Surface.GetLuminance() < 0.5f;
	}

	/** The current dot, the unread dot and the focus ring: the accent on dark, the text colour on light. */
	FLinearColor Mark(const FKrtuworksUiTheme& Theme)
	{
		return IsDark(Theme) ? Theme.Accent : Theme.Text;
	}

	FLinearColor DotOff(const FKrtuworksUiTheme& Theme)
	{
		return IsDark(Theme) ? FLinearColor::FromSRGBColor(FColor(0x48, 0x48, 0x4F)) : FLinearColor::FromSRGBColor(FColor(0xD1, 0xD1, 0xD6));
	}

	FLinearColor WithAlpha(const FLinearColor& Color, float Alpha)
	{
		return FLinearColor(Color.R, Color.G, Color.B, Alpha);
	}

	/** A controller glyph: a pill in the text colour, or in the accent's ink on an accent button. */
	TSharedRef<SWidget> Glyph(const FKrtuworksUiTheme& Theme, const FString& Text, bool bOnAccent)
	{
		const TSharedRef<FSlateBrush> Pill = MakeBrush(bOnAccent ? Theme.AccentInk : Theme.Text, U(14.0f));
		return SNew(SBox).MinDesiredWidth(U(28.0f)).HeightOverride(U(28.0f))
			[SNew(SBorder).BorderImage_Lambda([Pill]() { return &*Pill; }).Padding(FMargin(U(8.0f), 0.0f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[SNew(STextBlock).Text(FText::FromString(Text)).Font(KrtuworksParts::Font(Theme, 14, true)).ColorAndOpacity(FSlateColor(bOnAccent ? Theme.Accent : Theme.Surface))]];
	}

	/** The line that says a page went away: a soft danger band with its mark. */
	TSharedRef<SWidget> Problem(const FKrtuworksUiTheme& Theme, const FString& Text)
	{
		const TSharedRef<FSlateBrush> Band = MakeBrush(WithAlpha(Theme.Danger, IsDark(Theme) ? 0.14f : 0.1f), U(12.0f));
		return SNew(SBorder).BorderImage_Lambda([Band]() { return &*Band; }).Padding(FMargin(U(14.0f), U(10.0f)))
			[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.0f, 0.0f, U(10.0f), 0.0f))[SNew(SKrtuworksIcon).Icon(EKrtuworksIcon::Gone).Size(U(18.0f)).Color(Theme.Danger)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[KrtuworksParts::Text(Theme, Text, 14, Theme.Text)]];
	}

	/** A thin rule between the parts of a box. */
	TSharedRef<SWidget> Rule(const FKrtuworksUiTheme& Theme)
	{
		return SNew(SBox).HeightOverride(1.0f)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Theme.Line)];
	}

	/** The picture of an announcement at `Width`, no taller than `MaxHeight()`: the picture covers the box. */
	TSharedRef<SWidget> PictureBox(const FKrtuworksUiTheme& Theme, const krtu::AnnouncementItem& Item, const TSharedPtr<FKrtuworksAnnouncementPictures>& Pictures, float Width,
		const TFunction<float()>& MaxHeight, const FVector4& Radii)
	{
		const float Ratio = Item.image && Item.image->width > 0 ? static_cast<float>(Item.image->height) / static_cast<float>(Item.image->width) : 0.5f;
		return SNew(SBox).HeightOverride_Lambda([Width, Ratio, MaxHeight]() { return FMath::Min(Width * Ratio, MaxHeight()); })
			[SNew(SKrtuworksAnnouncementPicture).Pictures(Pictures).Id(ToFString(Item.id)).Radii(Radii).Placeholder(Theme.Raised)];
	}

	/** An announcement button's label marks: the controller's A before it, the "opens a page" mark after a web link. */
	TSharedPtr<SWidget> ButtonLeading(const FKrtuworksUiTheme& Theme, bool bPad, const FString& Label)
	{
		return bPad ? TSharedPtr<SWidget>(Glyph(Theme, Label, true)) : TSharedPtr<SWidget>();
	}

	TSharedPtr<SWidget> ButtonTrailing(const FKrtuworksUiTheme& Theme, const krtu::AnnouncementButton& Button, bool bOff)
	{
		return Button.kind == "url" ? TSharedPtr<SWidget>(SNew(SKrtuworksIcon).Icon(EKrtuworksIcon::OpensPage).Size(U(16.0f)).Color(bOff ? Theme.Muted : Theme.AccentInk)) : TSharedPtr<SWidget>();
	}

	/** One-shot focus on the next frame, once the rebuilt widget has joined the window's layout. */
	void FocusNextFrame(const TWeakPtr<SWidget>& Target)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Target](float) {
			if (const TSharedPtr<SWidget> Held = Target.Pin())
			{
				if (FSlateApplication::IsInitialized())
				{
					FSlateApplication::Get().SetUserFocus(0, Held, EFocusCause::SetDirectly);
				}
			}
			return false;
		}));
	}
}
