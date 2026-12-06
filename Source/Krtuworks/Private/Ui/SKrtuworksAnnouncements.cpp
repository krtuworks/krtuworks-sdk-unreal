#include "SKrtuworksAnnouncements.h"

#include <optional>

#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "KrtuworksConvert.h"
#include "KrtuworksRemoteImage.h"
#include "KrtuworksUiScale.h"
#include "Misc/DateTime.h"
#include "SKrtuworksIcon.h"
#include "SKrtuworksParts.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SLeafWidget.h"
#include "Styling/CoreStyle.h"
#include "Ui/KrtuworksUiLook.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;
using KrtuworksUiScale::U;

namespace
{
	/** A press of A or Enter this soon after the window appears is ignored (a player still mashing through the splash). */
	constexpr double InputGuardSeconds = 0.5;

	TSharedRef<FSlateBrush> MakeBrush(const FLinearColor& Fill, float Radius, const FLinearColor& Outline = FLinearColor::Transparent, float OutlineWidth = 0.0f)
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

	bool IsAcceptKey(const FKey& Key)
	{
		return Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom || Key == EKeys::Virtual_Accept;
	}

	bool IsBackKey(const FKey& Key)
	{
		return Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Virtual_Back;
	}

	bool IsNextKey(const FKey& Key)
	{
		return Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_RightShoulder;
	}

	bool IsPreviousKey(const FKey& Key)
	{
		return Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftShoulder;
	}

	/** The player's first contact with a screen: the key row, or a gamepad, decides which glyphs the buttons carry. */
	bool IsFromGamepad(const FKeyEvent& Event)
	{
		return Event.GetKey().IsGamepadKey();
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
	TSharedRef<SWidget> SpacedText(const FKrtuworksUiTheme& Theme, const FString& Text, int32 Size, const FLinearColor& Color, bool bBold = false)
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
	TSharedRef<SWidget> Glyph(const FKrtuworksUiTheme& Theme, const FString& Text, bool bOnAccent = false)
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

	/** A round symbol button (close, arrows, back): a circle that shows the raised colour under the pointer. */
	class SRoundButton : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SRoundButton)
			: _Size(40.0f)
			, _Fill(FLinearColor::Transparent)
			, _Outline(FLinearColor::Transparent)
		{
		}
		SLATE_ARGUMENT(FKrtuworksUiTheme, Theme)
		SLATE_ARGUMENT(float, Size)
		SLATE_ARGUMENT(FLinearColor, Fill)
		SLATE_ARGUMENT(FLinearColor, Outline)
		SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_EVENT(FKrtuworksPress, OnPressed)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			const float Radius = InArgs._Size * 0.5f;
			const float Width = InArgs._Outline.A > 0.0f ? 1.0f : 0.0f;
			Normal = KrtuworksParts::Rounded(InArgs._Fill, Radius, InArgs._Outline, Width);
			Hovered = KrtuworksParts::Rounded(InArgs._Theme.Raised, Radius, InArgs._Outline, Width);
			OnPressed = InArgs._OnPressed;
			ChildSlot[SNew(SBox).WidthOverride(InArgs._Size).HeightOverride(InArgs._Size)
				[SNew(SBorder).BorderImage_Lambda([this]() { return IsHovered() ? &Hovered : &Normal; }).Padding(0.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[InArgs._Content.Widget]]];
		}

		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& MouseEvent) override
		{
			return MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton ? FReply::Handled() : FReply::Unhandled();
		}

		virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& MouseEvent) override
		{
			if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && IsHovered())
			{
				OnPressed.ExecuteIfBound();
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}

	private:
		FSlateBrush Normal;
		FSlateBrush Hovered;
		FKrtuworksPress OnPressed;
	};

	/**
	 * A picture that covers its box (cut to the box's shape, centred) with rounded corners: the window's top corners follow
	 * the card, the section's pictures and thumbnails are rounded all round. The raised colour while the picture loads.
	 */
	class SPicture : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPicture) {}
		SLATE_ARGUMENT(TSharedPtr<FKrtuworksAnnouncementPictures>, Pictures)
		SLATE_ARGUMENT(FString, Id)
		/** Top left, top right, bottom right, bottom left. */
		SLATE_ARGUMENT(FVector4, Radii)
		SLATE_ARGUMENT(FLinearColor, Placeholder)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Pictures = InArgs._Pictures;
			Id = InArgs._Id;
			Radii = InArgs._Radii;
			Placeholder = InArgs._Placeholder;
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle&, bool) const override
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

	private:
		TSharedPtr<FKrtuworksAnnouncementPictures> Pictures;
		FString Id;
		FVector4 Radii = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
		FLinearColor Placeholder = FLinearColor::Transparent;
	};

	/** A row of the section's list: flat, the hover colour under the pointer, a ring when reached by keys or a controller. */
	class SListRow : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SListRow) {}
		SLATE_ARGUMENT(FKrtuworksUiTheme, Theme)
		SLATE_ARGUMENT(FLinearColor, Mark)
		/** Whether the player is moving with keys or a controller (the ring shows only then). */
		SLATE_ARGUMENT(TFunction<bool()>, ByKeys)
		SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_EVENT(FKrtuworksPress, OnPressed)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			const FLinearColor Hover = WithAlpha(InArgs._Theme.Text, IsDark(InArgs._Theme) ? 0.05f : 0.045f);
			Plain = KrtuworksParts::Rounded(FLinearColor::Transparent, 0.0f, FLinearColor::Transparent, 0.0f);
			Hovered = KrtuworksParts::Rounded(Hover, 0.0f, FLinearColor::Transparent, 0.0f);
			Ringed = KrtuworksParts::Rounded(Hover, U(10.0f), InArgs._Mark, 2.0f);
			ByKeys = InArgs._ByKeys;
			OnPressed = InArgs._OnPressed;
			ChildSlot[SNew(SBorder)
					.BorderImage_Lambda([this]() { return HasKeyboardFocus() && ByKeys && ByKeys() ? &Ringed : (IsHovered() ? &Hovered : &Plain); })
					.Padding(FMargin(U(24.0f), U(12.0f)))[InArgs._Content.Widget]];
		}

		virtual bool SupportsKeyboardFocus() const override { return true; }

		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& InKeyEvent) override
		{
			if (IsAcceptKey(InKeyEvent.GetKey()))
			{
				OnPressed.ExecuteIfBound();
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}

		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& MouseEvent) override
		{
			return MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton ? FReply::Handled() : FReply::Unhandled();
		}

		virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& MouseEvent) override
		{
			if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && IsHovered())
			{
				OnPressed.ExecuteIfBound();
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}

	private:
		FSlateBrush Plain;
		FSlateBrush Hovered;
		FSlateBrush Ringed;
		TFunction<bool()> ByKeys;
		FKrtuworksPress OnPressed;
	};

	/** The soft shadow under a card: rounded layers that fade outwards, a little lower than the card. */
	class SCardShadow : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SCardShadow) {}
		SLATE_ARGUMENT(float, Radius)
		SLATE_ARGUMENT(float, Strength)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Radius = InArgs._Radius;
			Strength = InArgs._Strength;
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle&, bool) const override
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

	private:
		float Radius = 0.0f;
		float Strength = 0.5f;
	};

	/** The picture of an announcement at `Width`, no taller than `MaxHeight()`: the picture covers the box. */
	TSharedRef<SWidget> PictureBox(const FKrtuworksUiTheme& Theme, const krtu::AnnouncementItem& Item, const TSharedPtr<FKrtuworksAnnouncementPictures>& Pictures, float Width,
		const TFunction<float()>& MaxHeight, const FVector4& Radii)
	{
		const float Ratio = Item.image && Item.image->width > 0 ? static_cast<float>(Item.image->height) / static_cast<float>(Item.image->width) : 0.5f;
		return SNew(SBox).HeightOverride_Lambda([Width, Ratio, MaxHeight]() { return FMath::Min(Width * Ratio, MaxHeight()); })
			[SNew(SPicture).Pictures(Pictures).Id(ToFString(Item.id)).Radii(Radii).Placeholder(Theme.Raised)];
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

// ── FKrtuworksAnnouncementPictures ───────────────────────────────────────

namespace
{
	TFunction<TSharedPtr<FKrtuworksRemoteImage>(const FString&)>& PictureSource()
	{
		static TFunction<TSharedPtr<FKrtuworksRemoteImage>(const FString&)> Source;
		return Source;
	}
}

void FKrtuworksAnnouncementPictures::SetSource(TFunction<TSharedPtr<FKrtuworksRemoteImage>(const FString& Url)> Source)
{
	PictureSource() = MoveTemp(Source);
}

FKrtuworksAnnouncementPictures::FKrtuworksAnnouncementPictures(TFunction<void()> InChanged) : Changed(MoveTemp(InChanged))
{
}

void FKrtuworksAnnouncementPictures::Detach()
{
	bDetached = true;
}

TOptional<FKrtuworksAnnouncementPictures::EState> FKrtuworksAnnouncementPictures::StateOf(const krtu::AnnouncementItem& Item)
{
	if (!Item.image)
	{
		return TOptional<EState>();
	}
	const FString Id = ToFString(Item.id);
	if (const FEntry* Known = Entries.Find(Id))
	{
		return Known->State;
	}
	const FString Url = ToFString(Item.image->url);
	if (PictureSource())
	{
		if (const TSharedPtr<FKrtuworksRemoteImage> Made = PictureSource()(Url))
		{
			FEntry& Entry = Entries.Add(Id);
			Entry.Image = Made;
			Entry.State = Made->GetBrush() != nullptr ? EState::Ready : EState::Failed;
			return Entry.State;
		}
	}
	Entries.Add(Id);
	const TSharedRef<FKrtuworksRemoteImage> Loading = FKrtuworksRemoteImage::Load(
		Url, [this, Id]() { Finish(Id, EState::Ready); }, [this, Id]() { Finish(Id, EState::Failed); });
	if (FEntry* Entry = Entries.Find(Id))
	{
		Entry->Image = Loading;
		return Entry->State;
	}
	return EState::Loading;
}

const FSlateBrush* FKrtuworksAnnouncementPictures::BrushOf(const FString& Id) const
{
	const FEntry* Found = Entries.Find(Id);
	return Found != nullptr && Found->Image.IsValid() ? Found->Image->GetBrush() : nullptr;
}

void FKrtuworksAnnouncementPictures::GiveUp(const krtu::AnnouncementItem& Item)
{
	if (FEntry* Found = Entries.Find(ToFString(Item.id)))
	{
		if (Found->State == EState::Loading)
		{
			Found->State = EState::Failed;
		}
	}
}

void FKrtuworksAnnouncementPictures::Finish(const FString& Id, EState State)
{
	FEntry* Found = Entries.Find(Id);
	if (Found == nullptr || Found->State != EState::Loading)
	{
		return;
	}
	Found->State = State;
	if (!bDetached && Changed)
	{
		Changed();
	}
}

// ── SKrtuworksAnnouncementWindow ─────────────────────────────────────────

void SKrtuworksAnnouncementWindow::Construct(const FArguments& InArgs)
{
	Look = InArgs._Look;
	Screen = InArgs._Screen;
	OnEnded = InArgs._OnEnded;
	OnNotice = InArgs._OnNotice;
	bPad = Look->bControllerHints;
	const TWeakPtr<SKrtuworksAnnouncementWindow> Weak = StaticCastSharedRef<SKrtuworksAnnouncementWindow>(AsShared());
	Pictures = MakeShared<FKrtuworksAnnouncementPictures>([Weak]() {
		if (const TSharedPtr<SKrtuworksAnnouncementWindow> Self = Weak.Pin())
		{
			Self->Draw();
		}
	});
	const std::vector<krtu::AnnouncementItem> Items = Screen->items();
	if (!Items.empty())
	{
		Current = ToFString(Items.front().id);
		Pictures->StateOf(Items.front());
	}
	Screen->setChangedHandler([Weak]() {
		AsyncTask(ENamedThreads::GameThread, [Weak]() {
			if (const TSharedPtr<SKrtuworksAnnouncementWindow> Self = Weak.Pin())
			{
				Self->ScreenChanged();
			}
		});
	});
	Draw();	// The first page is on the screen now: only now is it seen.
	if (!Items.empty())
	{
		const std::shared_ptr<krtu::AnnouncementScreen> Held = Screen;
		const std::string First = Items.front().id;
		Async(EAsyncExecution::Thread, [Held, First]() { Held->show(First); });
	}
}

bool SKrtuworksAnnouncementWindow::FirstPictureSettled()
{
	const std::vector<krtu::AnnouncementItem> Items = Screen->items();
	if (Items.empty())
	{
		return true;
	}
	const TOptional<FKrtuworksAnnouncementPictures::EState> State = Pictures->StateOf(Items.front());
	return !State.IsSet() || State.GetValue() != FKrtuworksAnnouncementPictures::EState::Loading;
}

void SKrtuworksAnnouncementWindow::GiveUpFirstPicture()
{
	const std::vector<krtu::AnnouncementItem> Items = Screen->items();
	if (!Items.empty())
	{
		Pictures->GiveUp(Items.front());
		Draw();
	}
}

void SKrtuworksAnnouncementWindow::Dispose()
{
	bEnded = true;
	Screen->setChangedHandler(nullptr);
	Pictures->Detach();
}

void SKrtuworksAnnouncementWindow::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (OpenedAt < 0.0)
	{
		OpenedAt = FPlatformTime::Seconds();
	}
	ScreenHeight = KrtuworksParts::ScreenLayoutHeight(*Look, AllottedGeometry);
}

int32 SKrtuworksAnnouncementWindow::IndexOfCurrent(const std::vector<krtu::AnnouncementItem>& Items) const
{
	for (size_t Index = 0; Index < Items.size(); ++Index)
	{
		if (ToFString(Items[Index].id) == Current)
		{
			return static_cast<int32>(Index);
		}
	}
	return -1;
}

void SKrtuworksAnnouncementWindow::SetPad(bool bValue)
{
	if (bPad != bValue)
	{
		bPad = bValue;
		Draw();
	}
}

FReply SKrtuworksAnnouncementWindow::OnKeyDown(const FGeometry&, const FKeyEvent& InKeyEvent)
{
	SetPad(IsFromGamepad(InKeyEvent));
	const FKey Key = InKeyEvent.GetKey();
	if (IsNextKey(Key))
	{
		const std::vector<krtu::AnnouncementItem> Items = Screen->items();
		Go(IndexOfCurrent(Items) + 1);
		return FReply::Handled();
	}
	if (IsPreviousKey(Key))
	{
		const std::vector<krtu::AnnouncementItem> Items = Screen->items();
		Go(IndexOfCurrent(Items) - 1);
		return FReply::Handled();
	}
	if (IsBackKey(Key))
	{
		Close();
		return FReply::Handled();
	}
	if (IsAcceptKey(Key))
	{
		Press();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SKrtuworksAnnouncementWindow::OnMouseMove(const FGeometry&, const FPointerEvent&)
{
	SetPad(false);
	return FReply::Unhandled();
}

FReply SKrtuworksAnnouncementWindow::OnTouchStarted(const FGeometry&, const FPointerEvent&)
{
	SetPad(false);
	return FReply::Unhandled();
}

void SKrtuworksAnnouncementWindow::Go(int32 To)
{
	const std::vector<krtu::AnnouncementItem> Items = Screen->items();
	if (bEnded || To < 0 || To >= static_cast<int32>(Items.size()) || ToFString(Items[To].id) == Current)
	{
		return;
	}
	Current = ToFString(Items[To].id);
	Notice.Empty();
	const std::shared_ptr<krtu::AnnouncementScreen> Held = Screen;
	const std::string Id = Items[To].id;
	Async(EAsyncExecution::Thread, [Held, Id]() { Held->show(Id); });
	Draw();
}

void SKrtuworksAnnouncementWindow::Press()
{
	if (bEnded || !Busy.IsEmpty() || OpenedAt < 0.0 || FPlatformTime::Seconds() - OpenedAt < InputGuardSeconds)
	{
		return;
	}
	const std::vector<krtu::AnnouncementItem> Items = Screen->items();
	const int32 At = IndexOfCurrent(Items);
	if (At < 0 || !Screen->button(Items[At].id))
	{
		return;
	}
	const FString Id = ToFString(Items[At].id);
	Busy = Id;
	Draw();
	const TWeakPtr<SKrtuworksAnnouncementWindow> Weak = StaticCastSharedRef<SKrtuworksAnnouncementWindow>(AsShared());
	const std::shared_ptr<krtu::AnnouncementScreen> Held = Screen;
	// The press asks the server and waits for the window's first check: it blocks, so not on the game thread.
	Async(EAsyncExecution::Thread, [Weak, Held, Id]() {
		const std::optional<krtu::AnnouncementAction> Action = Held->press(ToStd(Id));
		AsyncTask(ENamedThreads::GameThread, [Weak, Id, Action]() {
			if (const TSharedPtr<SKrtuworksAnnouncementWindow> Self = Weak.Pin())
			{
				Self->PressDone(Id, Action);
			}
		});
	});
}

void SKrtuworksAnnouncementWindow::PressDone(const FString& Id, const std::optional<krtu::AnnouncementAction>& Action)
{
	if (bEnded)
	{
		return;
	}
	Busy.Empty();
	if (Action)
	{
		OpenTarget(*Action);
		Finish(Action);
		return;
	}
	if (!Screen->isOpen())
	{
		Finish(std::nullopt);
		return;
	}
	const std::vector<krtu::AnnouncementItem> Items = Screen->items();
	if (IndexOfCurrent(Items) < 0 && Items.empty())
	{
		Close();
		OnNotice.ExecuteIfBound(Look->Text("ann.gone"));
		return;
	}
	if (std::none_of(Items.begin(), Items.end(), [&Id](const krtu::AnnouncementItem& Item) { return ToFString(Item.id) == Id; }))
	{
		Notice = Look->Text("ann.gone");
	}
	Draw();
}

void SKrtuworksAnnouncementWindow::Close()
{
	if (bEnded)
	{
		return;
	}
	const std::shared_ptr<krtu::AnnouncementScreen> Held = Screen;
	Async(EAsyncExecution::Thread, [Held]() { Held->close(); });
	Finish(std::nullopt);
}

void SKrtuworksAnnouncementWindow::Finish(const std::optional<krtu::AnnouncementAction>& Action)
{
	if (bEnded)
	{
		return;
	}
	Dispose();
	OnEnded.ExecuteIfBound(Action);
}

void SKrtuworksAnnouncementWindow::ScreenChanged()
{
	if (bEnded || !Screen->isOpen())
	{
		return;
	}
	if (Screen->items().empty())
	{
		Close();
		return;
	}
	Draw();
}

void SKrtuworksAnnouncementWindow::Draw()
{
	if (bEnded)
	{
		return;
	}
	const std::vector<krtu::AnnouncementItem> Items = Screen->items();
	if (Items.empty())
	{
		return;
	}
	const FKrtuworksUiTheme& Theme = Look->Theme;
	int32 At = IndexOfCurrent(Items);
	if (At < 0)
	{
		At = 0;
		Current = ToFString(Items.front().id);
	}
	const krtu::AnnouncementItem& Item = Items[At];
	const bool bSingle = Items.size() == 1;
	const FString Id = ToFString(Item.id);
	const float Width = U(400.0f);
	for (const krtu::AnnouncementItem& Other : Items)
	{
		Pictures->StateOf(Other);
	}
	const TOptional<FKrtuworksAnnouncementPictures::EState> Picture = Pictures->StateOf(Item);
	const bool bPicture = Picture.IsSet() && Picture.GetValue() != FKrtuworksAnnouncementPictures::EState::Failed;

	const std::optional<krtu::AnnouncementButton> Live = Screen->button(Item.id);
	const bool bOff = Screen->uncertain(Item.id);
	const std::optional<krtu::AnnouncementButton> Button = Live ? Live : (bOff ? Item.button : std::nullopt);

	const TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
	if (bPicture)
	{
		const float Corner = FMath::Max(0.0f, Theme.Radius - 1.0f);
		Column->AddSlot().AutoHeight()[PictureBox(Theme, Item, Pictures, Width - 2.0f, [this]() { return 0.32f * ScreenHeight; }, FVector4(Corner, Corner, 0.0f, 0.0f))];
	}
	const float TextBottom = Button ? 4.0f : (bSingle ? U(24.0f) : U(6.0f));
	const TSharedRef<SVerticalBox> Words = SNew(SVerticalBox);
	Words->AddSlot().AutoHeight().Padding(FMargin(0.0f, 0.0f, bPicture ? 0.0f : U(40.0f), U(8.0f)))[KrtuworksParts::Text(Theme, ToFString(Item.title), 20, Theme.Text, true)];
	Words->AddSlot().AutoHeight()[SpacedText(Theme, ToFString(Item.body), 15, Theme.Text)];
	Column->AddSlot().FillHeight(1.0f)[SNew(SScrollBox) + SScrollBox::Slot().Padding(FMargin(U(24.0f), bPicture ? U(20.0f) : U(24.0f), U(24.0f), TextBottom))[Words]];
	if (Button)
	{
		const bool bBusy = Busy == Id;
		const TSharedRef<SVerticalBox> Action = SNew(SVerticalBox);
		Action->AddSlot().AutoHeight()
			[SNew(SKrtuworksButton)
					.Theme(Theme)
					.Label(ToFString(Button->label))
					.Disabled(bOff)
					.Busy(bBusy)
					.Focusable(false)
					.MinHeight(U(48.0f))
					.Leading(ButtonLeading(Theme, bPad, Look->Text("hint.selectButton")))
					.Trailing(ButtonTrailing(Theme, *Button, bOff))
					.OnPressed(FKrtuworksPress::CreateSP(this, &SKrtuworksAnnouncementWindow::Press))];
		if (bOff)
		{
			Action->AddSlot().AutoHeight().Padding(FMargin(0.0f, U(8.0f), 0.0f, 0.0f))[KrtuworksParts::Text(Theme, Look->Text("ann.stale"), 14, Theme.Muted, false, true)];
		}
		Column->AddSlot().AutoHeight().Padding(FMargin(U(24.0f), U(14.0f), U(24.0f), bSingle ? U(24.0f) : 0.0f))[Action];
	}
	if (!Notice.IsEmpty())
	{
		Column->AddSlot().AutoHeight().Padding(FMargin(U(16.0f), U(14.0f), U(16.0f), 0.0f))[Problem(Theme, Notice)];
	}
	if (!bSingle)
	{
		const TSharedRef<SHorizontalBox> Dots = SNew(SHorizontalBox);
		for (int32 Index = 0; Index < static_cast<int32>(Items.size()); ++Index)
		{
			const bool bOn = Index == At;
			const TSharedRef<FSlateBrush> Dot = MakeBrush(bOn ? Mark(Theme) : DotOff(Theme), U(4.0f));
			Dots->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(U(3.0f), 0.0f))
				[SNew(SBox).WidthOverride(bOn ? U(22.0f) : U(8.0f)).HeightOverride(U(8.0f))[SNew(SBorder).BorderImage_Lambda([Dot]() { return &*Dot; })]];
		}
		const float Size = U(44.0f);
		const FLinearColor ArrowLine = bPad ? FLinearColor::Transparent : Theme.Line;
		const auto Arrow = [&](EKrtuworksIcon Icon, const TCHAR* PadLabel, int32 To, bool bShown) {
			const TSharedRef<SWidget> Symbol = bPad ? Glyph(Theme, PadLabel) : StaticCastSharedRef<SWidget>(SNew(SKrtuworksIcon).Icon(Icon).Size(U(22.0f)).Color(Theme.Text));
			return SNew(SBox).Visibility(bShown ? EVisibility::Visible : EVisibility::Hidden)
				[SNew(SRoundButton).Theme(Theme).Size(Size).Outline(ArrowLine).OnPressed(FKrtuworksPress::CreateLambda([this, To]() { Go(To); }))[Symbol]];
		};
		Column->AddSlot().AutoHeight().Padding(FMargin(U(12.0f), U(14.0f), U(12.0f), U(12.0f)))
			[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Arrow(EKrtuworksIcon::Previous, TEXT("LB"), At - 1, At > 0)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[Dots]
				+ SHorizontalBox::Slot().AutoWidth()[Arrow(EKrtuworksIcon::Next, TEXT("RB"), At + 1, At < static_cast<int32>(Items.size()) - 1)]];
	}

	const TSharedRef<FSlateBrush> WindowBrush = MakeBrush(Theme.Surface, Theme.Radius, Theme.Line, 1.0f);
	const TSharedRef<SWidget> CloseSymbol = bPad ? Glyph(Theme, TEXT("B")) : StaticCastSharedRef<SWidget>(SNew(SKrtuworksIcon).Icon(EKrtuworksIcon::Close).Size(U(20.0f)).Color(Theme.Text));
	ChildSlot[SNew(SKrtuworksScaled).Look(Look)
		[SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(Theme.Backdrop)
				.Padding(FMargin(U(16.0f)))
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[SNew(SBox)
						.WidthOverride(Width)
						.MaxDesiredHeight_Lambda([this]() { return FMath::Max(U(120.0f), ScreenHeight - U(32.0f)); })
						[SNew(SOverlay)
							+ SOverlay::Slot()[SNew(SCardShadow).Radius(Theme.Radius).Strength(IsDark(Theme) ? 0.6f : 0.35f)]
							+ SOverlay::Slot()[SNew(SBorder).BorderImage_Lambda([WindowBrush]() { return &*WindowBrush; }).Padding(1.0f)
								[SNew(SOverlay) + SOverlay::Slot()[Column]
									+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(U(12.0f)))
										  [SNew(SRoundButton).Theme(Theme).Size(U(38.0f)).Fill(WithAlpha(IsDark(Theme) ? Theme.Raised : Theme.Surface, 0.94f)).Outline(Theme.Line).OnPressed(FKrtuworksPress::CreateSP(this, &SKrtuworksAnnouncementWindow::Close))[CloseSymbol]]]]]]]];
}

// ── SKrtuworksAnnouncementInbox ──────────────────────────────────────────

void SKrtuworksAnnouncementInbox::Construct(const FArguments& InArgs)
{
	Look = InArgs._Look;
	Screen = InArgs._Screen;
	bStale = InArgs._Stale;
	OnEnded = InArgs._OnEnded;
	OnNotice = InArgs._OnNotice;
	bPad = Look->bControllerHints;
	const TWeakPtr<SKrtuworksAnnouncementInbox> Weak = StaticCastSharedRef<SKrtuworksAnnouncementInbox>(AsShared());
	Pictures = MakeShared<FKrtuworksAnnouncementPictures>([Weak]() {
		if (const TSharedPtr<SKrtuworksAnnouncementInbox> Self = Weak.Pin())
		{
			Self->Draw();
		}
	});
	for (const krtu::AnnouncementItem& Item : Screen->items())
	{
		if (Item.read)
		{
			Read.Add(ToFString(Item.id));
		}
	}
	Screen->setChangedHandler([Weak]() {
		AsyncTask(ENamedThreads::GameThread, [Weak]() {
			if (const TSharedPtr<SKrtuworksAnnouncementInbox> Self = Weak.Pin())
			{
				Self->ScreenChanged();
			}
		});
	});
	Draw();
}

void SKrtuworksAnnouncementInbox::Dispose()
{
	bEnded = true;
	Screen->setChangedHandler(nullptr);
	Pictures->Detach();
}

void SKrtuworksAnnouncementInbox::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	ScreenHeight = KrtuworksParts::ScreenLayoutHeight(*Look, AllottedGeometry);
}

void SKrtuworksAnnouncementInbox::SetPad(bool bValue)
{
	if (bPad != bValue)
	{
		bPad = bValue;
		Draw();
	}
}

FReply SKrtuworksAnnouncementInbox::OnKeyDown(const FGeometry&, const FKeyEvent& InKeyEvent)
{
	bKeys = true;
	SetPad(IsFromGamepad(InKeyEvent));
	if (IsBackKey(InKeyEvent.GetKey()))
	{
		if (Open.IsEmpty())
		{
			Close();
		}
		else
		{
			Back();
		}
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SKrtuworksAnnouncementInbox::OnMouseMove(const FGeometry&, const FPointerEvent&)
{
	bKeys = false;
	SetPad(false);
	return FReply::Unhandled();
}

FReply SKrtuworksAnnouncementInbox::OnTouchStarted(const FGeometry&, const FPointerEvent&)
{
	SetPad(false);
	return FReply::Unhandled();
}

void SKrtuworksAnnouncementInbox::FocusLater(const TSharedPtr<SWidget>& Target)
{
	FocusNextFrame(Target.IsValid() ? Target : TSharedPtr<SWidget>(AsShared()));
}

void SKrtuworksAnnouncementInbox::OpenItem(const FString& Id)
{
	Open = Id;
	Read.Add(Id);
	const std::shared_ptr<krtu::AnnouncementScreen> Held = Screen;
	const std::string Key = ToStd(Id);
	Async(EAsyncExecution::Thread, [Held, Key]() { Held->show(Key); });
	Draw();
}

void SKrtuworksAnnouncementInbox::Back()
{
	LastRow = Open;
	Open.Empty();
	Screen->show(std::nullopt);
	Draw();
}

void SKrtuworksAnnouncementInbox::Press(const FString& Id)
{
	if (bEnded || !Busy.IsEmpty() || !Screen->button(ToStd(Id)))
	{
		return;
	}
	Busy = Id;
	Draw();
	const TWeakPtr<SKrtuworksAnnouncementInbox> Weak = StaticCastSharedRef<SKrtuworksAnnouncementInbox>(AsShared());
	const std::shared_ptr<krtu::AnnouncementScreen> Held = Screen;
	Async(EAsyncExecution::Thread, [Weak, Held, Id]() {
		const std::optional<krtu::AnnouncementAction> Action = Held->press(ToStd(Id));
		AsyncTask(ENamedThreads::GameThread, [Weak, Id, Action]() {
			if (const TSharedPtr<SKrtuworksAnnouncementInbox> Self = Weak.Pin())
			{
				Self->PressDone(Id, Action);
			}
		});
	});
}

void SKrtuworksAnnouncementInbox::PressDone(const FString& Id, const std::optional<krtu::AnnouncementAction>& Action)
{
	if (bEnded)
	{
		return;
	}
	Busy.Empty();
	if (Action)
	{
		OpenTarget(*Action);
		Finish(Action);
		return;
	}
	if (!Screen->isOpen())
	{
		Finish(std::nullopt);
		return;
	}
	const std::vector<krtu::AnnouncementItem> Items = Screen->items();
	if (std::none_of(Items.begin(), Items.end(), [&Id](const krtu::AnnouncementItem& Item) { return ToFString(Item.id) == Id; }))
	{
		Open.Empty();
		OnNotice.ExecuteIfBound(Look->Text("ann.gone"));
	}
	Draw();
}

void SKrtuworksAnnouncementInbox::Close()
{
	if (bEnded)
	{
		return;
	}
	const std::shared_ptr<krtu::AnnouncementScreen> Held = Screen;
	Async(EAsyncExecution::Thread, [Held]() { Held->close(); });
	Finish(std::nullopt);
}

void SKrtuworksAnnouncementInbox::Finish(const std::optional<krtu::AnnouncementAction>& Action)
{
	if (bEnded)
	{
		return;
	}
	Dispose();
	OnEnded.ExecuteIfBound(Action);
}

void SKrtuworksAnnouncementInbox::ScreenChanged()
{
	if (!bEnded && Screen->isOpen())
	{
		Draw();
	}
}

void SKrtuworksAnnouncementInbox::Draw()
{
	if (bEnded)
	{
		return;
	}
	const FKrtuworksUiTheme& Theme = Look->Theme;
	const std::vector<krtu::AnnouncementItem> Items = Screen->items();
	const krtu::AnnouncementItem* Opened = nullptr;
	for (const krtu::AnnouncementItem& Item : Items)
	{
		if (!Open.IsEmpty() && ToFString(Item.id) == Open)
		{
			Opened = &Item;
		}
	}
	if (Opened == nullptr)
	{
		Open.Empty();
	}
	const float Width = U(500.0f);

	const TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox);
	const float Icon = U(40.0f);
	if (Opened != nullptr)
	{
		Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.0f, 0.0f, U(6.0f), 0.0f))
			[SNew(SRoundButton).Theme(Theme).Size(Icon).OnPressed(FKrtuworksPress::CreateSP(this, &SKrtuworksAnnouncementInbox::Back))
				[SNew(SKrtuworksIcon).Icon(EKrtuworksIcon::Previous).Size(U(20.0f)).Color(Theme.Text)]];
	}
	Head->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[KrtuworksParts::Text(Theme, Look->Text("ann.title"), 18, Theme.Text, true)];
	Head->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[SNew(SRoundButton).Theme(Theme).Size(Icon).OnPressed(FKrtuworksPress::CreateSP(this, &SKrtuworksAnnouncementInbox::Close))
			[bPad ? Glyph(Theme, TEXT("B")) : StaticCastSharedRef<SWidget>(SNew(SKrtuworksIcon).Icon(EKrtuworksIcon::Close).Size(U(20.0f)).Color(Theme.Text))]];

	const TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
	Column->AddSlot().AutoHeight()
		[SNew(SBox).MinDesiredHeight(U(64.0f)).VAlign(VAlign_Center).Padding(FMargin(Opened != nullptr ? U(12.0f) : U(24.0f), U(12.0f), U(12.0f), U(12.0f)))[Head]];
	Column->AddSlot().AutoHeight()[Rule(Theme)];
	if (bStale && Screen->stale())
	{
		Column->AddSlot().AutoHeight()
			[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Theme.Raised).Padding(FMargin(U(24.0f), U(10.0f)))
				[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.0f, 0.0f, U(10.0f), 0.0f))[SNew(SKrtuworksIcon).Icon(EKrtuworksIcon::Offline).Size(U(18.0f)).Color(Theme.Muted)]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[KrtuworksParts::Text(Theme, Look->Text("ann.stale"), 14, Theme.Muted)]]];
		Column->AddSlot().AutoHeight()[Rule(Theme)];
	}

	TSharedPtr<SWidget> Focus;
	if (Opened != nullptr)
	{
		const FString Id = ToFString(Opened->id);
		const TOptional<FKrtuworksAnnouncementPictures::EState> Picture = Pictures->StateOf(*Opened);
		const bool bPicture = Picture.IsSet() && Picture.GetValue() != FKrtuworksAnnouncementPictures::EState::Failed;
		const TSharedRef<SVerticalBox> Words = SNew(SVerticalBox);
		if (bPicture)
		{
			const float Corner = U(12.0f);
			Words->AddSlot().AutoHeight().Padding(FMargin(0.0f, U(20.0f), 0.0f, U(18.0f)))
				[PictureBox(Theme, *Opened, Pictures, Width - U(48.0f) - 2.0f, [this]() { return 0.26f * ScreenHeight; }, FVector4(Corner, Corner, Corner, Corner))];
		}
		Words->AddSlot().AutoHeight().Padding(FMargin(0.0f, bPicture ? 0.0f : U(20.0f), 0.0f, U(6.0f)))[KrtuworksParts::Text(Theme, ToFString(Opened->title), 20, Theme.Text, true)];
		Words->AddSlot().AutoHeight().Padding(FMargin(0.0f, 0.0f, 0.0f, U(12.0f)))[SpacedText(Theme, ShortDate(Opened->startsAt), 14, Theme.Muted)];
		Words->AddSlot().AutoHeight()[SpacedText(Theme, ToFString(Opened->body), 15, Theme.Text)];
		Column->AddSlot().FillHeight(1.0f)[SNew(SScrollBox) + SScrollBox::Slot().Padding(FMargin(U(24.0f), 0.0f, U(24.0f), U(24.0f)))[Words]];
		const std::optional<krtu::AnnouncementButton> Live = Screen->button(Opened->id);
		const bool bOff = Screen->uncertain(Opened->id);
		const std::optional<krtu::AnnouncementButton> Button = Live ? Live : (bOff ? Opened->button : std::nullopt);
		if (Button)
		{
			const TSharedRef<SVerticalBox> Action = SNew(SVerticalBox);
			const TSharedRef<SKrtuworksButton> Primary = SNew(SKrtuworksButton)
															 .Theme(Theme)
															 .Label(ToFString(Button->label))
															 .Disabled(bOff)
															 .Busy(Busy == Id)
															 .Focusable(true)
															 .MinHeight(U(48.0f))
															 .Leading(ButtonLeading(Theme, bPad, Look->Text("hint.selectButton")))
															 .Trailing(ButtonTrailing(Theme, *Button, bOff))
															 .OnPressed(FKrtuworksPress::CreateLambda([this, Id]() { Press(Id); }));
			Action->AddSlot().AutoHeight()[Primary];
			if (bOff)
			{
				Action->AddSlot().AutoHeight().Padding(FMargin(0.0f, U(8.0f), 0.0f, 0.0f))[KrtuworksParts::Text(Theme, Look->Text("ann.stale"), 14, Theme.Muted, false, true)];
			}
			else
			{
				Focus = Primary;
			}
			Column->AddSlot().AutoHeight()[Rule(Theme)];
			Column->AddSlot().AutoHeight().Padding(FMargin(U(24.0f), U(14.0f), U(24.0f), U(18.0f)))[Action];
		}
	}
	else if (Items.empty())
	{
		Column->AddSlot().FillHeight(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[SNew(SBox).Padding(FMargin(U(24.0f), U(48.0f)))[KrtuworksParts::Text(Theme, Look->Text("ann.empty"), 15, Theme.Muted, false, true)]];
	}
	else
	{
		const TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		const TSharedRef<FSlateBrush> DotBrush = MakeBrush(Mark(Theme), U(4.5f));
		const float Thumb = U(8.0f);
		for (const krtu::AnnouncementItem& Item : Items)
		{
			const FString Id = ToFString(Item.id);
			const bool bUnread = !Read.Contains(Id);
			const TOptional<FKrtuworksAnnouncementPictures::EState> Picture = Pictures->StateOf(Item);
			const TSharedRef<SWidget> ThumbFill = Picture.IsSet() && Picture.GetValue() != FKrtuworksAnnouncementPictures::EState::Failed
				? StaticCastSharedRef<SWidget>(SNew(SPicture).Pictures(Pictures).Id(Id).Radii(FVector4(Thumb, Thumb, Thumb, Thumb)).Placeholder(Theme.Raised))
				: StaticCastSharedRef<SWidget>(SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SPicture).Radii(FVector4(Thumb, Thumb, Thumb, Thumb)).Placeholder(Theme.Raised)]
						+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SKrtuworksIcon).Icon(EKrtuworksIcon::Megaphone).Size(U(20.0f)).Color(Theme.Muted)]);
			const TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(U(72.0f)).HeightOverride(U(44.0f))[ThumbFill]];
			Line->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(FMargin(U(14.0f), 0.0f))
				[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).MaxDesiredHeight(U(44.0f)).Clipping(EWidgetClipping::ClipToBounds)[SpacedText(Theme, ToFString(Item.title), 15, Theme.Text, bUnread)]]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, U(2.0f), 0.0f, 0.0f))[SpacedText(Theme, ShortDate(Item.startsAt), 14, Theme.Muted)]];
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[SNew(SBox).WidthOverride(U(9.0f)).HeightOverride(U(9.0f)).Visibility(bUnread ? EVisibility::Visible : EVisibility::Hidden)
						[SNew(SBorder).BorderImage_Lambda([DotBrush]() { return &*DotBrush; })]];
			const TWeakPtr<SKrtuworksAnnouncementInbox> Weak = StaticCastSharedRef<SKrtuworksAnnouncementInbox>(AsShared());
			const TSharedRef<SListRow> Row = SNew(SListRow).Theme(Theme).Mark(Mark(Theme)).ByKeys([Weak]() {
				const TSharedPtr<SKrtuworksAnnouncementInbox> Self = Weak.Pin();
				return Self.IsValid() && (Self->bKeys || Self->bPad);
			}).OnPressed(FKrtuworksPress::CreateLambda([Weak, Id]() {
				// Opening rebuilds the screen: not while the row is still handling its own press.
				AsyncTask(ENamedThreads::GameThread, [Weak, Id]() {
					if (const TSharedPtr<SKrtuworksAnnouncementInbox> Self = Weak.Pin())
					{
						Self->OpenItem(Id);
					}
				});
			}))[Line];
			if (!Focus.IsValid() || Id == LastRow)
			{
				Focus = Row;
			}
			List->AddSlot().AutoHeight()[Row];
		}
		Column->AddSlot().FillHeight(1.0f)[SNew(SScrollBox) + SScrollBox::Slot().Padding(FMargin(0.0f, U(6.0f)))[List]];
	}

	const TSharedRef<FSlateBrush> BoxBrush = MakeBrush(Theme.Surface, Theme.Radius, Theme.Line, 1.0f);
	const bool bBare = Opened == nullptr && Items.empty();
	ChildSlot[SNew(SKrtuworksScaled).Look(Look)
		[SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(Theme.Backdrop)
				.Padding(FMargin(U(16.0f)))
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[SNew(SBox)
						.WidthOverride(Width)
						.MinDesiredHeight(bBare ? 0.0f : U(420.0f))
						.MaxDesiredHeight_Lambda([this]() { return FMath::Max(U(120.0f), FMath::Min(U(540.0f), ScreenHeight - U(32.0f))); })
						[SNew(SOverlay)
							+ SOverlay::Slot()[SNew(SCardShadow).Radius(Theme.Radius).Strength(IsDark(Theme) ? 0.6f : 0.35f)]
							+ SOverlay::Slot()[SNew(SBorder).BorderImage_Lambda([BoxBrush]() { return &*BoxBrush; }).Padding(1.0f)[Column]]]]]];
	FocusLater(Focus);
}
