#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCore/Client.h"
#include "KrtuworksCrashSink.h"

#include <functional>
#include <mutex>
#include <string>
#include <vector>

class FOutputDevice;

/** The engine's error lines, kept until the core's log takes them: never reported by themselves; the SDK's own lines are left out. */
class FKrtuworksCrashLog
{
public:
	/** An error line with the moment it was written: it goes to that player's log, whoever plays when it is handed over. */
	struct FLine
	{
		krtu::CallMoment Moment;
		std::string Text;
	};

	explicit FKrtuworksCrashLog(FKrtuworksCrashSink& InSink);
	~FKrtuworksCrashLog();

	/** Starts listening to the engine's log; `Note` gets each error line. */
	void Attach(std::function<void(const std::string&)> Note);
	void Detach();
	void NoteLine(const std::string& Line, bool bError);
	/** The lines waiting for the core, which are no longer waiting. */
	std::vector<FLine> TakeLines();
	/** The last error line, or empty. */
	std::string LastErrorLine();

private:
	FKrtuworksCrashSink& Sink;
	std::mutex LineMutex;
	std::vector<FLine> Lines;
	std::string LastError;
	TUniquePtr<FOutputDevice> Device;
};
