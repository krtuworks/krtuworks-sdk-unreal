#include "SKrtuworksAnnouncementWindow.h"

#include <algorithm>

#include "HAL/PlatformTime.h"
#include "KrtuworksAnnouncementKeys.h"
#include "KrtuworksAnnouncementPictures.h"
#include "KrtuworksAnnouncementView.h"
#include "KrtuworksAnnouncementWindowDraw.h"
#include "KrtuworksConvert.h"
#include "SKrtuworksParts.h"
#include "Ui/KrtuworksUiLook.h"

using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;
using namespace KrtuworksAnnouncementKeys;

namespace
{
	/** A press of A or Enter this soon after the window appears is ignored (a player still mashing through the splash). */
	constexpr double InputGuardSeconds = 0.5;
}

void SKrtuworksAnnouncementWindow::Construct(const FArguments& InArgs)
{
	Look = InArgs._Look;
	OnNotice = InArgs._OnNotice;
	bPad = Look->bControllerHints;
	const TWeakPtr<SKrtuworksAnnouncementWindow> Weak = StaticCastSharedRef<SKrtuworksAnnouncementWindow>(AsShared());
	Pictures = MakeShared<FKrtuworksAnnouncementPictures>([Weak]() {
		if (const TSharedPtr<SKrtuworksAnnouncementWindow> Self = Weak.Pin())
		{
			Self->Draw();
		}
	});
	const TSharedPtr<FKrtuworksAnnouncementPictures> Held = Pictures;
	Session = MakeShared<FKrtuworksAnnouncementSession>(InArgs._Screen, InArgs._OnEnded, [Held]() { Held->Detach(); });
	const std::vector<krtu::AnnouncementItem> Items = Screen()->items();
	if (!Items.empty())
	{
		Current = ToFString(Items.front().id);
		Pictures->StateOf(Items.front());
	}
	Session->WatchChanges([Weak]() {
		if (const TSharedPtr<SKrtuworksAnnouncementWindow> Self = Weak.Pin())
		{
			Self->ScreenChanged();
		}
	});
	Draw();	// The first page is on the screen now: only now is it seen.
	if (!Items.empty())
	{
		Session->ShowAsync(Items.front().id);
	}
}

bool SKrtuworksAnnouncementWindow::FirstPictureSettled()
{
	const std::vector<krtu::AnnouncementItem> Items = Screen()->items();
	if (Items.empty())
	{
		return true;
	}
	const TOptional<FKrtuworksAnnouncementPictures::EState> State = Pictures->StateOf(Items.front());
	return !State.IsSet() || State.GetValue() != FKrtuworksAnnouncementPictures::EState::Loading;
}

void SKrtuworksAnnouncementWindow::GiveUpFirstPicture()
{
	const std::vector<krtu::AnnouncementItem> Items = Screen()->items();
	if (!Items.empty())
	{
		Pictures->GiveUp(Items.front());
		Draw();
	}
}

void SKrtuworksAnnouncementWindow::Dispose()
{
	Session->Dispose();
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
		const std::vector<krtu::AnnouncementItem> Items = Screen()->items();
		Go(IndexOfCurrent(Items) + 1);
		return FReply::Handled();
	}
	if (IsPreviousKey(Key))
	{
		const std::vector<krtu::AnnouncementItem> Items = Screen()->items();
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
	const std::vector<krtu::AnnouncementItem> Items = Screen()->items();
	if (Session->Ended() || To < 0 || To >= static_cast<int32>(Items.size()) || ToFString(Items[To].id) == Current)
	{
		return;
	}
	Current = ToFString(Items[To].id);
	Notice.Empty();
	Session->ShowAsync(Items[To].id);
	Draw();
}

void SKrtuworksAnnouncementWindow::Press()
{
	if (Session->Ended() || !Busy.IsEmpty() || OpenedAt < 0.0 || FPlatformTime::Seconds() - OpenedAt < InputGuardSeconds)
	{
		return;
	}
	const std::vector<krtu::AnnouncementItem> Items = Screen()->items();
	const int32 At = IndexOfCurrent(Items);
	if (At < 0 || !Screen()->button(Items[At].id))
	{
		return;
	}
	const FString Id = ToFString(Items[At].id);
	Busy = Id;
	Draw();
	const TWeakPtr<SKrtuworksAnnouncementWindow> Weak = StaticCastSharedRef<SKrtuworksAnnouncementWindow>(AsShared());
	Session->PressAsync(Id, [Weak, Id](const std::optional<krtu::AnnouncementAction>& Action) {
		if (const TSharedPtr<SKrtuworksAnnouncementWindow> Self = Weak.Pin())
		{
			Self->PressDone(Id, Action);
		}
	});
}

void SKrtuworksAnnouncementWindow::PressDone(const FString& Id, const std::optional<krtu::AnnouncementAction>& Action)
{
	if (Session->Ended())
	{
		return;
	}
	Busy.Empty();
	if (Session->Settle(Action))
	{
		return;
	}
	const std::vector<krtu::AnnouncementItem> Items = Screen()->items();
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
	Session->Close();
}

void SKrtuworksAnnouncementWindow::ScreenChanged()
{
	if (Session->Ended() || !Screen()->isOpen())
	{
		return;
	}
	if (Screen()->items().empty())
	{
		Close();
		return;
	}
	const bool bSettled = SettleCurrent();
	// A check that found nothing changed leaves the window as it is (the page's scroll and the focus stay).
	if (bSettled || KrtuworksAnnouncementView::Signature(*Screen()) != DrawnSignature)
	{
		Draw();
	}
}

bool SKrtuworksAnnouncementWindow::SettleCurrent()
{
	const std::vector<krtu::AnnouncementItem> Items = Screen()->items();
	if (Items.empty())
	{
		return false;
	}
	const krtu::AnnouncementItem& Settled = Items[KrtuworksAnnouncementView::Settle(Items, ToStd(Current), static_cast<size_t>((std::max)(PageAt, 0)))];
	if (ToFString(Settled.id) == Current)
	{
		return false;
	}
	Current = ToFString(Settled.id);
	Notice.Empty();
	Session->ShowAsync(Settled.id);
	return true;
}

void SKrtuworksAnnouncementWindow::Draw()
{
	if (Session->Ended())
	{
		return;
	}
	if (Screen()->items().empty())
	{
		return;
	}
	SettleCurrent();
	FKrtuworksWindowView View;
	View.Items = Screen()->items();
	if (View.Items.empty())
	{
		return;
	}
	View.At = (std::max)(IndexOfCurrent(View.Items), 0);
	PageAt = View.At;
	DrawnSignature = KrtuworksAnnouncementView::Signature(*Screen());
	const krtu::AnnouncementItem& Item = View.Items[View.At];
	const std::optional<krtu::AnnouncementButton> Live = Screen()->button(Item.id);
	View.bOff = Screen()->uncertain(Item.id);
	View.Button = Live ? Live : (View.bOff ? Item.button : std::nullopt);
	View.Look = Look;
	View.Pictures = Pictures;
	View.Busy = Busy;
	View.Notice = Notice;
	View.bPad = bPad;
	View.ScreenHeight = [this]() { return ScreenHeight; };
	View.OnGo = [this](int32 To) { Go(To); };
	View.OnPress = FKrtuworksPress::CreateSP(this, &SKrtuworksAnnouncementWindow::Press);
	View.OnClose = FKrtuworksPress::CreateSP(this, &SKrtuworksAnnouncementWindow::Close);
	ChildSlot[KrtuworksAnnouncementWindowDraw::Build(View)];
}
