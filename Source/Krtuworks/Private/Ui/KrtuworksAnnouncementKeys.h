#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Input/Events.h"

/** What the keys and the gamepad's buttons mean on the announcement screens. */
namespace KrtuworksAnnouncementKeys
{
	inline bool IsAcceptKey(const FKey& Key)
	{
		return Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom || Key == EKeys::Virtual_Accept;
	}

	inline bool IsBackKey(const FKey& Key)
	{
		return Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Virtual_Back;
	}

	inline bool IsNextKey(const FKey& Key)
	{
		return Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_RightShoulder;
	}

	inline bool IsPreviousKey(const FKey& Key)
	{
		return Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftShoulder;
	}

	/** The player's first contact with a screen: the key row, or a gamepad, decides which glyphs the buttons carry. */
	inline bool IsFromGamepad(const FKeyEvent& Event)
	{
		return Event.GetKey().IsGamepadKey();
	}
}
