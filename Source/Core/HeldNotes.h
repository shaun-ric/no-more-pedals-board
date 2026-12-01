#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <bitset>

// The notes an instrument plugin has been told to start and not yet to stop, per MIDI channel, and whether
// its sustain pedal is down (README section 51). When a note-off may have been missed (the instrument was
// switched off, its listening channel changed, or a footswitch asks for all notes off), releaseInto() gives
// the plugin a note-off for each held note, lifts the sustain pedal and sends All Notes Off, so nothing is
// left sounding. Audio thread only; no allocation (the buffer it writes to must have room reserved).
class HeldNotes
{
public:
    // Every event given to the plugin goes through here.
    void track (const juce::uint8* data, int size) noexcept
    {
        if (size < 1)
            return;

        const int status = data[0] & 0xf0;
        const int ch = data[0] & 0x0f;
        const int note = size > 1 ? (data[1] & 0x7f) : 0;
        const int value = size > 2 ? (data[2] & 0x7f) : 0;

        if (status == 0x90 && value > 0)
        {
            notes[(size_t) ch].set ((size_t) note);
            used.set ((size_t) ch);
        }
        else if (status == 0x80 || status == 0x90)
        {
            notes[(size_t) ch].reset ((size_t) note);
        }
        else if (status == 0xb0)
        {
            if (note == 64)
            {
                sustain.set ((size_t) ch, value >= 64);
                if (value >= 64)
                    used.set ((size_t) ch);
            }
            else if (note == 120 || note == 123)
            {
                notes[(size_t) ch].reset();
            }
        }
    }

    bool any() const noexcept
    {
        if (sustain.any())
            return true;
        for (const auto& n : notes)
            if (n.any())
                return true;
        return false;
    }

    int count() const noexcept
    {
        int c = 0;
        for (const auto& n : notes)
            c += (int) n.count();
        return c;
    }

    // Stops everything that may still sound, at sample 0 of `out`: note-offs for the held notes, then sustain
    // off and All Notes Off on every channel used since the last release (all 16 if `everyChannel`).
    void releaseInto (juce::MidiBuffer& out, bool everyChannel) noexcept
    {
        for (int ch = 0; ch < 16; ++ch)
        {
            auto& held = notes[(size_t) ch];
            for (int note = 0; note < 128; ++note)
                if (held.test ((size_t) note))
                {
                    const juce::uint8 off[3] = { (juce::uint8) (0x80 | ch), (juce::uint8) note, 0 };
                    out.addEvent (off, 3, 0);
                }

            if (everyChannel || used.test ((size_t) ch) || held.any())
            {
                const juce::uint8 pedalUp[3] = { (juce::uint8) (0xb0 | ch), 64, 0 };
                const juce::uint8 allOff[3] = { (juce::uint8) (0xb0 | ch), 123, 0 };
                out.addEvent (pedalUp, 3, 0);
                out.addEvent (allOff, 3, 0);
            }

            held.reset();
        }

        sustain.reset();
        used.reset();
    }

private:
    std::array<std::bitset<128>, 16> notes;
    std::bitset<16> sustain, used;
};
