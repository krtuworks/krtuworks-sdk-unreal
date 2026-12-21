#pragma once

#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "KrtuworksUiPending.h"
#include "KrtuworksUiViewport.h"
#include "SKrtuworksAccount.h"
#include "Widgets/SWidget.h"

#include <memory>

/**
 * A card in the corner of the screen that asks one question and never stops the game (the link reminder, the "game closed
 * unexpectedly" prompt): it answers `Later` when nobody does within `Seconds`. Game thread.
 */
template <class TAnswer>
class TKrtuworksCorner : public std::enable_shared_from_this<TKrtuworksCorner<TAnswer>>
{
public:
	using FPending = TPending<TAnswer>;
	/** Builds the card; its two buttons answer through the delegates it is given (the accepting one first). */
	using FMakeCard = TFunction<TSharedRef<SWidget>(FKrtuworksChosen Accept, FKrtuworksChosen Later)>;

	TKrtuworksCorner(TAnswer InAccept, TAnswer InLater, float InSeconds, FMakeCard InMakeCard) : Accept(InAccept), Later(InLater), Seconds(InSeconds), MakeCard(MoveTemp(InMakeCard)) {}

	/** Puts the card up for `Pending`; without a viewport the answer is `Later`. */
	void Open(const std::shared_ptr<FPending>& Pending)
	{
		Close(Later);
		if (!KrtuworksUiViewport::Exists())
		{
			Pending->Set(Later);
			return;
		}
		Asking = Pending;
		const std::weak_ptr<TKrtuworksCorner> Weak = this->weak_from_this();
		Card = MakeCard(FKrtuworksChosen::CreateLambda([Weak, Answer = Accept]() { Answered(Weak, Answer); }), FKrtuworksChosen::CreateLambda([Weak, Answer = Later]() { Answered(Weak, Answer); }));
		KrtuworksUiViewport::Add(Card.ToSharedRef(), KrtuworksUiViewport::CornerOrder);
		Timer = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Pending](float) {
			if (const std::shared_ptr<TKrtuworksCorner> Self = Weak.lock())
			{
				if (Self->Asking == Pending)
				{
					Self->Close(Self->Later);
				}
			}
			return false;
		}), Seconds);
	}

	/** Takes the card down and answers the waiting question. */
	void Close(TAnswer Answer)
	{
		if (Card.IsValid())
		{
			KrtuworksUiViewport::Remove(Card.ToSharedRef());
		}
		Card.Reset();
		if (Asking)
		{
			FTSTicker::GetCoreTicker().RemoveTicker(Timer);
			Asking->Set(Answer);
			Asking.reset();
		}
	}

private:
	/** A button was pressed: the card closes on the next turn, not while the button is still handling the press. */
	static void Answered(const std::weak_ptr<TKrtuworksCorner>& Weak, TAnswer Answer)
	{
		AsyncTask(ENamedThreads::GameThread, [Weak, Answer]() {
			if (const std::shared_ptr<TKrtuworksCorner> Self = Weak.lock())
			{
				Self->Close(Answer);
			}
		});
	}

	const TAnswer Accept;
	const TAnswer Later;
	const float Seconds;
	const FMakeCard MakeCard;
	TSharedPtr<SWidget> Card;
	std::shared_ptr<FPending> Asking;
	FTSTicker::FDelegateHandle Timer;
};
