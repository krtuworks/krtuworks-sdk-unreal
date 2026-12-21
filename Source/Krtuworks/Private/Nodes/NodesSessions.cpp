#include "KrtuworksNodes.h"

#include "Async/Async.h"
#include "KrtuworksConvert.h"
#include "KrtuworksCore/Client.h"
#include "KrtuworksPlatform.h"
#include "KrtuworksSubsystem.h"

using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;

// ── Sign-in ─────────────────────────────────────────────────────────────

UKrtuworksSignInAsGuest* UKrtuworksSignInAsGuest::SignInAsGuest(const UObject* WorldContextObject, const FString& BirthDate, const FString& AcceptedTerms)
{
	UKrtuworksSignInAsGuest* Node = NewObject<UKrtuworksSignInAsGuest>();
	Node->BirthDate = BirthDate;
	Node->AcceptedTerms = AcceptedTerms;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksSignInAsGuest::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	std::optional<std::string> Birth;
	std::optional<std::string> Terms;
	if (!BirthDate.IsEmpty())
	{
		Birth = ToStd(BirthDate);
		Terms = ToStd(AcceptedTerms);
	}
	TWeakObjectPtr<UKrtuworksSignInAsGuest> Self(this);
	Subsystem->RunFor<krtu::Player>(
		[](const krtu::Player& Player) { return Player.subject; },
		[Birth, Terms](krtu::Client& C) { return C.signInAsGuest(Birth, Terms); },
		[Self](const krtu::Player& Player) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast(KrtuworksConvert::ToPlayer(Player));
				Self->SetReadyToDestroy();
			}
		},
		[Self](const FKrtuworksError& Error) {
			if (Self.IsValid())
			{
				Self->Fail(Error);
			}
		});
}

UKrtuworksSignInWithPlatform* UKrtuworksSignInWithPlatform::SignInWithPlatform(const UObject* WorldContextObject)
{
	UKrtuworksSignInWithPlatform* Node = NewObject<UKrtuworksSignInWithPlatform>();
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksSignInWithPlatform::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	TWeakObjectPtr<UKrtuworksSignInWithPlatform> Self(this);
	Subsystem->RunFor<krtu::Player>(
		[](const krtu::Player& Player) { return Player.subject; },
		[](krtu::Client& C) { return C.signInWithPlatform(); },
		[Self](const krtu::Player& Player) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast(KrtuworksConvert::ToPlayer(Player));
				Self->SetReadyToDestroy();
			}
		},
		[Self](const FKrtuworksError& Error) {
			if (Self.IsValid())
			{
				Self->Fail(Error);
			}
		});
}

UKrtuworksSignIn* UKrtuworksSignIn::SignIn(const UObject* WorldContextObject)
{
	UKrtuworksSignIn* Node = NewObject<UKrtuworksSignIn>();
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksSignIn::Cancel()
{
	CancelToken.cancel();
}

void UKrtuworksSignIn::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	const krtu::CancelToken Cancel = CancelToken;
	TWeakObjectPtr<UKrtuworksSignIn> Self(this);
	Subsystem->RunFor<krtu::Player>(
		[](const krtu::Player& Player) { return Player.subject; },
		[Cancel](krtu::Client& C) {
			if (KrtuworksPlatform::SignsInOnPhone())
			{
				return C.signInWithApp(&KrtuworksPlatform::AuthenticateOnPhone, Cancel);
			}
			return C.signInWithBrowser(
				[](const std::string& Url) {
					// The browser opens from the game thread (macOS and Android want it there).
					AsyncTask(ENamedThreads::GameThread, [Address = ToFString(Url)]() { FPlatformProcess::LaunchURL(*Address, nullptr, nullptr); });
				},
				Cancel);
		},
		[Self](const krtu::Player& Player) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast(KrtuworksConvert::ToPlayer(Player));
				Self->SetReadyToDestroy();
			}
		},
		[Self](const FKrtuworksError& Error) {
			if (Self.IsValid())
			{
				Self->Fail(Error);
			}
		});
}

UKrtuworksSignInWithCode* UKrtuworksSignInWithCode::SignInWithCode(const UObject* WorldContextObject, const FString& DeviceName)
{
	UKrtuworksSignInWithCode* Node = NewObject<UKrtuworksSignInWithCode>();
	Node->DeviceName = DeviceName;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksSignInWithCode::Cancel()
{
	CancelToken.cancel();
}

void UKrtuworksSignInWithCode::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	std::optional<std::string> Name;
	if (!DeviceName.IsEmpty())
	{
		Name = ToStd(DeviceName);
	}
	const krtu::CancelToken Cancel = CancelToken;
	TWeakObjectPtr<UKrtuworksSignInWithCode> Self(this);
	Subsystem->RunFor<krtu::Player>(
		[](const krtu::Player& Player) { return Player.subject; },
		[Name, Cancel, Self](krtu::Client& C) {
			const krtu::DeviceLink Link = C.startDeviceLink(Name);
			AsyncTask(ENamedThreads::GameThread, [Self, Shown = KrtuworksConvert::ToDeviceLink(Link)]() {
				if (Self.IsValid())
				{
					Self->OnCode.Broadcast(Shown);
				}
			});
			return C.finishDeviceLink(Link, Cancel);
		},
		[Self](const krtu::Player& Player) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast(KrtuworksConvert::ToPlayer(Player));
				Self->SetReadyToDestroy();
			}
		},
		[Self](const FKrtuworksError& Error) {
			if (Self.IsValid())
			{
				Self->Fail(Error);
			}
		});
}

UKrtuworksSignOut* UKrtuworksSignOut::SignOut(const UObject* WorldContextObject)
{
	UKrtuworksSignOut* Node = NewObject<UKrtuworksSignOut>();
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksSignOut::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	TWeakObjectPtr<UKrtuworksSignOut> Self(this);
	Subsystem->RunFor<bool>(
		[](const bool&) { return std::string(); },
		[](krtu::Client& C) {
			C.signOut();
			return true;
		},
		[Self](const bool&) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast();
				Self->SetReadyToDestroy();
			}
		},
		[Self](const FKrtuworksError& Error) {
			if (Self.IsValid())
			{
				Self->Fail(Error);
			}
		});
}

UKrtuworksStartNewGuest* UKrtuworksStartNewGuest::StartNewGuest(const UObject* WorldContextObject, const FString& KeyThumbprint, int64 KeyAttempt)
{
	UKrtuworksStartNewGuest* Node = NewObject<UKrtuworksStartNewGuest>();
	Node->KeyThumbprint = KeyThumbprint;
	Node->KeyAttempt = KeyAttempt;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksStartNewGuest::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	std::optional<std::string> Key;
	if (!KeyThumbprint.IsEmpty())
	{
		Key = ToStd(KeyThumbprint);
	}
	std::optional<std::int64_t> Attempt;
	if (KeyAttempt >= 0)
	{
		Attempt = static_cast<std::int64_t>(KeyAttempt);
	}
	TWeakObjectPtr<UKrtuworksStartNewGuest> Self(this);
	Subsystem->RunFor<bool>(
		[](const bool&) { return std::string(); },
		[Key, Attempt](krtu::Client& C) {
			C.startNewGuest(Key, Attempt);
			return true;
		},
		[Self](const bool&) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast();
				Self->SetReadyToDestroy();
			}
		},
		[Self](const FKrtuworksError& Error) {
			if (Self.IsValid())
			{
				Self->Fail(Error);
			}
		});
}
