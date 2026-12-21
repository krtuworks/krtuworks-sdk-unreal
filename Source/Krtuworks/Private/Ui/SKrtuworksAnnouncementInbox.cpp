#include "SKrtuworksAnnouncementInbox.h"

#include <algorithm>

#include "Async/Async.h"
#include "KrtuworksAnnouncementInboxDraw.h"
#include "KrtuworksAnnouncementKeys.h"
#include "KrtuworksAnnouncementParts.h"
#include "KrtuworksAnnouncementPictures.h"
#include "KrtuworksAnnouncementView.h"
#include "KrtuworksConvert.h"
#include "SKrtuworksParts.h"
#include "Ui/KrtuworksUiLook.h"

using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;
using namespace KrtuworksAnnouncementKeys;

void SKrtuworksAnnouncementInbox::Construct(const FArguments& InArgs)
{
	Look = InArgs._Look;
	bStale = InArgs._Stale;
	OnNotice = InArgs._OnNotice;
	bPad = Look->bControllerHints;
	const TWeakPtr<SKrtuworksAnnouncementInbox> Weak = StaticCastSharedRef<SKrtuworksAnnouncementInbox>(AsShared());
	Pictures = MakeShared<FKrtuworksAnnouncementPictures>([Weak]() {
		if (const TSharedPtr<SKrtuworksAnnouncementInbox> Self = Weak.Pin())
		{
			Self->Draw();
		}
	});
	const TSharedPtr<FKrtuworksAnnouncementPictures> Held = Pictures;
	Session = MakeShared<FKrtuworksAnnouncementSession>(InArgs._Screen, InArgs._OnEnded, [Held]() { Held->Detach(); });
	for (const krtu::AnnouncementItem& Item : Screen()->items())
	{
		if (Item.read)
		{
			Read.Add(ToFString(Item.id));
		}
	}
	Session->WatchChanges([Weak]() {
		if (const TSharedPtr<SKrtuworksAnnouncementInbox> Self = Weak.Pin())
		{
			Self->ScreenChanged();
		}
	});
	Draw();
}

void SKrtuworksAnnouncementInbox::Dispose()
{
	Session->Dispose();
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
	KrtuworksAnnouncementParts::FocusNextFrame(Target.IsValid() ? Target : TSharedPtr<SWidget>(AsShared()));
}

void SKrtuworksAnnouncementInbox::OpenItem(const FString& Id)
{
	Open = Id;
	Read.Add(Id);
	Session->ShowAsync(ToStd(Id));
	Draw();
}

void SKrtuworksAnnouncementInbox::Back()
{
	LastRow = Open;
	Open.Empty();
	Screen()->show(std::nullopt);
	Draw();
}

void SKrtuworksAnnouncementInbox::Press(const FString& Id)
{
	if (Session->Ended() || !Busy.IsEmpty() || !Screen()->button(ToStd(Id)))
	{
		return;
	}
	Busy = Id;
	Draw();
	const TWeakPtr<SKrtuworksAnnouncementInbox> Weak = StaticCastSharedRef<SKrtuworksAnnouncementInbox>(AsShared());
	Session->PressAsync(Id, [Weak, Id](const std::optional<krtu::AnnouncementAction>& Action) {
		if (const TSharedPtr<SKrtuworksAnnouncementInbox> Self = Weak.Pin())
		{
			Self->PressDone(Id, Action);
		}
	});
}

void SKrtuworksAnnouncementInbox::PressDone(const FString& Id, const std::optional<krtu::AnnouncementAction>& Action)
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
	if (std::none_of(Items.begin(), Items.end(), [&Id](const krtu::AnnouncementItem& Item) { return ToFString(Item.id) == Id; }))
	{
		Open.Empty();
		OnNotice.ExecuteIfBound(Look->Text("ann.gone"));
	}
	Draw();
}

void SKrtuworksAnnouncementInbox::Close()
{
	Session->Close();
}

void SKrtuworksAnnouncementInbox::ScreenChanged()
{
	// A check that found nothing changed leaves the section as it is (the list's scroll and the focus stay).
	if (!Session->Ended() && Screen()->isOpen() && KrtuworksAnnouncementView::Signature(*Screen()) != DrawnSignature)
	{
		Draw();
	}
}

void SKrtuworksAnnouncementInbox::Draw()
{
	if (Session->Ended())
	{
		return;
	}
	FKrtuworksInboxView View;
	View.Items = Screen()->items();
	DrawnSignature = KrtuworksAnnouncementView::Signature(*Screen());
	for (size_t Index = 0; Index < View.Items.size(); ++Index)
	{
		if (!Open.IsEmpty() && ToFString(View.Items[Index].id) == Open)
		{
			View.OpenedAt = static_cast<int32>(Index);
		}
	}
	if (View.OpenedAt < 0)
	{
		Open.Empty();
	}
	else
	{
		const krtu::AnnouncementItem& Opened = View.Items[View.OpenedAt];
		const std::optional<krtu::AnnouncementButton> Live = Screen()->button(Opened.id);
		View.bOff = Screen()->uncertain(Opened.id);
		View.Button = Live ? Live : (View.bOff ? Opened.button : std::nullopt);
	}
	const TWeakPtr<SKrtuworksAnnouncementInbox> Weak = StaticCastSharedRef<SKrtuworksAnnouncementInbox>(AsShared());
	View.Look = Look;
	View.Pictures = Pictures;
	View.Read = Read;
	View.LastRow = LastRow;
	View.Busy = Busy;
	View.bShowStale = bStale && Screen()->stale();
	View.bPad = bPad;
	View.ScreenHeight = [this]() { return ScreenHeight; };
	View.ByKeys = [Weak]() {
		const TSharedPtr<SKrtuworksAnnouncementInbox> Self = Weak.Pin();
		return Self.IsValid() && (Self->bKeys || Self->bPad);
	};
	View.OnOpenItem = [Weak](const FString& Id) {
		// Opening rebuilds the screen: not while the row is still handling its own press.
		AsyncTask(ENamedThreads::GameThread, [Weak, Id]() {
			if (const TSharedPtr<SKrtuworksAnnouncementInbox> Self = Weak.Pin())
			{
				Self->OpenItem(Id);
			}
		});
	};
	View.OnPress = [this](const FString& Id) { Press(Id); };
	View.OnBack = FKrtuworksPress::CreateSP(this, &SKrtuworksAnnouncementInbox::Back);
	View.OnClose = FKrtuworksPress::CreateSP(this, &SKrtuworksAnnouncementInbox::Close);
	const FKrtuworksInboxBuilt Built = KrtuworksAnnouncementInboxDraw::Build(View);
	ChildSlot[Built.Root];
	FocusLater(Built.Focus);
}
