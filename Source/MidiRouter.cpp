#include "MidiRouter.h"

#include <algorithm>
#include <set>
#include <utility>

namespace
{
    constexpr int mapVersion = 3;
}

bool MidiRouter::isSlotTarget (const std::string& id)
{
    return id.rfind ("slot:", 0) == 0 && id.size() > 5;
}

bool MidiRouter::isGlobalTarget (const std::string& id)
{
    return id.rfind ("setlist:", 0) == 0 || isSlotTarget (id) || id == "tuner" || id == "allnotesoff";
}

bool MidiRouter::isKnownTarget (const std::string& target) const
{
    if (target == "scenepreset" || target.rfind ("scenepreset:", 0) == 0 || target == "setlist:next" || target == "setlist:prev"
        || target == "tuner" || target == "allnotesoff")
        return true;

    if (isSlotTarget (target))
        return true;

    if (target.rfind ("preset:", 0) == 0)
        return rig.graph().findNode (target.substr (7)) != nullptr;

    return rig.params().find (target) != nullptr;
}

juce::String MidiRouter::describe (const Binding& b) const
{
    if (b.param == "scenepreset")
        return "Scene preset  (CC value = preset slot number)";

    if (b.param == "tuner")
        return "Tuner on/off, outputs muted while on  (any value above 0)";

    if (b.param == "allnotesoff")
        return "All notes off: stops every instrument's notes  (any value above 0)";

    if (b.param == "setlist:next")
        return "Setlist: next entry  (any value above 0)";

    if (b.param == "setlist:prev")
        return "Setlist: previous entry  (any value above 0)";

    if (isSlotTarget (b.param))
        return "Footswitch button " + juce::String (b.param.substr (5)) + ": recalls this song's scene preset  (any value above 0)";

    if (b.param.rfind ("scenepreset:", 0) == 0)
        return "Recall scene preset \"" + juce::String (b.param.substr (12)) + "\"  (any value above 0)";

    if (b.param.rfind ("preset:", 0) == 0)
    {
        const auto n = rig.graph().findNode (b.param.substr (7));
        return (n != nullptr ? n->displayName() : juce::String (b.param.substr (7))) + ": preset  (CC value = preset slot number)";
    }

    const Param* p = rig.params().find (b.param);
    if (p == nullptr)
        return juce::String (b.param);

    const auto node = rig.graph().findNode (p->nodeId);
    const juce::String owner = node != nullptr ? node->displayName()
                                               : (p->nodeId == "rig" ? juce::String ("Rig") : juce::String());

    const bool isActive = node != nullptr && node->activeParam() == p;
    juce::String line = owner.isNotEmpty() ? owner + ": " + (isActive ? juce::String ("on/off") : p->name)
                                           : p->name;

    if (b.mode == Mode::Toggle)
        line += "  (toggles on any value of 64 or more)";
    else if (p->kind == ParamKind::Toggle)
        line += "  (64 or more = on, below 64 = off)";
    else
        line += "  (0 to 127 = " + juce::String (p->min, 1) + " to " + juce::String (p->max, 1) + p->unit + ")";

    return line;
}

bool MidiRouter::loadOrCreate (const juce::File& mapFile, juce::String& notice)
{
    int channel = 1;

    if (mapFile.existsAsFile())
    {
        bool usedBackup = false;
        const juce::var root = Library::readJsonWithBackup (mapFile, usedBackup);

        if (! root.isObject())
        {
            notice = "midi-map.json is not valid JSON. Fix it or delete it, and a new one is written.";
            return false;
        }

        if (usedBackup)
            notice = "midi-map.json was damaged: it was restored from the last good copy (midi-map.json.bak).";

        channel = juce::jlimit (1, 16, (int) root.getProperty ("channel", juce::var (1)));

        globalBindings.clear();
        if (const auto* entries = root.getProperty ("global", juce::var()).getArray())
            for (const auto& e : *entries)
            {
                Binding b;
                b.param = e.getProperty ("param", juce::var()).toString().toStdString();
                b.isNote = e.getProperty ("type", juce::var ("cc")).toString() == "note";
                b.channel = (int) e.getProperty ("channel", juce::var (1));
                b.number = (int) e.getProperty ("number", juce::var (0));
                b.mode = Mode::Set;
                b.learned = true;   // global bindings are only ever learned
                b.text = describe (b);

                if (isGlobalTarget (b.param))
                    globalBindings.push_back (b);
            }
    }

    globalChannel = channel;
    rig.notes().rigChannel.store (channel);
    this->mapFile = mapFile;

    saveGlobal();
    rebuildTable();
    return true;
}

void MidiRouter::saveGlobal()
{
    if (mapFile == juce::File())
        return;

    // Every scene has its own bindings, so this file holds the one channel they all use, and the few
    // bindings that belong to no scene (setlist next and previous).
    juce::Array<juce::var> entries;
    for (const auto& b : globalBindings)
    {
        auto* e = new juce::DynamicObject();
        e->setProperty ("param", juce::String (b.param));
        e->setProperty ("type", b.isNote ? "note" : "cc");
        e->setProperty ("channel", b.channel);
        e->setProperty ("number", b.number);
        entries.add (juce::var (e));
    }

    auto* o = new juce::DynamicObject();
    o->setProperty ("version", mapVersion);
    o->setProperty ("channel", globalChannel.load());
    o->setProperty ("note", "Every scene has its own MIDI bindings. This file sets the channel they all use, and holds the bindings that belong to no scene: setlist next and previous, and the footswitch buttons (slots).");
    o->setProperty ("global", entries);
    Library::safeWrite (mapFile, juce::JSON::toString (juce::var (o)), true);
}

// Since README section 59 no address is given out automatically: only learned bindings are added (owner's answer,
// 2026-12-01). This keeps the descriptions current and writes the readable copy. Entries saved by earlier versions
// are kept and still work: an automatic one cannot be told from one learned on the rig's channel, so none is
// dropped without the owner's say; the readable copy marks them.
void MidiRouter::ensureDefaults (const juce::File& printableFile)
{
    const int channel = globalChannel.load();
    auto& list = sceneBindings;

    for (auto& b : list)
        if (b.text.isEmpty())
            b.text = describe (b);


    // A readable copy to print and program the controller from.
    std::vector<Binding> sorted = list;
    std::sort (sorted.begin(), sorted.end(), [] (const Binding& a, const Binding& b)
    {
        if (a.channel != b.channel) return a.channel < b.channel;
        return a.number < b.number;
    });

    juce::String text;
    text << "RigBench MIDI map for the scene \"" << sceneName << "\"\n"
         << "Everything uses MIDI channel " << channel << ". Change \"channel\" in midi-map.json to move it all.\n"
         << "Only learned bindings are added: nothing is given an address automatically any more.\n"
         << "Entries marked * were saved by an earlier version: each is either an automatic address or one you learned\n"
         << "before learned bindings were marked. They still work. Clear one on the Edit tab, or delete it from the scene file.\n\n";

    for (const auto& b : sorted)
        text << (b.channel != channel ? "Ch " + juce::String (b.channel) + "  " : juce::String())
             << (b.isNote ? "Note " : "CC   ") << juce::String (b.number).paddedLeft (' ', 3) << (b.learned ? "    " : "  * ")
             << b.text << "\n";

    printableFile.getParentDirectory().createDirectory();
    Library::safeWrite (printableFile, text);
}

void MidiRouter::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (m.isActiveSense() || m.isMidiClock())
        return;

    // While a scene is being selected, later messages wait so they land on the new scene.
    if (sceneSwitchPending.load())
    {
        const juce::ScopedLock sl (deferLock);
        deferred.push_back (m);
        return;
    }

    processMessage (m);
}

void MidiRouter::processMessage (const juce::MidiMessage& m)
{
    if (learning.load())
    {
        // While learning, the first controller or note message is taken as the binding, and nothing else acts.
        if (m.isController() || m.isNoteOn())
        {
            const bool isNote = m.isNoteOn();
            const int channel = m.getChannel();
            const int number = isNote ? m.getNoteNumber() : m.getControllerNumber();

            learning = false;

            juce::WeakReference<MidiRouter> self (this);
            juce::MessageManager::callAsync ([self, isNote, channel, number]
            {
                if (self != nullptr)
                    self->finishLearn (isNote, channel, number);
            });
        }
        return;
    }

    // Notes and the few controllers an instrument uses go to the VST3 instruments, on any channel (each
    // instrument node listens to one: the rig's channel unless set otherwise), unless the address is bound
    // to a setting (a binding always wins). Notes are shown in the monitor like everything else.
    if (NoteBus::wanted (m))
    {
        const bool isNote = m.isNoteOnOrOff();
        const bool isCc = m.isController();
        const int number = isNote ? m.getNoteNumber() : isCc ? m.getControllerNumber() : 0;
        const bool bound = (isNote || isCc) && hasBinding (isNote, m.getChannel(), number);

        if (! bound)
        {
            rig.notes().push (m);

            if (isNote)
                addLog ("Ch " + juce::String (m.getChannel()) + (m.isNoteOn() ? " Note on " : " Note off ")
                        + juce::String (m.getNoteNumber()) + "  ->  instruments");
            return;
        }
    }

    if (m.isController())
    {
        dispatch (false, m.getChannel(), m.getControllerNumber(), m.getControllerValue(),
                  "Ch " + juce::String (m.getChannel()) + " CC " + juce::String (m.getControllerNumber())
                      + " = " + juce::String (m.getControllerValue()));
    }
    else if (m.isNoteOn())
    {
        dispatch (true, m.getChannel(), m.getNoteNumber(), m.getVelocity(),
                  "Ch " + juce::String (m.getChannel()) + " Note on " + juce::String (m.getNoteNumber())
                      + " velocity " + juce::String (m.getVelocity()));
    }
    else if (m.isNoteOff())
    {
        dispatch (true, m.getChannel(), m.getNoteNumber(), 0,
                  "Ch " + juce::String (m.getChannel()) + " Note off " + juce::String (m.getNoteNumber()));
    }
    else if (m.isProgramChange())
    {
        const int pc = m.getProgramChangeNumber();
        const int channel = m.getChannel();
        const juce::String where = "Ch " + juce::String (channel) + " PC " + juce::String (pc);

        juce::String sceneId;
        if (channel == globalChannel.load())
        {
            const juce::ScopedLock sl (programLock);
            for (const auto& entry : scenePrograms)
                if (entry.first == pc)
                    sceneId = entry.second;
        }

        if (sceneId.isNotEmpty())
        {
            addLog (where + "  ->  scene \"" + sceneId + "\"");

            sceneSwitchPending = true;
            switchScheduled = true;

            juce::WeakReference<MidiRouter> self (this);
            juce::MessageManager::callAsync ([self, sceneId]
            {
                if (self != nullptr)
                    self->runSceneSwitch (sceneId);
            });
        }
        else if (channel != globalChannel.load())
        {
            addLog (where + "  (the app listens on channel " + juce::String (globalChannel.load()) + ")");
        }
        else
        {
            addLog (where + "  (no scene has this program number)");
        }
    }
}

void MidiRouter::runSceneSwitch (const juce::String& sceneId)
{
    switchScheduled = false;

    if (onSelectScene)
        onSelectScene (sceneId);

    finishSceneSwitch();
}

void MidiRouter::finishSceneSwitch()
{
    for (;;)
    {
        std::deque<juce::MidiMessage> batch;
        {
            const juce::ScopedLock sl (deferLock);
            if (deferred.empty())
            {
                sceneSwitchPending = false;
                return;
            }
            batch.swap (deferred);
        }

        while (! batch.empty())
        {
            const juce::MidiMessage m = batch.front();
            batch.pop_front();
            processMessage (m);

            if (switchScheduled.load())
            {
                // A Program Change in this burst started another scene switch. Hold the rest until it is done.
                const juce::ScopedLock sl (deferLock);
                for (auto it = batch.rbegin(); it != batch.rend(); ++it)
                    deferred.push_front (*it);
                return;
            }
        }
    }
}

void MidiRouter::setScenePrograms (std::vector<std::pair<int, juce::String>> programs)
{
    const juce::ScopedLock sl (programLock);
    scenePrograms = std::move (programs);
}

bool MidiRouter::hasBinding (bool isNote, int channel, int number) const
{
    std::shared_ptr<const Table> t;
    {
        const juce::SpinLock::ScopedLockType lock (tableLock);
        t = table;
    }

    return t != nullptr && t->lookup.find (keyFor (isNote, channel, number)) != t->lookup.end();
}

void MidiRouter::dispatch (bool isNote, int channel, int number, int value, const juce::String& monitorText)
{
    std::shared_ptr<const Table> t;
    {
        const juce::SpinLock::ScopedLockType lock (tableLock);
        t = table;
    }

    if (t == nullptr)
        return;

    const auto it = t->lookup.find (keyFor (isNote, channel, number));

    if (it == t->lookup.end())
    {
        addLog (monitorText + "  (no binding)");
        return;
    }

    bool acted = false;

    for (const size_t index : it->second)
    {
        const Binding& b = t->bindings[index];

        // The all-notes-off switch (a global binding): every instrument stops its notes at its next block.
        // Asked for straight from the MIDI thread (an atomic flag per node), not via the message thread.
        if (b.param == "allnotesoff")
        {
            if (value <= 0)
                continue;

            if (isRepeatPress (b, monitorText)) { acted = true; continue; }
            logEvent ("Footswitch: " + b.text);
            if (onAllNotesOff)
                onAllNotesOff();
            addLog (monitorText + "  ->  " + b.text);
            acted = true;
            continue;
        }

        // The tuner switch (a global binding). A value of 0 is ignored.
        if (b.param == "tuner")
        {
            if (value <= 0)
                continue;

            if (isRepeatPress (b, monitorText)) { acted = true; continue; }
            logEvent ("Footswitch: " + b.text);

            juce::WeakReference<MidiRouter> self (this);
            juce::MessageManager::callAsync ([self]
            {
                if (self != nullptr && self->onTuner)
                    self->onTuner();
            });

            addLog (monitorText + "  ->  " + b.text);
            acted = true;
            continue;
        }

        // Setlist navigation (global bindings). A value of 0, such as a release, is ignored.
        if (b.param == "setlist:next" || b.param == "setlist:prev")
        {
            if (value <= 0)
                continue;

            if (isRepeatPress (b, monitorText)) { acted = true; continue; }
            logEvent ("Footswitch: " + b.text);

            const int delta = b.param == "setlist:next" ? 1 : -1;
            juce::WeakReference<MidiRouter> self (this);
            juce::MessageManager::callAsync ([self, delta]
            {
                if (self != nullptr && self->onSetlistStep)
                    self->onSetlistStep (delta);
            });

            addLog (monitorText + "  ->  " + b.text);
            acted = true;
            continue;
        }

        // A footswitch button of the current song (global bindings). A value of 0 is ignored.
        if (isSlotTarget (b.param))
        {
            if (value <= 0)
                continue;

            if (isRepeatPress (b, monitorText)) { acted = true; continue; }
            logEvent ("Footswitch: " + b.text);

            const int slot = juce::String (b.param.substr (5)).getIntValue();
            juce::WeakReference<MidiRouter> self (this);
            juce::MessageManager::callAsync ([self, slot]
            {
                if (self != nullptr && self->onSlot)
                    self->onSlot (slot);
            });

            addLog (monitorText + "  ->  " + b.text);
            acted = true;
            continue;
        }

        // Recall one particular scene preset. The value does not matter (a stock FCB1010 sends a fixed
        // value per switch), except that 0 is ignored, as a release or note off would be.
        if (b.param.rfind ("scenepreset:", 0) == 0)
        {
            if (value <= 0)
                continue;

            if (isRepeatPress (b, monitorText)) { acted = true; continue; }
            logEvent ("Footswitch: " + b.text);

            Command pc;
            pc.type = Command::Type::LoadScenePreset;
            pc.text = juce::String (b.param.substr (12));
            rig.submit (std::move (pc));
            addLog (monitorText + "  ->  " + b.text);
            acted = true;
            continue;
        }

        if (b.param == "scenepreset" || b.param.rfind ("preset:", 0) == 0)
        {
            if (b.mode == Mode::Toggle)
                continue;

            Command pc;
            pc.slot = value;   // the CC value is the preset's slot number

            if (b.param == "scenepreset")
            {
                pc.type = Command::Type::LoadScenePreset;
            }
            else
            {
                pc.type = Command::Type::LoadNodePreset;
                pc.target = b.param.substr (7);
            }

            rig.submit (std::move (pc));
            addLog (monitorText + "  ->  " + b.text);
            acted = true;
            continue;
        }

        const Param* p = rig.params().find (b.param);
        if (p == nullptr)
            continue;

        Command c;
        c.target = b.param;

        if (b.mode == Mode::Toggle)
        {
            if (value < 64)
                continue;   // the release of a press

            if (isRepeatPress (b, monitorText)) { acted = true; continue; }   // a bounce would toggle it straight back

            c.type = Command::Type::ToggleParam;
        }
        else
        {
            c.type = Command::Type::SetParam;
            c.value = p->kind == ParamKind::Toggle ? (value >= 64 ? 1.0f : 0.0f)
                                                   : p->min + (p->max - p->min) * ((float) value / 127.0f);
        }

        rig.submit (std::move (c));
        addLog (monitorText + "  ->  " + b.text);
        acted = true;
    }

    if (! acted)
        addLog (monitorText + "  (ignored)");
}

void MidiRouter::rebuildTable()
{
    auto t = std::make_shared<Table>();

    // A footswitch button, setlist step or tuner switch is global, so it wins over a setting in a scene that
    // uses the same message (a scene saved before the switch was learned). One message never does two jobs.
    std::set<int> globalKeys;
    for (const auto& b : globalBindings)
        globalKeys.insert (keyFor (b.isNote, b.channel, b.number));

    juce::StringArray shadowed;
    for (const auto& b : sceneBindings)
    {
        if (globalKeys.count (keyFor (b.isNote, b.channel, b.number)) != 0)
            shadowed.add ("Ch " + juce::String (b.channel) + (b.isNote ? " Note " : " CC ") + juce::String (b.number)
                          + " (" + describe (b) + ")");
        else
            t->bindings.push_back (b);
    }

    t->bindings.insert (t->bindings.end(), globalBindings.begin(), globalBindings.end());

    for (size_t i = 0; i < t->bindings.size(); ++i)
    {
        const auto& b = t->bindings[i];
        t->lookup[keyFor (b.isNote, b.channel, b.number)].push_back (i);
    }

    {
        const juce::SpinLock::ScopedLockType lock (tableLock);
        table = std::move (t);
    }

    if (! shadowed.isEmpty())
        addLog ("Not used in this scene, because a footswitch, setlist or tuner switch sends the same message: "
                + shadowed.joinIntoString ("; "));
}

void MidiRouter::loadScene (const juce::File& file)
{
    sceneFile = file;
    sceneBindings.clear();
    sceneName = "Default scene";
    scenePcValue = -1;

    if (file.existsAsFile())
    {
        const juce::var root = juce::JSON::parse (file);

        if (root.isObject())
        {
            sceneName = root.getProperty ("name", juce::var (sceneName)).toString();
            scenePcValue = (int) root.getProperty ("pc", juce::var (-1));

            const juce::var midi = root.getProperty ("midi", juce::var());
            if (const auto* entries = midi.getProperty ("entries", juce::var()).getArray())
            {
                for (const auto& e : *entries)
                {
                    Binding b;
                    b.param = e.getProperty ("param", juce::var()).toString().toStdString();
                    b.isNote = e.getProperty ("type", juce::var ("cc")).toString() == "note";
                    b.channel = (int) e.getProperty ("channel", juce::var (1));
                    b.number = (int) e.getProperty ("number", juce::var (0));
                    b.mode = e.getProperty ("mode", juce::var ("set")).toString() == "toggle" ? Mode::Toggle : Mode::Set;
                    b.learned = (bool) e.getProperty ("learned", juce::var (false));

                    b.text = e.getProperty ("description", juce::var()).toString();
                    if (b.text.isEmpty())
                        b.text = describe (b);

                    sceneBindings.push_back (b);
                }
            }
        }
    }
    else
    {
        saveScene();
    }

    rebuildTable();
}

void MidiRouter::saveScene()
{
    if (sceneFile == juce::File())
        return;

    juce::Array<juce::var> entries;
    for (const auto& b : sceneBindings)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("param", juce::String (b.param));
        o->setProperty ("type", b.isNote ? "note" : "cc");
        o->setProperty ("channel", b.channel);
        o->setProperty ("number", b.number);
        o->setProperty ("mode", b.mode == Mode::Toggle ? "toggle" : "set");
        o->setProperty ("description", b.text);
        if (b.learned)
            o->setProperty ("learned", true);   // learned by the owner (README section 59); older entries have no mark
        entries.add (juce::var (o));
    }

    auto* midi = new juce::DynamicObject();
    midi->setProperty ("entries", entries);
    const juce::var midiVar (midi);

    // Only the fields this class owns are written, so the scene's other fields (such as the model
    // and IR it uses) are kept.
    const bool saved = Library::updateJsonFile (sceneFile, [this, &midiVar] (juce::DynamicObject& root)
    {
        root.setProperty ("version", 1);
        root.setProperty ("name", sceneName);
        root.setProperty ("pc", scenePcValue);
        root.setProperty ("midi", midiVar);
    });

    // Usually the file was broken by hand while RigBench was running. It is left as it is (nothing in it
    // is lost), and the bindings learned since then are not saved until it is fixed.
    if (! saved)
    {
        const juce::String text = "MIDI bindings not saved: scene file " + sceneFile.getFileName()
                                  + " is not valid JSON (or cannot be written). Fix it and learn the binding again.";
        addLog (text);
        rig.addNotice (text);
    }
}

void MidiRouter::setScenePc (int pc)
{
    scenePcValue = pc;
    saveScene();
}

void MidiRouter::startLearn (const std::string& target, bool asToggle)
{
    if (! isKnownTarget (target))
        return;

    {
        const juce::ScopedLock sl (learnLock);
        learnTarget = target;
        learnAsToggle = asToggle;
    }
    learning = true;

    Binding preview;
    preview.param = target;
    preview.mode = asToggle ? Mode::Toggle : Mode::Set;
    addLog ("Learning: " + describe (preview) + "\nPress a switch or move a pedal now, or click the button again to cancel.");
}

void MidiRouter::cancelLearn()
{
    if (! learning.exchange (false))
        return;

    {
        const juce::ScopedLock sl (learnLock);
        learnTarget.clear();
    }
    addLog ("Learn cancelled.");
}

std::string MidiRouter::learningParam() const
{
    if (! learning.load())
        return {};

    const juce::ScopedLock sl (learnLock);
    return learnTarget;
}

void MidiRouter::finishLearn (bool isNote, int channel, int number)
{
    std::string id;
    bool asToggle = true;
    {
        const juce::ScopedLock sl (learnLock);
        id = learnTarget;
        asToggle = learnAsToggle;
        learnTarget.clear();
    }

    if (id.empty())
        return;

    Binding nb;
    nb.param = id;
    nb.isNote = isNote;
    nb.channel = channel;
    nb.number = number;
    nb.mode = asToggle ? Mode::Toggle : Mode::Set;
    nb.learned = true;
    nb.text = describe (nb);

    if (isGlobalTarget (id))
        nb.mode = Mode::Set;

    // One switch, one job: whatever this message did before (a footswitch button, the tuner, a setting in
    // this scene) it does no longer, and the setting being learned loses its earlier message.
    const auto sameAddress = [&nb] (const Binding& b)
    {
        return b.isNote == nb.isNote && b.channel == nb.channel && b.number == nb.number;
    };

    juce::StringArray replaced;
    const auto removeFrom = [&] (std::vector<Binding>& list, bool sameTargetToo)
    {
        bool changed = false;
        list.erase (std::remove_if (list.begin(), list.end(), [&] (const Binding& b)
        {
            const bool sameTarget = b.param == nb.param && (isGlobalTarget (b.param) || b.mode == nb.mode);
            if (sameAddress (b) && ! sameTarget)
                replaced.addIfNotAlreadyThere (describe (b));
            const bool remove = sameAddress (b) || (sameTargetToo && sameTarget);
            changed = changed || remove;
            return remove;
        }), list.end());
        return changed;
    };

    const bool global = isGlobalTarget (id);
    const bool globalChanged = removeFrom (globalBindings, global);
    const bool sceneChanged = removeFrom (sceneBindings, ! global);

    (global ? globalBindings : sceneBindings).push_back (nb);
    rebuildTable();

    if (global || globalChanged)
        saveGlobal();
    if (! global || sceneChanged)
        saveScene();

    juce::String line = "Learned: Ch " + juce::String (channel) + (isNote ? " Note " : " CC ") + juce::String (number) + "  ->  " + nb.text;
    if (! replaced.isEmpty())
        line << "\nIt no longer does: " << replaced.joinIntoString ("; ")
             << (globalChanged && ! global ? " (in every scene)" : "");
    addLog (line);
}

void MidiRouter::clearSceneBinding (const std::string& paramId)
{
    if (isGlobalTarget (paramId))
    {
        const auto beforeGlobal = globalBindings.size();
        globalBindings.erase (std::remove_if (globalBindings.begin(), globalBindings.end(),
                                              [&paramId] (const Binding& b) { return b.param == paramId; }),
                              globalBindings.end());

        if (globalBindings.size() != beforeGlobal)
        {
            rebuildTable();
            saveGlobal();
            addLog ("Cleared the MIDI binding for " + juce::String (paramId) + ".");
        }
        return;
    }

    const auto before = sceneBindings.size();

    sceneBindings.erase (std::remove_if (sceneBindings.begin(), sceneBindings.end(),
                                         [&paramId] (const Binding& b) { return b.param == paramId; }),
                         sceneBindings.end());

    if (sceneBindings.size() != before)
    {
        rebuildTable();
        saveScene();
        addLog ("Cleared the MIDI binding for " + juce::String (paramId) + ".");
    }
}

juce::String MidiRouter::sceneBindingText (const std::string& paramId) const
{
    for (const auto& b : globalBindings)
        if (b.param == paramId)
            return "Ch" + juce::String (b.channel) + (b.isNote ? " N" : " CC") + juce::String (b.number);

    for (const auto& b : sceneBindings)
        if (b.param == paramId)
            return "Ch" + juce::String (b.channel) + (b.isNote ? " N" : " CC") + juce::String (b.number)
                   + (b.mode == Mode::Toggle ? " tgl" : "");

    return {};
}

bool MidiRouter::isRepeatPress (const Binding& b, const juce::String& monitorText)
{
    const std::string key = b.param + (b.mode == Mode::Toggle ? "#toggle" : "");

    if (presses.accept (key, juce::Time::getMillisecondCounter()))
        return false;

    addLog (monitorText + "  (ignored: repeat within " + juce::String ((int) presses.windowMs()) + " ms)");
    logEvent ("Footswitch bounce ignored: " + b.text);
    return true;
}

void MidiRouter::logEvent (const juce::String& line)
{
    if (auto* log = events.load())
        log->add (line);
}

void MidiRouter::addLog (const juce::String& line)
{
    const juce::ScopedLock sl (logLock);
    log.add (line);

    while (log.size() > 200)
        log.remove (0);
}

juce::StringArray MidiRouter::takeLog()
{
    const juce::ScopedLock sl (logLock);
    juce::StringArray out = log;
    log.clear();
    return out;
}
