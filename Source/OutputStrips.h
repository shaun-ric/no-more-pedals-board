#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

#include "AudioEngine.h"
#include "Theme.h"

// The master output volume, one control per interface output (README section 39). The volume lives outside
// scenes; MainComponent keeps the values, saves them in settings.json and gives them to the engine. Two looks:
//  - Stage: vertical channel strips (name, level meter, fader, value), which can be minimised to thin meters;
//  - Setup: one row per output (name, horizontal slider, level meter).
// Both read the engine's output meters, which show what actually leaves each output, after the master.
class OutputStrips : public juce::Component,
                     private juce::Timer
{
public:
    enum class Style { stage, setup };

    static constexpr float offDb = -60.0f;   // the bottom of the fader: silent
    static constexpr float maxDb = 0.0f;     // the outputs are limited before this, so no boost

    static float gainFor (float db) { return db <= offDb ? 0.0f : juce::Decibels::decibelsToGain (db); }

    OutputStrips (AudioEngine& e, Style s) : engine (e), style (s)
    {
        collapseButton.onClick = [this] { setCollapsed (! collapsed); if (onCollapsedChanged) onCollapsedChanged (collapsed); };
        collapseButton.setTriggeredOnMouseDown (false);
        collapseButton.setTooltip ("Minimise or show the output strips");
        if (style == Style::stage)
            addAndMakeVisible (collapseButton);

        startTimerHz (20);
    }

    std::function<void (int channel, float db)> onChange;   // a fader was moved (message thread)
    std::function<void (bool collapsed)> onCollapsedChanged;

    // The device's active outputs, in the order the audio callback sees them. Rebuilds the strips.
    void setChannels (const juce::StringArray& names, const std::vector<float>& dbs)
    {
        strips.clear();

        for (int c = 0; c < juce::jmin (names.size(), AudioEngine::maxOutputs); ++c)
        {
            auto s = std::make_unique<Strip>();
            s->name = names[c];

            auto& sl = s->slider;
            sl.setSliderStyle (style == Style::stage ? juce::Slider::LinearVertical : juce::Slider::LinearHorizontal);
            sl.setTextBoxStyle (style == Style::stage ? juce::Slider::NoTextBox : juce::Slider::TextBoxRight, false, 70, 24);
            // Linear in dB (README section 42): the middle of the fader is -30 dB. The fader follows the
            // pointer: touching the track moves it there, and dragging keeps it under the finger.
            sl.setRange (offDb, maxDb, 0.5);
            sl.setDoubleClickReturnValue (true, 0.0);
            sl.setSliderSnapsToMousePosition (true);
            sl.setVelocityBasedMode (false);
            sl.setScrollWheelEnabled (false);   // the mouse wheel never changes a setting
            sl.textFromValueFunction = [] (double v) { return textFor ((float) v); };
            sl.valueFromTextFunction = [] (const juce::String& t)
            {
                return t.trim().equalsIgnoreCase ("off") ? (double) offDb : juce::jlimit ((double) offDb, (double) maxDb, t.getDoubleValue());
            };
            sl.setValue (c < (int) dbs.size() ? dbs[(size_t) c] : 0.0, juce::dontSendNotification);
            sl.onValueChange = [this, c]
            {
                const float db = (float) strips[(size_t) c]->slider.getValue();
                if (onChange)
                    onChange (c, db);
                repaint();
            };
            addChildComponent (sl);
            strips.push_back (std::move (s));
        }

        updateVisibility();
        resized();
        repaint();
    }

    void setDb (int channel, float db)
    {
        if (channel >= 0 && channel < (int) strips.size())
            strips[(size_t) channel]->slider.setValue (db, juce::dontSendNotification);
        repaint();
    }

    void setCollapsed (bool c)
    {
        collapsed = c;
        updateVisibility();
        if (auto* p = getParentComponent())
            p->resized();   // the strips' width changes
        resized();
        repaint();
    }

    bool isCollapsed() const { return collapsed; }

    // Stage: the width the strips want. Setup: the height of the rows.
    int preferredWidth() const
    {
        if (strips.empty())
            return 0;
        // As in the mockup: 232 px for two outputs (2 x 108 + 16), 64 px minimised.
        return collapsed ? juce::jmax (64, 24 + 20 * (int) strips.size()) : 16 + stripWidth * (int) strips.size();
    }
    int preferredHeight() const { return 26 + rowHeight * (int) strips.size(); }

    static juce::String textFor (float db) { return db <= offDb ? juce::String ("Off") : juce::String (db, 1) + " dB"; }

    void resized() override
    {
        auto area = getLocalBounds();

        if (style == Style::setup)
        {
            area.removeFromTop (26);   // the heading
            for (auto& s : strips)
            {
                auto row = area.removeFromTop (rowHeight).withTrimmedBottom (6);
                s->nameArea = row.removeFromLeft (190);
                s->meterArea = row.removeFromRight (200).reduced (0, 6);
                row.removeFromRight (12);
                s->slider.setBounds (row);
            }
            return;
        }

        // Stage, to docs/mockups/stage-playing.png: a 48 x 48 minimise button top right (top left when minimised);
        // per output a card with its name, a 20 px meter, the fader (cap 40 x 28) with a dB scale, and the value.
        if (collapsed)
        {
            collapseButton.setIcon (theme::icon::Kind::chevronLeft);
            collapseButton.setBounds (8, 8, 48, 48);
            for (size_t k = 0; k < strips.size(); ++k)
            {
                auto& st = *strips[k];
                st.meterArea = juce::Rectangle<int> (14 + (int) k * 20, 72, 16, juce::jmax (0, getHeight() - 72 - 40));
                st.nameArea = juce::Rectangle<int> (st.meterArea.getX() - 2, st.meterArea.getBottom() + 8, 20, 24);
            }
            return;
        }

        collapseButton.setIcon (theme::icon::Kind::chevronRight);
        collapseButton.setBounds (getWidth() - 56, 8, 48, 48);
        titleArea = juce::Rectangle<int> (16, 4, 140, 56);

        const int top = 116, bottom = juce::jmax (top + 40, getHeight() - 60);
        for (size_t k = 0; k < strips.size(); ++k)
        {
            auto& st = *strips[k];
            const int x0 = 8 + (int) k * stripWidth;
            st.stripArea = juce::Rectangle<int> (x0 + 2, 64, stripWidth - 4, juce::jmax (0, getHeight() - 72));
            st.nameArea = juce::Rectangle<int> (x0, 72, stripWidth, 24);
            st.meterArea = juce::Rectangle<int> (x0 + 6, top, 20, bottom - top);
            // The thumb radius is 14 (Theme), so the fader's range spans exactly top to bottom.
            st.slider.setBounds (x0 + 52 - 20, top - 14, 40, bottom - top + 28);
            st.valueArea = juce::Rectangle<int> (x0, bottom + 14, stripWidth, 30);
        }
    }

    void paint (juce::Graphics& g) override
    {
        if (style == Style::setup)
        {
            g.setColour (juce::Colours::white);
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            g.drawText ("Master output volume (kept for every scene; also on the Stage tab)",
                        getLocalBounds().removeFromTop (22), juce::Justification::centredLeft);

            for (auto& s : strips)
            {
                g.setColour (juce::Colours::white);
                g.setFont (juce::FontOptions (14.0f));
                g.drawText (s->name, s->nameArea, juce::Justification::centredLeft);
                drawMeter (g, *s, false);
            }
            return;
        }

        using namespace theme;
        g.setColour (strip);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), radius::tile);

        if (collapsed)
        {
            for (size_t k = 0; k < strips.size(); ++k)
            {
                drawMeter (g, *strips[k], true);
                g.setColour (textDim);
                g.setFont (font (type::secondary));
                g.drawText (juce::String ((int) k + 1), strips[k]->nameArea, juce::Justification::centredTop);
            }
            return;
        }

        g.setColour (textDim);
        g.setFont (font (type::secondary));
        g.drawText ("Outputs", titleArea, juce::Justification::centredLeft);

        for (auto& sp : strips)
        {
            auto& st = *sp;
            g.setColour (surface);
            g.fillRoundedRectangle (st.stripArea.toFloat(), radius::chip);

            g.setColour (text);
            g.setFont (font (type::secondary));
            g.drawFittedText (st.name, st.nameArea, juce::Justification::centred, 1);

            drawMeter (g, st, true);

            // The meter's marks at -6 and -18 dBFS.
            const auto m = st.meterArea.toFloat();
            for (const float d : { -6.0f, -18.0f })
            {
                g.setColour (juce::Colours::white.withAlpha (0.55f));
                g.fillRect (m.getX(), m.getY() + m.getHeight() * (-d) / -floorDb, m.getWidth(), 2.0f);
            }

            // The fader's scale (linear in dB): ticks left of the track, numbers right of it.
            const int x0 = st.nameArea.getX();
            for (const float d : { 0.0f, -6.0f, -12.0f, -20.0f, -30.0f, -40.0f, -50.0f, -60.0f })
            {
                const float y = (float) st.slider.getY() + st.slider.getPositionOfValue (d);
                const bool zero = d == 0.0f;
                g.setColour (zero ? text : textOff);
                g.fillRect ((float) x0 + 34.0f, y - (zero ? 1.5f : 1.0f), zero ? 12.0f : 8.0f, zero ? 3.0f : 2.0f);
                g.setColour (zero ? text : textDim);
                g.setFont (font (type::detail, zero));
                g.drawText (d <= offDb ? juce::String ("Off") : juce::String ((int) d), x0 + 78, (int) y - 8, 30, 16,
                            juce::Justification::centredLeft);
            }

            const float db = (float) st.slider.getValue();
            g.setColour (db <= offDb ? danger : text);
            g.setFont (font (type::value));
            g.drawText (textFor (db), st.valueArea, juce::Justification::centred);
        }
    }

    // Minimised strips open again with a touch anywhere on them.
    void mouseUp (const juce::MouseEvent&) override
    {
        if (style == Style::stage && collapsed)
        {
            setCollapsed (false);
            if (onCollapsedChanged)
                onCollapsedChanged (false);
        }
    }

private:
    struct Strip
    {
        juce::String name;
        juce::Slider slider;
        juce::Rectangle<int> stripArea, nameArea, meterArea, valueArea;
        float level = 0.0f;
        int clipHold = 0;
    };

    static constexpr int stripWidth = 108;
    static constexpr int rowHeight = 36;
    static constexpr float floorDb = -60.0f;

    void updateVisibility()
    {
        for (auto& s : strips)
            s->slider.setVisible (style == Style::setup || ! collapsed);
    }

    void timerCallback() override
    {
        // The meters are shared by the Stage and Setup strips, and reading one resets it, so only the strips
        // on screen read them.
        if (! isShowing())
            return;

        for (size_t c = 0; c < strips.size(); ++c)
        {
            auto& s = *strips[c];
            const float p = engine.outputMeters[c].take();
            s.level = juce::jmax (p, s.level * 0.89f);   // falls back about 1 dB per tick
            if (p >= 0.89f)                              // -1 dBFS: at the outputs' limiter
                s.clipHold = 40;
            else if (s.clipHold > 0)
                --s.clipHold;
        }

        repaint();
    }

    void drawMeter (juce::Graphics& g, const Strip& s, bool vertical)
    {
        const auto bar = s.meterArea.toFloat();
        g.setColour (theme::meterBg);
        g.fillRoundedRectangle (bar, 3.0f);

        const float db = juce::Decibels::gainToDecibels (s.level, floorDb);
        const float frac = juce::jlimit (0.0f, 1.0f, (db - floorDb) / -floorDb);
        g.setColour (s.clipHold > 0 || db > -3.0f ? theme::danger : db > -12.0f ? theme::warn : theme::ok);

        if (vertical)
            g.fillRoundedRectangle (bar.withTop (bar.getBottom() - bar.getHeight() * frac), 3.0f);
        else
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * frac), 3.0f);
    }

    AudioEngine& engine;
    Style style;
    bool collapsed = false;
    theme::IconButton collapseButton { theme::icon::Kind::chevronRight };
    juce::Rectangle<int> titleArea;
    std::vector<std::unique_ptr<Strip>> strips;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OutputStrips)
};
