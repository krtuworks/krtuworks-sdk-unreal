#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "UObject/GCObject.h"

class UTexture2D;

/**
 * A picture from an https address (the player's picture, a save's picture): fetched with the engine's web request,
 * decoded and held as a texture for a Slate brush. Nothing shows while it loads or when it fails (`OnFailed` says so).
 */
class FKrtuworksRemoteImage : public FGCObject, public TSharedFromThis<FKrtuworksRemoteImage>
{
public:
	/** Starts loading `Url`; `OnLoaded` runs on the game thread when the picture is ready, `OnFailed` when it cannot be had (never both). */
	static TSharedRef<FKrtuworksRemoteImage> Load(const FString& Url, TFunction<void()> OnLoaded, TFunction<void()> OnFailed = nullptr);

	/** A picture made from pixels in memory (B, G, R, A bytes, Width x Height), no network: the engine checks draw sample announcements with it. */
	static TSharedRef<FKrtuworksRemoteImage> FromBgra(const TArray<uint8>& Pixels, int32 Width, int32 Height);

	/** The picture, or nothing until it has loaded. */
	const FSlateBrush* GetBrush() const;

	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override;

private:
	void Start(const FString& Url, TFunction<void()> OnLoaded, TFunction<void()> OnFailed);
	void Decode(const TArray<uint8>& Bytes);
	void Adopt(const TArray64<uint8>& Raw, int32 Width, int32 Height);

	UTexture2D* Texture = nullptr;
	FSlateBrush Brush;
	bool bLoaded = false;
};
