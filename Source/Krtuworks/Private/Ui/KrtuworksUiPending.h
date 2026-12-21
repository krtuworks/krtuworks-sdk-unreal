#pragma once

#include "KrtuworksCore/Ui.h"

#include <chrono>
#include <future>
#include <mutex>
#include <optional>

/** One question waiting for its answer: set once, by whoever comes first. */
template <class TAnswer>
class TPending
{
public:
	TPending() : Future(Promise.get_future()) {}

	void Set(const TAnswer& Answer)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		if (!bSet)
		{
			bSet = true;
			Promise.set_value(Answer);
		}
	}

	/** True once the answer is there. */
	bool Wait(std::chrono::milliseconds Duration) { return Future.wait_for(Duration) == std::future_status::ready; }

	TAnswer Get() { return Future.get(); }

private:
	std::mutex Mutex;
	bool bSet = false;
	std::promise<TAnswer> Promise;
	std::future<TAnswer> Future;
};

using FPendingAnswer = TPending<krtu::UiAnswer>;
using FPendingReminder = TPending<krtu::UiReminderAnswer>;
using FPendingCrash = TPending<krtu::UiCrashAnswer>;
using FPendingAction = TPending<std::optional<krtu::AnnouncementAction>>;
