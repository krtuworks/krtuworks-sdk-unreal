#include "KrtuworksAnnouncementWindowDraw.h"

#include "KrtuworksAnnouncementParts.h"
#include "KrtuworksAnnouncementPictures.h"
#include "KrtuworksConvert.h"
#include "KrtuworksUiScale.h"
#include "SKrtuworksAnnouncementControls.h"
#include "SKrtuworksAnnouncementPaint.h"
#include "SKrtuworksIcon.h"
#include "SKrtuworksParts.h"
#include "Styling/CoreStyle.h"
#include "Ui/KrtuworksUiLook.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

using KrtuworksAnnouncementParts::ButtonLeading;
using KrtuworksAnnouncementParts::ButtonTrailing;
using KrtuworksAnnouncementParts::Glyph;
using KrtuworksAnnouncementParts::IsDark;
using KrtuworksAnnouncementParts::MakeBrush;
using KrtuworksAnnouncementParts::Mark;
using KrtuworksAnnouncementParts::DotOff;
using KrtuworksAnnouncementParts::PictureBox;
using KrtuworksAnnouncementParts::Problem;
using KrtuworksAnnouncementParts::SpacedText;
using KrtuworksAnnouncementParts::WithAlpha;
using KrtuworksConvert::ToFString;
using KrtuworksUiScale::U;

namespace
{
	/** The window's width. */
	float WindowWidth()
	{
		return U(400.0f);
	}

	/** The page's picture, when it has one that is not given up, across the top of the card. */
	bool AddWindowPicture(const TSharedRef<SVerticalBox>& Column, const FKrtuworksWindowView& View, const krtu::AnnouncementItem& Item)
	{
		const FKrtuworksUiTheme& Theme = View.Look->Theme;
		for (const krtu::AnnouncementItem& Other : View.Items)
		{
			View.Pictures->StateOf(Other);
		}
		const TOptional<FKrtuworksAnnouncementPictures::EState> Picture = View.Pictures->StateOf(Item);
		const bool bPicture = Picture.IsSet() && Picture.GetValue() != FKrtuworksAnnouncementPictures::EState::Failed;
		if (bPicture)
		{
			const float Corner = FMath::Max(0.0f, Theme.Radius - 1.0f);
			const TFunction<float()> ScreenHeight = View.ScreenHeight;
			Column->AddSlot().AutoHeight()[PictureBox(Theme, Item, View.Pictures, WindowWidth() - 2.0f, [ScreenHeight]() { return 0.32f * ScreenHeight(); }, FVector4(Corner, Corner, 0.0f, 0.0f))];
		}
		return bPicture;
	}

	/** The page's title and text, scrolling inside the card when long. */
	void AddWindowWords(const TSharedRef<SVerticalBox>& Column, const FKrtuworksWindowView& View, const krtu::AnnouncementItem& Item, bool bPicture)
	{
		const FKrtuworksUiTheme& Theme = View.Look->Theme;
		const bool bSingle = View.Items.size() == 1;
		const float TextBottom = View.Button ? 4.0f : (bSingle ? U(24.0f) : U(6.0f));
		const TSharedRef<SVerticalBox> Words = SNew(SVerticalBox);
		Words->AddSlot().AutoHeight().Padding(FMargin(0.0f, 0.0f, bPicture ? 0.0f : U(40.0f), U(8.0f)))[KrtuworksParts::Text(Theme, ToFString(Item.title), 20, Theme.Text, true)];
		Words->AddSlot().AutoHeight()[SpacedText(Theme, ToFString(Item.body), 15, Theme.Text)];
		Column->AddSlot().FillHeight(1.0f)[SNew(SScrollBox) + SScrollBox::Slot().Padding(FMargin(U(24.0f), bPicture ? U(20.0f) : U(24.0f), U(24.0f), TextBottom))[Words]];
	}

	/** The page's one button, with the stale line under it when it is off. */
	void AddWindowAction(const TSharedRef<SVerticalBox>& Column, const FKrtuworksWindowView& View, const krtu::AnnouncementItem& Item)
	{
		const FKrtuworksUiTheme& Theme = View.Look->Theme;
		const bool bSingle = View.Items.size() == 1;
		const bool bBusy = View.Busy == ToFString(Item.id);
		const TSharedRef<SVerticalBox> Action = SNew(SVerticalBox);
		Action->AddSlot().AutoHeight()
			[SNew(SKrtuworksButton)
					.Theme(Theme)
					.Label(ToFString(View.Button->label))
					.Disabled(View.bOff)
					.Busy(bBusy)
					.Focusable(false)
					.MinHeight(U(48.0f))
					.Leading(ButtonLeading(Theme, View.bPad, View.Look->Text("hint.selectButton")))
					.Trailing(ButtonTrailing(Theme, *View.Button, View.bOff))
					.OnPressed(View.OnPress)];
		if (View.bOff)
		{
			Action->AddSlot().AutoHeight().Padding(FMargin(0.0f, U(8.0f), 0.0f, 0.0f))[KrtuworksParts::Text(Theme, View.Look->Text("ann.stale"), 14, Theme.Muted, false, true)];
		}
		Column->AddSlot().AutoHeight().Padding(FMargin(U(24.0f), U(14.0f), U(24.0f), bSingle ? U(24.0f) : 0.0f))[Action];
	}

	/** A round arrow to the page `To` (the shoulder button's glyph for a controller); hidden when there is no such page. */
	TSharedRef<SWidget> WindowArrow(const FKrtuworksWindowView& View, EKrtuworksIcon Icon, const TCHAR* PadLabel, int32 To, bool bShown)
	{
		const FKrtuworksUiTheme& Theme = View.Look->Theme;
		const FLinearColor ArrowLine = View.bPad ? FLinearColor::Transparent : Theme.Line;
		const TSharedRef<SWidget> Symbol = View.bPad ? Glyph(Theme, PadLabel) : StaticCastSharedRef<SWidget>(SNew(SKrtuworksIcon).Icon(Icon).Size(U(22.0f)).Color(Theme.Text));
		const TFunction<void(int32)> OnGo = View.OnGo;
		return SNew(SBox).Visibility(bShown ? EVisibility::Visible : EVisibility::Hidden)
			[SNew(SKrtuworksRoundButton).Theme(Theme).Size(U(44.0f)).Outline(ArrowLine).OnPressed(FKrtuworksPress::CreateLambda([OnGo, To]() { OnGo(To); }))[Symbol]];
	}

	/** The row under the page: the arrows and a dot per page. */
	void AddWindowPager(const TSharedRef<SVerticalBox>& Column, const FKrtuworksWindowView& View)
	{
		const FKrtuworksUiTheme& Theme = View.Look->Theme;
		const TSharedRef<SHorizontalBox> Dots = SNew(SHorizontalBox);
		for (int32 Index = 0; Index < static_cast<int32>(View.Items.size()); ++Index)
		{
			const bool bOn = Index == View.At;
			const TSharedRef<FSlateBrush> Dot = MakeBrush(bOn ? Mark(Theme) : DotOff(Theme), U(4.0f));
			Dots->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(U(3.0f), 0.0f))
				[SNew(SBox).WidthOverride(bOn ? U(22.0f) : U(8.0f)).HeightOverride(U(8.0f))[SNew(SBorder).BorderImage_Lambda([Dot]() { return &*Dot; })]];
		}
		Column->AddSlot().AutoHeight().Padding(FMargin(U(12.0f), U(14.0f), U(12.0f), U(12.0f)))
			[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[WindowArrow(View, EKrtuworksIcon::Previous, TEXT("LB"), View.At - 1, View.At > 0)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[Dots]
				+ SHorizontalBox::Slot().AutoWidth()[WindowArrow(View, EKrtuworksIcon::Next, TEXT("RB"), View.At + 1, View.At < static_cast<int32>(View.Items.size()) - 1)]];
	}

	/** The card over the dimmed backdrop: its shadow, `Column` and the close button in the corner. */
	TSharedRef<SWidget> WindowFrame(const FKrtuworksWindowView& View, const TSharedRef<SVerticalBox>& Column)
	{
		const FKrtuworksUiTheme& Theme = View.Look->Theme;
		const TSharedRef<FSlateBrush> WindowBrush = MakeBrush(Theme.Surface, Theme.Radius, Theme.Line, 1.0f);
		const TSharedRef<SWidget> CloseSymbol = View.bPad ? Glyph(Theme, TEXT("B")) : StaticCastSharedRef<SWidget>(SNew(SKrtuworksIcon).Icon(EKrtuworksIcon::Close).Size(U(20.0f)).Color(Theme.Text));
		const TFunction<float()> ScreenHeight = View.ScreenHeight;
		return SNew(SKrtuworksScaled).Look(View.Look)
			[SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(Theme.Backdrop)
					.Padding(FMargin(U(16.0f)))
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[SNew(SBox)
							.WidthOverride(WindowWidth())
							.MaxDesiredHeight_Lambda([ScreenHeight]() { return FMath::Max(U(120.0f), ScreenHeight() - U(32.0f)); })
							[SNew(SOverlay)
								+ SOverlay::Slot()[SNew(SKrtuworksCardShadow).Radius(Theme.Radius).Strength(IsDark(Theme) ? 0.6f : 0.35f)]
								+ SOverlay::Slot()[SNew(SBorder).BorderImage_Lambda([WindowBrush]() { return &*WindowBrush; }).Padding(1.0f)
									[SNew(SOverlay) + SOverlay::Slot()[Column]
										+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(U(12.0f)))
											  [SNew(SKrtuworksRoundButton).Theme(Theme).Size(U(38.0f)).Fill(WithAlpha(IsDark(Theme) ? Theme.Raised : Theme.Surface, 0.94f)).Outline(Theme.Line).OnPressed(View.OnClose)[CloseSymbol]]]]]]];
	}
}

TSharedRef<SWidget> KrtuworksAnnouncementWindowDraw::Build(const FKrtuworksWindowView& View)
{
	const krtu::AnnouncementItem& Item = View.Items[View.At];
	const TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
	const bool bPicture = AddWindowPicture(Column, View, Item);
	AddWindowWords(Column, View, Item, bPicture);
	if (View.Button)
	{
		AddWindowAction(Column, View, Item);
	}
	if (!View.Notice.IsEmpty())
	{
		Column->AddSlot().AutoHeight().Padding(FMargin(U(16.0f), U(14.0f), U(16.0f), 0.0f))[Problem(View.Look->Theme, View.Notice)];
	}
	if (View.Items.size() != 1)
	{
		AddWindowPager(Column, View);
	}
	return WindowFrame(View, Column);
}
