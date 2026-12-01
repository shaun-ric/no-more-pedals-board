#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <string>
#include <utility>

#include "Param.h"

// Every processing block in the rig (input, amp, IR, effect, output, and later
// plugins and utilities) implements this one interface.
//
// A node processes its buffer in place. The graph sums the incoming edges into the
// buffer before calling run(), and downstream nodes read the buffer afterwards.
// Every node has an "active" parameter. An inactive node passes audio through
// unchanged, except inputs and outputs, which go silent.
class Node
{
public:
    Node (std::string nodeId, juce::String displayName, std::string typeName,
          ParamRegistry& reg, bool startActive, int numChannels = 1)
        : id_ (std::move (nodeId)), name_ (std::move (displayName)), type_ (std::move (typeName)),
          registry (reg), channels_ (numChannels)
    {
        active_ = registry.add (id_, "active", "Active", ParamKind::Toggle, 0.0f, 1.0f,
                                startActive ? 1.0f : 0.0f, 1.0f);
    }

    virtual ~Node() = default;

    const std::string& id() const noexcept { return id_; }
    juce::String displayName() const
    {
        const juce::SpinLock::ScopedLockType lock (nameLock);
        return name_;
    }

    // The label and colour can be changed while the rig runs (never read by the audio thread).
    void setDisplayName (const juce::String& newName)
    {
        const juce::SpinLock::ScopedLockType lock (nameLock);
        name_ = newName;
    }

    juce::uint32 colour() const noexcept { return colourArgb.load(); }           // 0 = the node type's colour
    void setColour (juce::uint32 argb) noexcept { colourArgb.store (argb); }
    const std::string& type() const noexcept { return type_; }
    int numChannels() const noexcept { return channels_; }
    Param* activeParam() const noexcept { return active_; }

    virtual void prepare (double /*sampleRate*/, int /*maxBlockSize*/) {}
    // A text setting some nodes have (the MIDI output node's device). Saved with the scene's graph.
    virtual bool hasText() const { return false; }
    virtual juce::String textLabel() const { return {}; }
    virtual juce::String textValue() const { return {}; }
    virtual juce::StringArray textOptions() const { return {}; }
    virtual void setTextValue (const juce::String&) {}

    // Called (not on the audio thread) after a preset's settings were applied to this node, for nodes
    // that do something at that moment (the MIDI output node sends its messages). Returns what went wrong,
    // or an empty string.
    virtual juce::String presetApplied() { return {}; }

    // How long run() takes, measured by the graph on the audio thread (two clock reads per block, no locks).
    void addTiming (juce::int64 ticks) noexcept
    {
        timeSum.fetch_add (ticks, std::memory_order_relaxed);
        timeCount.fetch_add (1, std::memory_order_relaxed);
        if (ticks > timeMax.load (std::memory_order_relaxed))
            timeMax.store (ticks, std::memory_order_relaxed);
    }

    struct Timing { double meanSeconds = 0.0, maxSeconds = 0.0; };

    Timing timing() const noexcept
    {
        Timing t;
        const auto count = timeCount.load (std::memory_order_relaxed);
        if (count > 0)
            t.meanSeconds = juce::Time::highResolutionTicksToSeconds (timeSum.load (std::memory_order_relaxed)) / (double) count;
        t.maxSeconds = juce::Time::highResolutionTicksToSeconds (timeMax.load (std::memory_order_relaxed));
        return t;
    }

    void resetTiming() noexcept { timeSum = 0; timeCount = 0; timeMax = 0; }

    // Invalid audio (README section 43). The graph calls reportFault() on the audio thread when this node's
    // output held a NaN, an infinity or an absurdly loud sample; the graph has already cleared that block. The
    // node then resets itself at the start of its next block (onFault()). The count is read by the UI.
    void reportFault() noexcept
    {
        faultCount_.fetch_add (1, std::memory_order_relaxed);
        resetPending.store (true, std::memory_order_relaxed);
    }
    juce::uint32 faultCount() const noexcept { return faultCount_.load (std::memory_order_relaxed); }

    // Nodes that take notes (VST3 instruments). The graph hands them the block's MIDI before run().
    virtual bool acceptsMidi() const { return false; }
    // `rigChannel` is the rig's MIDI channel (1-16), for nodes that listen to it by default.
    void setMidiIn (const juce::MidiBuffer* m, int rigChannel = 1) noexcept { midiIn = m; midiRigChannel = rigChannel; }

    // MIDI that reaches this node through its connections: what the nodes feeding it made this block (a
    // guitar-to-MIDI plugin such as Jam Origin MIDI Guitar feeding an instrument). Set by the graph before
    // run(), audio thread. Played as it comes, on its own channels (README section 50).
    void setConnectedMidi (const juce::MidiBuffer* m) noexcept { connectedMidi = m; }

    // MIDI this node made in this block's run(), for the nodes it feeds, or nullptr. Audio thread.
    const juce::MidiBuffer* midiOut() const noexcept { return producedMidi; }

    virtual int latencySamples() const { return 0; }          // the graph delays parallel paths to match (read when the graph is committed)
    virtual bool isInput() const { return false; }
    virtual bool isOutput() const { return false; }
    virtual int deviceInputChannel() const { return -1; }     // for input nodes: the interface channel, from 0
    virtual int deviceOutputChannel() const { return -1; }    // for output nodes: the interface channel, from 0

    // A file property, such as a NAM capture or a cab IR. Empty and false for nodes without one.
    virtual bool hasFile() const { return false; }
    virtual juce::String filePath() const { return {}; }
    virtual juce::String fileName() const { return {}; }

    // Called by the graph (control thread, before the node is used): sizes the crossfade used when
    // the node is switched on or off, so a bypass change never clicks.
    void prepareFade (double sampleRate, int maxBlockSize)
    {
        fadeSampleRate = sampleRate;
        fadeLen = juce::jmax (0, (int) (0.010 * sampleRate));   // 10 ms unless fadeMsParam says otherwise
        dry.setSize (channels_, juce::jmax (1, maxBlockSize));
        dry.clear();
    }

    // Lets a node take its on/off fade time, in milliseconds, from a global setting (0 = switch at once).
    void setFadeParam (Param* p) noexcept { fadeMsParam = p; }

    // For nodes that calibrate against the interface level of the input feeding them. The graph calls
    // this on every commit with the nearest upstream input's interface-level parameter (or null).
    virtual void setUpstreamInterface (Param*) {}

    // Audio thread.
    void run (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        producedMidi = nullptr;   // only what process() makes in this block is passed on
        const bool isActive = active_->on();

        if (resetPending.exchange (false, std::memory_order_relaxed))
            onFault();

        if (! initialised)
        {
            initialised = true;
            wasActive = isActive;
            if (isActive)
                onActivate();
        }
        else if (isActive != wasActive)
        {
            if (isActive)
                onActivate();

            wasActive = isActive;

            if (fadeMsParam != nullptr)
                fadeLen = juce::jmax (0, (int) (0.001 * (double) fadeMsParam->get() * fadeSampleRate));

            if (fadeLen > 0 && dry.getNumSamples() >= numSamples)
            {
                // Switched again while still fading: carry on from the same level in the other direction,
                // instead of jumping to the start of a new fade.
                fadePos = fading ? juce::jlimit (0, fadeLen, fadeLen - fadePos) : 0;
                fading = true;
            }
        }

        if (! fading)
        {
            if (isActive)
                process (buffer, numSamples);
            else
                processInactive (buffer, numSamples);
            return;
        }

        if (dry.getNumSamples() < numSamples)
        {
            fading = false;
            return;
        }

        // Crossfade between the processed signal and what the node does while inactive. Both are
        // computed for the ten milliseconds it takes, so tails fade out instead of being cut.
        for (int c = 0; c < buffer.getNumChannels() && c < dry.getNumChannels(); ++c)
            dry.copyFrom (c, 0, buffer, c, 0, numSamples);

        processInactive (dry, numSamples);
        process (buffer, numSamples);

        auto wetGain = [this] (int pos)
        {
            const float t = juce::jlimit (0.0f, 1.0f, (float) pos / (float) fadeLen);
            return wasActive ? t : 1.0f - t;
        };

        const float g0 = wetGain (fadePos), g1 = wetGain (fadePos + numSamples);

        for (int c = 0; c < buffer.getNumChannels() && c < dry.getNumChannels(); ++c)
        {
            buffer.applyGainRamp (c, 0, numSamples, g0, g1);
            buffer.addFromWithRamp (c, 0, dry.getReadPointer (c), numSamples, 1.0f - g0, 1.0f - g1);
        }

        fadePos += numSamples;
        if (fadePos >= fadeLen)
            fading = false;
    }

protected:
    virtual void process (juce::AudioBuffer<float>& buffer, int numSamples) = 0;
    virtual void processInactive (juce::AudioBuffer<float>&, int) {}   // default: pass through
    virtual void onActivate() {}                                       // reset tails and state
    // After invalid output (audio thread, start of the next block). By default the node resets as when it is
    // switched on. A node that cannot reset on the audio thread overrides this and asks for help elsewhere.
    virtual void onFault() { onActivate(); }

    ParamRegistry& params() noexcept { return registry; }
    const juce::MidiBuffer* midiIn = nullptr;   // audio thread: this block's notes, if acceptsMidi()
    int midiRigChannel = 1;                     // audio thread: the rig's MIDI channel this block
    const juce::MidiBuffer* connectedMidi = nullptr;   // audio thread: MIDI from the nodes feeding this one
    const juce::MidiBuffer* producedMidi = nullptr;    // audio thread: set by process() when it made MIDI

    Param* addNumber (const char* shortName, const juce::String& display, float min, float max,
                      float def, float step, const juce::String& unit = {}, bool persist = false)
    {
        return registry.add (id_, shortName, display, ParamKind::Number, min, max, def, step, unit, persist);
    }

    Param* addToggle (const char* shortName, const juce::String& display, bool def, bool persist = false)
    {
        return registry.add (id_, shortName, display, ParamKind::Toggle, 0.0f, 1.0f, def ? 1.0f : 0.0f, 1.0f, {}, persist);
    }

private:
    std::string id_;
    mutable juce::SpinLock nameLock;
    std::atomic<juce::uint32> colourArgb { 0 };
    juce::String name_;
    std::string type_;
    ParamRegistry& registry;
    int channels_;
    Param* active_ = nullptr;
    bool wasActive = false;
    bool initialised = false;
    bool fading = false;
    int fadePos = 0;
    int fadeLen = 0;
    double fadeSampleRate = 44100.0;
    Param* fadeMsParam = nullptr;
    juce::AudioBuffer<float> dry;
    std::atomic<juce::int64> timeSum { 0 }, timeMax { 0 };
    std::atomic<juce::int64> timeCount { 0 };
    std::atomic<juce::uint32> faultCount_ { 0 };
    std::atomic<bool> resetPending { false };
};
