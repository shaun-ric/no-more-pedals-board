#include "VstNode.h"

namespace
{
    constexpr int maxExposedParams = 64;

    // Moves a plugin's own parameter changes (its window, its automation) into the node's setting.
    struct Bridge : juce::AudioProcessorParameter::Listener
    {
        Param* param = nullptr;
        std::atomic<float>* last = nullptr;

        void parameterValueChanged (int, float newValue) override
        {
            last->store (newValue);
            param->set (newValue);
        }

        void parameterGestureChanged (int, bool) override {}
    };
}

struct VstNode::Loaded
{
    std::shared_ptr<juce::AudioPluginInstance> plugin;

    std::vector<Param*> params;                                 // the node's settings
    std::vector<juce::AudioProcessorParameter*> pluginParams;   // the matching plugin parameters
    std::unique_ptr<std::atomic<float>[]> last;                 // what the plugin was last told, or told us
    std::vector<std::unique_ptr<Bridge>> bridges;

    int numIn = 0, numOut = 0;
    juce::AudioBuffer<float> work;
    juce::MidiBuffer midi;
    HeldNotes held;        // instruments: what this plugin is sounding (audio thread)
    int lastListen = 0;    // instruments: the MIDI channel it listened to last block (0 = none yet)

    juce::String name;
    juce::String path;

    ~Loaded()
    {
        for (size_t i = 0; i < bridges.size(); ++i)
            pluginParams[i]->removeListener (bridges[i].get());
    }
};

VstNode::VstNode (const std::string& id, const juce::String& name, ParamRegistry& reg, bool startActive,
                  bool isInstrument)
    : Node (id, name, isInstrument ? "vsti" : "vst3", reg, startActive), instrument (isInstrument)
{
    pendingMidi.ensureSize (4096);

    // An effect lets the signal by when it is off. An instrument has nothing to pass, so it is just silent.
    passthrough = addToggle ("passthrough", "Pass audio through when off", ! isInstrument);

    if (instrument)
    {
        level = addNumber ("level", "Level", -48.0f, 12.0f, 0.0f, 0.1f, " dB");

        // Which MIDI channel's notes this instrument plays (README section 42). 0 is the rig's channel (Setup
        // tab), as before; 1-16 picks one, so two instruments can be played from different channels. Saved
        // with the scene, like an interface channel, not in presets.
        midiChannel = addNumber ("midichannel", "Listens to MIDI channel", 0.0f, 16.0f, 0.0f, 1.0f);
        midiChannel->structural = true;
        midiChannel->zeroText = "The rig's channel";
    }
}

VstNode::~VstNode() = default;

juce::String VstNode::filePath() const
{
    const juce::ScopedLock sl (infoLock);
    return pluginPath;
}

juce::String VstNode::fileName() const
{
    const juce::ScopedLock sl (infoLock);
    return pluginName;
}

std::shared_ptr<juce::AudioPluginInstance> VstNode::instance() const
{
    const juce::SpinLock::ScopedLockType lock (const_cast<juce::SpinLock&> (swapLock));
    return current != nullptr ? current->plugin : nullptr;
}

juce::String VstNode::stateBase64()
{
    const auto plugin = instance();
    if (plugin == nullptr)
        return {};

    juce::MemoryBlock block;
    plugin->getStateInformation (block);
    const juce::String text = block.toBase64Encoding();

    const juce::ScopedLock sl (infoLock);
    lastState = text;   // recalling the preset just saved changes nothing, so it need not be applied again
    return text;
}

bool VstNode::stateDiffers (const juce::String& state) const
{
    const juce::ScopedLock sl (infoLock);
    return state.isNotEmpty() && state != lastState;
}

bool VstNode::applyState (const juce::String& state, juce::String& error)
{
    const auto plugin = instance();
    if (plugin == nullptr)
    {
        error = "no plugin is loaded to give the saved state to";
        return false;
    }

    auto block = std::make_shared<juce::MemoryBlock>();
    if (! block->fromBase64Encoding (state))
    {
        error = "the saved plugin state could not be read";
        return false;
    }

    auto apply = [plugin, block] { plugin->setStateInformation (block->getData(), (int) block->getSize()); };

    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        apply();
    }
    else
    {
        auto done = std::make_shared<juce::WaitableEvent>();
        juce::MessageManager::callAsync ([apply, done] { apply(); done->signal(); });

        bool finished = false;
        for (int i = 0; i < 100 && ! finished; ++i)   // up to 10 s, but gives up if the control thread is told to stop
        {
            finished = done->wait (100);

            if (auto* t = juce::Thread::getCurrentThread())
                if (t->threadShouldExit())
                    break;
        }

        if (! finished)
        {
            error = "the plugin took too long to take its saved state";
            return false;
        }
    }

    const juce::ScopedLock sl (infoLock);
    lastState = state;
    return true;
}

void VstNode::prepare (double sampleRate, int maxBlockSize)
{
    sampleRate_ = sampleRate;
    maxBlock_ = maxBlockSize;

    const juce::SpinLock::ScopedLockType lock (swapLock);
    if (current == nullptr)
        return;

    current->plugin->setPlayConfigDetails (current->numIn, current->numOut, sampleRate, maxBlockSize);
    current->plugin->prepareToPlay (sampleRate, maxBlockSize);
    current->work.setSize (juce::jmax (1, current->numIn, current->numOut), juce::jmax (1, maxBlockSize));
    current->work.clear();
    current->midi.ensureSize (8192);   // room for a block's notes, so the audio thread never grows it
    latency = current->plugin->getLatencySamples();
}

std::shared_ptr<VstNode::Loaded> VstNode::prepareLoad (const juce::File& file, juce::String& error)
{
    const double sr = sampleRate_.load();
    const int block = maxBlock_.load();

    // Plugins expect to be created on the message thread, so the work is handed over and waited for.
    struct Result
    {
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::String error, name;
        bool isInstrument = false;
        juce::WaitableEvent done;
    };

    auto result = std::make_shared<Result>();
    const juce::String path = file.getFullPathName();

    juce::MessageManager::callAsync ([result, path, sr, block]
    {
        juce::VST3PluginFormat format;
        juce::OwnedArray<juce::PluginDescription> descriptions;
        format.findAllTypesForFile (descriptions, path);

        if (descriptions.isEmpty())
        {
            result->error = "no VST3 plugin found in that file";
        }
        else
        {
            result->name = descriptions[0]->name;
            result->isInstrument = descriptions[0]->isInstrument;
            result->plugin = format.createInstanceFromDescription (*descriptions[0], sr, block, result->error);
        }

        result->done.signal();
    });

    bool finished = false;
    for (int i = 0; i < 300 && ! finished; ++i)   // up to 30 s, but gives up if the control thread is told to stop
    {
        finished = result->done.wait (100);

        if (auto* t = juce::Thread::getCurrentThread())
            if (t->threadShouldExit())
                break;
    }

    if (! finished)
    {
        error = "the plugin took too long to load";
        return nullptr;
    }

    if (result->plugin == nullptr)
    {
        error = result->error.isNotEmpty() ? result->error : juce::String ("the plugin could not be created");
        return nullptr;
    }

    if (result->isInstrument != instrument)
    {
        error = result->isInstrument ? "that plugin is an instrument. Add it as a \"VST3 instrument\" node"
                                     : "that plugin is an effect. Add it as a \"VST3 effect plugin\" node";
        return nullptr;
    }

    auto fresh = std::make_shared<Loaded>();
    fresh->plugin = std::shared_ptr<juce::AudioPluginInstance> (std::move (result->plugin));
    fresh->name = result->name;
    fresh->path = path;

    auto& plugin = *fresh->plugin;

    // Stereo in and out if the plugin allows it (most reverbs and delays are stereo), else its own layout.
    {
        auto layout = plugin.getBusesLayout();

        if (plugin.getBusCount (true) > 0)
            layout.getChannelSet (true, 0) = juce::AudioChannelSet::stereo();
        if (plugin.getBusCount (false) > 0)
            layout.getChannelSet (false, 0) = juce::AudioChannelSet::stereo();

        if (plugin.checkBusesLayoutSupported (layout))
            plugin.setBusesLayout (layout);
    }

    fresh->numIn = plugin.getTotalNumInputChannels();
    fresh->numOut = plugin.getTotalNumOutputChannels();
    plugin.setPlayConfigDetails (fresh->numIn, fresh->numOut, sr, block);
    plugin.prepareToPlay (sr, block);
    fresh->work.setSize (juce::jmax (1, fresh->numIn, fresh->numOut), juce::jmax (1, block));
    fresh->work.clear();
    fresh->midi.ensureSize (8192);

    // Settings: hide the ones from a previous plugin in this node, then register this plugin's.
    for (auto* p : params().all())
        if (p->nodeId == id() && p != activeParam() && p != passthrough)
            p->hidden = true;

    const auto& list = plugin.getParameters();
    int exposed = 0;

    for (int i = 0; i < list.size() && exposed < maxExposedParams; ++i)
    {
        auto* pp = list[i];
        if (! pp->isAutomatable())
            continue;

        juce::String label = pp->getName (40);
        if (label.isEmpty())
            label = "Parameter " + juce::String (i + 1);

        auto* setting = params().add (id(), "p" + std::to_string (i), label, ParamKind::Number,
                                      0.0f, 1.0f, pp->getDefaultValue(), 0.001f, {}, false);
        fresh->params.push_back (setting);
        fresh->pluginParams.push_back (pp);
        ++exposed;
    }

    fresh->last.reset (new std::atomic<float>[fresh->params.size() > 0 ? fresh->params.size() : 1]);
    for (size_t i = 0; i < fresh->params.size(); ++i)
    {
        const float v = fresh->pluginParams[i]->getValue();
        fresh->last[i].store (v);
        fresh->params[i]->set (v);

        auto bridge = std::make_unique<Bridge>();
        bridge->param = fresh->params[i];
        bridge->last = &fresh->last[i];
        fresh->pluginParams[i]->addListener (bridge.get());
        fresh->bridges.push_back (std::move (bridge));
    }

    return fresh;
}

void VstNode::swapIn (std::shared_ptr<Loaded> fresh, const juce::File& file)
{
    std::shared_ptr<Loaded> old;

    {
        const juce::ScopedLock sl (infoLock);
        pluginName = fresh->name;
        pluginPath = file.getFullPathName();
        lastState = {};
    }

    latency = fresh->plugin->getLatencySamples();
    needsReset = false;

    {
        const juce::SpinLock::ScopedLockType lock (swapLock);
        old = std::move (current);
        current = std::move (fresh);
    }

    // Plugins are taken down on the message thread too.
    if (old != nullptr)
        juce::MessageManager::callAsync ([old]() mutable { old.reset(); });
}

// Instruments: this block's MIDI for the plugin. Notes from the MIDI inputs on the chosen channel, moved to
// channel 1, then MIDI from connected plugins as it comes (README section 50). Each event given to the plugin
// is tracked in `held` (null while it is only being kept for the next block).
void VstNode::addIncomingMidi (juce::MidiBuffer& target, int listen, HeldNotes* held, int numSamples)
{
    const bool keeping = held == nullptr;
    auto add = [&] (const juce::uint8* bytes, int size, int position)
    {
        if (keeping && pendingMidi.getNumEvents() >= 300)
            return;   // a stall long enough to fill this is not survivable anyway; never allocate
        target.addEvent (bytes, size, keeping ? 0 : position);
        if (held != nullptr)
            held->track (bytes, size);
    };

    if (midiIn != nullptr)
    {
        for (const auto meta : *midiIn)
        {
            if (meta.numBytes < 1 || meta.numBytes > 3 || (meta.data[0] & 0xf0) == 0xf0)
                continue;
            if ((meta.data[0] & 0x0f) + 1 != listen)
                continue;

            juce::uint8 bytes[3] = { (juce::uint8) (meta.data[0] & 0xf0), 0, 0 };
            for (int i = 1; i < meta.numBytes; ++i)
                bytes[i] = meta.data[i];
            add (bytes, meta.numBytes, 0);
        }
    }

    if (connectedMidi != nullptr)
        for (const auto meta : *connectedMidi)
            if (meta.samplePosition < numSamples && meta.numBytes >= 1 && meta.numBytes <= 3)
                add (meta.data, meta.numBytes, meta.samplePosition);
}

void VstNode::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    juce::ScopedNoDenormals noDenormals;

    // The channel the instrument takes notes from: its own setting, or the rig's channel.
    const int chosen = midiChannel != nullptr ? juce::roundToInt (midiChannel->get()) : 0;
    const int listen = chosen >= 1 && chosen <= 16 ? chosen : midiRigChannel;

    const juce::SpinLock::ScopedTryLockType lock (swapLock);
    if (! lock.isLocked() || current == nullptr || current->work.getNumSamples() < numSamples)
    {
        // Nothing loaded, or not this block: the signal passes through. An instrument keeps this block's MIDI
        // for the next one, because a lost note-off is a note that never stops (README section 51). With no
        // plugin loaded there is nothing to keep it for (`current` is only read while the lock is held).
        if (instrument)
        {
            if (lock.isLocked() && current == nullptr)
                pendingMidi.clear();
            else
                addIncomingMidi (pendingMidi, listen, nullptr, numSamples);
        }
        return;
    }

    auto& L = *current;
    bool release = false, everyChannel = false;

    if (needsReset.exchange (false))
    {
        L.plugin->reset();
        release = true;   // note-offs that came while the node was off never reached the plugin
        if (level != nullptr)
            lastGain = juce::Decibels::decibelsToGain (level->get(), -48.0f);
    }

    if (allNotesOff.exchange (false))
        release = everyChannel = true;

    // Switched off: release the held notes now, so their release tails fade out with the node instead of
    // ringing on inside the plugin until it is switched on again.
    if (instrument && ! activeParam()->on() && L.held.any())
        release = true;

    if (instrument && listen != L.lastListen)
    {
        release = release || L.lastListen != 0;   // the old channel's note-offs will no longer get through
        L.lastListen = listen;
    }

    // Settings to the plugin, only when they changed.
    for (size_t i = 0; i < L.params.size(); ++i)
    {
        const float v = L.params[i]->get();
        if (v != L.last[i].load())
        {
            L.last[i].store (v);
            L.pluginParams[i]->setValue (v);
        }
    }

    const int channels = L.work.getNumChannels();
    for (int c = 0; c < channels; ++c)
    {
        if (c < L.numIn)
            L.work.copyFrom (c, 0, buffer, 0, 0, numSamples);
        else
            L.work.clear (c, 0, numSamples);
    }

    juce::AudioBuffer<float> view (L.work.getArrayOfWritePointers(), channels, numSamples);
    L.midi.clear();
    if (instrument)
    {
        // First stop anything that may have lost its note-off, then what a skipped block kept, then this
        // block's notes. The MIDI controllers' notes are on the chosen channel only; MIDI from a connected
        // plugin (Jam Origin MIDI Guitar, say) comes as it is, with its own channels and timing.
        if (release)
            L.held.releaseInto (L.midi, everyChannel);

        for (const auto meta : pendingMidi)
        {
            L.midi.addEvent (meta.data, meta.numBytes, 0);
            L.held.track (meta.data, meta.numBytes);
        }
        pendingMidi.clear();

        addIncomingMidi (L.midi, listen, &L.held, numSamples);
    }

    L.plugin->processBlock (view, L.midi);

    // An effect plugin that makes MIDI (a guitar-to-MIDI converter) leaves it in the buffer: pass it on to the
    // instruments this node feeds. Instruments' leftovers are not passed on.
    if (! instrument && L.plugin->producesMidi() && ! L.midi.isEmpty())
        producedMidi = &L.midi;

    if (L.numOut <= 0)
        return;

    // The plugin's outputs, averaged to the node's one channel.
    float* out = buffer.getWritePointer (0);
    juce::FloatVectorOperations::copy (out, view.getReadPointer (0), numSamples);
    for (int c = 1; c < L.numOut; ++c)
        juce::FloatVectorOperations::add (out, view.getReadPointer (c), numSamples);
    if (L.numOut > 1)
        juce::FloatVectorOperations::multiply (out, 1.0f / (float) L.numOut, numSamples);

    if (level != nullptr)
    {
        const float gain = juce::Decibels::decibelsToGain (level->get(), -48.0f);
        buffer.applyGainRamp (0, 0, numSamples, lastGain, gain);
        lastGain = gain;
    }

    latency.store (L.plugin->getLatencySamples(), std::memory_order_relaxed);
}
