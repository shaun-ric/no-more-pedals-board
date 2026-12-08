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

    // ---- The footswitch layout (README section 55) -------------------------------------------------------------
    // How the player's controller looks: a grid of rows x columns, which row the Stage tab draws larger, and the
    // label printed on each switch. Button n (from 1) is the n-th switch counted row by row from the top left; its
    // MIDI binding is the global "slot:n", whatever its label. Kept in settings.json as "footswitch"; "slots" (the
    // number of buttons, written by older versions) is still read when "footswitch" is missing, and still written.
    struct FootswitchLayout
    {
        static constexpr int maxRows = 4, maxCols = 8, maxButtons = 20, maxLabelLength = 6;

        int rows = 2, cols = 4;
        LargerRow larger = LargerRow::bottom;
        juce::StringArray labels;   // one per button; an empty label shows the button's number

        int count() const noexcept { return rows * cols; }

        juce::String label (int index) const
        {
            const auto l = index >= 0 && index < labels.size() ? labels[index].trim() : juce::String();
            return l.isNotEmpty() ? l : juce::String (index + 1);
        }

        // Rows and columns within limits, one label per button (kept where they were, numbered where new).
        void normalise()
        {
            rows = juce::jlimit (1, maxRows, rows);
            cols = juce::jlimit (1, maxCols, cols);
            while (rows * cols > maxButtons)
                --cols;
            while (labels.size() > count())
                labels.remove (labels.size() - 1);
            while (labels.size() < count())
                labels.add (juce::String (labels.size() + 1));
            for (auto& l : labels)
                l = l.trim().substring (0, maxLabelLength);
        }

        // Quick fills: 1 to n; or numbers on every row but the last, and letters A, B... on the last row (the
        // MIDI Captain: 1-4 on top, A-D below).
        void fillNumbers()
        {
            labels.clear();
            for (int i = 0; i < count(); ++i)
                labels.add (juce::String (i + 1));
        }

        void fillNumbersThenLetters()
        {
            fillNumbers();
            if (rows < 2)
                return;
            for (int c = 0; c < cols && c < 26; ++c)
                labels.set ((rows - 1) * cols + c, juce::String::charToString ((juce::juce_wchar) ('A' + c)));
        }

        static const char* largerName (LargerRow r) { return r == LargerRow::top ? "top" : r == LargerRow::bottom ? "bottom" : "none"; }

        juce::var toVar() const
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("rows", rows);
            o->setProperty ("columns", cols);
            o->setProperty ("largerRow", largerName (larger));
            juce::Array<juce::var> list;
            for (int i = 0; i < count(); ++i)
                list.add (label (i));
            o->setProperty ("labels", list);
            return juce::var (o);
        }

        // From the whole settings.json object. Without "footswitch": the old "slots" count in the shape the Stage
        // tab always drew it, numbered 1 to n, the bottom row larger when there are two rows.
        static FootswitchLayout fromSettings (const juce::var& settings)
        {
            FootswitchLayout f;
            const auto fs = settings.getProperty ("footswitch", juce::var());

            if (fs.isObject())
            {
                f.rows = (int) fs.getProperty ("rows", juce::var (2));
                f.cols = (int) fs.getProperty ("columns", juce::var (4));
                const auto larger = fs.getProperty ("largerRow", juce::var ("bottom")).toString();
                f.larger = larger == "top" ? LargerRow::top : larger == "none" ? LargerRow::none : LargerRow::bottom;
                if (const auto* list = fs.getProperty ("labels", juce::var()).getArray())
                    for (const auto& l : *list)
                        f.labels.add (l.toString());
            }
            else
            {
                const int n = juce::jlimit (1, maxButtons, (int) settings.getProperty ("slots", juce::var (8)));
                defaultShape (n, f.rows, f.cols);
                f.larger = f.rows == 2 ? LargerRow::bottom : LargerRow::none;
                // An odd old count (say 7) becomes a full grid (2 x 4): the extra button is simply unassigned.
            }

            f.normalise();
            return f;
        }
    };

    // ---- Guitar tags (README section 56) ----------------------------------------------------------------------
    // A tag at the end of a setlist entry's name, such as "Still into You [P90]", names the guitar the song is
    // played on. The tags, their badge text, colour and guitar come from settings.json ("guitarTags"), not from
    // code; with no tags nothing is drawn and nothing is warned about.
    struct GuitarTag
    {
        juce::String tag;          // as typed at the end of the name: "[HB]"
        juce::String badge;        // drawn in the badge: "HB"
        juce::uint32 colour = 0xff8a6fd1;
        juce::String guitar;       // what it means: "Les Paul (humbuckers)"
    };

    struct GuitarTags
    {
        std::vector<GuitarTag> list;
        bool warnOnChange = true;   // "Guitar change: ..." on Previous / Next

        // The owner's two guitars, as in the mockup. Used only when settings.json has no "guitarTags" yet.
        static GuitarTags defaults()
        {
            GuitarTags t;
            t.list.push_back ({ "[HB]", "HB", 0xff8a6fd1, "Les Paul (humbuckers)" });
            t.list.push_back ({ "[P90]", "P90", 0xff2fb5b0, "Tele (P-90s)" });
            return t;
        }

        // The tag a name ends with (case and spaces around it ignored), or null. The longest match wins, so "[HB2]"
        // is not taken for "[HB]" when both exist.
        const GuitarTag* match (const juce::String& name) const
        {
            const auto n = name.trimEnd();
            const GuitarTag* best = nullptr;
            for (const auto& t : list)
            {
                const auto tag = t.tag.trim();
                if (tag.isNotEmpty() && n.endsWithIgnoreCase (tag) && (best == nullptr || tag.length() > best->tag.trim().length()))
                    best = &t;
            }
            return best;
        }

        // The name without its tag, for drawing next to the badge. A name with no known tag is unchanged.
        juce::String withoutTag (const juce::String& name) const
        {
            if (const auto* t = match (name))
                return name.trimEnd().dropLastCharacters (t->tag.trim().length()).trimEnd();
            return name;
        }

        // The warning on a Previous / Next tile: the other song's badge when both songs have a tag and they differ.
        juce::String changeWarning (const juce::String& currentName, const juce::String& otherName) const
        {
            if (! warnOnChange)
                return {};
            const auto* a = match (currentName);
            const auto* b = match (otherName);
            if (a == nullptr || b == nullptr || a->tag.trim().equalsIgnoreCase (b->tag.trim()))
                return {};
            return "Guitar change: " + (b->badge.isNotEmpty() ? b->badge : b->tag.trim());
        }

        juce::var toVar() const
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("warnOnChange", warnOnChange);
            juce::Array<juce::var> items;
            for (const auto& t : list)
            {
                auto* e = new juce::DynamicObject();
                e->setProperty ("tag", t.tag);
                e->setProperty ("badge", t.badge);
                e->setProperty ("colour", "#" + juce::String::toHexString ((int) (t.colour & 0xffffffu)).paddedLeft ('0', 6).toUpperCase());
                e->setProperty ("guitar", t.guitar);
                items.add (juce::var (e));
            }
            o->setProperty ("tags", items);
            return juce::var (o);
        }

        // "#RRGGBB" (or "RRGGBB") to a colour; false if it is not one.
        static bool parseColour (const juce::String& text, juce::uint32& out)
        {
            auto t = text.trim();
            if (t.startsWithChar ('#'))
                t = t.substring (1);
            if (t.length() != 6 || ! t.containsOnly ("0123456789abcdefABCDEF"))
                return false;
            out = 0xff000000u | (juce::uint32) t.getHexValue32();
            return true;
        }

        static GuitarTags fromSettings (const juce::var& settings)
        {
            const auto g = settings.getProperty ("guitarTags", juce::var());
            if (! g.isObject())
                return defaults();

            GuitarTags t;
            t.warnOnChange = (bool) g.getProperty ("warnOnChange", juce::var (true));
            if (const auto* items = g.getProperty ("tags", juce::var()).getArray())
                for (const auto& e : *items)
                {
                    GuitarTag tag;
                    tag.tag = e.getProperty ("tag", juce::var()).toString().trim();
                    tag.badge = e.getProperty ("badge", juce::var()).toString().trim();
                    tag.guitar = e.getProperty ("guitar", juce::var()).toString();
                    juce::uint32 c = 0;
                    if (parseColour (e.getProperty ("colour", juce::var()).toString(), c))
                        tag.colour = c;
                    if (tag.tag.isNotEmpty())
                        t.list.push_back (tag);
                }
            return t;
        }
    };

    // ---- A part or song change that has not arrived yet (README section 57) ------------------------------------
    // Started when a part button is pressed or the song changes, with what should then be playing ("scene/preset").
    // Pending until the rig reports it; after 3 s it is "not loaded" for 5 s (and reported once), then it clears.
    // If it does arrive late, the failure clears at once and the late arrival is reported. Message thread only;
    // the time is passed in so it can be tested.
    class Pending
    {
    public:
        enum class State { idle, pending, failed };
        static constexpr juce::uint32 timeoutMs = 3000, failedShownMs = 5000;

        void start (const juce::String& expectedNow, juce::uint32 nowMs)
        {
            expected = expectedNow;
            startedMs = nowMs;
            state = expected.isEmpty() ? State::idle : State::pending;
            justFailed = lateArrival = false;
        }

        void cancel() { state = State::idle; expected = {}; justFailed = lateArrival = false; }

        // Call regularly with what is playing now.
        State update (const juce::String& current, juce::uint32 nowMs)
        {
            if (state == State::pending)
            {
                if (current == expected)
                    state = State::idle;
                else if (nowMs - startedMs >= timeoutMs)
                {
                    state = State::failed;
                    failedMs = nowMs;
                    justFailed = true;
                }
            }
            else if (state == State::failed)
            {
                if (current == expected)
                {
                    state = State::idle;
                    lateArrival = true;
                    lateMs = nowMs - startedMs;
                }
                else if (nowMs - failedMs >= failedShownMs)
                    state = State::idle;
            }
            return state;
        }

        State getState() const noexcept { return state; }
        const juce::String& getExpected() const noexcept { return expected; }

        // True once, right after the timeout: for the event log.
        bool takeJustFailed() { const bool f = justFailed; justFailed = false; return f; }
        // True once, when a change that was reported as not loaded arrived after all; `afterMs` since it started.
        bool takeLateArrival (juce::uint32& afterMs) { const bool l = lateArrival; lateArrival = false; afterMs = lateMs; return l; }

    private:
        State state = State::idle;
        juce::String expected;
        juce::uint32 startedMs = 0, failedMs = 0, lateMs = 0;
        bool justFailed = false, lateArrival = false;
    };
}
