#include "KrtuworksCrashEnsure.h"

#include "Async/Async.h"
#include "HAL/PlatformStackWalk.h"

#include <cstdio>
#include <mutex>

namespace
{
	/** Longest stack kept for an ensure. */
	constexpr uint32 MaxStackDepth = 48;

	/** `0x1a2b`. */
	std::string HexOffset(uint64 Offset)
	{
		char Text[24];
		std::snprintf(Text, sizeof Text, "0x%llx", static_cast<unsigned long long>(Offset));
		return Text;
	}

	/** The last part of a module's path. */
	std::string BaseName(const std::string& Path)
	{
		const std::size_t Cut = Path.find_last_of("/\\");
		return Cut == std::string::npos ? Path : Path.substr(Cut + 1);
	}
}

FKrtuworksCrashEnsure::FKrtuworksCrashEnsure(std::string InProjectName) : ProjectName(std::move(InProjectName))
{
}

/** The frames of a stack named as the studio's symbols read them: module and offset always, names where the engine has them. */
std::vector<krtu::CrashFrame> FKrtuworksCrashEnsure::NameFrames(const std::vector<uint64>& Addresses, const std::string& ProjectName)
{
	FPlatformStackWalk::InitStackWalking();
	std::vector<krtu::CrashFrame> Frames;
	for (const uint64 Address : Addresses)
	{
		FProgramCounterSymbolInfo Info;
		FPlatformStackWalk::ProgramCounterToSymbolInfo(Address, Info);
		krtu::CrashFrame Frame;
		if (Info.FunctionName[0] != 0)
		{
			Frame.function = std::string(Info.FunctionName);
		}
		if (Info.ModuleName[0] != 0)
		{
			Frame.module = BaseName(Info.ModuleName);
		}
		if (Info.Filename[0] != 0)
		{
			Frame.file = std::string(Info.Filename);
		}
		if (Info.LineNumber > 0)
		{
			Frame.line = static_cast<int>(Info.LineNumber);
		}
		Frame.moduleOffset = HexOffset(Info.OffsetInModule);
		const std::string Where = Frame.module.value_or("") + " " + Frame.file.value_or("");
		Frame.inApp = !ProjectName.empty() && Where.find(ProjectName) != std::string::npos;
		Frames.push_back(std::move(Frame));
	}
	return Frames;
}

/** An ensure ran: the stack is taken here (cheap), named and sent on a thread of its own. */
void FKrtuworksCrashEnsure::OnEnsure(const std::shared_ptr<FKrtuworksCrashSink>& Sink, FKrtuworksCrashLog& Log)
{
	uint64 Addresses[MaxStackDepth] = {};
	const uint32 Count = FPlatformStackWalk::CaptureStackBackTrace(Addresses, MaxStackDepth);
	std::vector<uint64> Stack(Addresses, Addresses + Count);
	std::string Message;
	{
		Message = Log.LastErrorLine();
	}
	// Whose the ensure is, read as it fails: naming the stack takes a while, and another player may sign in meanwhile.
	std::optional<krtu::CrashContext> Context;
	if (const std::shared_ptr<krtu::Client> Held = Sink->Client.lock())
	{
		Context = Held->crashContext();
	}
	Async(EAsyncExecution::Thread, [SinkRef = std::weak_ptr<FKrtuworksCrashSink>(Sink), Name = ProjectName, Stack = std::move(Stack), Message = std::move(Message), Context = std::move(Context)]() {
		const std::shared_ptr<FKrtuworksCrashSink> Held = SinkRef.lock();
		if (!Held)
		{
			return;
		}
		krtu::CrashInput Input;
		Input.kind = "ASSERT";
		Input.type = "Ensure";
		Input.message = Message.empty() ? std::string("An ensure failed") : Message;
		Input.handled = true;
		Input.frames = NameFrames(Stack, Name);
		Input.context = Context;
		Held->Send(std::move(Input));
	});
}
