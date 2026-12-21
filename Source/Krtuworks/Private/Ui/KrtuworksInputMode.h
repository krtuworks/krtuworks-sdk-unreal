// How the game had the player's input before a screen took it; no engine types, so it is tested without the engine.
#pragma once

#include <optional>

namespace KrtuworksInputMode
{
	enum class EMode
	{
		GameOnly,
		GameAndUI,
		UIOnly
	};

	/**
	 * The mode the game viewport's input settings amount to, by the engine's own reading (the one behind the controller's input debug string,
	 * which Shipping builds do not have): input not ignored and the mouse captured for good is the game alone; input ignored and the mouse never
	 * captured is the UI alone; input not ignored and the mouse captured less than that is both. Nothing when the settings fit none of the three.
	 */
	inline std::optional<EMode> FromViewport(bool bIgnoreInput, bool bCapturesPermanently, bool bCapturesNothing)
	{
		if (!bIgnoreInput)
		{
			return bCapturesPermanently ? EMode::GameOnly : EMode::GameAndUI;
		}
		if (bCapturesNothing)
		{
			return EMode::UIOnly;
		}
		return std::nullopt;
	}

	/**
	 * The mode to hand back when the last screen closes: the project's choice when it made one, else what the viewport's input settings say, else what the
	 * cursor suggests (a cursor on screen: a menu that lets the game hear the keys too; none: the game alone).
	 */
	inline EMode Resolve(const std::optional<EMode>& Configured, const std::optional<EMode>& Read, bool bCursorShown)
	{
		if (Configured)
		{
			return *Configured;
		}
		if (Read)
		{
			return *Read;
		}
		return bCursorShown ? EMode::GameAndUI : EMode::GameOnly;
	}
}
