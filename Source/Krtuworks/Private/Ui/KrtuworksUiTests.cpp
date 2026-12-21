// The ready-made screens built inside the engine (headless in the editor: Automation RunTests Krtuworks). Every
// screen kind, the corner reminder, the sign-in button and the account chip construct with their buttons; the core's
// tests cover what each screen answers, these cover that the Slate side draws it.
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "KrtuworksRemoteImage.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "KrtuworksAnnouncementPictures.h"
#include "SKrtuworksAnnouncementInbox.h"
#include "SKrtuworksAnnouncementWindow.h"
#include "UnrealClient.h"
#include "KrtuworksCore/Qr.h"
#include "KrtuworksCore/Ui.h"
#include "Ui/KrtuworksUiLook.h"
#include "Ui/SKrtuworksAccount.h"
#include "Ui/SKrtuworksScreen.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace
{
	constexpr auto KrtuworksUiTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** How many widgets of `Type` sit in the tree under `Widget`, the widget itself included. */
	int32 CountOf(const TSharedRef<SWidget>& Widget, const FName Type)
	{
		int32 Count = Widget->GetType() == Type ? 1 : 0;
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			Count += CountOf(Children->GetChildAt(Index), Type);
		}
		return Count;
	}

	krtu::UiScreen ScreenOf(krtu::UiScreenKind Kind)
	{
		krtu::UiScreen Screen;
		Screen.kind = Kind;
		Screen.termsUrl = "https://id.krtuworks.com/legal/terms/latest";
		Screen.privacyUrl = "https://id.krtuworks.com/legal/privacy/latest";
		switch (Kind)
		{
		case krtu::UiScreenKind::Age:
			for (int Year = 2026; Year > 1906; --Year)
			{
				Screen.years.push_back(Year);
			}
			Screen.signIn = true;
			break;
		case krtu::UiScreenKind::Conflict:
			Screen.slot = "save-1";
			Screen.cards[0].label = "This device";
			Screen.cards[0].newer = true;
			Screen.cards[0].when = "Today";
			Screen.cards[0].size = "12 KB";
			Screen.cards[1].label = "Cloud";
			Screen.cards[1].when = "Yesterday";
			Screen.cards[1].size = "11 KB";
			break;
		case krtu::UiScreenKind::Error:
			Screen.message = "Something went wrong.";
			Screen.retry = true;
			break;
		case krtu::UiScreenKind::Waiting:
			Screen.url = "https://id.krtuworks.com/oidc/auth";
			break;
		case krtu::UiScreenKind::Device:
			Screen.code = "ABCD-EFGH-JK";
			Screen.uri = "https://id.krtuworks.com/link";
			Screen.uriComplete = "https://id.krtuworks.com/link?code=ABCD-EFGH-JK";
			Screen.qr = krtu::qrModules(Screen.uriComplete);
			Screen.expiresAtMs = static_cast<std::int64_t>((FDateTime::UtcNow() - FDateTime(1970, 1, 1)).GetTotalMilliseconds()) + 600000;
			break;
		default:
			break;
		}
		return Screen;
	}
}

namespace
{
	krtu::AnnouncementItem Sample(const char* Id, const char* Title, const char* Body, const char* Date, bool bPicture, const char* ButtonLabel, const char* ButtonKind, bool bRead = false)
	{
		krtu::AnnouncementItem Item;
		Item.id = Id;
		Item.title = Title;
		Item.body = Body;
		Item.startsAt = Date;
		Item.read = bRead;
		if (bPicture)
		{
			Item.image = krtu::AnnouncementImage{std::string("sample://") + Id, 640, 360};
		}
		if (ButtonLabel != nullptr)
		{
			Item.button = krtu::AnnouncementButton{ButtonLabel, ButtonKind, std::string(ButtonKind) == "url" ? "https://example.com/news" : "store/season-pass"};
		}
		return Item;
	}

	std::vector<krtu::AnnouncementItem> SampleItems()
	{
		return {
			Sample("ann_1", "Winter update is live", "New maps, a new season pass and a long list of fixes.\nRead the notes for everything that changed.", "2026-12-04T09:00:00Z", true, "Read the notes", "url"),
			Sample("ann_2", "Double rewards weekend", "Play any match from Friday evening to Sunday night and every reward counts twice.", "2026-12-03T09:00:00Z", true, nullptr, "", true),
			Sample("ann_3", "Server maintenance on Tuesday",
				"The servers go down for about two hours on Tuesday at 08:00 UTC.\n\nNothing is lost: progress made before the break is kept, and matches that are running finish normally. "
				"We are moving to new machines, which makes matchmaking faster in every region. If you play in a club, let your teammates know so nobody is surprised.\n\n"
				"Thank you for your patience. The list of what changes for players, in short: faster queues, new replays, a smaller download.",
				"2026-12-02T09:00:00Z", false, "Open the store", "deeplink"),
			Sample("ann_4", "Community tournament signups", "Signups for the winter tournament open next week.", "2026-11-28T09:00:00Z", false, nullptr, "", true),
			Sample("ann_5", "New language: Turkish", "The game now speaks Turkish in menus and subtitles.", "2026-11-20T09:00:00Z", true, nullptr, "", true),
		};
	}

	/**
	 * A picture made in memory: the two-colour diagonal gradient the web screens' sample data uses for the same
	 * announcement (top left to bottom right), so the shots compare like for like.
	 */
	TSharedPtr<FKrtuworksRemoteImage> SamplePicture(const FString& Url)
	{
		struct FStops
		{
			const TCHAR* Id;
			FColor From;
			FColor To;
		};
		static const FStops Gradients[] = {
			{TEXT("ann_1"), FColor(0x3D, 0x2B, 0xFF), FColor(0x41, 0xFF, 0x1A)},
			{TEXT("ann_2"), FColor(0xFF, 0x2B, 0x6E), FColor(0xFF, 0xE0, 0x1A)},
			{TEXT("ann_5"), FColor(0xC4, 0x00, 0x6E), FColor(0xE6, 0xFF, 0x3D)},
		};
		if (!Url.StartsWith(TEXT("sample://")))
		{
			return nullptr;
		}
		const FString Id = Url.RightChop(9);
		FColor From(0x80, 0x80, 0x80);
		FColor To(0xC0, 0xC0, 0xC0);
		for (const FStops& Stops : Gradients)
		{
			if (Id == Stops.Id)
			{
				From = Stops.From;
				To = Stops.To;
			}
		}
		constexpr int32 Width = 640;
		constexpr int32 Height = 360;
		TArray<uint8> Pixels;
		Pixels.SetNumUninitialized(Width * Height * 4);
		const auto Mix = [](uint8 A, uint8 B, float T) { return static_cast<uint8>(FMath::RoundToInt(A + (B - A) * T)); };
		for (int32 Y = 0; Y < Height; ++Y)
		{
			for (int32 X = 0; X < Width; ++X)
			{
				const float T = 0.5f * (static_cast<float>(X) / (Width - 1) + static_cast<float>(Y) / (Height - 1));
				uint8* Pixel = &Pixels[(Y * Width + X) * 4];
				Pixel[0] = Mix(From.B, To.B, T);
				Pixel[1] = Mix(From.G, To.G, T);
				Pixel[2] = Mix(From.R, To.R, T);
				Pixel[3] = 255;
			}
		}
		return FKrtuworksRemoteImage::FromBgra(Pixels, Width, Height);
	}

	/**
	 * Opens the window and the section over sample announcements in the game viewport, once per theme, and writes a
	 * screenshot of each (`-KrtuworksShotsDir=<dir>`, the size is the viewport's: -ResX -ResY).
	 */
	class FKrtuworksShotsCommand : public IAutomationLatentCommand
	{
	public:
		FKrtuworksShotsCommand(FAutomationTestBase* InTest, const FString& InDirectory) : Test(InTest), Directory(InDirectory), Started(FPlatformTime::Seconds())
		{
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			switch (Phase)
			{
			case EPhase::WaitForViewport:
				if (GEngine != nullptr && GEngine->GameViewport != nullptr && GEngine->GameViewport->Viewport != nullptr && FSlateApplication::IsInitialized())
				{
					Phase = EPhase::Build;
				}
				else if (Now - Started > 90.0)
				{
					Test->AddError(TEXT("no game viewport to draw on"));
					return true;
				}
				return false;
			case EPhase::Build:
			{
				if (Job >= 4)
				{
					return true;
				}
				const bool bLight = Job >= 2;
				const bool bInbox = (Job % 2) == 1;
				const std::shared_ptr<FKrtuworksUiLook> Look = std::make_shared<FKrtuworksUiLook>();
				Look->Theme = bLight ? FKrtuworksUiTheme::Light() : FKrtuworksUiTheme();
				FKrtuworksAnnouncementPictures::SetSource(&SamplePicture);
				if (bInbox)
				{
					Widget = SNew(SKrtuworksAnnouncementInbox).Look(Look).Screen(std::make_shared<krtu::AnnouncementScreen>(krtu::AnnouncementScreen::sample("inbox", SampleItems())));
				}
				else
				{
					Widget = SNew(SKrtuworksAnnouncementWindow).Look(Look).Screen(std::make_shared<krtu::AnnouncementScreen>(krtu::AnnouncementScreen::sample("popup", SampleItems())));
				}
				GEngine->GameViewport->AddViewportWidgetContent(Widget.ToSharedRef(), 20000);
				const FIntPoint Size = GEngine->GameViewport->Viewport->GetSizeXY();
				Path = FString::Printf(TEXT("%s/%s-%dx%d-%s.png"), *Directory, bInbox ? TEXT("inbox") : TEXT("window"), Size.X, Size.Y, bLight ? TEXT("light") : TEXT("dark"));
				IFileManager::Get().Delete(*Path);
				Frames = 40;
				Attempts = 0;
				Phase = EPhase::Settle;
				return false;
			}
			case EPhase::Settle:
				if (--Frames > 0)
				{
					return false;
				}
				FScreenshotRequest::RequestScreenshot(Path, true, false);
				RequestedAt = Now;
				++Attempts;
				Phase = EPhase::WaitForFile;
				return false;
			case EPhase::WaitForFile:
				if (!FScreenshotRequest::IsScreenshotRequested() && IFileManager::Get().FileExists(*Path))
				{
					AddInfo(Path);
				}
				else if (Now - RequestedAt < 30.0)
				{
					return false;
				}
				else if (Attempts < 3)
				{
					// The first frames after a resolution change can be spent compiling shaders: ask again.
					Frames = 40;
					Phase = EPhase::Settle;
					return false;
				}
				else
				{
					Test->AddError(FString::Printf(TEXT("no screenshot written to %s"), *Path));
				}
				GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
				Widget.Reset();
				++Job;
				Phase = EPhase::Build;
				return false;
			}
			return true;
		}

	private:
		void AddInfo(const FString& Line) const
		{
			Test->AddInfo(FString::Printf(TEXT("KRTU-SHOT %s"), *Line));
		}

		enum class EPhase
		{
			WaitForViewport,
			Build,
			Settle,
			WaitForFile
		};

		FAutomationTestBase* Test;
		FString Directory;
		FString Path;
		TSharedPtr<SWidget> Widget;
		EPhase Phase = EPhase::WaitForViewport;
		int32 Job = 0;
		int32 Frames = 0;
		int32 Attempts = 0;
		double Started = 0.0;
		double RequestedAt = 0.0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKrtuworksUiAnnouncementsTest, "Krtuworks.Ui.AnnouncementsDraw", KrtuworksUiTestFlags)

bool FKrtuworksUiAnnouncementsTest::RunTest(const FString& Parameters)
{
	if (!TestTrue(TEXT("Slate is running"), FSlateApplication::IsInitialized()))
	{
		return false;
	}
	const std::shared_ptr<FKrtuworksUiLook> Look = std::make_shared<FKrtuworksUiLook>();
	FKrtuworksAnnouncementPictures::SetSource(&SamplePicture);
	const FName Button(TEXT("SKrtuworksButton"));
	const std::shared_ptr<krtu::AnnouncementScreen> Pages = std::make_shared<krtu::AnnouncementScreen>(krtu::AnnouncementScreen::sample("popup", SampleItems()));
	bool bEnded = false;
	std::optional<krtu::AnnouncementAction> Given;
	const TSharedRef<SKrtuworksAnnouncementWindow> Window = SNew(SKrtuworksAnnouncementWindow).Look(Look).Screen(Pages).OnEnded(FKrtuworksAnnouncementEnded::CreateLambda([&](const std::optional<krtu::AnnouncementAction>& Action) {
		bEnded = true;
		Given = Action;
	}));
	// The page's button, then the close cross and the two arrows (the first page has no previous one to show, but it is there).
	TestTrue(TEXT("the window draws its page button"), CountOf(Window, Button) >= 1);
	TestTrue(TEXT("the window draws its close cross and its arrows"), CountOf(Window, FName(TEXT("SKrtuworksRoundButton"))) >= 3);
	TestTrue(TEXT("the first page has a picture in memory"), Window->FirstPictureSettled());
	Window->Dispose();
	TestFalse(TEXT("disposing the window ends nothing by itself"), bEnded);

	const std::shared_ptr<krtu::AnnouncementScreen> Section = std::make_shared<krtu::AnnouncementScreen>(krtu::AnnouncementScreen::sample("inbox", SampleItems(), true));
	const TSharedRef<SKrtuworksAnnouncementInbox> Inbox = SNew(SKrtuworksAnnouncementInbox).Look(Look).Screen(Section).Stale(true);
	TestEqual(TEXT("the section lists every announcement as a row"), CountOf(Inbox, FName(TEXT("SKrtuworksListRow"))), 5);
	Inbox->Dispose();
	const std::shared_ptr<krtu::AnnouncementScreen> Empty = std::make_shared<krtu::AnnouncementScreen>(krtu::AnnouncementScreen::sample("inbox", {}));
	const TSharedRef<SKrtuworksAnnouncementInbox> None = SNew(SKrtuworksAnnouncementInbox).Look(Look).Screen(Empty);
	TestEqual(TEXT("an empty section lists nothing"), CountOf(None, FName(TEXT("SKrtuworksListRow"))), 0);
	None->Dispose();
	FKrtuworksAnnouncementPictures::SetSource(nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKrtuworksUiShotsTest, "Krtuworks.Ui.AnnouncementShots", KrtuworksUiTestFlags)

bool FKrtuworksUiShotsTest::RunTest(const FString& Parameters)
{
	FString Directory;
	if (!FParse::Value(FCommandLine::Get(), TEXT("KrtuworksShotsDir="), Directory))
	{
		AddInfo(TEXT("KRTU-SHOT skipped: no -KrtuworksShotsDir"));
		return true;
	}
	IFileManager::Get().MakeDirectory(*Directory, true);
	ADD_LATENT_AUTOMATION_COMMAND(FKrtuworksShotsCommand(this, Directory));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKrtuworksUiScreensTest, "Krtuworks.Ui.ScreensDraw", KrtuworksUiTestFlags)

bool FKrtuworksUiScreensTest::RunTest(const FString& Parameters)
{
	if (!TestTrue(TEXT("Slate is running"), FSlateApplication::IsInitialized()))
	{
		return false;
	}
	const std::shared_ptr<FKrtuworksUiLook> Look = std::make_shared<FKrtuworksUiLook>();
	const FName Button(TEXT("SKrtuworksButton"));
	const struct
	{
		krtu::UiScreenKind Kind;
		const TCHAR* Name;
		int32 Buttons;
	} Screens[] = {
		{krtu::UiScreenKind::Age, TEXT("age"), 2},
		{krtu::UiScreenKind::Terms, TEXT("terms"), 1},
		{krtu::UiScreenKind::Underage, TEXT("under 13"), 1},
		{krtu::UiScreenKind::Conflict, TEXT("save conflict"), 1},
		{krtu::UiScreenKind::Error, TEXT("error"), 1},
		{krtu::UiScreenKind::Waiting, TEXT("waiting"), 2},
		{krtu::UiScreenKind::Device, TEXT("console code"), 1},
		{krtu::UiScreenKind::Crash, TEXT("what happened"), 2},
	};
	for (const auto& Entry : Screens)
	{
		const TSharedRef<SKrtuworksScreen> Screen = SNew(SKrtuworksScreen).Look(Look).Screen(ScreenOf(Entry.Kind));
		const int32 Count = CountOf(Screen, Button);
		AddInfo(FString::Printf(TEXT("KRTU-UI %s buttons=%d"), Entry.Name, Count));
		TestTrue(FString::Printf(TEXT("the %s screen draws its buttons"), Entry.Name), Count >= Entry.Buttons);
		TestTrue(FString::Printf(TEXT("the %s screen has a control to focus"), Entry.Name), Screen->GetInitialFocus().IsValid());
	}
	const TSharedRef<SKrtuworksScreen> Conflict = SNew(SKrtuworksScreen).Look(Look).Screen(ScreenOf(krtu::UiScreenKind::Conflict));
	TestEqual(TEXT("the save conflict screen offers both saves"), CountOf(Conflict, FName(TEXT("SKrtuworksChoice"))), 2);
	krtu::UiScreen Expired = ScreenOf(krtu::UiScreenKind::Device);
	Expired.expired = true;
	const TSharedRef<SKrtuworksScreen> Device = SNew(SKrtuworksScreen).Look(Look).Screen(ScreenOf(krtu::UiScreenKind::Device));
	Device->SetScreen(Expired);
	TestTrue(TEXT("an expired code redraws in place with its buttons"), CountOf(Device, Button) >= 1);

	const TSharedRef<SKrtuworksReminder> Reminder = SNew(SKrtuworksReminder).Look(Look);
	TestTrue(TEXT("the corner reminder draws Link and Later"), CountOf(Reminder, Button) >= 2);
	krtu::UiScreen Again = ScreenOf(krtu::UiScreenKind::Crash);
	Again.crashProblem = "Too many reports are waiting to be sent. Try again later.";
	const TSharedRef<SKrtuworksScreen> CrashAgain = SNew(SKrtuworksScreen).Look(Look).Screen(Again);
	TestTrue(TEXT("the crash form comes back with its sentence and a field to focus"), CountOf(CrashAgain, Button) >= 2 && CrashAgain->GetInitialFocus().IsValid());
	const TSharedRef<SKrtuworksReminder> CrashCorner = SNew(SKrtuworksReminder).Look(Look).Title(TEXT("The game closed unexpectedly")).Body(TEXT("Tell the developers what you were doing?")).LaterLabel(TEXT("Not now")).AcceptLabel(TEXT("Tell them"));
	TestTrue(TEXT("the crash corner draws Tell them and Not now"), CountOf(CrashCorner, Button) >= 2);
	const TSharedRef<SKrtuworksNotice> Notice = SNew(SKrtuworksNotice).Look(Look).Text(TEXT("Sent. Thanks."));
	TestTrue(TEXT("the sent line draws"), Notice->GetChildren() && Notice->GetChildren()->Num() > 0);
	const TSharedRef<SKrtuworksSignIn> SignIn = SNew(SKrtuworksSignIn).Look(Look);
	TestTrue(TEXT("the sign-in button draws"), SignIn->GetChildren() && SignIn->GetChildren()->Num() > 0);
	const TSharedRef<SKrtuworksAccountChip> Chip = SNew(SKrtuworksAccountChip).Look(Look);
	TestTrue(TEXT("the account chip builds while nobody plays"), Chip->GetChildren() != nullptr);
	return true;
}

#endif
