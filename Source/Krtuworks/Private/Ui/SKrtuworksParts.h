#pragma once

#include "CoreMinimal.h"
#include "KrtuworksSettings.h"
#include "Styling/SlateBrush.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"

#include <memory>
#include <vector>

struct FKrtuworksUiLook;

/** The small pieces the ready-made screens are built from; every colour, corner and font comes from the theme. */
namespace KrtuworksParts
{
	/** The theme's typeface at `Size` (bold or not), else the engine's default font. */
	FSlateFontInfo Font(const FKrtuworksUiTheme& Theme, int32 Size, bool bBold = false);

	/** The game viewport's size in pixels (the 1280x800 design size when there is none, as in the widget designer). */
	FVector2D ViewportSize();

	/** The height of the screen in the SDK's own layout units, for a widget that sits above its SKrtuworksScaled. */
	float ScreenLayoutHeight(const FKrtuworksUiLook& Look, const FGeometry& Geometry);

	/** A rounded fill with an optional outline. */
	FSlateBrush Rounded(const FLinearColor& Fill, float Radius, const FLinearColor& Outline = FLinearColor::Transparent, float OutlineWidth = 0.0f);

	/** A wrapped line of text. */
	TSharedRef<SWidget> Text(const FKrtuworksUiTheme& Theme, const FString& Text, int32 Size, const FLinearColor& Color, bool bBold = false, bool bCentered = false);

	/** The pad-button chip of the controller hints row (`A`, `B`). */
	TSharedRef<SWidget> Pad(const FKrtuworksUiTheme& Theme, const FString& Glyph);
}

DECLARE_DELEGATE(FKrtuworksPress);

/**
 * Draws its content at the SDK's own size: the layout scale is computed from the game viewport (1 = the 1280x800
 * design size, see KrtuworksUiScale.h) and the game's UiScale, and the engine's own DPI curve is divided out, so a
 * screen looks the same in every game and its text never draws under the Steam Deck minimum.
 */
class SKrtuworksScaled : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKrtuworksScaled)
	{
	}
	SLATE_ARGUMENT(std::shared_ptr<FKrtuworksUiLook>, Look)
	SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	std::shared_ptr<FKrtuworksUiLook> Look;
	float Scale = 1.0f;
};

/** A button: accent filled, ghost (outlined) or a bare link. Focusable by keyboard and gamepad; Accept presses it. */
class SKrtuworksButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKrtuworksButton)
		: _Ghost(false)
		, _Link(false)
		, _Disabled(false)
		, _Busy(false)
		, _Focusable(true)
		, _MinHeight(46.0f)
		, _Compact(false)
	{
	}
	SLATE_ARGUMENT(FKrtuworksUiTheme, Theme)
	SLATE_ARGUMENT(FString, Label)
	SLATE_ARGUMENT(bool, Ghost)
	SLATE_ARGUMENT(bool, Link)
	/** Greyed out: it shows its label in the muted colour and does nothing. */
	SLATE_ARGUMENT(bool, Disabled)
	/** A spinner instead of the label while the press is answered. */
	SLATE_ARGUMENT(bool, Busy)
	/** False: the button never takes the keyboard focus (its screen handles the keys). */
	SLATE_ARGUMENT(bool, Focusable)
	SLATE_ARGUMENT(float, MinHeight)
	/** A small round button for a symbol (the close cross, an arrow): little padding, a soft fill over pictures. */
	SLATE_ARGUMENT(bool, Compact)
	/** A widget before the label (the "K" mark). */
	SLATE_ARGUMENT(TSharedPtr<SWidget>, Leading)
	/** A widget after the label (the "opens a page" mark). */
	SLATE_ARGUMENT(TSharedPtr<SWidget>, Trailing)
	SLATE_EVENT(FKrtuworksPress, OnPressed)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return bFocusable; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	FSlateBrush NormalBrush;
	FSlateBrush FocusBrush;
	FKrtuworksPress OnPressed;
	bool bFocusable = true;
	bool bDisabled = false;
};

/** A choice among a list (a day, a month, a year): Left and Right step it, the shoulders and Page keys step by ten. */
class SKrtuworksStepper : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKrtuworksStepper)
		: _StartIndex(0)
	{
	}
	SLATE_ARGUMENT(FKrtuworksUiTheme, Theme)
	SLATE_ARGUMENT(FString, Label)
	SLATE_ARGUMENT(TArray<FString>, Items)
	/** Where the first step lands from "nothing chosen". */
	SLATE_ARGUMENT(int32, StartIndex)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** The chosen item, or -1 while nothing is chosen. */
	int32 GetIndex() const { return Index; }

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	void Step(int32 By);
	FText Value() const;

	FSlateBrush NormalBrush;
	FSlateBrush FocusBrush;
	TArray<FString> Items;
	int32 StartIndex = 0;
	int32 Index = -1;
};

/** A box the player ticks (the terms), or a card the player picks (a save): focusable, Accept presses it. */
class SKrtuworksChoice : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKrtuworksChoice)
		: _Card(false)
		, _Selected(false)
	{
	}
	SLATE_ARGUMENT(FKrtuworksUiTheme, Theme)
	/** A card holding `Content`, rather than a tick box beside it. */
	SLATE_ARGUMENT(bool, Card)
	SLATE_ARGUMENT(bool, Selected)
	SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_EVENT(FKrtuworksPress, OnPressed)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	bool IsSelected() const { return bSelected; }
	void SetSelected(bool bValue) { bSelected = bValue; }

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	void Press();

	FSlateBrush OffBrush;
	FSlateBrush OnBrush;
	FSlateBrush FocusOffBrush;
	FSlateBrush FocusOnBrush;
	bool bSelected = false;
	bool bCard = false;
	FKrtuworksPress OnPressed;
};

DECLARE_DELEGATE(FKrtuworksTyped);

/**
 * The multi-line field of the crash form. With a keyboard the field itself takes the focus; on a gamepad the field is a
 * card that opens the platform's keyboard when Accept (A) is pressed.
 */
class SKrtuworksNote : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKrtuworksNote)
		: _Pad(false)
	{
	}
	SLATE_ARGUMENT(FKrtuworksUiTheme, Theme)
	/** Shown while the field is empty. */
	SLATE_ARGUMENT(FString, Hint)
	/** What the field starts with (the player's words when the form comes back). */
	SLATE_ARGUMENT(FString, Initial)
	/** A gamepad drives the screen: the card is what takes the focus. */
	SLATE_ARGUMENT(bool, Pad)
	SLATE_ARGUMENT(int32, MaxCharacters)
	SLATE_EVENT(FKrtuworksTyped, OnTyped)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	FString GetValue() const;
	bool HasText() const;
	/** The widget that takes the focus first: the card on a gamepad, else the field. */
	TSharedPtr<SWidget> GetFocusTarget() const;

	virtual bool SupportsKeyboardFocus() const override { return bPad; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	void Edit();

	TSharedPtr<SMultiLineEditableTextBox> Field;
	FSlateBrush FocusBrush;
	bool bPad = false;
};

/** A QR code painted as whole-pixel boxes (crisp at any size) with its quiet zone; dark modules black on white. */
class SKrtuworksQr : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SKrtuworksQr)
		: _Size(200.0f)
	{
	}
	SLATE_ARGUMENT(std::vector<std::vector<bool>>, Modules)
	SLATE_ARGUMENT(float, Size)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	std::vector<std::vector<bool>> Modules;
	float Size = 200.0f;
};
