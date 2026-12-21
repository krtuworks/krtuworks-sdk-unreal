#include "UnrealHttpTransport.h"

#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "KrtuworksConvert.h"
#include "KrtuworksCore/Error.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <stdexcept>

namespace
{
	/** The request's end as the engine reports it, shared with its callback (which may come after a timeout). */
	struct FHttpWait
	{
		std::mutex Mutex;
		std::condition_variable Done;
		bool bFinished = false;
		bool bConnected = false;
		FHttpResponsePtr Response;
		/** How big the answer is, once its headers said so. */
		std::atomic<std::int64_t> AnnouncedBytes{0};
	};

	/** Counts a call as inside `send` for as long as it lives, so `close` can wait for the last one to leave. */
	class FInSend
	{
	public:
		FInSend(std::mutex& InMutex, std::condition_variable& InLeft, int& InCount) : Mutex(InMutex), Left(InLeft), Count(InCount)
		{
			std::lock_guard<std::mutex> Lock(Mutex);
			++Count;
		}
		~FInSend()
		{
			{
				std::lock_guard<std::mutex> Lock(Mutex);
				--Count;
			}
			Left.notify_all();
		}

	private:
		std::mutex& Mutex;
		std::condition_variable& Left;
		int& Count;
	};

	constexpr auto CloseWait = std::chrono::seconds(3);
	/** How often a waiting call looks whether the transport was closed. */
	constexpr auto CloseLook = std::chrono::milliseconds(100);
}

void FUnrealHttpTransport::close()
{
	bClosed.store(true);
	std::unique_lock<std::mutex> Lock(Mutex);
	Left.wait_for(Lock, CloseWait, [this] { return InSend == 0; });
}

krtu::HttpAnswer FUnrealHttpTransport::send(const krtu::HttpCall& Call)
{
	if (IsInGameThread())
	{
		throw std::logic_error("the SDK's HTTP calls run off the game thread (the engine finishes requests on it)");
	}
	// Counted before the flag is read: a call that passes the flag is one `close` waits for.
	const FInSend Inside(Mutex, Left, InSend);
	if (bClosed.load())
	{
		throw krtu::Error("network_error", "No answer: the network is closed (the game is quitting).");
	}
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(KrtuworksConvert::ToFString(Call.url));
	Request->SetVerb(KrtuworksConvert::ToFString(Call.method));
	for (const auto& Header : Call.headers.all())
	{
		Request->SetHeader(KrtuworksConvert::ToFString(Header.first), KrtuworksConvert::ToFString(Header.second));
	}
	if (!Call.body.empty())
	{
		Request->SetContent(KrtuworksConvert::ToArray(Call.body));
	}
	// A call with little to move keeps the base time; a big body, and a big answer once its headers told the size, is given the time a slow connection needs for it
	// (the wait below). The engine's own timeout cannot grow while a request runs, so it is set to the longest any answer may need and only backs the wait up; a transfer that
	// stalls is ended by its activity timeout (http.HttpActivityTimeout, 30 s by default).
	const std::int64_t BodyBytes = static_cast<std::int64_t>(Call.body.size());
	Request->SetTimeout(static_cast<float>(Call.timeoutSeconds > 0 ? Call.timeoutSeconds : krtu::HttpLimits::secondsFor(BodyBytes, krtu::HttpLimits::largestAnswerBytes)));
	// Complete on the HTTP thread: the game thread may be waiting on this very call (quit waits for the session's end), and the
	// default would queue the completion on the game thread, behind that wait.
	Request->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnHttpThread);
	const std::shared_ptr<FHttpWait> Wait = std::make_shared<FHttpWait>();
	Request->OnProcessRequestComplete().BindLambda([Wait](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected) {
		{
			std::lock_guard<std::mutex> Lock(Wait->Mutex);
			Wait->Response = Response;
			Wait->bConnected = bConnected;
			Wait->bFinished = true;
		}
		Wait->Done.notify_all();
	});
	Request->OnHeaderReceived().BindLambda([Wait](FHttpRequestPtr, const FString& Name, const FString& Value) {
		const std::int64_t Announced = krtu::HttpLimits::announcedBytes(KrtuworksConvert::ToStd(Name), KrtuworksConvert::ToStd(Value));
		if (Announced > 0)
		{
			Wait->AnnouncedBytes.store(Announced);
		}
	});
	const std::string Host = Call.url.substr(0, Call.url.find('/', Call.url.find("://") + 3));
	if (!Request->ProcessRequest())
	{
		throw krtu::Error("network_error", "No answer from " + Host + ": the request did not start.");
	}
	std::unique_lock<std::mutex> Lock(Wait->Mutex);
	const auto Started = std::chrono::steady_clock::now();
	while (!Wait->bFinished)
	{
		const int Limit = Call.timeoutSeconds > 0 ? Call.timeoutSeconds : krtu::HttpLimits::secondsFor(BodyBytes, Wait->AnnouncedBytes.load());
		const bool bOut = std::chrono::steady_clock::now() >= Started + std::chrono::seconds(Limit);
		if (bOut || bClosed.load())
		{
			Lock.unlock();
			Request->CancelRequest();
			throw krtu::Error("network_error", "No answer from " + Host + (bOut ? ": timed out." : ": the game is quitting."));
		}
		Wait->Done.wait_for(Lock, CloseLook, [&Wait] { return Wait->bFinished; });
	}
	if (!Wait->bConnected || !Wait->Response.IsValid())
	{
		throw krtu::Error("network_error", "No answer from " + Host + ".");
	}
	krtu::HttpAnswer Answer;
	Answer.status = Wait->Response->GetResponseCode();
	for (const FString& Line : Wait->Response->GetAllHeaders())
	{
		FString Name;
		FString Value;
		if (Line.Split(TEXT(":"), &Name, &Value))
		{
			Answer.headers.set(KrtuworksConvert::ToStd(Name.TrimStartAndEnd()), KrtuworksConvert::ToStd(Value.TrimStartAndEnd()));
		}
	}
	Answer.body = KrtuworksConvert::ToBytes(Wait->Response->GetContent());
	return Answer;
}
