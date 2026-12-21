#include "KrtuworksAnnouncementInboxDraw.h"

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
using KrtuworksAnnouncementParts::PictureBox;
using KrtuworksAnnouncementParts::Rule;
using KrtuworksAnnouncementParts::ShortDate;
using KrtuworksAnnouncementParts::SpacedText;
using KrtuworksConvert::ToFString;
using KrtuworksUiScale::U;

namespace
{
	/** The section's width. */
	float InboxWidth()
	{
		return U(500.0f);
	}

	/** Whether an announcement's picture is there to show (or still coming). */
	bool HasInboxPicture(const FKrtuworksInboxView& View, const krtu::AnnouncementItem& Item)
	{
		const TOptional<FKrtuworksAnnouncementPictures::EState> Picture = View.Pictures->StateOf(Item);
		return Picture.IsSet() && Picture.GetValue() != FKrtuworksAnnouncementPictures::EState::Failed;
	}

	/** The title bar: Back when one announcement is open, the title, the close button. */
	TSharedRef<SWidget> InboxHead(const FKrtuworksInboxView& View)
	{
		const FKrtuworksUiTheme& Theme = View.Look->Theme;
		const TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox);
		const float Icon = U(40.0f);
		if (View.OpenedAt >= 0)
		{
			Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.0f, 0.0f, U(6.0f), 0.0f))
				[SNew(SKrtuworksRoundButton).Theme(Theme).Size(Icon).OnPressed(View.OnBack)
					[SNew(SKrtuworksIcon).Icon(EKrtuworksIcon::Previous).Size(U(20.0f)).Color(Theme.Text)]];
		}
		Head->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[KrtuworksParts::Text(Theme, View.Look->Text("ann.title"), 18, Theme.Text, true)];
		Head->AddSlot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SKrtuworksRoundButton).Theme(Theme).Size(Icon).OnPressed(View.OnClose)
				[View.bPad ? Glyph(Theme, TEXT("B")) : StaticCastSharedRef<SWidget>(SNew(SKrtuworksIcon).Icon(EKrtuworksIcon::Close).Size(U(20.0f)).Color(Theme.Text))]];
		return SNew(SBox).MinDesiredHeight(U(64.0f)).VAlign(VAlign_Center).Padding(FMargin(View.OpenedAt >= 0 ? U(12.0f) : U(24.0f), U(12.0f), U(12.0f), U(12.0f)))[Head];
	}

	/** The band over a kept copy: "May be out of date". */
	TSharedRef<SWidget> InboxStaleBand(const FKrtuworksInboxView& View)
	{
		const FKrtuworksUiTheme& Theme = View.Look->Theme;
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Theme.Raised).Padding(FMargin(U(24.0f), U(10.0f)))
			[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.0f, 0.0f, U(10.0f), 0.0f))[SNew(SKrtuworksIcon).Icon(EKrtuworksIcon::Offline).Size(U(18.0f)).Color(Theme.Muted)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[KrtuworksParts::Text(Theme, View.Look->Text("ann.stale"), 14, Theme.Muted)]];
	}

	/** The announcement's button and, when it is off, why; the control to focus is the button when it is on. */
	TSharedRef<SWidget> InboxAction(const FKrtuworksInboxView& View, const krtu::AnnouncementItem& Opened, TSharedPtr<SWidget>& Focus)
	{
		const FKrtuworksUiTheme& Theme = View.Look->Theme;
		const FString Id = ToFString(Opened.id);
		const TFunction<void(const FString&)> OnPress = View.OnPress;
		const TSharedRef<SVerticalBox> Action = SNew(SVerticalBox);
		const TSharedRef<SKrtuworksButton> Primary = SNew(SKrtuworksButton)
														 .Theme(Theme)
														 .Label(ToFString(View.Button->label))
														 .Disabled(View.bOff)
														 .Busy(View.Busy == Id)
														 .Focusable(true)
														 .MinHeight(U(48.0f))
														 .Leading(ButtonLeading(Theme, View.bPad, View.Look->Text("hint.selectButton")))
														 .Trailing(ButtonTrailing(Theme, *View.Button, View.bOff))
														 .OnPressed(FKrtuworksPress::CreateLambda([OnPress, Id]() { OnPress(Id); }));
		Action->AddSlot().AutoHeight()[Primary];
		if (View.bOff)
		{
			Action->AddSlot().AutoHeight().Padding(FMargin(0.0f, U(8.0f), 0.0f, 0.0f))[KrtuworksParts::Text(Theme, View.Look->Text("ann.stale"), 14, Theme.Muted, false, true)];
		}
		else
		{
			Focus = Primary;
		}
		return Action;
	}

	/** One announcement in full: its picture, title, date and text, then its button. */
	void AddInboxOpened(const TSharedRef<SVerticalBox>& Column, const FKrtuworksInboxView& View, TSharedPtr<SWidget>& Focus)
	{
		const FKrtuworksUiTheme& Theme = View.Look->Theme;
		const krtu::AnnouncementItem& Opened = View.Items[View.OpenedAt];
		const bool bPicture = HasInboxPicture(View, Opened);
		const TSharedRef<SVerticalBox> Words = SNew(SVerticalBox);
		if (bPicture)
		{
			const float Corner = U(12.0f);
			const TFunction<float()> ScreenHeight = View.ScreenHeight;
			Words->AddSlot().AutoHeight().Padding(FMargin(0.0f, U(20.0f), 0.0f, U(18.0f)))
				[PictureBox(Theme, Opened, View.Pictures, InboxWidth() - U(48.0f) - 2.0f, [ScreenHeight]() { return 0.26f * ScreenHeight(); }, FVector4(Corner, Corner, Corner, Corner))];
		}
		Words->AddSlot().AutoHeight().Padding(FMargin(0.0f, bPicture ? 0.0f : U(20.0f), 0.0f, U(6.0f)))[KrtuworksParts::Text(Theme, ToFString(Opened.title), 20, Theme.Text, true)];
		Words->AddSlot().AutoHeight().Padding(FMargin(0.0f, 0.0f, 0.0f, U(12.0f)))[SpacedText(Theme, ShortDate(Opened.startsAt), 14, Theme.Muted)];
		Words->AddSlot().AutoHeight()[SpacedText(Theme, ToFString(Opened.body), 15, Theme.Text)];
		Column->AddSlot().FillHeight(1.0f)[SNew(SScrollBox) + SScrollBox::Slot().Padding(FMargin(U(24.0f), 0.0f, U(24.0f), U(24.0f)))[Words]];
		if (View.Button)
		{
			const TSharedRef<SWidget> Action = InboxAction(View, Opened, Focus);
			Column->AddSlot().AutoHeight()[Rule(Theme)];
			Column->AddSlot().AutoHeight().Padding(FMargin(U(24.0f), U(14.0f), U(24.0f), U(18.0f)))[Action];
		}
	}

	/** A row's picture, or the megaphone on the raised colour when it has none. */
	TSharedRef<SWidget> InboxThumb(const FKrtuworksInboxView& View, const krtu::AnnouncementItem& Item)
	{
		const FKrtuworksUiTheme& Theme = View.Look->Theme;
		const FString Id = ToFString(Item.id);
		const float Thumb = U(8.0f);
		return HasInboxPicture(View, Item)
			? StaticCastSharedRef<SWidget>(SNew(SKrtuworksAnnouncementPicture).Pictures(View.Pictures).Id(Id).Radii(FVector4(Thumb, Thumb, Thumb, Thumb)).Placeholder(Theme.Raised))
			: StaticCastSharedRef<SWidget>(SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SKrtuworksAnnouncementPicture).Radii(FVector4(Thumb, Thumb, Thumb, Thumb)).Placeholder(Theme.Raised)]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SKrtuworksIcon).Icon(EKrtuworksIcon::Megaphone).Size(U(20.0f)).Color(Theme.Muted)]);
	}

	/** One row of the list: the picture, the title (bold while unread), the date and the unread dot. */
	TSharedRef<SKrtuworksListRow> InboxRow(const FKrtuworksInboxView& View, const krtu::AnnouncementItem& Item, const TSharedRef<FSlateBrush>& DotBrush)
	{
		const FKrtuworksUiTheme& Theme = View.Look->Theme;
		const FString Id = ToFString(Item.id);
		const bool bUnread = !View.Read.Contains(Id);
		const TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(U(72.0f)).HeightOverride(U(44.0f))[InboxThumb(View, Item)]];
		Line->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(FMargin(U(14.0f), 0.0f))
			[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).MaxDesiredHeight(U(44.0f)).Clipping(EWidgetClipping::ClipToBounds)[SpacedText(Theme, ToFString(Item.title), 15, Theme.Text, bUnread)]]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, U(2.0f), 0.0f, 0.0f))[SpacedText(Theme, ShortDate(Item.startsAt), 14, Theme.Muted)]];
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(U(9.0f)).HeightOverride(U(9.0f)).Visibility(bUnread ? EVisibility::Visible : EVisibility::Hidden)
					[SNew(SBorder).BorderImage_Lambda([DotBrush]() { return &*DotBrush; })]];
		const TFunction<void(const FString&)> OnOpenItem = View.OnOpenItem;
		return SNew(SKrtuworksListRow).Theme(Theme).Mark(Mark(Theme)).ByKeys(View.ByKeys).OnPressed(FKrtuworksPress::CreateLambda([OnOpenItem, Id]() { OnOpenItem(Id); }))[Line];
	}

	/** The list of announcements; the row to focus is the one the player came back from, else the first. */
	void AddInboxList(const TSharedRef<SVerticalBox>& Column, const FKrtuworksInboxView& View, TSharedPtr<SWidget>& Focus)
	{
		const TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		const TSharedRef<FSlateBrush> DotBrush = MakeBrush(Mark(View.Look->Theme), U(4.5f));
		for (const krtu::AnnouncementItem& Item : View.Items)
		{
			const TSharedRef<SKrtuworksListRow> Row = InboxRow(View, Item, DotBrush);
			if (!Focus.IsValid() || ToFString(Item.id) == View.LastRow)
			{
				Focus = Row;
			}
			List->AddSlot().AutoHeight()[Row];
		}
		Column->AddSlot().FillHeight(1.0f)[SNew(SScrollBox) + SScrollBox::Slot().Padding(FMargin(0.0f, U(6.0f)))[List]];
	}

	/** The box over the dimmed backdrop: the shadow and `Column`; `bBare` (nothing to list) has no minimum height. */
	TSharedRef<SWidget> InboxFrame(const FKrtuworksInboxView& View, const TSharedRef<SVerticalBox>& Column, bool bBare)
	{
		const FKrtuworksUiTheme& Theme = View.Look->Theme;
		const TSharedRef<FSlateBrush> BoxBrush = MakeBrush(Theme.Surface, Theme.Radius, Theme.Line, 1.0f);
		const TFunction<float()> ScreenHeight = View.ScreenHeight;
		return SNew(SKrtuworksScaled).Look(View.Look)
			[SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(Theme.Backdrop)
					.Padding(FMargin(U(16.0f)))
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[SNew(SBox)
							.WidthOverride(InboxWidth())
							.MinDesiredHeight(bBare ? 0.0f : U(420.0f))
							.MaxDesiredHeight_Lambda([ScreenHeight]() { return FMath::Max(U(120.0f), FMath::Min(U(540.0f), ScreenHeight() - U(32.0f))); })
							[SNew(SOverlay)
								+ SOverlay::Slot()[SNew(SKrtuworksCardShadow).Radius(Theme.Radius).Strength(IsDark(Theme) ? 0.6f : 0.35f)]
								+ SOverlay::Slot()[SNew(SBorder).BorderImage_Lambda([BoxBrush]() { return &*BoxBrush; }).Padding(1.0f)[Column]]]]];
	}
}

FKrtuworksInboxBuilt KrtuworksAnnouncementInboxDraw::Build(const FKrtuworksInboxView& View)
{
	const FKrtuworksUiTheme& Theme = View.Look->Theme;
	const TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
	Column->AddSlot().AutoHeight()[InboxHead(View)];
	Column->AddSlot().AutoHeight()[Rule(Theme)];
	if (View.bShowStale)
	{
		Column->AddSlot().AutoHeight()[InboxStaleBand(View)];
		Column->AddSlot().AutoHeight()[Rule(Theme)];
	}
	TSharedPtr<SWidget> Focus;
	if (View.OpenedAt >= 0)
	{
		AddInboxOpened(Column, View, Focus);
	}
	else if (View.Items.empty())
	{
		Column->AddSlot().FillHeight(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[SNew(SBox).Padding(FMargin(U(24.0f), U(48.0f)))[KrtuworksParts::Text(Theme, View.Look->Text("ann.empty"), 15, Theme.Muted, false, true)]];
	}
	else
	{
		AddInboxList(Column, View, Focus);
	}
	return FKrtuworksInboxBuilt{InboxFrame(View, Column, View.OpenedAt < 0 && View.Items.empty()), Focus};
}
