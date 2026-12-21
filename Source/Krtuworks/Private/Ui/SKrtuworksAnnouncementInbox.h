#pragma once

#include "CoreMinimal.h"
#include "KrtuworksAnnouncementSession.h"
#include "KrtuworksCore/Types.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

#include <memory>
#include <optional>
#include <string>

struct FKrtuworksUiLook;
class FKrtuworksAnnouncementPictures;

/**
 * The "Announcements" section: one column, the list (a picture or a megaphone, the title bold while unread, the date,
 * the unread dot), one announcement read in full with Back. A kept copy shows "May be out of date" and its buttons are
 * off. Resolves through `OnEnded` with the pressed button's action, or nothing when the player closed it.
 */
class SKrtuworksAnnouncementInbox : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKrtuworksAnnouncementInbox)
		: _Stale(false)
	{
	}
	SLATE_ARGUMENT(std::shared_ptr<FKrtuworksUiLook>, Look)
	SLATE_ARGUMENT(std::shared_ptr<krtu::AnnouncementScreen>, Screen)
	SLATE_ARGUMENT(bool, Stale)
	SLATE_EVENT(FKrtuworksAnnouncementEnded, OnEnded)
	SLATE_EVENT(FKrtuworksAnnouncementNotice, OnNotice)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void Dispose();

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnTouchStarted(const FGeometry& MyGeometry, const FPointerEvent& InTouchEvent) override;

private:
	void Draw();
	void OpenItem(const FString& Id);
	void Back();
	void Press(const FString& Id);
	void PressDone(const FString& Id, const std::optional<krtu::AnnouncementAction>& Action);
	void Close();
	void ScreenChanged();
	void SetPad(bool bValue);
	void FocusLater(const TSharedPtr<SWidget>& Target);
	const std::shared_ptr<krtu::AnnouncementScreen>& Screen() const { return Session->Screen(); }

	std::shared_ptr<FKrtuworksUiLook> Look;
	FKrtuworksAnnouncementNotice OnNotice;
	TSharedPtr<FKrtuworksAnnouncementSession> Session;
	TSharedPtr<FKrtuworksAnnouncementPictures> Pictures;
	TSet<FString> Read;
	FString Open;
	/** What the last draw showed (`KrtuworksAnnouncementView::Signature`): a check that found nothing changed leaves the list as it is. */
	std::string DrawnSignature;
	FString LastRow;
	FString Busy;
	bool bStale = false;
	bool bPad = false;
	/** Keys moved the focus since the pointer last moved: the focused row shows its ring. */
	bool bKeys = false;
	float ScreenHeight = 850.0f;
};
