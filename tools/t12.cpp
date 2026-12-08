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

    return 0;
}
