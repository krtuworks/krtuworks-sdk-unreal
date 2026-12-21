#pragma once

#include "CoreMinimal.h"
#include "KrtuworksSettings.h"
#include "SKrtuworksParts.h"
#include "Styling/SlateBrush.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

/** A round symbol button (close, arrows, back): a circle that shows the raised colour under the pointer. */
class SKrtuworksRoundButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKrtuworksRoundButton)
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

	void Construct(const FArguments& InArgs);

	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& MouseEvent) override;

private:
	FSlateBrush Normal;
	FSlateBrush Hovered;
	FKrtuworksPress OnPressed;
};

/** A row of the section's list: flat, the hover colour under the pointer, a ring when reached by keys or a controller. */
class SKrtuworksListRow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKrtuworksListRow) {}
	SLATE_ARGUMENT(FKrtuworksUiTheme, Theme)
	SLATE_ARGUMENT(FLinearColor, Mark)
	/** Whether the player is moving with keys or a controller (the ring shows only then). */
	SLATE_ARGUMENT(TFunction<bool()>, ByKeys)
	SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_EVENT(FKrtuworksPress, OnPressed)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& MouseEvent) override;

private:
	FSlateBrush Plain;
	FSlateBrush Hovered;
	FSlateBrush Ringed;
	TFunction<bool()> ByKeys;
	FKrtuworksPress OnPressed;
};
