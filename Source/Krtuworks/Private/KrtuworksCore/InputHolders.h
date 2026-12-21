#pragma once

#include <vector>

namespace krtu::detail
{
/// Who holds the keyboard, the gamepad and the cursor while several screens are up, and what each take and release
/// asks of the engine. The holders are told apart by an address only; the newest one has the input.
class InputHolders
{
public:
    enum class Step
    {
        /// Nothing to do: the input stays where it is.
        None,
        /// The first holder: remember how the game had the input, then give it to `holder`.
        Grab,
        /// Give the input to `holder`.
        Hand,
        /// The last holder is gone: give the input back to the game as it was before the first take.
        Restore
    };

    struct Change
    {
        Step step = Step::None;
        const void* holder = nullptr;
    };

    /// `holder` has the input from now on; a holder that takes again becomes the newest.
    Change take(const void* holder);
    /// `holder` lets go. A holder that never took, or already let go, changes nothing.
    Change release(const void* holder);

private:
    std::vector<const void*> holders_;
};
}  // namespace krtu::detail
