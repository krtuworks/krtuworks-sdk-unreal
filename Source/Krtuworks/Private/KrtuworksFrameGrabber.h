#pragma once

#include "CoreMinimal.h"

class FFrameGrabber;

/**
 * Small pictures of the shown frame for a crash report's replay, taken by the engine's frame grabber: the GPU copies the frame, scaled down, into a
 * small surface that is read back a few frames later while the game goes on drawing. Nothing goes through the engine's screenshot request, so no
 * screenshot file is written and `UGameViewportClient::OnScreenshotCaptured` (the game's own photo mode listens to it) never fires. One picture
 * is asked for at a time. All calls are made on the game thread.
 */
class FKrtuworksFrameGrabber
{
public:
	FKrtuworksFrameGrabber();
	~FKrtuworksFrameGrabber();

	/** True from a request until its picture came, or the wait ended. */
	bool IsWaiting() const { return bWaiting; }

	/** Asks for the frame being shown, scaled to fit `MaxEdge` pixels. False when the engine has no viewport to take it from. */
	bool Request(int32 MaxEdge, double Now);

	/** The picture asked for, once it came: its size and pixels (BGRA). False while it is still on its way (or when the wait ended: `IsWaiting()` says which). */
	bool Take(double Now, FIntPoint& OutSize, TArray<FColor>& OutColors);

	/** Gives the grabber back to the engine (the module is off, the game is in the background, or the SDK stops). */
	void Stop();

private:
	TSharedPtr<FFrameGrabber> Grabber;
	FIntPoint GrabbedSize = FIntPoint::ZeroValue;
	double AskedAt = 0.0;
	bool bWaiting = false;
};
