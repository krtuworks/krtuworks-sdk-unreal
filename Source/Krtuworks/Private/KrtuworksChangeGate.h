// A change of player waiting for the game thread to clear the crash reporter; no engine types, so it is tested
// without the engine.
#pragma once

#include <algorithm>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

#include "KrtuworksCore/Types.h"

namespace KrtuworksChangeGate
{
	/**
	 * A change of player waits here until the game thread has cleared what the engine's crash reporter holds of the
	 * leaving player, with no time limit: a change let through before that leaves the earlier player's session on a
	 * hard crash of the next one. The game thread never waits for a change (it clears at once when it changes the
	 * player itself), and a change takes no lock the game thread needs, so a busy game thread only delays it.
	 *
	 * Closing (the watch stopping, game thread) clears for every change still waiting and lets it go. A change after
	 * that passes at once: nobody plays through the SDK any more, the fields name the last one who did.
	 */
	class FGate : public std::enable_shared_from_this<FGate>
	{
	public:
		using FClear = std::function<void(const krtu::PlayerTurn& Leaving)>;
		using FPost = std::function<void(std::function<void()>)>;

		/** Game thread: from here on a change waits for `InClear`. */
		void Open(FClear InClear)
		{
			std::lock_guard<std::mutex> Lock(Mutex);
			Clear = std::move(InClear);
			bClosed = false;
		}

		/**
		 * The thread changing the player, before it does: returns once the reporter is cleared. Off the game thread
		 * the clearing is handed to it through `Post`.
		 */
		void BeforeChange(const krtu::PlayerTurn& Leaving, bool bOnGameThread, const FPost& Post)
		{
			if (bOnGameThread)
			{
				FClear Now;
				{
					std::lock_guard<std::mutex> Lock(Mutex);
					if (bClosed)
					{
						return;
					}
					Now = Clear;
				}
				if (Now)
				{
					Now(Leaving);
				}
				return;
			}
			const std::shared_ptr<FAsk> Ask = std::make_shared<FAsk>();
			Ask->Leaving = Leaving;
			{
				std::lock_guard<std::mutex> Lock(Mutex);
				if (bClosed || !Clear)
				{
					return;
				}
				Waiting.push_back(Ask);
			}
			const std::weak_ptr<FGate> Weak = shared_from_this();
			Post([Weak, Ask]() {
				if (const std::shared_ptr<FGate> Self = Weak.lock())
				{
					Self->ClearFor(Ask);
				}
			});
			std::unique_lock<std::mutex> Lock(Mutex);
			Cleared.wait(Lock, [&Ask] { return Ask->bDone; });
		}

		/** Game thread: clears for the changes still waiting, lets them go, and lets every later one pass. */
		void Close()
		{
			FClear Last;
			std::vector<std::shared_ptr<FAsk>> Asked;
			{
				std::lock_guard<std::mutex> Lock(Mutex);
				bClosed = true;
				Last = std::move(Clear);
				Clear = nullptr;
				Asked.swap(Waiting);
			}
			if (!Asked.empty() && Last)
			{
				Last(Asked.back()->Leaving);
			}
			{
				std::lock_guard<std::mutex> Lock(Mutex);
				for (const std::shared_ptr<FAsk>& Ask : Asked)
				{
					Ask->bDone = true;
				}
			}
			Cleared.notify_all();
		}

	private:
		struct FAsk
		{
			krtu::PlayerTurn Leaving;
			bool bDone = false;
		};

		/** Game thread: the handed clearing, unless closing took care of it. */
		void ClearFor(const std::shared_ptr<FAsk>& Ask)
		{
			FClear Now;
			{
				std::lock_guard<std::mutex> Lock(Mutex);
				if (Ask->bDone || bClosed)
				{
					return;
				}
				Now = Clear;
			}
			if (Now)
			{
				Now(Ask->Leaving);
			}
			{
				std::lock_guard<std::mutex> Lock(Mutex);
				Ask->bDone = true;
				Waiting.erase(std::remove(Waiting.begin(), Waiting.end(), Ask), Waiting.end());
			}
			Cleared.notify_all();
		}

		std::mutex Mutex;
		std::condition_variable Cleared;
		FClear Clear;
		bool bClosed = false;
		std::vector<std::shared_ptr<FAsk>> Waiting;
	};
}
