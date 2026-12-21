#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCore/Client.h"
#include "KrtuworksCrashLog.h"
#include "KrtuworksCrashSink.h"

#include <memory>
#include <string>
#include <vector>

/** An ensure the engine ran: its stack is taken where it fails, named and sent on a thread of its own. */
class FKrtuworksCrashEnsure
{
public:
	explicit FKrtuworksCrashEnsure(std::string InProjectName);

	/** An ensure ran: the stack is taken here (cheap), named and sent on a thread of its own. */
	void OnEnsure(const std::shared_ptr<FKrtuworksCrashSink>& Sink, FKrtuworksCrashLog& Log);

private:
	/** The frames of a stack named as the studio's symbols read them: module and offset always, names where the engine has them. */
	static std::vector<krtu::CrashFrame> NameFrames(const std::vector<uint64>& Addresses, const std::string& ProjectName);

	std::string ProjectName;
};
