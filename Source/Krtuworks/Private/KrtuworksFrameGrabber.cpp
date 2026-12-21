#include "KrtuworksFrameGrabber.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "FrameGrabber.h"
#include "Slate/SceneViewport.h"
#include "Widgets/SViewport.h"

namespace
{
	/** The picture is given up on when it did not come within this long: the request is over and the next one may start. */
	constexpr double WaitSeconds = 3.0;

	TSharedPtr<FSceneViewport> FindSceneViewport()
	{
		if (GEngine == nullptr || GEngine->GameViewport == nullptr)
		{
			return nullptr;
		}
		const TSharedPtr<SViewport> Widget = GEngine->GameViewport->GetGameViewportWidget();
		return Widget.IsValid() ? StaticCastSharedPtr<FSceneViewport>(Widget->GetViewportInterface().Pin()) : nullptr;
	}

	/** `Size` scaled down, keeping its shape, so that neither edge passes `MaxEdge`. */
	FIntPoint FittedTo(const FIntPoint& Size, int32 MaxEdge)
	{
		const int32 Longest = FMath::Max(Size.X, Size.Y);
		if (MaxEdge <= 0 || Longest <= MaxEdge)
		{
			return Size;
		}
		return FIntPoint(FMath::Clamp(static_cast<int32>(static_cast<int64>(Size.X) * MaxEdge / Longest), 1, MaxEdge), FMath::Clamp(static_cast<int32>(static_cast<int64>(Size.Y) * MaxEdge / Longest), 1, MaxEdge));
	}
}

FKrtuworksFrameGrabber::FKrtuworksFrameGrabber() = default;

FKrtuworksFrameGrabber::~FKrtuworksFrameGrabber()
{
	Stop();
}

bool FKrtuworksFrameGrabber::Request(int32 MaxEdge, double Now)
{
	const TSharedPtr<FSceneViewport> Viewport = FindSceneViewport();
	if (!Viewport.IsValid() || Viewport->GetSize().X <= 0 || Viewport->GetSize().Y <= 0)
	{
		return false;
	}
	const FIntPoint Wanted = FittedTo(Viewport->GetSize(), MaxEdge);
	if (!Grabber.IsValid() || GrabbedSize != Wanted)
	{
		// The window changed its size or shape: the surfaces are made again for the new one.
		Stop();
		Grabber = MakeShareable(new FFrameGrabber(Viewport.ToSharedRef(), Wanted));
		GrabbedSize = Wanted;
		Grabber->StartCapturingFrames();
	}
	Grabber->CaptureThisFrame(FFramePayloadPtr());
	AskedAt = Now;
	bWaiting = true;
	return true;
}

bool FKrtuworksFrameGrabber::Take(double Now, FIntPoint& OutSize, TArray<FColor>& OutColors)
{
	if (!bWaiting || !Grabber.IsValid())
	{
		return false;
	}
	TArray<FCapturedFrameData> Frames = Grabber->GetCapturedFrames();
	if (Frames.Num() > 0)
	{
		bWaiting = false;
		// A frame that arrived for an earlier request that was given up on comes first: the newest is the one asked for now.
		FCapturedFrameData& Newest = Frames.Last();
		OutSize = Newest.BufferSize;
		OutColors = MoveTemp(Newest.ColorBuffer);
		return OutColors.Num() == OutSize.X * OutSize.Y;
	}
	if (Now - AskedAt > WaitSeconds)
	{
		bWaiting = false;
	}
	return false;
}

void FKrtuworksFrameGrabber::Stop()
{
	bWaiting = false;
	if (Grabber.IsValid())
	{
		Grabber->StopCapturingFrames();
		Grabber->Shutdown();
		Grabber.Reset();
	}
}
