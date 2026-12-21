#pragma once

#include "CoreMinimal.h"
#include "KrtuworksAnnouncementSession.h"
#include "KrtuworksCore/Types.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

struct FKrtuworksUiLook;
class FKrtuworksAnnouncementPictures;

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
	void ScreenChanged();
	/** The page on show was withdrawn: the one now in its place is on show, so it is seen, its button works and it is counted. True when it changed. */
	bool SettleCurrent();
	void SetPad(bool bValue);
	int32 IndexOfCurrent(const std::vector<krtu::AnnouncementItem>& Items) const;
	const std::shared_ptr<krtu::AnnouncementScreen>& Screen() const { return Session->Screen(); }

	std::shared_ptr<FKrtuworksUiLook> Look;
	FKrtuworksAnnouncementNotice OnNotice;
	TSharedPtr<FKrtuworksAnnouncementSession> Session;
	TSharedPtr<FKrtuworksAnnouncementPictures> Pictures;
	FString Current;
	/** Where the page on show was in the list: a page that is withdrawn is replaced by the one now in its place. */
	int32 PageAt = 0;
	/** What the last draw showed (`KrtuworksAnnouncementView::Signature`): a check that found nothing changed leaves the window as it is. */
	std::string DrawnSignature;
	FString Busy;
	FString Notice;
	bool bPad = false;
	/** When the window first drew (seconds); A and Enter are ignored for a moment after it. */
	double OpenedAt = -1.0;
	/** The height of the screen in layout units: the window and its picture stay within it. */
	float ScreenHeight = 850.0f;
};
