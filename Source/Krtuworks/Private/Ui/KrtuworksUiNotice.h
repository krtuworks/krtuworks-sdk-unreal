#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "SKrtuworksAccount.h"

#include <memory>

struct FKrtuworksUiLook;

/** A line in the corner that goes away by itself. Game thread. */
class FKrtuworksNoticeLine : public std::enable_shared_from_this<FKrtuworksNoticeLine>
{
public:
	explicit FKrtuworksNoticeLine(std::shared_ptr<FKrtuworksUiLook> InLook) : Look(std::move(InLook)) {}

	void Open(const FString& Line);
	void Close();

private:
	std::shared_ptr<FKrtuworksUiLook> Look;
	TSharedPtr<SKrtuworksNotice> Notice;
	FTSTicker::FDelegateHandle Timer;
};
