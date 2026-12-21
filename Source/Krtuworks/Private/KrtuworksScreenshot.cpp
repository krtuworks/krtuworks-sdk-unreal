#include "KrtuworksScreenshot.h"

#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "UnrealClient.h"

namespace KrtuworksScreenshot
{
	namespace
	{
		constexpr float CaptureWaitSeconds = 3.0f;

		/** One capture: the engine's answer and the time limit race; whichever comes first finishes it. */
		struct FPending
		{
			TFunction<void(TArray<uint8>)> Done;
			FDelegateHandle Captured;
			FTSTicker::FDelegateHandle Timeout;
			bool bFinished = false;

			void Finish(TArray<uint8> Bytes)
			{
				if (bFinished)
				{
					return;
				}
				bFinished = true;
				UGameViewportClient::OnScreenshotCaptured().Remove(Captured);
				FTSTicker::GetCoreTicker().RemoveTicker(Timeout);
				Done(MoveTemp(Bytes));
			}
		};

		/** The picture scaled down to fit `MaxEdge` (nearest pixel: a crash frame is small and quick, not pretty). */
		TArray<FColor> Scaled(int32& Width, int32& Height, const TArray<FColor>& Colors, int32 MaxEdge)
		{
			const int32 Longest = Width > Height ? Width : Height;
			if (MaxEdge <= 0 || Longest <= MaxEdge || Width <= 0 || Height <= 0)
			{
				return Colors;
			}
			const int32 NewWidth = FMath::Clamp(static_cast<int32>(static_cast<int64>(Width) * MaxEdge / Longest), 1, MaxEdge);
			const int32 NewHeight = FMath::Clamp(static_cast<int32>(static_cast<int64>(Height) * MaxEdge / Longest), 1, MaxEdge);
			TArray<FColor> Out;
			for (int32 Y = 0; Y < NewHeight; ++Y)
			{
				const int32 SourceY = static_cast<int32>(static_cast<int64>(Y) * Height / NewHeight);
				for (int32 X = 0; X < NewWidth; ++X)
				{
					const int32 SourceX = static_cast<int32>(static_cast<int64>(X) * Width / NewWidth);
					Out.Add(Colors.GetData()[static_cast<int64>(SourceY) * Width + SourceX]);
				}
			}
			Width = NewWidth;
			Height = NewHeight;
			return Out;
		}

		TArray<uint8> Jpeg(int32 Width, int32 Height, const TArray<FColor>& Colors, int32 Quality)
		{
			TArray<uint8> Bytes;
			IImageWrapperModule& Images = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName(TEXT("ImageWrapper")));
			const TSharedPtr<IImageWrapper> Writer = Images.CreateImageWrapper(EImageFormat::JPEG);
			if (Writer.IsValid() && Writer->SetRaw(Colors.GetData(), static_cast<int64>(Colors.Num()) * static_cast<int64>(sizeof(FColor)), Width, Height, ERGBFormat::BGRA, 8))
			{
				const TArray64<uint8> Compressed = Writer->GetCompressed(Quality);
				Bytes.Append(Compressed.GetData(), static_cast<int32>(Compressed.Num()));
			}
			return Bytes;
		}
	}

	void Encode(int32 Width, int32 Height, TArray<FColor> Colors, int32 Quality, TFunction<void(TArray<uint8>)> Done)
	{
		// The module is loaded here, on the game thread: loading it from a worker is not safe.
		FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName(TEXT("ImageWrapper")));
		const int32 Clamped = FMath::Clamp(Quality, 1, 100);
		Async(EAsyncExecution::ThreadPool, [Width, Height, Colors = MoveTemp(Colors), Clamped, Done = MoveTemp(Done)]() mutable {
			TArray<uint8> Bytes = Jpeg(Width, Height, Colors, Clamped);
			AsyncTask(ENamedThreads::GameThread, [Bytes = MoveTemp(Bytes), Done = MoveTemp(Done)]() mutable { Done(MoveTemp(Bytes)); });
		});
	}

	void Capture(int32 Quality, TFunction<void(TArray<uint8>)> Done)
	{
		CaptureScaled(Quality, 0, MoveTemp(Done));
	}

	void CaptureScaled(int32 Quality, int32 MaxEdge, TFunction<void(TArray<uint8>)> Done)
	{
		if (GEngine == nullptr || GEngine->GameViewport == nullptr || GEngine->GameViewport->Viewport == nullptr)
		{
			Done(TArray<uint8>());
			return;
		}
		const TSharedRef<FPending> Pending = MakeShared<FPending>();
		Pending->Done = MoveTemp(Done);
		const int32 Clamped = FMath::Clamp(Quality, 1, 100);
		Pending->Captured = UGameViewportClient::OnScreenshotCaptured().AddLambda([Pending, Clamped, MaxEdge](int32 Width, int32 Height, const TArray<FColor>& Colors) {
			int32 OutWidth = Width;
			int32 OutHeight = Height;
			const TArray<FColor> Small = Scaled(OutWidth, OutHeight, Colors, MaxEdge);
			Pending->Finish(Jpeg(OutWidth, OutHeight, Small, Clamped));
		});
		Pending->Timeout = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Pending](float) {
			Pending->Finish(TArray<uint8>());
			return false;
		}), CaptureWaitSeconds);
		FScreenshotRequest::RequestScreenshot(false);
	}
}
