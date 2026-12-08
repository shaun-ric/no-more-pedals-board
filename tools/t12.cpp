// The Stage tab's logic without a screen (Source/Core/StageModel.h): touches that act only when the finger goes
// down and comes up on the same target (README section 53).
#include "Core/StageModel.h"

#include <cstdio>

int main()
{
    // Touches. Targets: 3 = Previous, 4 = Next, 105 = footswitch button 6.
    {
        stage::Touch t;
        t.down (4);
        const int pressedWhileDown = t.shownPressed();
        const int tap = t.up (4);

        t.down (105);
        t.move (4);   // slid off the button onto the Next tile
        const int shownAfterSlide = t.shownPressed();
        const int slideOff = t.up (4);

        t.down (105);
        t.move (-1);
        t.move (105);   // off and back on: still the same target
        const int backOn = t.up (105);

        t.down (-1);   // went down on nothing, lifted on a button
        const int slideOn = t.up (105);

        t.down (3);
        t.cancel();   // the song changed while the finger was down
        const int cancelled = t.up (3);

        std::printf ("touch: tap %d shown %d slide-off %d shown-after-slide %d back-on %d slide-on %d cancelled %d down-after %d\n",
                     tap, pressedWhileDown, slideOff, shownAfterSlide, backOn, slideOn, cancelled, (int) t.isDown());
    }

    // The footswitch grid at 1600 x 1000 with the strips open (Stage view 1340 x 890, as in docs/mockups/src/stage.html):
    // buttons 320 wide, the top row 242 high and the bottom row 362, 12 px gaps.
    {
        const auto r = stage::gridRects (12, 194, 1316, 616, 2, 4, 8, stage::LargerRow::bottom, 12);
        const bool shape = r.size() == 8 && r[0] == stage::Rect { 12, 194, 320, 242 } && r[3] == stage::Rect { 1008, 194, 320, 242 }
                        && r[4] == stage::Rect { 12, 448, 320, 362 } && r[7].y + r[7].h == 810;
        const auto even = stage::gridRects (0, 0, 400, 212, 2, 4, 8, stage::LargerRow::none, 12);
        const auto top = stage::gridRects (0, 0, 400, 512, 2, 4, 8, stage::LargerRow::top, 12);
        const auto one = stage::gridRects (0, 0, 400, 300, 1, 4, 4, stage::LargerRow::bottom, 12);   // one row: nothing larger
        const auto partial = stage::gridRects (0, 0, 400, 300, 2, 4, 6, stage::LargerRow::bottom, 12);
        const auto over = stage::gridRects (0, 0, 400, 300, 2, 4, 12, stage::LargerRow::bottom, 12);  // only 8 fit
        int rows = 0, cols = 0, r3 = 0, c3 = 0, r10 = 0, c10 = 0;
        stage::defaultShape (8, rows, cols);
        stage::defaultShape (3, r3, c3);
        stage::defaultShape (10, r10, c10);
        std::printf ("grid: mockup %d even %d top %d one-row %d partial %d over %d shape %dx%d %dx%d %dx%d\n", (int) shape,
                     (int) (even[0].h == 100 && even[4].h == 100), (int) (top[0].h == 300 && top[4].h == 200),
                     (int) (one.size() == 4 && one[0].h == 300), (int) (partial.size() == 6 && partial[5].x == 103),
                     (int) over.size(), rows, cols, r3, c3, r10, c10);
    }

    // Part names lose the "<song> - " their presets are stored with; nothing else is shortened.
    {
        const bool a = stage::partName ("Still into You - Verse", "Still into You [P90]", "Still into You") == "Verse";
        const bool b = stage::partName ("Ain't It Fun - Crunch", "Ain't It Fun", "AC30 pop") == "Crunch";
        const bool c = stage::partName ("Clean - Verse", "Other song", "Clean") == "Verse";            // the scene's name
        const bool d = stage::partName ("Lead boost", "Umbrella", "AC30 pop") == "Lead boost";        // no prefix
        const bool e = stage::partName ("Umbrella - ", "Umbrella", "") == "Umbrella - ";              // nothing after it
        const bool f = stage::partName ("Verse - Umbrella", "Umbrella", "") == "Verse - Umbrella";    // not at the start
        const bool g = stage::withoutTrailingTag ("Sk8er Boi [HB] ") == "Sk8er Boi" && stage::withoutTrailingTag ("[HB]").isEmpty()
                    && stage::withoutTrailingTag ("Plain") == "Plain";
        std::printf ("names: %d %d %d %d %d %d %d\n", (int) a, (int) b, (int) c, (int) d, (int) e, (int) f, (int) g);
    }

    return 0;
}
