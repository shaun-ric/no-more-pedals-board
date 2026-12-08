#pragma once

#include <juce_core/juce_core.h>

// The Stage tab's logic that does not need a screen, so the harness (tools/t12.cpp) can test it.
namespace stage
{
    // ---- Touches (README section 53) -------------------------------------------------------------------
    // A touch acts only if the finger goes down and comes up on the same target. While the finger is down,
    // that target is drawn pressed as long as the finger is still on it. Targets are small integers chosen by
    // the view (-1 = nothing). One touch still does what it did: there is no "touch twice".
    class Touch
    {
    public:
        static constexpr int none = -1;

        void down (int target) noexcept { pressedTarget = target; overTarget = target; }

        void move (int target) noexcept { overTarget = target; }

        // The target to act on, or none. The press is over either way.
        int up (int target) noexcept
        {
            const int acted = (pressedTarget != none && target == pressedTarget) ? pressedTarget : none;
            pressedTarget = overTarget = none;
            return acted;
        }

        void cancel() noexcept { pressedTarget = overTarget = none; }

        // The target to draw pressed: the one the finger went down on, while it is still on it.
        int shownPressed() const noexcept { return pressedTarget != none && overTarget == pressedTarget ? pressedTarget : none; }

        bool isDown() const noexcept { return pressedTarget != none; }

    private:
        int pressedTarget = none, overTarget = none;
    };
}
