#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <functional>
#include <memory>
#include <vector>

#include "Core/Node.h"
#include "Core/StageModel.h"
#include "PlayView.h"
#include "Theme.h"

// A second playing view, built around songs: the previous, current and next entry of the setlist, a
// large button for each footswitch slot (showing the scene preset it recalls in this song), and a strip
// of node chips. Everything can be touched: the song names step through the setlist, the slot buttons
// recall their scene preset, and a chip switches its node. Drawn to docs/mockups/stage-playing.png (README
// section 54); the arithmetic follows docs/mockups/src/stage.html.
class StageView : public juce::Component
{
public:
    // A guitar badge (README section 56): its text and colour; empty text = no badge.
    struct Badge
    {
        juce::String text;
        juce::uint32 colour = 0;
        bool operator== (const Badge& o) const { return text == o.text && colour == o.colour; }
    };

    struct Song
    {
        juce::String previous, current, next, detail;   // detail: the scene and position, such as "Scene: Clean   ·   Song 3 of 12"
        Badge previousBadge, currentBadge, nextBadge;
        juce::String previousWarning, nextWarning;      // "Guitar change: HB", or empty
        int loading = 0;                                // the song change: 1 loading, 2 not loaded (README section 57)
        bool inSetlist = false;
        bool operator== (const Song& o) const
        {
            return previous == o.previous && current == o.current && next == o.next && detail == o.detail && inSetlist == o.inSetlist
                && previousBadge == o.previousBadge && currentBadge == o.currentBadge && nextBadge == o.nextBadge
                && previousWarning == o.previousWarning && nextWarning == o.nextWarning && loading == o.loading;
        }
    };

    // Draws a badge: the tag's colour, black or white text (whichever reads), radius 6.
    static void drawBadge (juce::Graphics& g, const Badge& b, juce::Rectangle<int> r, float fontHeight)
    {
        if (b.text.isEmpty())
            return;
        const juce::Colour c (b.colour);
        g.setColour (c);
        g.fillRoundedRectangle (r.toFloat(), theme::radius::control);
        g.setColour (c.getPerceivedBrightness() > 0.45f ? juce::Colours::black : juce::Colours::white);
        g.setFont (theme::font (fontHeight));
        g.drawFittedText (b.text, r.reduced (4, 0), juce::Justification::centred, 1, 0.8f);
    }

    struct Button
    {
        juce::String label;     // printed on the pedal's switch ("1", "A"...)
        juce::String preset;    // what it recalls, as shown; empty = nothing
        bool active = false;    // that preset is the one playing
        int loading = 0;        // 1 pressed, not arrived yet ("Loading..."); 2 not arrived after 3 s ("Not loaded")
        bool operator== (const Button& o) const { return label == o.label && preset == o.preset && active == o.active && loading == o.loading; }
    };

    // The grid's shape (from the footswitch layout on the Setup tab).
    struct Grid
    {
        int rows = 2, cols = 4;
        stage::LargerRow larger = stage::LargerRow::bottom;
        bool operator== (const Grid& o) const { return rows == o.rows && cols == o.cols && larger == o.larger; }
    };

    std::function<void (int delta)> onStep;
    std::function<void (int slot)> onSlot;                  // from 1
    std::function<void (const std::string& nodeId)> onToggleNode;
    std::function<void()> onTuner;                          // the Tuner button, or a touch on the tuner display

    // The tuner display, drawn over the footswitch buttons while the tuner is on. `note` is empty when no
    // pitch is heard; `cents` runs from -50 (flat) to +50 (sharp).
    void setTuner (bool on, const juce::String& note = {}, float cents = 0.0f)
    {
        if (on == tunerOn && note == tunerNote && std::abs (cents - tunerCents) < 0.05f)
            return;

        tunerOn = on;
        tunerNote = note;
        tunerCents = cents;
        repaint();
    }

    void setState (const Song& s, const std::vector<Button>& b, const Grid& gr)
    {
        if (s == song && b == buttons && gr == grid)
            return;

        if (! (s == song))
            touch.cancel();   // another song: a finger already down does not act on it
        song = s;
        buttons = b;
        grid = gr;
        resized();
        repaint();
    }

    void setNodes (const std::vector<std::shared_ptr<Node>>& all)
    {
        touch.cancel();
        chips.clear();
        for (const auto& n : all)
            if (! n->isInput() && ! n->isOutput())
                chips.push_back (n);
        resized();
        repaint();
    }

    void refresh() { repaint(); }   // chips follow changes made by MIDI

    // The health pill in the song box (README section 49): a word ("OK", "DROPOUT 25 s", "WARNING", "NO AUDIO",
    // "MIDI LOST") and a level, 0 fine (green), 1 look at this (amber), 2 problem now (red). Touching it does nothing.
    void setHealth (const juce::String& text, int level)
    {
        if (text == healthText && level == healthLevel)
            return;
        healthText = text;
        healthLevel = level;
        repaint (healthRect);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        g.fillAll (bg);

        // ---- The song header -------------------------------------------------------------------
        paintSide (g, prevRect, song.previous, "Previous", false, song.inSetlist && song.previous.isNotEmpty(), song.previousBadge, song.previousWarning);
        paintSide (g, nextRect, song.next, "Next", true, song.inSetlist && song.next.isNotEmpty(), song.nextBadge, song.nextWarning);
        drawPressed (g, prevRect, tPrev, radius::tile);
        drawPressed (g, nextRect, tNext, radius::tile);

        paintSongBox (g);

        if (tunerOn)
        {
            paintTuner (g);
            drawPressed (g, tunerArea, tTunerArea, radius::stage);
            return;   // the footswitch buttons and node chips are covered while tuning
        }

        // ---- The footswitch buttons ----------------------------------------------------------------
        for (size_t i = 0; i < buttonRects.size() && i < buttons.size(); ++i)
        {
            paintButton (g, buttons[i], buttonRects[i], buttonIsLarge[i]);
            drawPressed (g, buttonRects[i], tButton + (int) i, radius::stage);
        }

        // ---- Node chips: on = the node's colour, off = outlined ----------------------------------------------
        for (size_t i = 0; i < chipRects.size() && i < chips.size(); ++i)
        {
            const auto& n = *chips[i];
            const bool on = n.activeParam() != nullptr && n.activeParam()->on();
            const auto r = chipRects[i].toFloat();

            g.setColour (on ? PlayView::colourFor (n) : surface);
            g.fillRoundedRectangle (r, radius::chip);
            if (! on)
            {
                g.setColour (line);
                g.drawRoundedRectangle (r.reduced (1.0f), radius::chip, 2.0f);
            }
            g.setColour (on ? juce::Colours::black : juce::Colour (0xff8a8f96));
            g.setFont (font (type::secondary));
            g.drawFittedText (n.displayName(), chipRects[i].reduced (8, 2), juce::Justification::centred, 2, 1.0f);
            drawPressed (g, chipRects[i], tChip + (int) i, radius::chip);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (theme::space::gutter);

        auto header = area.removeFromTop (juce::jmin (170, area.getHeight() / 4));
        area.removeFromTop (theme::space::gutter);
        const int sideW = header.getWidth() / 4;
        prevRect = header.removeFromLeft (sideW);
        nextRect = header.removeFromRight (sideW);
        header.reduce (theme::space::gutter, 0);
        currentRect = header;

        chipRects.clear();
        auto chipArea = area.removeFromBottom (chips.empty() ? 0 : 56);
        if (! chips.empty())
        {
            area.removeFromBottom (theme::space::gutter);
            const int gap = theme::space::inGroup;
            const int w = juce::jmin (180, (chipArea.getWidth() - gap * ((int) chips.size() - 1)) / (int) chips.size());
            for (size_t i = 0; i < chips.size(); ++i)
                chipRects.push_back (juce::Rectangle<int> (chipArea.getX() + (int) i * (w + gap), chipArea.getY(), w, chipArea.getHeight()));
        }

        // In the song box: the Tuner button bottom right (where it always was), the health pill top right.
        tunerRect = juce::Rectangle<int> (currentRect.getRight() - 92, currentRect.getBottom() - 38, 84, 30);
        healthRect = juce::Rectangle<int> (currentRect.getRight() - 208, currentRect.getY() + 8, 200, 40);
        tunerArea = area.getUnion (chipArea);

        // The footswitch grid, in the shape set on the Setup tab; one row may be larger (the bottom row, used first).
        buttonRects.clear();
        buttonIsLarge.clear();
        const auto rects = stage::gridRects (area.getX(), area.getY(), area.getWidth(), area.getHeight(),
                                             grid.rows, grid.cols, (int) buttons.size(), grid.larger, theme::space::gutter);
        int smallest = 1 << 30;
        for (const auto& r : rects)
            smallest = juce::jmin (smallest, r.h);
        for (const auto& r : rects)
        {
            buttonRects.push_back ({ r.x, r.y, r.w, r.h });
            buttonIsLarge.push_back (r.h > smallest);
        }
    }

    // Touches act only when the finger goes down and comes up on the same target (README section 53). The
    // target under the finger is drawn pressed; sliding off it and lifting does nothing.
    void mouseDown (const juce::MouseEvent& e) override
    {
        touch.down (targetAt (e.getPosition()));
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const int before = touch.shownPressed();
        touch.move (targetAt (e.getPosition()));
        if (touch.shownPressed() != before)
            repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const int target = touch.up (targetAt (e.getPosition()));
        repaint();
        act (target);
    }

private:
    // Touch targets: small integers, so a press can be followed while the finger moves.
    enum Target { tTuner = 1, tTunerArea = 2, tPrev = 3, tNext = 4, tButton = 100, tChip = 300 };

    int targetAt (juce::Point<int> p) const
    {
        if (tunerRect.contains (p))
            return tTuner;
        if (tunerOn)
            return tunerArea.contains (p) ? tTunerArea : stage::Touch::none;   // buttons and chips are covered

        if (prevRect.contains (p)) return song.inSetlist && song.previous.isNotEmpty() ? tPrev : stage::Touch::none;
        if (nextRect.contains (p)) return song.inSetlist && song.next.isNotEmpty() ? tNext : stage::Touch::none;

        for (size_t i = 0; i < buttonRects.size(); ++i)
            if (buttonRects[i].contains (p))
                return tButton + (int) i;

        for (size_t i = 0; i < chipRects.size() && i < chips.size(); ++i)
            if (chipRects[i].contains (p))
                return tChip + (int) i;

        return stage::Touch::none;
    }

    void act (int target)
    {
        if (target == stage::Touch::none)
            return;

        if (target == tTuner || target == tTunerArea) { if (onTuner) onTuner(); return; }
        if (target == tPrev) { if (onStep && song.inSetlist) onStep (-1); return; }
        if (target == tNext) { if (onStep && song.inSetlist) onStep (1); return; }

        if (target >= tButton && target < tChip)
        {
            if (onSlot && target - tButton < (int) buttonRects.size())
                onSlot (target - tButton + 1);
            return;
        }

        const int chip = target - tChip;
        if (chip >= 0 && chip < (int) chips.size())
        {
            if (onToggleNode) onToggleNode (chips[(size_t) chip]->id());
            repaint();
        }
    }

    bool isPressed (int target) const { return touch.shownPressed() == target; }

    // The pressed look: the fill lightened by 15% and a 2 px border, while the finger is down on the target.
    void drawPressed (juce::Graphics& g, juce::Rectangle<int> r, int target, float radius) const
    {
        if (! isPressed (target))
            return;
        g.setColour (juce::Colours::white.withAlpha (0.15f));
        g.fillRoundedRectangle (r.toFloat(), radius);
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        g.drawRoundedRectangle (r.toFloat().reduced (1.0f), radius, 2.0f);
    }

    // Previous / Next: a chevron and the word, the song name (24 px, two lines).
    // With a guitar badge on the right of the caption, and "Guitar change: HB" with an amber border when the guitar
    // differs from the current song's.
    void paintSide (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& name, const char* caption, bool isNext, bool enabled,
                    const Badge& badge, const juce::String& warning)
    {
        using namespace theme;
        g.setColour (enabled ? raised : surface);
        g.fillRoundedRectangle (r.toFloat(), radius::tile);

        const bool warnHere = enabled && warning.isNotEmpty();
        if (warnHere)
        {
            g.setColour (warn);
            g.drawRoundedRectangle (r.toFloat().reduced (1.5f), radius::tile - 1.5f, 3.0f);
            auto w = juce::Rectangle<int> (r.getX() + 14, r.getBottom() - 40, r.getWidth() - 28, 28);
            g.setFont (font (type::secondary));
            const int tw = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), warning);
            auto line = w.withSizeKeepingCentre (juce::jmin (w.getWidth(), tw + 28), 28);
            icon::draw (g, icon::Kind::warning, line.removeFromLeft (20).toFloat(), warn, raised);
            line.removeFromLeft (8);
            g.setColour (warn);
            g.drawText (warning, line, juce::Justification::centredLeft, true);
        }

        if (enabled)
            drawBadge (g, badge, juce::Rectangle<int> (r.getRight() - 14 - 56, r.getY() + 12, 56, 28), type::secondary);

        const auto dim = enabled ? textDim : textOff;
        auto cap = juce::Rectangle<int> (r.getX() + 14, r.getY() + 12, r.getWidth() - 28, 28);
        g.setFont (font (type::secondary));
        const int textW = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), caption) + 2;
        if (isNext)
        {
            g.setColour (dim);
            g.drawText (caption, cap.withWidth (textW), juce::Justification::centredLeft);
            icon::draw (g, icon::Kind::chevronRight, cap.withX (cap.getX() + textW + 6).withWidth (18).toFloat(), dim);
        }
        else
        {
            icon::draw (g, icon::Kind::chevronLeft, cap.withWidth (18).toFloat(), dim);
            g.setColour (dim);
            g.drawText (caption, cap.withTrimmedLeft (24).withWidth (textW), juce::Justification::centredLeft);
        }

        if (name.isNotEmpty())
        {
            g.setColour (enabled ? text : textOff);
            g.setFont (font (type::label));
            g.drawFittedText (name, juce::Rectangle<int> (r.getX() + 14, r.getY() + 44, r.getWidth() - 28, warnHere ? 74 : 86),
                              juce::Justification::centred, 2, 1.0f);
        }
    }

    // The current song: name 40 px on a light box, the health pill, the scene and position, the Tuner button.
    void paintSongBox (juce::Graphics& g)
    {
        using namespace theme;
        const auto r = currentRect;
        g.setColour (songBox);
        g.fillRoundedRectangle (r.toFloat(), radius::stage);

        g.setColour (juce::Colours::black);
        g.setFont (font (type::song));
        g.drawFittedText (song.current.isNotEmpty() ? song.current : juce::String ("(no song)"),
                          juce::Rectangle<int> (r.getX() + 16, r.getY() + 50, r.getWidth() - 32, r.getHeight() - 50 - 38),
                          juce::Justification::centred, 2, 1.0f);

        drawBadge (g, song.currentBadge, juce::Rectangle<int> (r.getX() + 12, r.getY() + 12, 72, 36), type::value);

        // The health pill, top right: always a word as well as a colour.
        if (healthText.isNotEmpty())
        {
            g.setColour (healthLevel >= 2 ? danger : healthLevel == 1 ? warn : ok);
            g.fillRoundedRectangle (healthRect.toFloat(), radius::tile);
            g.setColour (juce::Colours::black);
            g.setFont (font (type::value));
            g.drawFittedText (healthText, healthRect.reduced (6, 0), juce::Justification::centred, 1);
        }

        // The scene and position; while the song change has not arrived, "Loading..." (README section 57).
        const juce::Rectangle<int> detailArea (r.getX() + 16, r.getBottom() - 34, r.getWidth() - 32 - 100, 24);
        if (song.loading != 0)
            paintLoading (g, detailArea, song.loading, juce::Justification::centredLeft);
        else
        {
            g.setFont (font (type::secondary, false));
            g.setColour (line);
            g.drawText (song.detail, detailArea, juce::Justification::centredLeft, true);
        }

        // The Tuner button, in the corner of the song box (where it always was).
        g.setColour (tunerOn ? live : juce::Colour (0xff2e3238));
        g.fillRoundedRectangle (tunerRect.toFloat(), radius::control);
        g.setColour (tunerOn ? juce::Colours::black : text);
        g.setFont (font (15.0f));
        g.drawText ("Tuner", tunerRect, juce::Justification::centred);
        drawPressed (g, tunerRect, tTuner, radius::control);
    }

    // A footswitch button: the switch's label top left; the part name in the middle (26 px, 30 px on the larger
    // row); the playing part amber with a white inner border and PLAYING; an empty button recedes (dark, dashed).
    void paintButton (juce::Graphics& g, const Button& b, juce::Rectangle<int> rect, bool large)
    {
        using namespace theme;
        const bool assigned = b.preset.isNotEmpty();
        const auto r = rect.toFloat();

        if (b.active)
        {
            g.setColour (live);
            g.fillRoundedRectangle (r, radius::stage);
            g.setColour (juce::Colours::white.withAlpha (0.92f));
            g.drawRoundedRectangle (r.reduced (2.0f), radius::stage - 2.0f, 4.0f);
        }
        else if (assigned)
        {
            g.setColour (raised);
            g.fillRoundedRectangle (r, radius::stage);
            if (b.loading != 0)   // pressed, not arrived: an amber (or, after 3 s, red) border; it is not PLAYING yet
            {
                g.setColour (b.loading == 1 ? live : danger);
                g.drawRoundedRectangle (r.reduced (2.0f), radius::stage - 2.0f, 4.0f);
            }
        }
        else
        {
            g.setColour (bg);
            g.fillRoundedRectangle (r, radius::stage);
            juce::Path outline, dashed;
            outline.addRoundedRectangle (r.reduced (0.5f), radius::stage);
            const float dashes[] = { 4.0f, 4.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
            g.setColour (line);
            g.fillPath (dashed);
        }

        const auto fg = b.active ? juce::Colours::black : assigned ? text : textOff;

        g.setColour (fg.withMultipliedAlpha (assigned ? 0.75f : 1.0f));
        g.setFont (font (type::label));
        g.drawText (b.label, rect.getX() + 16, rect.getY() + 12, juce::jmin (120, rect.getWidth() - 32), 30, juce::Justification::centredLeft);

        if (b.active && rect.getWidth() >= 200)
        {
            const juce::Rectangle<float> pill ((float) rect.getRight() - 128.0f, (float) rect.getY() + 14.0f, 112.0f, 28.0f);
            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (pill.reduced (1.0f), 14.0f, 2.0f);
            g.setFont (font (type::secondary));
            g.drawText ("PLAYING", pill, juce::Justification::centred);
        }

        if (assigned)
        {
            g.setColour (fg);
            g.setFont (font (large ? type::partLarge : type::partTop));
            const bool showLoading = b.loading != 0 && ! b.active;
            g.drawFittedText (b.preset, juce::Rectangle<int> (rect.getX() + 16, rect.getY() + 48, rect.getWidth() - 32,
                                                              rect.getHeight() - 48 - (showLoading ? 64 : 28)),
                              juce::Justification::centred, 3, 1.0f);
            if (showLoading)
                paintLoading (g, juce::Rectangle<int> (rect.getX() + 16, rect.getBottom() - 64, rect.getWidth() - 32, 32), b.loading,
                              juce::Justification::centred);
        }
    }

    // "Loading..." with a static ring (amber), or "Not loaded" with a warning sign (red). No animation.
    static void paintLoading (juce::Graphics& g, juce::Rectangle<int> area, int loading, juce::Justification just)
    {
        using namespace theme;
        const bool failed = loading == 2;
        const juce::String text = failed ? "Not loaded" : "Loading...";
        const auto colour = failed ? danger : live;
        g.setFont (font (area.getHeight() >= 30 ? type::value : type::secondary));
        const int iconSize = area.getHeight() >= 30 ? 24 : 20;
        const int w = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + iconSize + 10;
        auto line = just == juce::Justification::centred ? area.withSizeKeepingCentre (juce::jmin (w, area.getWidth()), area.getHeight())
                                                         : area.withWidth (juce::jmin (w, area.getWidth()));
        icon::draw (g, failed ? icon::Kind::warning : icon::Kind::ring,
                    line.removeFromLeft (iconSize).withSizeKeepingCentre (iconSize, iconSize).toFloat(), colour, juce::Colours::white);
        line.removeFromLeft (10);
        g.setColour (colour);
        g.drawText (text, line, juce::Justification::centredLeft, true);
    }

    // The note name large in the middle, and a needle on a scale from 50 cents flat to 50 cents sharp. Green
    // within 3 cents, amber within 10, red beyond.
    void paintTuner (juce::Graphics& g)
    {
        auto r = tunerArea;
        g.setColour (juce::Colour (0xff181a1d));
        g.fillRoundedRectangle (r.toFloat(), 12.0f);

        const bool heard = tunerNote.isNotEmpty();
        const float off = std::abs (tunerCents);
        const auto colour = ! heard ? juce::Colour (0xff4a4e54)
                          : off <= 3.0f ? juce::Colour (0xff3fd06a)
                          : off <= 10.0f ? juce::Colour (0xffe0b030) : juce::Colour (0xffe05a4a);

        auto inner = r.reduced (24, 16);

        g.setColour (juce::Colour (0xffb8bcc2));
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText ("TUNER   outputs muted   touch here, press the tuner switch, or change part to leave",
                    inner.removeFromTop (26), juce::Justification::centred);

        auto scale = inner.removeFromBottom (juce::jmin (110, inner.getHeight() / 3));
        auto readout = scale.removeFromBottom (30);

        g.setColour (colour);
        g.setFont (juce::FontOptions ((float) juce::jlimit (60, 220, inner.getHeight() - 10), juce::Font::bold));
        g.drawText (heard ? tunerNote : juce::String ("--"), inner, juce::Justification::centred);

        // The scale: a track, a mark every 10 cents, a taller one in the middle, and the needle.
        const auto track = scale.reduced (20, 0).toFloat();
        const float midX = track.getCentreX(), y = track.getCentreY();
        g.setColour (juce::Colour (0xff3a3d42));
        g.fillRoundedRectangle (track.getX(), y - 4.0f, track.getWidth(), 8.0f, 4.0f);

        for (int c = -50; c <= 50; c += 10)
        {
            const float x = midX + track.getWidth() * 0.5f * (float) c / 50.0f;
            const float h = c == 0 ? track.getHeight() * 0.5f : 12.0f;
            g.setColour (c == 0 ? juce::Colour (0xfff2f2f2) : juce::Colour (0xff6a6f76));
            g.fillRect (x - 1.5f, y - h, 3.0f, 2.0f * h);
        }

        if (heard)
        {
            const float x = midX + track.getWidth() * 0.5f * juce::jlimit (-50.0f, 50.0f, tunerCents) / 50.0f;
            g.setColour (colour);
            g.fillRoundedRectangle (x - 7.0f, y - track.getHeight() * 0.45f, 14.0f, track.getHeight() * 0.9f, 5.0f);
        }

        g.setColour (heard ? colour : juce::Colour (0xff6a6f76));
        g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
        const int rounded = juce::roundToInt (tunerCents);
        g.drawText (! heard ? juce::String ("play a string")
                            : rounded == 0 ? juce::String ("in tune")
                            : juce::String (std::abs (rounded)) + (rounded > 0 ? " cents sharp" : " cents flat"),
                    readout, juce::Justification::centred);
    }

    stage::Touch touch;

    juce::String healthText;
    int healthLevel = 0;
    juce::Rectangle<int> healthRect;

    bool tunerOn = false;
    juce::String tunerNote;
    float tunerCents = 0.0f;
    juce::Rectangle<int> tunerRect, tunerArea;

    Song song;
    Grid grid;
    std::vector<Button> buttons;
    std::vector<std::shared_ptr<Node>> chips;
    juce::Rectangle<int> prevRect, nextRect, currentRect;
    std::vector<juce::Rectangle<int>> buttonRects, chipRects;
    std::vector<bool> buttonIsLarge;
};
