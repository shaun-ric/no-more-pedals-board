#pragma once

#include <juce_core/juce_core.h>

#include <cmath>
#include <vector>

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

    // ---- The footswitch grid (README section 54) --------------------------------------------------------------
    struct Rect
    {
        int x = 0, y = 0, w = 0, h = 0;
        bool operator== (const Rect& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
    };

    enum class LargerRow { none = 0, top = 1, bottom = 2 };

    // The grid shape for a number of buttons when nothing else is set: up to 4 in one row, otherwise two rows
    // (the shape the Stage tab always used).
    inline void defaultShape (int count, int& rows, int& cols)
    {
        count = juce::jmax (1, count);
        cols = count <= 4 ? count : (count + 1) / 2;
        rows = (count + cols - 1) / cols;
    }

    // The buttons' rectangles, row by row from the top-left, inside x, y, w, h. The larger row (if any, and if
    // there is more than one row) gets one and a half times the height of the others: 60% / 40% with two rows,
    // as in the mockup (242 and 362 px at 1600 x 1000). Buttons past rows x cols are not laid out.
    inline std::vector<Rect> gridRects (int x, int y, int w, int h, int rows, int cols, int count, LargerRow larger, int gap)
    {
        std::vector<Rect> out;
        rows = juce::jmax (1, rows);
        cols = juce::jmax (1, cols);
        count = juce::jlimit (0, rows * cols, count);
        if (count == 0)
            return out;

        const int usedRows = (count + cols - 1) / cols;
        const int largeRow = usedRows < 2 ? -1 : larger == LargerRow::top ? 0 : larger == LargerRow::bottom ? usedRows - 1 : -1;
        const int available = juce::jmax (0, h - gap * (usedRows - 1));
        const double total = usedRows + (largeRow >= 0 ? 0.5 : 0.0);

        std::vector<int> heights ((size_t) usedRows);
        int used = 0;
        for (int r = 0; r < usedRows; ++r)
        {
            heights[(size_t) r] = r == usedRows - 1 ? available - used
                                                    : (int) std::lround (available * (r == largeRow ? 1.5 : 1.0) / total);
            used += heights[(size_t) r];
        }

        const int bw = (w - gap * (cols - 1)) / cols;
        int rowY = y;
        for (int r = 0; r < usedRows; ++r)
        {
            for (int c = 0; c < cols && r * cols + c < count; ++c)
                out.push_back ({ x + c * (bw + gap), rowY, bw, heights[(size_t) r] });
            rowY += heights[(size_t) r] + gap;
        }
        return out;
    }

    // ---- Names --------------------------------------------------------------------------------------------------
    // A song title without a trailing "[...]" tag: "Still into You [P90]" -> "Still into You".
    inline juce::String withoutTrailingTag (const juce::String& name)
    {
        const auto t = name.trimEnd();
        if (t.endsWithChar (']') && t.containsChar ('['))
            return t.upToLastOccurrenceOf ("[", false, false).trimEnd();
        return t;
    }

    // What a footswitch button shows for a part: the scene preset's name without a leading "<song> - " or
    // "<scene> - " ("Still into You - Verse" -> "Verse"). Display only; nothing stored changes. A name that is
    // only the prefix is kept whole.
    inline juce::String partName (const juce::String& presetName, const juce::String& songTitle, const juce::String& sceneName)
    {
        for (const auto& owner : { withoutTrailingTag (songTitle), sceneName.trim() })
        {
            if (owner.isEmpty())
                continue;
            const auto prefix = owner + " - ";
            if (presetName.startsWithIgnoreCase (prefix) && presetName.length() > prefix.length())
                return presetName.substring (prefix.length()).trim();
        }
        return presetName;
    }
}
