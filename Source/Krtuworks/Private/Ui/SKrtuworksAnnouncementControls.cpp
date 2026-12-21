#include "SKrtuworksAnnouncementControls.h"

#include "InputCoreTypes.h"
#include "KrtuworksAnnouncementKeys.h"
#include "KrtuworksAnnouncementParts.h"
#include "KrtuworksUiScale.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"

using KrtuworksAnnouncementKeys::IsAcceptKey;
using KrtuworksAnnouncementParts::IsDark;
using KrtuworksAnnouncementParts::WithAlpha;
using KrtuworksUiScale::U;

void SKrtuworksRoundButton::Construct(const FArguments& InArgs)
{
	const float Radius = InArgs._Size * 0.5f;
	const float Width = InArgs._Outline.A > 0.0f ? 1.0f : 0.0f;
	Normal = KrtuworksParts::Rounded(InArgs._Fill, Radius, InArgs._Outline, Width);
	Hovered = KrtuworksParts::Rounded(InArgs._Theme.Raised, Radius, InArgs._Outline, Width);
	OnPressed = InArgs._OnPressed;
	ChildSlot[SNew(SBox).WidthOverride(InArgs._Size).HeightOverride(InArgs._Size)
		[SNew(SBorder).BorderImage_Lambda([this]() { return IsHovered() ? &Hovered : &Normal; }).Padding(0.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)[InArgs._Content.Widget]]];
}

FReply SKrtuworksRoundButton::OnMouseButtonDown(const FGeometry&, const FPointerEvent& MouseEvent)
{
	return MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton ? FReply::Handled() : FReply::Unhandled();
}

FReply SKrtuworksRoundButton::OnMouseButtonUp(const FGeometry&, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && IsHovered())
	{
		OnPressed.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SKrtuworksListRow::Construct(const FArguments& InArgs)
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

FReply SKrtuworksListRow::OnKeyDown(const FGeometry&, const FKeyEvent& InKeyEvent)
{
	if (IsAcceptKey(InKeyEvent.GetKey()))
	{
		OnPressed.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SKrtuworksListRow::OnMouseButtonDown(const FGeometry&, const FPointerEvent& MouseEvent)
{
	return MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton ? FReply::Handled() : FReply::Unhandled();
}

FReply SKrtuworksListRow::OnMouseButtonUp(const FGeometry&, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && IsHovered())
	{
		OnPressed.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}
