#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

#include "Core/StageModel.h"
#include "MidiRouter.h"
#include "Theme.h"

// Cards on the Setup tab that own their controls (docs/mockups/setup.png).

namespace setupui
{
    // A MIDI learn button and its clear button, for a global target ("slot:3", "tuner", "setlist:next").
    inline void startOrCancelLearn (MidiRouter& router, const std::string& target)
    {
        if (router.learningParam() == target)
            router.cancelLearn();
        else
            router.startLearn (target, false);
    }

    inline void showLearn (MidiRouter& router, const std::string& target, juce::TextButton& learn, juce::TextButton& clear, bool visible)
    {
        const bool learning = router.learningParam() == target;
        const juce::String bound = router.sceneBindingText (target);
        learn.setButtonText (learning ? juce::String ("Learning...") : bound.isNotEmpty() ? bound : juce::String ("MIDI"));
        learn.setColour (juce::TextButton::buttonColourId, theme::learnColour (learning, bound.isNotEmpty()));
        learn.setColour (juce::TextButton::textColourOffId, learning ? juce::Colours::black : theme::text);
        clear.setVisible (visible && bound.isNotEmpty());
    }
}

// ---- Footswitch layout (README section 55) ------------------------------------------------------------------------
// The controller's grid (rows, columns, which row is larger on Stage), a label per switch, and each switch's MIDI
// learn (the global "slot:n" bindings, moved here from the Setlist tab).
class FootswitchLayoutCard : public theme::Card
{
public:
    std::function<void (const stage::FootswitchLayout&)> onChanged;

    explicit FootswitchLayoutCard (MidiRouter& r)
        : theme::Card ("Footswitch layout", "Describe your controller once: the grid, the label printed on each switch, and its MIDI "
                                            "message. The Stage tab draws the buttons in this shape with these labels."),
          router (r)
    {
        setInterceptsMouseClicks (false, true);

        for (int n = 1; n <= stage::FootswitchLayout::maxRows; ++n) rowsBox.addItem (juce::String (n), n);
        for (int n = 1; n <= stage::FootswitchLayout::maxCols; ++n) colsBox.addItem (juce::String (n), n);
        largerBox.addItem ("Bottom row (60%)", 1);
        largerBox.addItem ("Top row (60%)", 2);
        largerBox.addItem ("All rows the same", 3);

        for (auto* b : { &rowsBox, &colsBox, &largerBox })
            b->setScrollWheelEnabled (false);

        rowsBox.onChange = [this] { layout.rows = rowsBox.getSelectedId(); changed (true); };
        colsBox.onChange = [this] { layout.cols = colsBox.getSelectedId(); changed (true); };
        largerBox.onChange = [this]
        {
            const int id = largerBox.getSelectedId();
            layout.larger = id == 2 ? stage::LargerRow::top : id == 3 ? stage::LargerRow::none : stage::LargerRow::bottom;
            changed (false);
        };

        fillNumbers.onClick = [this] { layout.fillNumbers(); changed (true); };
        fillLetters.onClick = [this] { layout.fillNumbersThenLetters(); changed (true); };

        rowsLabel.setText ("Rows", juce::dontSendNotification);
        colsLabel.setText ("Columns", juce::dontSendNotification);
        largerLabel.setText ("Larger row on Stage", juce::dontSendNotification);
        fillLabel.setText ("Fill labels", juce::dontSendNotification);
        countLabel.setColour (juce::Label::textColourId, theme::textDim);
        countLabel.setJustificationType (juce::Justification::centredRight);
        hint.setText ("Click a label to rename it. Click MIDI, then press the switch. Switches that only change the pedal's own "
                      "bank (such as arrow switches) are left out.", juce::dontSendNotification);
        hint.setColour (juce::Label::textColourId, theme::textDim);
        hint.setJustificationType (juce::Justification::topLeft);

        for (auto* c : std::initializer_list<juce::Component*> { &rowsLabel, &rowsBox, &colsLabel, &colsBox, &countLabel, &largerLabel,
                                                                  &largerBox, &fillLabel, &fillNumbers, &fillLetters, &hint })
            addAndMakeVisible (*c);
    }

    void setLayout (const stage::FootswitchLayout& f)
    {
        layout = f;
        layout.normalise();
        rebuild();
    }

    const stage::FootswitchLayout& getLayout() const { return layout; }

    // From the UI timer: the learn buttons' text and colour.
    void refresh()
    {
        for (size_t i = 0; i < cells.size(); ++i)
            setupui::showLearn (router, target ((int) i), cells[i]->learn, cells[i]->clear, isShowing());
    }

    // The height this card needs at a width.
    int preferredHeight (int width)
    {
        setSize (width, getHeight());
        return headerHeight() + 3 * 40 + gridHeight() + 8 + 58 + 16;
    }

    void resized() override
    {
        auto area = getLocalBounds().withTrimmedTop (headerHeight()).reduced (16, 0);

        auto r1 = area.removeFromTop (30);
        rowsLabel.setBounds (r1.removeFromLeft (70));
        rowsBox.setBounds (r1.removeFromLeft (70));
        r1.removeFromLeft (16);
        colsLabel.setBounds (r1.removeFromLeft (84));
        colsBox.setBounds (r1.removeFromLeft (70));
        countLabel.setBounds (r1);
        area.removeFromTop (10);

        auto r2 = area.removeFromTop (30);
        largerLabel.setBounds (r2.removeFromLeft (170));
        largerBox.setBounds (r2.removeFromLeft (200));
        area.removeFromTop (10);

        auto r3 = area.removeFromTop (30);
        fillLabel.setBounds (r3.removeFromLeft (170));
        fillNumbers.setBounds (r3.removeFromLeft (juce::jmax (70, fillNumbers.getBestWidthForHeight (30) + 16)));
        r3.removeFromLeft (8);
        fillLetters.setBounds (r3.removeFromLeft (juce::jmax (120, fillLetters.getBestWidthForHeight (30) + 16)));
        fillLetters.setVisible (layout.rows >= 2);
        area.removeFromTop (10);

        // The grid, in the same shape as on Stage (the larger row taller here too).
        auto grid = area.removeFromTop (gridHeight());
        const auto rects = stage::gridRects (grid.getX(), grid.getY(), grid.getWidth(), grid.getHeight(), layout.rows, layout.cols,
                                             layout.count(), layout.larger, 8);
        cellRects.clear();
        for (size_t i = 0; i < cells.size() && i < rects.size(); ++i)
        {
            const juce::Rectangle<int> r (rects[i].x, rects[i].y, rects[i].w, rects[i].h);
            cellRects.push_back (r);
            auto& c = *cells[i];
            auto inner = r.reduced (8);
            auto top = inner.removeFromTop (juce::jmin (36, inner.getHeight() / 2));
            c.label.setBounds (top.removeFromLeft (52));
            c.number.setBounds (top);
            auto bottom = inner.removeFromBottom (28);
            c.clear.setBounds (bottom.removeFromRight (24));
            bottom.removeFromRight (4);
            c.learn.setBounds (bottom);
        }

        area.removeFromTop (8);
        hint.setBounds (area.removeFromTop (58));
    }

    void paint (juce::Graphics& g) override
    {
        theme::Card::paint (g);
        g.setColour (theme::raised);
        for (auto& r : cellRects)
            g.fillRoundedRectangle (r.toFloat(), theme::radius::chip);
    }

private:
    struct Cell
    {
        juce::TextEditor label;
        juce::Label number;
        juce::TextButton learn { "MIDI" }, clear { "x" };
    };

    static std::string target (int index) { return "slot:" + std::to_string (index + 1); }

    // Small rows (the 40% ones) are 96 px, the larger row 130 px, as in the mockup; with many rows they shrink.
    int gridHeight() const
    {
        const bool large = layout.rows >= 2 && layout.larger != stage::LargerRow::none;
        const int small = layout.rows <= 2 ? 96 : 80;
        return small * layout.rows + (large ? small * 35 / 100 : 0) + 8 * (layout.rows - 1);
    }

    void changed (bool shapeChanged)
    {
        layout.normalise();
        if (shapeChanged)
            rebuild();
        else
            resized();
        if (onChanged)
            onChanged (layout);
        repaint();
    }

    void rebuild()
    {
        rowsBox.setSelectedId (layout.rows, juce::dontSendNotification);
        colsBox.setSelectedId (layout.cols, juce::dontSendNotification);
        largerBox.setSelectedId (layout.larger == stage::LargerRow::top ? 2 : layout.larger == stage::LargerRow::none ? 3 : 1,
                                 juce::dontSendNotification);
        countLabel.setText (juce::String (layout.count()) + " buttons", juce::dontSendNotification);
        fillNumbers.setButtonText ("1 to " + juce::String (layout.count()));
        fillLetters.setButtonText (layout.rows == 2 ? "1-" + juce::String (layout.cols) + " top, A-"
                                                          + juce::String::charToString ((juce::juce_wchar) ('A' + juce::jmin (25, layout.cols - 1))) + " bottom"
                                                    : juce::String ("Letters on the bottom row"));

        cells.clear();
        for (int i = 0; i < layout.count(); ++i)
        {
            auto c = std::make_unique<Cell>();
            c->label.setText (layout.label (i), false);
            c->label.setInputRestrictions (stage::FootswitchLayout::maxLabelLength);
            c->label.setJustification (juce::Justification::centred);
            c->label.setFont (theme::font (i / layout.cols == largeRowIndex() ? 22.0f : 18.0f));
            auto commit = [this, i]
            {
                const auto text = cells[(size_t) i]->label.getText().trim();
                if (text != layout.labels[i])
                {
                    layout.labels.set (i, text);
                    layout.normalise();
                    if (onChanged)
                        onChanged (layout);
                }
            };
            c->label.onReturnKey = commit;
            c->label.onFocusLost = commit;

            c->number.setText ("btn " + juce::String (i + 1), juce::dontSendNotification);
            c->number.setColour (juce::Label::textColourId, theme::textDim);
            c->number.setJustificationType (juce::Justification::centredRight);
            c->number.setFont (theme::font (theme::type::detail, false));

            const std::string t = target (i);
            c->learn.onClick = [this, t] { setupui::startOrCancelLearn (router, t); };
            c->clear.onClick = [this, t] { router.clearSceneBinding (t); };
            c->learn.setTooltip ("MIDI learn for footswitch button " + juce::String (i + 1) + ": click, then press the switch");

            for (auto* comp : std::initializer_list<juce::Component*> { &c->label, &c->number, &c->learn })
                addAndMakeVisible (*comp);
            addChildComponent (c->clear);
            cells.push_back (std::move (c));
        }

        resized();
        refresh();
        repaint();
    }

    int largeRowIndex() const
    {
        if (layout.rows < 2) return -1;
        return layout.larger == stage::LargerRow::top ? 0 : layout.larger == stage::LargerRow::bottom ? layout.rows - 1 : -1;
    }

    MidiRouter& router;
    stage::FootswitchLayout layout;
    juce::Label rowsLabel, colsLabel, countLabel, largerLabel, fillLabel, hint;
    juce::ComboBox rowsBox, colsBox, largerBox;
    juce::TextButton fillNumbers, fillLetters;
    std::vector<std::unique_ptr<Cell>> cells;
    std::vector<juce::Rectangle<int>> cellRects;   // the grid's cells, in this card's coordinates
};

// ---- Footswitches for the whole rig -------------------------------------------------------------------------------
// The global switches that are not part buttons: the tuner, and next/previous song (the same bindings as on the
// Setlist tab, which keeps its buttons too).
class RigSwitchesCard : public theme::Card
{
public:
    explicit RigSwitchesCard (MidiRouter& r)
        : theme::Card ("Footswitches for the whole rig", "Learned once; they work in every scene."), router (r)
    {
        setInterceptsMouseClicks (false, true);
        add ("Tuner", "Mutes the outputs", "tuner");
        add ("All notes off", "Stops stuck notes", "allnotesoff");
        add ("Next song", {}, "setlist:next");
        add ("Previous song", {}, "setlist:prev");

        hint.setText ("Next and Previous also stay on the Setlist tab. A button shows \"Learning...\" in amber while it waits for a switch.",
                      juce::dontSendNotification);
        hint.setColour (juce::Label::textColourId, theme::textDim);
        hint.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (hint);
    }

    void refresh()
    {
        for (auto& row : rows)
            setupui::showLearn (router, row->target, row->learn, row->clear, isShowing());
    }

    int preferredHeight (int width)
    {
        setSize (width, getHeight());
        return headerHeight() + (int) rows.size() * 50 + 50 + 16;
    }

    void resized() override
    {
        auto area = getLocalBounds().withTrimmedTop (headerHeight()).reduced (16, 0);
        for (auto& row : rows)
        {
            auto r = area.removeFromTop (44);
            area.removeFromTop (6);
            row->name.setBounds (r.removeFromLeft (juce::jmax (120, r.getWidth() - 200)));
            auto buttons = r.withSizeKeepingCentre (r.getWidth(), 32);
            row->learn.setBounds (buttons.removeFromLeft (130));
            buttons.removeFromLeft (8);
            row->clear.setBounds (buttons.removeFromLeft (30));
        }
        hint.setBounds (area.removeFromTop (44));
    }

private:
    struct Row
    {
        std::string target;
        juce::Label name;
        juce::TextButton learn { "MIDI" }, clear { "x" };
    };

    void add (const juce::String& title, const juce::String& detail, const std::string& target)
    {
        auto row = std::make_unique<Row>();
        row->target = target;
        row->name.setText (detail.isNotEmpty() ? title + "\n" + detail : title, juce::dontSendNotification);
        row->name.setJustificationType (juce::Justification::centredLeft);
        row->learn.onClick = [this, target] { setupui::startOrCancelLearn (router, target); };
        row->clear.onClick = [this, target] { router.clearSceneBinding (target); };
        addAndMakeVisible (row->name);
        addAndMakeVisible (row->learn);
        addChildComponent (row->clear);
        rows.push_back (std::move (row));
    }

    MidiRouter& router;
    std::vector<std::unique_ptr<Row>> rows;
    juce::Label hint;
};

// ---- Guitar tags (README section 56) ------------------------------------------------------------------------------
// The list of {tag, badge, colour, guitar}. A row's changes are kept when you press Enter or leave the field.
class GuitarTagsCard : public theme::Card
{
public:
    std::function<void (const stage::GuitarTags&)> onChanged;

    GuitarTagsCard()
        : theme::Card ("Guitar tags", "A tag at the end of a setlist entry's name, such as \"Still into You [P90]\", shows as a coloured "
                                      "badge on Stage and in the setlist. With no tags, nothing is drawn.")
    {
        setInterceptsMouseClicks (false, true);
        addButton.setButtonText ("+ Add tag");
        addButton.onClick = [this]
        {
            tags.list.push_back ({ "[TAG]", "TAG", 0xffd1b640, "" });
            rebuild();
            changed();
        };
        warnToggle.setButtonText ("Warn on Next / Previous when the guitar changes");
        warnToggle.onClick = [this] { tags.warnOnChange = warnToggle.getToggleState(); changed(); };

        for (auto* h : { &hTag, &hBadge, &hColour, &hGuitar })
        {
            h->setColour (juce::Label::textColourId, theme::textDim);
            h->setFont (theme::font (theme::type::detail, false));
            addAndMakeVisible (*h);
        }
        hTag.setText ("Tag", juce::dontSendNotification);
        hBadge.setText ("Badge", juce::dontSendNotification);
        hColour.setText ("Colour", juce::dontSendNotification);
        hGuitar.setText ("Guitar", juce::dontSendNotification);
        addAndMakeVisible (addButton);
        addAndMakeVisible (warnToggle);
    }

    void setTags (const stage::GuitarTags& t)
    {
        tags = t;
        rebuild();
    }

    int preferredHeight (int width)
    {
        setSize (width, getHeight());
        return headerHeight() + 22 + (int) rows.size() * 40 + 8 + 36 + 8 + 30 + 16;
    }

    void resized() override
    {
        auto area = getLocalBounds().withTrimmedTop (headerHeight()).reduced (16, 0);
        auto columns = [] (juce::Rectangle<int> r, juce::Rectangle<int>* out)
        {
            out[0] = r.removeFromLeft (70); r.removeFromLeft (8);
            out[1] = r.removeFromLeft (62); r.removeFromLeft (8);
            out[2] = r.removeFromLeft (100); r.removeFromLeft (8);
            out[4] = r.removeFromRight (30); r.removeFromRight (8);
            out[3] = r;
        };

        juce::Rectangle<int> h[5];
        columns (area.removeFromTop (22), h);
        hTag.setBounds (h[0]); hBadge.setBounds (h[1]); hColour.setBounds (h[2]); hGuitar.setBounds (h[3]);

        for (auto& row : rows)
        {
            juce::Rectangle<int> c[5];
            columns (area.removeFromTop (32), c);
            area.removeFromTop (8);
            row->tag.setBounds (c[0]);
            row->badge.setBounds (c[1]);
            row->colour.setBounds (c[2].withTrimmedLeft (22));
            row->swatch = c[2].removeFromLeft (16).withSizeKeepingCentre (16, 16);
            row->guitar.setBounds (c[3]);
            row->remove.setBounds (c[4]);
        }

        addButton.setBounds (area.removeFromTop (36).removeFromLeft (120).withTrimmedTop (4));
        area.removeFromTop (8);
        warnToggle.setBounds (area.removeFromTop (30));
    }

    void paint (juce::Graphics& g) override
    {
        theme::Card::paint (g);
        for (size_t i = 0; i < rows.size() && i < tags.list.size(); ++i)
        {
            const juce::Colour c (tags.list[i].colour);
            g.setColour (c);
            g.fillRoundedRectangle (rows[i]->swatch.toFloat(), 3.0f);
        }
    }

private:
    struct Row
    {
        juce::TextEditor tag, badge, colour, guitar;
        juce::TextButton remove { "x" };
        juce::Rectangle<int> swatch;
    };

    void changed()
    {
        if (onChanged)
            onChanged (tags);
        if (auto* p = getParentComponent())
            p->resized();   // the card's height follows the number of tags
        repaint();
    }

    // The badge field is drawn as the badge: the tag's colour, with black or white text.
    static void styleBadge (Row& r, const stage::GuitarTag& t)
    {
        const juce::Colour c (t.colour);
        r.badge.setColour (juce::TextEditor::backgroundColourId, c);
        r.badge.setColour (juce::TextEditor::outlineColourId, c);
        r.badge.applyColourToAllText (c.getPerceivedBrightness() > 0.45f ? juce::Colours::black : juce::Colours::white);
        r.badge.applyFontToAllText (theme::font (theme::type::secondary));
    }

    void rebuild()
    {
        warnToggle.setToggleState (tags.warnOnChange, juce::dontSendNotification);
        for (auto& r : rows)   // no callbacks while the old fields are destroyed
            for (auto* e : { &r->tag, &r->badge, &r->colour, &r->guitar })
                e->onReturnKey = e->onFocusLost = nullptr;
        rows.clear();

        for (size_t i = 0; i < tags.list.size(); ++i)
        {
            auto row = std::make_unique<Row>();
            const auto& t = tags.list[i];
            row->tag.setText (t.tag, false);
            row->badge.setText (t.badge, false);
            row->badge.setInputRestrictions (6);
            row->badge.setJustification (juce::Justification::centred);
            styleBadge (*row, t);
            row->colour.setText ("#" + juce::String::toHexString ((int) (t.colour & 0xffffffu)).paddedLeft ('0', 6).toUpperCase(), false);
            row->guitar.setText (t.guitar, false);
            row->tag.setInputRestrictions (12);
            row->colour.setInputRestrictions (7, "#0123456789abcdefABCDEF");

            auto commit = [this, i]
            {
                if (i >= rows.size() || i >= tags.list.size())
                    return;
                auto& r = *rows[i];
                auto& t2 = tags.list[i];
                const auto newTag = r.tag.getText().trim();
                const auto newBadge = r.badge.getText().trim();
                if (newTag.isNotEmpty())
                {
                    // The badge follows the tag ("[P90]" -> "P90") unless it was set to something else.
                    const auto oldDefault = t2.tag.trim().removeCharacters ("[]");
                    const bool tagChanged = newTag != t2.tag;
                    t2.badge = newBadge.isEmpty() || (tagChanged && newBadge == oldDefault)
                                   ? newTag.removeCharacters ("[]").substring (0, 6) : newBadge;
                    t2.tag = newTag;
                }
                juce::uint32 c = 0;
                if (stage::GuitarTags::parseColour (r.colour.getText(), c))
                    t2.colour = c;
                t2.guitar = r.guitar.getText();
                r.tag.setText (t2.tag, false);
                r.badge.setText (t2.badge, false);
                styleBadge (r, t2);
                r.colour.setText ("#" + juce::String::toHexString ((int) (t2.colour & 0xffffffu)).paddedLeft ('0', 6).toUpperCase(), false);
                changed();
            };

            for (auto* e : { &row->tag, &row->badge, &row->colour, &row->guitar })
            {
                e->onReturnKey = commit;
                e->onFocusLost = commit;
                addAndMakeVisible (*e);
            }

            row->remove.setColour (juce::TextButton::textColourOffId, theme::danger);
            row->remove.setTooltip ("Remove this tag (setlist names are not changed)");
            row->remove.onClick = [this, i]
            {
                if (i < tags.list.size())
                {
                    tags.list.erase (tags.list.begin() + (long) i);
                    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<GuitarTagsCard> (this)]
                    {
                        if (sp != nullptr) { sp->rebuild(); sp->changed(); }
                    });
                }
            };
            addAndMakeVisible (row->remove);
            rows.push_back (std::move (row));
        }

        resized();
        repaint();
    }

    stage::GuitarTags tags;
    std::vector<std::unique_ptr<Row>> rows;
    juce::Label hTag, hBadge, hColour, hGuitar;
    juce::TextButton addButton;
    juce::ToggleButton warnToggle;
};
