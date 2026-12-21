#include "KrtuworksCrashLog.h"

#include "CoreGlobals.h"
#include "KrtuworksConvert.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"

using KrtuworksConvert::ToStd;

namespace
{
	/** Error lines waiting for the core's log are cut here: a burst of errors costs the oldest. */
	constexpr std::size_t MaxPendingLines = 200;

	/** Errors in the engine's log go to the core's log ring (never reported by themselves); the SDK's own lines are left out. */
	class FErrorLogRing : public FOutputDevice
	{
	public:
		FErrorLogRing(std::function<void(const std::string&)> InNote) : Note(std::move(InNote)), Own(TEXT("LogKrtuworks")) {}

		virtual void Serialize(const TCHAR* Text, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			const ELogVerbosity::Type Level = static_cast<ELogVerbosity::Type>(Verbosity & ELogVerbosity::VerbosityMask);
			if ((Level != ELogVerbosity::Error && Level != ELogVerbosity::Fatal) || Category == Own || bInside)
			{
				return;
			}
			bInside = true;
			Note("[" + ToStd(Category.ToString()) + "] " + ToStd(FString(Text)));
			bInside = false;
		}

		virtual bool CanBeUsedOnAnyThread() const override { return true; }

	private:
		std::function<void(const std::string&)> Note;
		FName Own;
		static thread_local bool bInside;
	};

	thread_local bool FErrorLogRing::bInside = false;
}

void FKrtuworksCrashLog::NoteLine(const std::string& Line, bool bError)
{
	// Any thread: the moment is read from the core's own short lock, which is never held across the engine.
	krtu::CallMoment Moment;
	if (const std::shared_ptr<krtu::Client> Held = Sink.Client.lock())
	{
		Moment = Held->callMoment();
	}
	std::lock_guard<std::mutex> Lock(LineMutex);
	if (bError)
	{
		LastError = Line;
	}
	if (Lines.size() >= MaxPendingLines)
	{
		Lines.erase(Lines.begin());
	}
	Lines.push_back(FLine{std::move(Moment), Line});
}

FKrtuworksCrashLog::FKrtuworksCrashLog(FKrtuworksCrashSink& InSink) : Sink(InSink)
{
}

FKrtuworksCrashLog::~FKrtuworksCrashLog() = default;

void FKrtuworksCrashLog::Attach(std::function<void(const std::string&)> Note)
{
	Device = TUniquePtr<FOutputDevice>(new FErrorLogRing(std::move(Note)));
	GLog->AddOutputDevice(Device.Get());
}

void FKrtuworksCrashLog::Detach()
{
	if (Device)
	{
		GLog->RemoveOutputDevice(Device.Get());
	}
}

std::vector<FKrtuworksCrashLog::FLine> FKrtuworksCrashLog::TakeLines()
{
	std::vector<FLine> Pending;
	{
		std::lock_guard<std::mutex> Lock(LineMutex);
		Pending.swap(Lines);
	}
	return Pending;
}

std::string FKrtuworksCrashLog::LastErrorLine()
{
	std::lock_guard<std::mutex> Lock(LineMutex);
	return LastError;
}
