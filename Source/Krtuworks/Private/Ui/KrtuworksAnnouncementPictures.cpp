#include "KrtuworksAnnouncementPictures.h"

#include "KrtuworksConvert.h"
#include "KrtuworksRemoteImage.h"

using KrtuworksConvert::ToFString;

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
