// (t13) MIDI made by a node (a guitar-to-MIDI plugin such as Jam Origin MIDI Guitar) reaches the instrument it feeds,
// through connections that are on, with its channel and timing kept; it stops when the connection or the source
// node is switched off, and it is never repeated in a later block (README section 50).
#include "Core/Graph.h"
#include <cstdio>

struct In : Node
{
    In (ParamRegistry& r) : Node ("in", "in", "input", r, true) {}
    bool isInput() const override { return true; }
    int deviceInputChannel() const override { return 0; }
    void process (juce::AudioBuffer<float>&, int) override {}
};

// Makes one note-on, on channel 4 at sample 10, in the first block after `fire` is set.
struct Maker : Node
{
    Maker (ParamRegistry& r) : Node ("jam", "jam", "vst3", r, true) { made.ensureSize (256); }
    bool fire = false;
    juce::MidiBuffer made;
    void process (juce::AudioBuffer<float>&, int) override
    {
        made.clear();
        if (! fire)
            return;
        fire = false;
        made.addEvent (juce::MidiMessage::noteOn (4, 60, (juce::uint8) 100), 10);
        producedMidi = &made;
    }
};

struct Instrument : Node
{
    Instrument (ParamRegistry& r) : Node ("synth", "synth", "vsti", r, true) {}
    bool acceptsMidi() const override { return true; }
    bool isOutput() const override { return true; }
    int deviceOutputChannel() const override { return 0; }
    int notes = 0, channel = 0, position = -1;
    void process (juce::AudioBuffer<float>&, int) override
    {
        if (connectedMidi == nullptr)
            return;
        for (const auto meta : *connectedMidi)
        {
            const auto m = meta.getMessage();
            if (m.isNoteOn()) { ++notes; channel = m.getChannel(); position = meta.samplePosition; }
        }
    }
};

int main()
{
    ParamRegistry reg;
    Graph g (reg);
    auto in = std::make_shared<In> (reg);
    auto jam = std::make_shared<Maker> (reg);
    auto synth = std::make_shared<Instrument> (reg);
    g.addNode (in); g.addNode (jam); g.addNode (synth);
    g.connect ("in", "jam"); g.connect ("jam", "synth");
    g.prepare (48000, 128);
    juce::String err;
    if (! g.commit (err)) { std::printf ("commit failed %s\n", err.toRawUTF8()); return 1; }

    float a[128] = {}, b[128] = {};
    const float* ins[1] = { a };
    float* outs[1] = { b };
    auto block = [&] { g.process (ins, 1, outs, 1, 128); };

    // On: the note arrives once, on its own channel, at its own sample.
    jam->fire = true; block(); block();
    std::printf ("connected: notes %d channel %d position %d\n", synth->notes, synth->channel, synth->position);

    // Connection off: nothing arrives.
    reg.find ("edge:jam>synth/enabled")->set (0.0f);
    synth->notes = 0; jam->fire = true; block();
    std::printf ("edge off: notes %d\n", synth->notes);
    reg.find ("edge:jam>synth/enabled")->set (1.0f);

    // Source switched off (it does not run, so it makes nothing): nothing arrives, even from earlier blocks.
    for (int i = 0; i < 40; ++i) block();   // let any fade finish
    jam->activeParam()->set (0.0f);
    for (int i = 0; i < 40; ++i) block();
    synth->notes = 0; jam->fire = true; block(); block();
    std::printf ("source off: notes %d\n", synth->notes);
    return 0;
}
