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

    // The footswitch layout in settings.json (README section 55): a round trip, the old "slots" count only, nothing
    // at all, out-of-range values, and the quick fills.
    {
        stage::FootswitchLayout f;
        f.rows = 2; f.cols = 4; f.larger = stage::LargerRow::top;
        f.fillNumbersThenLetters();
        auto* o = new juce::DynamicObject();
        o->setProperty ("footswitch", f.toVar());
        const juce::var saved (o);
        const auto back = stage::FootswitchLayout::fromSettings (juce::JSON::parse (juce::JSON::toString (saved)));
        const bool trip = back.rows == 2 && back.cols == 4 && back.larger == stage::LargerRow::top
                       && back.labels.joinIntoString (",") == "1,2,3,4,A,B,C,D";

        auto* old = new juce::DynamicObject();
        old->setProperty ("slots", 6);
        const auto fromOld = stage::FootswitchLayout::fromSettings (juce::var (old));
        const bool oldOk = fromOld.rows == 2 && fromOld.cols == 3 && fromOld.larger == stage::LargerRow::bottom
                        && fromOld.labels.joinIntoString (",") == "1,2,3,4,5,6";

        const auto none = stage::FootswitchLayout::fromSettings (juce::var());
        const bool noneOk = none.count() == 8 && none.label (7) == "8" && none.larger == stage::LargerRow::bottom;

        auto* bad = new juce::DynamicObject();
        auto* fs = new juce::DynamicObject();
        fs->setProperty ("rows", 9);
        fs->setProperty ("columns", 0);
        fs->setProperty ("largerRow", "sideways");
        fs->setProperty ("labels", juce::Array<juce::var> { "  X  ", "", "LONGLABEL" });
        bad->setProperty ("footswitch", juce::var (fs));
        const auto b = stage::FootswitchLayout::fromSettings (juce::var (bad));
        const bool badOk = b.rows == 4 && b.cols == 1 && b.count() == 4 && b.label (0) == "X" && b.label (1) == "2"
                        && b.label (2) == "LONGLA" && b.label (3) == "4" && b.larger == stage::LargerRow::bottom;

        stage::FootswitchLayout big;
        big.rows = 4; big.cols = 8;
        big.normalise();   // at most 20 buttons
        stage::FootswitchLayout one;
        one.rows = 1; one.cols = 5;
        one.normalise();
        one.fillNumbersThenLetters();   // one row: numbers only
        std::printf ("layout: round-trip %d old-slots %d none %d bad %d max %dx%d one-row %s\n", (int) trip, (int) oldOk, (int) noneOk,
                     (int) badOk, big.rows, big.cols, one.labels.joinIntoString (",").toRawUTF8());
    }

    // Guitar tags (README section 56): the defaults, matching at the end of a name only, the longest tag winning, the
    // change warning, no tags at all, and settings.json.
    {
        const auto t = stage::GuitarTags::defaults();
        const auto* hb = t.match ("Umbrella [HB]");
        const auto* p90 = t.match ("Still into You  [p90] ");
        const bool m = hb != nullptr && hb->badge == "HB" && p90 != nullptr && p90->badge == "P90"
                    && t.match ("[HB] Umbrella") == nullptr && t.match ("Umbrella") == nullptr;
        const bool strip = t.withoutTag ("Still into You [P90]") == "Still into You" && t.withoutTag ("Plain [X]") == "Plain [X]";
        const auto w1 = t.changeWarning ("Still into You [P90]", "Umbrella [HB]");
        const auto w2 = t.changeWarning ("Umbrella [HB]", "The Anthem [HB]");
        const auto w3 = t.changeWarning ("Umbrella [HB]", "Untagged song");

        stage::GuitarTags longest = t;
        longest.list.push_back ({ "[HB2]", "HB2", 0xff000000, "" });
        const bool longOk = longest.match ("Song [HB2]") != nullptr && longest.match ("Song [HB2]")->badge == "HB2";

        stage::GuitarTags none;
        none.list.clear();
        const bool noneOk = none.match ("Umbrella [HB]") == nullptr && none.withoutTag ("Umbrella [HB]") == "Umbrella [HB]"
                         && none.changeWarning ("A [HB]", "B [P90]").isEmpty();

        stage::GuitarTags off = t;
        off.warnOnChange = false;

        auto* o = new juce::DynamicObject();
        o->setProperty ("guitarTags", none.toVar());
        const auto emptyBack = stage::GuitarTags::fromSettings (juce::JSON::parse (juce::JSON::toString (juce::var (o))));
        auto* o2 = new juce::DynamicObject();
        o2->setProperty ("guitarTags", t.toVar());
        const auto back = stage::GuitarTags::fromSettings (juce::JSON::parse (juce::JSON::toString (juce::var (o2))));
        const bool trip = back.list.size() == 2 && back.list[1].tag == "[P90]" && back.list[1].colour == 0xff2fb5b0u
                       && back.list[0].guitar == "Les Paul (humbuckers)" && back.warnOnChange;
        const bool missing = stage::GuitarTags::fromSettings (juce::var()).list.size() == 2;
        juce::uint32 c = 0;
        const bool colours = stage::GuitarTags::parseColour ("#8A6FD1", c) && c == 0xff8a6fd1u && ! stage::GuitarTags::parseColour ("red", c);

        std::printf ("tags: match %d strip %d warn '%s' same '%s' untagged '%s' off '%s' longest %d none %d saved-empty %d round-trip %d missing %d colours %d\n",
                     (int) m, (int) strip, w1.toRawUTF8(), w2.toRawUTF8(), w3.toRawUTF8(),
                     off.changeWarning ("A [HB]", "B [P90]").toRawUTF8(), (int) longOk, (int) noneOk,
                     (int) emptyBack.list.empty(), (int) trip, (int) missing, (int) colours);
    }

    // A part change that has not arrived (README section 57): it clears on arrival, times out at 3 s into "not loaded"
    // for 5 s (reported once), clears at once if it arrives late, and a newer press replaces an older one.
    {
        using S = stage::Pending::State;
        stage::Pending p;
        p.start ("scene/verse", 1000);
        const bool pend = p.update ("scene/chorus", 1500) == S::pending;
        const bool arrived = p.update ("scene/verse", 1750) == S::idle && ! p.takeJustFailed();

        p.start ("scene/lead", 10000);
        const bool still = p.update ("scene/verse", 12999) == S::pending;
        const bool failed = p.update ("scene/verse", 13000) == S::failed;
        const bool reportedOnce = p.takeJustFailed() && ! p.takeJustFailed();
        const bool shown = p.update ("scene/verse", 17999) == S::failed;
        const bool cleared = p.update ("scene/verse", 18000) == S::idle;

        p.start ("scene/lead", 20000);
        p.update ("scene/verse", 23500);   // failed
        juce::uint32 after = 0;
        const bool late = p.update ("scene/lead", 24000) == S::idle && p.takeLateArrival (after) && after == 4000;

        p.start ("scene/a", 30000);
        p.start ("scene/b", 30100);         // a second press before the first arrived
        const bool replaced = p.update ("scene/a", 30200) == S::pending && p.update ("scene/b", 30300) == S::idle;

        p.start ({}, 40000);                // nothing to wait for (a scene with no presets)
        const bool nothing = p.getState() == S::idle;

        p.start ("scene/x", 0xffffff00u);   // across the millisecond counter's wrap
        const bool wrap = p.update ("scene/y", 0x00000100u) == S::pending && p.update ("scene/y", 0x00000c00u) == S::failed;

        std::printf ("pending: waits %d arrives %d times-out %d %d once %d shown-5s %d %d late %d replaced %d nothing %d wrap %d\n",
                     (int) pend, (int) arrived, (int) still, (int) failed, (int) reportedOnce, (int) shown, (int) cleared,
                     (int) late, (int) replaced, (int) nothing, (int) wrap);
    }

    return 0;
}
