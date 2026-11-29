#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <memory>

namespace KrtuworksHandOff
{
	/**
	 * Hands `Tell` to another thread through `Post` and waits up to `Limit` for its answer. Past it the hand-off is given
	 * up: `Tell` then never runs, and the answer is false. Either `Tell` runs and its answer is returned, or it does not
	 * run and the answer is false; never both.
	 */
	inline bool Wait(const std::function<void(std::function<void()>)>& Post, std::function<bool()> Tell, std::chrono::milliseconds Limit)
	{
		// 0 waiting, 1 taken by the other thread, 2 given up here (the other thread then leaves it).
		struct FState
		{
			std::atomic<int> Step{0};
			std::promise<bool> Answer;
		};
		const std::shared_ptr<FState> State = std::make_shared<FState>();
		std::future<bool> Answer = State->Answer.get_future();
		Post([State, Tell = std::move(Tell)]() {
			int Waiting = 0;
			if (State->Step.compare_exchange_strong(Waiting, 1))
			{
				bool bTold = false;
				try
				{
					bTold = Tell();
				}
				catch (...)
				{
				}
				State->Answer.set_value(bTold);
			}
		});
		if (Answer.wait_for(Limit) != std::future_status::ready)
		{
			int Waiting = 0;
			if (State->Step.compare_exchange_strong(Waiting, 2))
			{
				return false;
			}
		}
		return Answer.get();
	}
}
