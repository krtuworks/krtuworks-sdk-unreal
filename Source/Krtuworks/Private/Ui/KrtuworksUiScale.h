#pragma once

#include <algorithm>

/**
 * How big the ready-made screens draw, independent of the game's own DPI curve. Plain C++ (no engine types) so the
 * size rules are checked by the unit tests.
 *
 * A screen's font size is in design units: at the 1280x800 design size one unit is 1.25 px of text height (the web
 * package's unit), whatever DPI curve the game's UserInterfaceSettings has. The screens' host wraps them in a scaler
 * whose scale it computes from the viewport size, so the same sentence is the same size on every game.
 *
 * Valve's Steam Deck rule (partner.steamgames.com/doc/steamdeck/compat): at 1280x800 no on-screen character is under
 * 9 px tall, which is about 17 px of font size. The smallest text the screens use is 14 design units; a game's own
 * scale never takes it under 17 px at 1280x800.
 */
namespace KrtuworksUiScale
{
	constexpr float DesignWidth = 1280.0f;
	constexpr float DesignHeight = 800.0f;
	/** Text height in pixels of one font-size unit at the design size with a game scale of 1. */
	constexpr float UnitPx = 1.25f;
	/** Slate draws a font of size N at N * 96 / 72 pixels (at a layout scale of 1). */
	constexpr float PixelsPerPoint = 96.0f / 72.0f;
	/** The Deck's smallest text, as a font size in pixels at 1280x800. */
	constexpr float DeckMinTextPx = 17.0f;
	/** The smallest font size the screens use, in design units. */
	constexpr float SmallestFontSize = 14.0f;
	/** A viewport smaller than the design size shrinks the screens no further than this share of it. */
	constexpr float MinViewportFactor = 0.8f;

	/** A layout length of `Units` design units: the layout scale is UnitPx / PixelsPerPoint, so one unit (UnitPx pixels) is PixelsPerPoint layout units. */
	constexpr float U(float Units)
	{
		return Units * PixelsPerPoint;
	}

	/** How much the viewport is bigger than the 1280x800 design size (1 at 1280x800, 1.5 at 1920x1200), never under MinViewportFactor. */
	inline float ViewportFactor(float ViewportWidth, float ViewportHeight)
	{
		const float Factor = std::min(ViewportWidth / DesignWidth, ViewportHeight / DesignHeight);
		return std::max(MinViewportFactor, Factor);
	}

	/** The game's scale (1 = the design size; 0 or less = not set) never under the one that keeps the smallest text at the Deck minimum. */
	inline float EffectiveScale(float GameScale)
	{
		const float Floor = DeckMinTextPx / (SmallestFontSize * UnitPx);
		return GameScale > 0.0f ? std::max(GameScale, Floor) : 1.0f;
	}

	/** The height in pixels a font of `FontSize` design units is drawn at on a viewport, with the game's scale. */
	inline float TextPx(float FontSize, float ViewportWidth, float ViewportHeight, float GameScale)
	{
		return FontSize * UnitPx * ViewportFactor(ViewportWidth, ViewportHeight) * EffectiveScale(GameScale);
	}

	/** The layout scale (layout length to pixels) the screens' scaler has to give so a font of N units draws at TextPx. */
	inline float LayoutScale(float ViewportWidth, float ViewportHeight, float GameScale)
	{
		return UnitPx * ViewportFactor(ViewportWidth, ViewportHeight) * EffectiveScale(GameScale) / PixelsPerPoint;
	}
}
