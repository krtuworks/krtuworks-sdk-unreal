#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCore/Types.h"
#include "Styling/SlateBrush.h"

#include <memory>

class FKrtuworksRemoteImage;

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
