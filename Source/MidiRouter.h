#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Core/EventLog.h"
#include "Core/PressFilter.h"
#include "Core/Rig.h"

// Turns incoming MIDI into rig commands.
//
// Each scene has its own MIDI bindings, saved in the scene file. Since README section 59 these are only the
// bindings the owner learns (marked "learned": true). Versions before that also gave every node and setting an
// automatic address (CC 20-59 node on/off and toggle, 60-99 numeric settings and preset selectors, 100-119 other
// on/off settings); entries saved then are kept and still work, because an automatic one cannot be told from one
// learned on the rig's channel. The readable map marks them with *.
//
// Everything shares ONE MIDI channel (the "channel" setting in midi-map.json, default 1), so other devices
// can keep their own channels. A preset selector takes the CC value as the preset's slot number.
//
// A Program Change on that channel selects the scene that has that program number. Messages that arrive
// while a scene is being selected wait, and are applied afterwards in order, so they never land on the old scene.
class MidiRouter : public juce::MidiInputCallback
{
public:
    explicit MidiRouter (Rig& rigToControl) : rig (rigToControl) { rebuildTable(); }

    // Reads the shared channel from midi-map.json (writing the file if needed). `notice` is set when there is
    // something to tell the user, and the result is false only on a real error.
    bool loadOrCreate (const juce::File& mapFile, juce::String& notice);

    // Writes the readable copy of the current scene's bindings (no address is given out automatically any more,
    // README section 59). Call it whenever the graph changes (message thread).
    void ensureDefaults (const juce::File& printableFile);

    // The scene's own MIDI bindings and program number (message thread). The file is created if it does
    // not exist, and rewritten whenever a binding is learned or cleared.
    void loadScene (const juce::File& sceneFile);
    void setScenePc (int pc);

    // Which Program Change selects which scene, and what to do when one arrives (called on the message thread).
    void setScenePrograms (std::vector<std::pair<int, juce::String>> programs);
    std::function<void (const juce::String&)> onSelectScene;

    // Setlist navigation: "setlist:next" and "setlist:prev" can be learned like any other target. They
    // are global (kept in midi-map.json, not in a scene), because they have to work whatever scene is
    // playing. Called on the message thread with +1 or -1.
    std::function<void (int)> onSetlistStep;

    // Footswitch buttons: "slot:1", "slot:2"... are learned like the setlist ones, are global, and report the
    // button number (from 1) on the message thread. What a button does depends on the song playing.
    std::function<void (int)> onSlot;
    // The tuner switch: "tuner" is learned like the setlist ones, is global, and is reported on the message thread.
    std::function<void()> onTuner;

    // The all-notes-off switch ("allnotesoff", global, learned on the Setup tab). Called on the MIDI thread:
    // it must only set flags (README section 51).
    std::function<void()> onAllNotesOff;

    static bool isSlotTarget (const std::string& id);
    static bool isGlobalTarget (const std::string& id);   // setlist:..., slot:... and tuner

    // MIDI learn (message thread). The next controller or note message binds to the target, which is a
    // setting's ID, "preset:<node id>" or "scenepreset". A toggle binding flips an on/off setting on any
    // value of 64 or more; otherwise the value is applied directly.
    void startLearn (const std::string& target, bool asToggle);
    void cancelLearn();
    std::string learningParam() const;
    void clearSceneBinding (const std::string& target);
    juce::String sceneBindingText (const std::string& target) const;   // empty if the scene has none

    // MIDI thread.
    void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message) override;

    // GUI thread: the monitor lines since the last call, oldest first.
    juce::StringArray takeLog();

    // Where footswitch presses and ignored bounces are recorded (set once at startup; may be null).
    void setEventLog (EventLog* log) noexcept { events.store (log); }

private:
    enum class Mode { Set, Toggle };

    struct Binding
    {
        std::string param;   // a setting's ID, "preset:<node id>", or "scenepreset"
        Mode mode = Mode::Set;
        bool isNote = false;
        int channel = 1;
        int number = 0;
        bool learned = false;   // learned by the owner; false for entries saved before README section 59
        juce::String text;
    };

    // What the MIDI thread reads. It is replaced as a whole, never edited in place.
    struct Table
    {
        std::vector<Binding> bindings;
        std::unordered_map<int, std::vector<size_t>> lookup;   // address -> indices into bindings
    };

    static int keyFor (bool isNote, int channel, int number) noexcept
    {
        return ((isNote ? 1 : 0) << 16) | (channel << 8) | number;
    }

    bool isKnownTarget (const std::string& target) const;
    juce::String describe (const Binding& b) const;
    void rebuildTable();
    void saveScene();
    void processMessage (const juce::MidiMessage& message);
    void finishLearn (bool isNote, int channel, int number);
    bool hasBinding (bool isNote, int channel, int number) const;
    void dispatch (bool isNote, int channel, int number, int value, const juce::String& monitorText);
    void runSceneSwitch (const juce::String& sceneId);
    void finishSceneSwitch();
    void addLog (const juce::String& line);

    // Footswitch debounce: true (and the press is reported as ignored) if this binding was pressed within
    // the last 150 ms. Used for presses only: setlist next/previous, footswitch buttons, scene preset
    // recalls and toggles. Settings set by value (an expression pedal) are never filtered.
    bool isRepeatPress (const Binding& b, const juce::String& monitorText);
    void logEvent (const juce::String& line);

    Rig& rig;
    PressFilter presses;
    std::atomic<EventLog*> events { nullptr };

    std::vector<Binding> sceneBindings;    // message thread only
    std::vector<Binding> globalBindings;   // message thread only: setlist next and previous
    juce::File mapFile;
    void saveGlobal();
    juce::File sceneFile;
    juce::String sceneName { "Default scene" };
    int scenePcValue = -1;

    std::atomic<int> globalChannel { 1 };

    juce::SpinLock tableLock;
    std::shared_ptr<const Table> table;

    mutable juce::CriticalSection learnLock;
    std::string learnTarget;
    bool learnAsToggle = true;
    std::atomic<bool> learning { false };

    juce::CriticalSection programLock;
    std::vector<std::pair<int, juce::String>> scenePrograms;
    std::atomic<bool> sceneSwitchPending { false };
    std::atomic<bool> switchScheduled { false };
    juce::CriticalSection deferLock;
    std::deque<juce::MidiMessage> deferred;

    juce::CriticalSection logLock;
    juce::StringArray log;

    JUCE_DECLARE_WEAK_REFERENCEABLE (MidiRouter)
};
