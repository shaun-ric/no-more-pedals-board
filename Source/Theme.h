#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// The look of RigBench (README section 54): the designer's tokens from docs/mockups/README.md (palette, type
// scale, spacing, icons), and a LookAndFeel built from them that every tab uses. Colours that mean something
// on stage (live, ok, warn, danger) are used only for that.
namespace theme
{
    // ---- Palette --------------------------------------------------------------------------------------------
    inline const juce::Colour bg       { 0xff101214 };   // window, Stage, empty footswitch buttons, inputs
    inline const juce::Colour surface  { 0xff1b1e22 };   // cards, panels, tab bar
    inline const juce::Colour overlay  { 0xff181a1d };   // the tuner display
    inline const juce::Colour strip    { 0xff17191c };   // the output strips
    inline const juce::Colour raised   { 0xff2a2e34 };   // buttons, tiles, assigned footswitch buttons
    inline const juce::Colour line     { 0xff3a3d42 };   // borders, tracks
    inline const juce::Colour text     { 0xfff2f2f2 };
    inline const juce::Colour textDim  { 0xffb8bcc2 };
    inline const juce::Colour textOff  { 0xff6a6f76 };
    inline const juce::Colour live     { 0xffd9822b };   // the playing part, pending, Tuner on, selected tab, MIDI learning
    inline const juce::Colour ok       { 0xff3fd06a };
    inline const juce::Colour warn     { 0xffe0b030 };
    inline const juce::Colour danger   { 0xffe05a4a };
    inline const juce::Colour select   { 0xff4a90d9 };   // editor selection, switches; never on Stage
    inline const juce::Colour bound    { 0xff2a6b5a };   // a MIDI button that has a binding
    inline const juce::Colour meterBg  { 0xff202020 };
    inline const juce::Colour capEdge  { 0xff5b6066 };
    inline const juce::Colour songBox  { 0xfff2f2f2 };

    // ---- Type scale (JUCE font heights) and spacing -----------------------------------------------------------
    namespace type { constexpr float detail = 13, body = 14, secondary = 16, value = 20, label = 24, partTop = 26,
                                     partLarge = 30, tunerReadout = 30, song = 40; }
    namespace space { constexpr int inGroup = 8, gutter = 12, section = 24; }
    namespace radius { constexpr float control = 6, chip = 8, tile = 10, stage = 12; }

    inline juce::Font font (float height, bool bold = true)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }

    // The colour of a MIDI learn button: learning, bound, or neither.
    inline juce::Colour learnColour (bool learning, bool isBound) { return learning ? live : isBound ? bound : raised; }

    // ---- Icons: the mockup's SVG paths on a 24 x 24 grid, drawn into any square ----------------------------------
    namespace icon
    {
        enum class Kind { chevronLeft, chevronRight, warning, ring, fork, mute };

        inline void draw (juce::Graphics& g, Kind kind, juce::Rectangle<float> area, juce::Colour colour,
                          juce::Colour cutout = juce::Colours::black)
        {
            const float s = juce::jmin (area.getWidth(), area.getHeight()) / 24.0f;
            const auto at = juce::AffineTransform::scale (s).translated (area.getCentreX() - 12.0f * s, area.getCentreY() - 12.0f * s);
            auto stroke = [&] (const juce::Path& p, float width)
            {
                g.strokePath (p, juce::PathStrokeType (width * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), at);
            };

            g.setColour (colour);
            juce::Path p;

            switch (kind)
            {
                case Kind::chevronLeft:
                    p.startNewSubPath (15, 4); p.lineTo (7, 12); p.lineTo (15, 20);
                    stroke (p, 3.0f);
                    break;

                case Kind::chevronRight:
                    p.startNewSubPath (9, 4); p.lineTo (17, 12); p.lineTo (9, 20);
                    stroke (p, 3.0f);
                    break;

                case Kind::warning:
                {
                    p.addTriangle (12.0f, 2.5f, 23.0f, 21.5f, 1.0f, 21.5f);
                    g.fillPath (p, at);
                    g.setColour (cutout);
                    juce::Path mark;
                    mark.addRoundedRectangle (10.8f, 8.5f, 2.4f, 7.0f, 1.0f);
                    mark.addEllipse (10.6f, 16.9f, 2.8f, 2.8f);
                    g.fillPath (mark, at);
                    break;
                }

                case Kind::ring:
                {
                    juce::Path full;
                    full.addEllipse (3, 3, 18, 18);
                    g.setColour (colour.withMultipliedAlpha (0.3f));
                    stroke (full, 3.2f);
                    g.setColour (colour);
                    p.addCentredArc (12, 12, 9, 9, 0.0f, 0.0f, juce::MathConstants<float>::halfPi, true);
                    stroke (p, 3.2f);
                    break;
                }

                case Kind::fork:
                    p.startNewSubPath (7, 2); p.lineTo (7, 9);
                    p.addCentredArc (12, 9, 5, 5, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi);
                    p.lineTo (17, 2);
                    p.startNewSubPath (12, 14); p.lineTo (12, 22);
                    stroke (p, 2.4f);
                    break;

                case Kind::mute:
                {
                    juce::Path body;
                    body.startNewSubPath (3, 9); body.lineTo (7, 9); body.lineTo (12, 5); body.lineTo (12, 19);
                    body.lineTo (7, 15); body.lineTo (3, 15); body.closeSubPath();
                    g.fillPath (body, at);
                    p.startNewSubPath (16, 9); p.lineTo (21, 15);
                    p.startNewSubPath (21, 9); p.lineTo (16, 15);
                    stroke (p, 2.2f);
                    break;
                }
            }
        }
    }

    // A square button showing an icon (the output strips' minimise and reopen buttons).
    class IconButton : public juce::Button
    {
    public:
        explicit IconButton (icon::Kind k) : juce::Button ("icon"), kind (k) {}
        void setIcon (icon::Kind k) { kind = k; repaint(); }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (down ? raised.brighter (0.15f) : over ? raised.brighter (0.06f) : raised);
            g.fillRoundedRectangle (r, radius::control);
            if (down)
            {
                g.setColour (theme::text.withAlpha (0.9f));
                g.drawRoundedRectangle (r.reduced (1.0f), radius::control, 2.0f);
            }
            icon::draw (g, kind, r.withSizeKeepingCentre (22.0f, 22.0f), theme::text);
        }

    private:
        icon::Kind kind;
    };

    // A section card on the Setup tab (setup.png): the surface colour, radius 10, a title and a line or two of
    // explanation. It only paints; the controls are placed on top of it. headerHeight() is where they start.
    class Card : public juce::Component
    {
    public:
        Card (juce::String titleText, juce::String subText = {}) : title (std::move (titleText)), sub (std::move (subText))
        {
            setInterceptsMouseClicks (false, false);
        }

        void setTexts (const juce::String& t, const juce::String& s) { title = t; sub = s; repaint(); }

        int headerHeight() const
        {
            if (sub.isEmpty())
                return 16 + 26 + 8;
            juce::AttributedString a;
            a.append (sub, font (type::body, false));
            juce::TextLayout tl;
            tl.createLayout (a, (float) juce::jmax (100, getWidth() - 32));
            return 16 + 26 + (int) std::ceil (tl.getHeight()) + 12;
        }

        juce::Rectangle<int> content() const
        {
            return getBounds().withTrimmedTop (headerHeight()).reduced (16, 0).withTrimmedBottom (16);
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (surface);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), radius::tile);
            g.setColour (text);
            g.setFont (font (18.0f));
            g.drawText (title, 16, 14, getWidth() - 32, 26, juce::Justification::centredLeft);
            if (sub.isNotEmpty())
            {
                g.setColour (textDim);
                g.setFont (font (type::body, false));
                g.drawFittedText (sub, juce::Rectangle<int> (16, 42, getWidth() - 32, headerHeight() - 50),
                                  juce::Justification::topLeft, 4, 1.0f);
            }
        }

    private:
        juce::String title, sub;
    };

    // ---- The LookAndFeel ------------------------------------------------------------------------------------------
    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel()
            : juce::LookAndFeel_V4 (juce::LookAndFeel_V4::ColourScheme (bg, surface, surface, line, text, raised, text, select, text))
        {
            setColour (juce::ResizableWindow::backgroundColourId, bg);
            setColour (juce::DocumentWindow::backgroundColourId, bg);
            setColour (juce::TextButton::buttonColourId, raised);
            setColour (juce::TextButton::buttonOnColourId, live);
            setColour (juce::TextButton::textColourOffId, text);
            setColour (juce::TextButton::textColourOnId, juce::Colours::black);
            setColour (juce::ComboBox::backgroundColourId, bg);
            setColour (juce::ComboBox::outlineColourId, line);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, textDim);
            setColour (juce::TextEditor::backgroundColourId, bg);
            setColour (juce::TextEditor::outlineColourId, line);
            setColour (juce::TextEditor::focusedOutlineColourId, select);
            setColour (juce::TextEditor::textColourId, text);
            setColour (juce::Label::textColourId, text);
            setColour (juce::ListBox::backgroundColourId, bg);
            setColour (juce::ListBox::outlineColourId, line);
            setColour (juce::ToggleButton::textColourId, text);
            setColour (juce::ToggleButton::tickColourId, select);
            setColour (juce::ToggleButton::tickDisabledColourId, textOff);
            setColour (juce::Slider::backgroundColourId, line);
            setColour (juce::Slider::trackColourId, textDim);
            setColour (juce::Slider::thumbColourId, raised);
            setColour (juce::Slider::textBoxBackgroundColourId, bg);
            setColour (juce::Slider::textBoxOutlineColourId, line);
            setColour (juce::Slider::textBoxTextColourId, text);
            setColour (juce::PopupMenu::backgroundColourId, surface);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, select);
            setColour (juce::ScrollBar::thumbColourId, line);
            setColour (juce::TabbedButtonBar::tabOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::TabbedButtonBar::frontOutlineColourId, juce::Colours::transparentBlack);
        }

        // Buttons: radius 6, the button's own colour; pressed is 15% lighter with a 2 px border (as on Stage).
        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& background, bool over, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            auto fill = b.isEnabled() ? background : background.withMultipliedAlpha (0.5f);
            if (down)
                fill = fill.brighter (0.15f);
            else if (over)
                fill = fill.brighter (0.06f);

            g.setColour (fill);
            g.fillRoundedRectangle (r, radius::control);
            g.setColour (down ? text.withAlpha (0.9f) : line);
            g.drawRoundedRectangle (r, radius::control, down ? 2.0f : 1.0f);
        }

        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
        {
            return font (juce::jmin (16.0f, (float) buttonHeight * 0.55f), false);
        }

        // On/off settings are drawn as a switch (36 x 20), not a tick box.
        void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
        {
            const float h = 20.0f, w = 36.0f;
            const auto area = b.getLocalBounds().toFloat();
            const juce::Rectangle<float> track (2.0f, area.getCentreY() - h * 0.5f, w, h);
            const bool on = b.getToggleState();

            g.setColour (! b.isEnabled() ? line : on ? select : line.brighter (over ? 0.15f : 0.0f));
            g.fillRoundedRectangle (track, h * 0.5f);
            g.setColour (b.isEnabled() ? text : textOff);
            const float knob = h - 6.0f;
            g.fillEllipse (on ? track.getRight() - knob - 3.0f : track.getX() + 3.0f, track.getY() + 3.0f, knob, knob);

            g.setColour (b.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
            g.setFont (font (type::body + 1.0f, false));
            g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft ((int) w + 12), juce::Justification::centredLeft, 2);
        }

        // Faders. Vertical (the Stage strips): a 6 px track, lit below the cap, and a 40 x 28 cap with a line.
        // Horizontal (Setup): the same track, lit to the left, with a 16 x 24 cap. The value is linear in the
        // slider's range (the master faders are linear in dB, README section 42).
        int getSliderThumbRadius (juce::Slider& s) override { return s.isVertical() ? 14 : 8; }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float pos, float, float,
                               juce::Slider::SliderStyle style, juce::Slider& s) override
        {
            if (style != juce::Slider::LinearVertical && style != juce::Slider::LinearHorizontal)
            {
                juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, pos, 0, 0, style, s);
                return;
            }

            const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
            const bool vertical = style == juce::Slider::LinearVertical;
            const auto lit = s.isEnabled() ? textDim : textOff;

            if (vertical)
            {
                const float cx = bounds.getCentreX();
                const float top = (float) y + 14.0f, bottom = (float) (y + height) - 14.0f;   // the thumb's travel
                g.setColour (line);
                g.fillRoundedRectangle (cx - 3.0f, top, 6.0f, bottom - top, 3.0f);
                g.setColour (lit);
                g.fillRoundedRectangle (cx - 3.0f, pos, 6.0f, juce::jmax (0.0f, bottom - pos), 3.0f);

                const juce::Rectangle<float> cap (cx - 20.0f, pos - 14.0f, 40.0f, 28.0f);
                g.setColour (juce::Colours::black.withAlpha (0.6f));
                g.fillRoundedRectangle (cap.translated (0.0f, 2.0f), 5.0f);
                g.setColour (raised);
                g.fillRoundedRectangle (cap, 5.0f);
                g.setColour (capEdge);
                g.drawRoundedRectangle (cap.reduced (0.5f), 5.0f, 1.0f);
                g.setColour (text);
                g.fillRect (cap.getCentreX() - 14.0f, pos - 1.0f, 28.0f, 2.0f);
            }
            else
            {
                const float cy = bounds.getCentreY();
                g.setColour (line);
                const float left = bounds.getX() + 8.0f, right = bounds.getRight() - 8.0f;   // the thumb's travel
                g.fillRoundedRectangle (left, cy - 3.0f, right - left, 6.0f, 3.0f);
                g.setColour (lit);
                g.fillRoundedRectangle (left, cy - 3.0f, juce::jmax (0.0f, pos - left), 6.0f, 3.0f);
                const juce::Rectangle<float> cap (pos - 8.0f, cy - 12.0f, 16.0f, 24.0f);
                g.setColour (raised);
                g.fillRoundedRectangle (cap, 4.0f);
                g.setColour (capEdge);
                g.drawRoundedRectangle (cap.reduced (0.5f), 4.0f, 1.0f);
            }
        }

        // Tabs: a 44 px bar on the surface colour; the selected tab is raised with a 4 px amber line under it.
        int getTabButtonBestWidth (juce::TabBarButton&, int) override { return 164; }
        int getTabButtonOverlap (int) override { return 0; }
        int getTabButtonSpaceAroundImage() override { return 0; }

        void drawTabbedButtonBarBackground (juce::TabbedButtonBar& bar, juce::Graphics& g) override
        {
            g.setColour (surface);
            g.fillRoundedRectangle (bar.getLocalBounds().toFloat(), radius::control);
        }

        void drawTabAreaBehindFrontButton (juce::TabbedButtonBar&, juce::Graphics&, int, int) override {}

        void drawTabButton (juce::TabBarButton& b, juce::Graphics& g, bool over, bool) override
        {
            const auto r = b.getLocalBounds().reduced (2, 0);
            const bool front = b.isFrontTab();

            if (front)
            {
                juce::Path p;
                p.addRoundedRectangle ((float) r.getX(), (float) r.getY(), (float) r.getWidth(), (float) r.getHeight(),
                                       radius::control, radius::control, true, true, false, false);
                g.setColour (raised);
                g.fillPath (p);
                g.setColour (live);
                g.fillRect (r.withTop (r.getBottom() - 4));
            }
            else if (over)
            {
                g.setColour (raised.withAlpha (0.4f));
                g.fillRoundedRectangle (r.toFloat(), radius::control);
            }

            g.setColour (front ? text : textDim);
            g.setFont (font (type::secondary));
            g.drawText (b.getButtonText(), r, juce::Justification::centred);
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override { return font (type::body + 1.0f, false); }
        juce::Font getPopupMenuFont() override { return font (type::body + 1.0f, false); }
    };
}
