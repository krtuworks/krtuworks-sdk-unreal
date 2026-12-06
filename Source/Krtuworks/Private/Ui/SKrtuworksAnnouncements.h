#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCore/Types.h"
#include "Styling/SlateBrush.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

#include <memory>
#include <optional>

struct FKrtuworksUiLook;
class FKrtuworksRemoteImage;

DECLARE_DELEGATE_OneParam(FKrtuworksAnnouncementEnded, const std::optional<krtu::AnnouncementAction>&);
DECLARE_DELEGATE_OneParam(FKrtuworksAnnouncementNotice, const FString&);

/**
 * The pictures of an announcement screen, by announcement: each loads once, behind the page that shows it. A picture
 * that cannot be had is no picture (never a broken frame).
 */
class FKrtuworksAnnouncementPictures
{
public:
	enum class EState
	{
		Loading,
		Ready,
		Failed
	};

	/** Fills `Url` from memory instead of the network (the engine checks draw sample announcements this way). */
	static void SetSource(TFunction<TSharedPtr<FKrtuworksRemoteImage>(const FString& Url)> Source);

	explicit FKrtuworksAnnouncementPictures(TFunction<void()> InChanged);

	/** Stops the change callback (the screen is gone). */
	void Detach();

	/** The state of the announcement's picture, started loading on first ask; unset when it has none. */
	TOptional<EState> StateOf(const krtu::AnnouncementItem& Item);
	const FSlateBrush* BrushOf(const FString& Id) const;
	/** A picture still loading is given up: its page opens without it and stays so. */
	void GiveUp(const krtu::AnnouncementItem& Item);

private:
	struct FEntry
	{
		EState State = EState::Loading;
		TSharedPtr<FKrtuworksRemoteImage> Image;
	};

	void Finish(const FString& Id, EState State);

	TFunction<void()> Changed;
	TMap<FString, FEntry> Entries;
	bool bDetached = false;
};

/**
 * The launch window: one window over a dimmed backdrop, its pages a carousel (arrows, dots, Left and Right, the
 * shoulder buttons), one close (the cross, Escape, B) and each page's one button (a click, Enter, A). The window is as
 * tall as the page it shows, up to the screen; a longer text scrolls inside it. Resolves through `OnEnded` with the
 * pressed button's action, or nothing when the player closed it or its pages left.
 */
class SKrtuworksAnnouncementWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKrtuworksAnnouncementWindow)
	{
	}
	SLATE_ARGUMENT(std::shared_ptr<FKrtuworksUiLook>, Look)
	SLATE_ARGUMENT(std::shared_ptr<krtu::AnnouncementScreen>, Screen)
	SLATE_EVENT(FKrtuworksAnnouncementEnded, OnEnded)
	SLATE_EVENT(FKrtuworksAnnouncementNotice, OnNotice)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** True once the first page's picture is decided (or it has none): the window opens then. */
	bool FirstPictureSettled();
	/** The first page's picture did not come in time: the window opens without it. */
	void GiveUpFirstPicture();
	/** Detaches from the screen without closing it (the host removes the widget). */
	void Dispose();

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnTouchStarted(const FGeometry& MyGeometry, const FPointerEvent& InTouchEvent) override;

private:
	void Draw();
	void Go(int32 To);
	void Press();
	void PressDone(const FString& Id, const std::optional<krtu::AnnouncementAction>& Action);
	void Close();
	void Finish(const std::optional<krtu::AnnouncementAction>& Action);
	void ScreenChanged();
	void SetPad(bool bValue);
	int32 IndexOfCurrent(const std::vector<krtu::AnnouncementItem>& Items) const;

	std::shared_ptr<FKrtuworksUiLook> Look;
	std::shared_ptr<krtu::AnnouncementScreen> Screen;
	FKrtuworksAnnouncementEnded OnEnded;
	FKrtuworksAnnouncementNotice OnNotice;
	TSharedPtr<FKrtuworksAnnouncementPictures> Pictures;
	FString Current;
	FString Busy;
	FString Notice;
	bool bPad = false;
	bool bEnded = false;
	/** When the window first drew (seconds); A and Enter are ignored for a moment after it. */
	double OpenedAt = -1.0;
	/** The height of the screen in layout units: the window and its picture stay within it. */
	float ScreenHeight = 850.0f;
};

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
	void Finish(const std::optional<krtu::AnnouncementAction>& Action);
	void ScreenChanged();
	void SetPad(bool bValue);
	void FocusLater(const TSharedPtr<SWidget>& Target);

	std::shared_ptr<FKrtuworksUiLook> Look;
	std::shared_ptr<krtu::AnnouncementScreen> Screen;
	FKrtuworksAnnouncementEnded OnEnded;
	FKrtuworksAnnouncementNotice OnNotice;
	TSharedPtr<FKrtuworksAnnouncementPictures> Pictures;
	TSet<FString> Read;
	FString Open;
	FString LastRow;
	FString Busy;
	bool bStale = false;
	bool bPad = false;
	/** Keys moved the focus since the pointer last moved: the focused row shows its ring. */
	bool bKeys = false;
	bool bEnded = false;
	float ScreenHeight = 850.0f;
};
