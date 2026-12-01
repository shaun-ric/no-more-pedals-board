#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "AudioEngine.h"
#include "Core/EventLog.h"
#include "Core/PitchDetector.h"
#include "Core/Rig.h"
#include "LevelMeter.h"
#include "MidiRouter.h"
#include "SceneManager.h"
#include "NodesPanel.h"
#include "PlayView.h"
#include "GraphView.h"
#include "AssetBrowser.h"
#include "SetlistManager.h"
#include "StatusStrip.h"
#include "SetlistPanel.h"
#include "PluginWindow.h"
#include "StageView.h"
#include "OutputStrips.h"
#include "SetupCards.h"
#include "Core/AutoStart.h"

class MainComponent : public juce::Component,
                      private juce::Timer,
                      private juce::ChangeListener
{
public:
    MainComponent();
    ~MainComponent() override;

    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (theme::bg); }

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void rebuildGraphViews();
    void rebuildPanel();
    void loadSettings();
    void saveSettings();
    void updatePlaySetlist();
    void updateStage();
    void pressSlot (int slot);   // footswitch button 1, 2, 3...: recalls what the current song assigns to it
    void stepSong (int delta);   // Previous / Next (Stage, footswitch): the song change, shown as loading until it arrives
    // A part or song change that has not arrived yet (README section 57).
    stage::Pending partPending, songPending;
    int pendingSlot = -1;                 // the button pressed (from 0)
    juce::String pendingSlotName;         // for the event log
    juce::String playingKey() const;      // "scene/preset" playing now
    void checkPending();
    void applyFootswitchLayout (const stage::FootswitchLayout& layout);
    void updateStatusStrip (const juce::StringArray& freshMidi);
    std::map<std::string, juce::Point<float>> savedPositions() const;
    GraphEditor makeEditor();
    void appendLogLine (const juce::String& line);
    void refreshSceneLists();
    void updateTabVisibility();
    // The tab on screen, as one of the Tab values below, whichever tabs are shown (the Play tab can be hidden).
    int currentTab() const
    {
        const int i = tabs.getCurrentTabIndex();
        return i >= 0 && i < (int) shownTabs.size() ? shownTabs[(size_t) i] : (int) tabStage;
    }
    void showTab (int tab, bool notify = true);
    void rebuildTabs();   // after "Show the Play tab" changes (README section 60)

    // ---- Audio device recovery (README section 33) ------------------------------------------------------
    // The "intended" device is the one chosen on the Setup tab (or saved in device.xml). If it closes, stops
    // delivering audio, or is replaced by another device, the app reconnects to it every 2 seconds.
    void captureIntendedDevice();
    void readIntendedDevice (const juce::XmlElement& saved);
    void saveDeviceState();
    void checkAudioDevice();
    juce::String intendedDeviceName() const;
    juce::String describeDevice() const;
    juce::String intendedType;
    juce::AudioDeviceManager::AudioDeviceSetup intendedSetup;
    bool haveIntendedDevice = false;
    bool deviceLost = false;
    juce::uint32 lastRetryMs = 0, blocksStillSinceMs = 0;
    uint64_t lastBlockCount = 0;
    juce::String lastRetryError;

    // ---- MIDI controllers that go away (README section 47) -----------------------------------------------
    // Inputs that were enabled (in device.xml at startup, or switched on during the session). One that is gone
    // raises a warning; when it comes back it is closed and opened again, because JUCE keeps a dead handle open
    // for it and then does not reopen it. Message thread only.
    struct WantedMidi { juce::String name, identifier; bool lost = false; };
    std::vector<WantedMidi> wantedMidi;
    juce::MidiDeviceListConnection midiListConnection;
    std::atomic<bool> midiListChanged { false };
    int midiCheckTicks = 0;
    void checkMidiInputs (bool reopenPresent);

    // ---- Tuner (README section 36) ----------------------------------------------------------------------
    struct TickTimer : juce::Timer
    {
        std::function<void()> onTick;
        void timerCallback() override { if (onTick) onTick(); }
    };
    void setTuner (bool on);
    void tunerTick();
    void reportSetlistProblems();
    TickTimer tunerTimer;
    std::vector<float> tunerWindow;   // the most recent input, oldest first
    int tunerFilled = 0;
    pitch::Smoother tunerSmoother;
    void stopAllNotes();   // every instrument releases its notes (the All notes off footswitch)

    // Setup tab: the fallback for part changes (README section 35).
    juce::ToggleButton presetMuteToggle { "Mute the outputs during part changes\nThe old behaviour: turn on if a part change clicks." };

    // Every current warning: the rig's own, plus switched-on amps that have no capture loaded.
    juce::String currentWarnings();

    // ---- Invalid audio (README section 43) ----------------------------------------------------------------
    // The graph silences a node's block that held NaN/inf and resets the node; this reports it, and reloads a
    // NAM capture that keeps faulting (NAM cannot be reset on the audio thread).
    struct FaultWatch
    {
        const Node* node = nullptr;   // a node with the same ID in a new scene is a different node
        juce::uint32 seen = 0, unlogged = 0;
        int busyTicks = 0;
        juce::uint32 lastFaultMs = 0, lastLogMs = 0, lastReloadMs = 0;
        bool shown = false;
    };
    std::map<std::string, FaultWatch> faultWatch;
    void checkFaults();

    // ---- Event log: only changes are written (README section 33) ---------------------------------------
    void logChanges();
    juce::String loggedScene, loggedPreset, loggedStatus, loggedDevice;
    int loggedEntry = -2, loggedXruns = 0;
    uint64_t loggedOverruns = 0, loggedLate = 0;
    // The health light (README section 49): the counts at the last tick, and when the last dropout was seen.
    uint64_t healthOverruns = 0, healthLate = 0;
    int healthXruns = 0;
    juce::uint32 lastDropoutMs = 0;   // 0 = none since start

    // ---- Startup on the last setlist entry --------------------------------------------------------------
    struct StartupEntry { juce::String scene, preset; int index = -1; bool resumedPart = false; };
    StartupEntry readStartupEntry() const;
    bool previousSessionCrashed = false;   // the last session's log has no "RigBench closed" (README section 44)
    int savedEntry = -1;              // the setlist entry last playing, remembered in settings.json
    juce::String savedEntrySetlist;   // which setlist that entry belongs to
    // The part (scene preset) playing in that entry, used only after a crash (README section 46). Saved at most
    // every 2 s, so a burst of part changes writes settings.json once.
    juce::String savedEntryPreset;
    int savedEntryPresetFor = -1;     // the entry it was playing in
    bool resumeDirty = false;
    juce::uint32 lastResumeSaveMs = 0;

    Library library { juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RigBench") };
    EventLog events { library.rootFolder().getChildFile ("logs") };
    Rig rig;
    AudioEngine engine { rig };
    MidiRouter midiRouter { rig };
    SceneManager sceneManager { library, rig, midiRouter };
    SetlistManager setlists { library, sceneManager };
    SetlistPanel setlistPanel { library, sceneManager, setlists, midiRouter, rig };
    juce::AudioDeviceManager deviceManager;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;

    // Tabs: 0 Play, 1 Stage, 2 Edit, 3 Setlist, 4 Setup, 5 Diagnostics
    enum Tab { tabPlay = 0, tabStage, tabEdit, tabSetlist, tabSetup, tabDiagnostics };
    std::vector<int> shownTabs;        // the Tab of each button in the tab bar, in order
    bool showPlayTab = false;          // settings.json "showPlayTab"; off by default (README section 60)
    theme::Card displayCard { "Display and start-up" };
    // Windows: start at login and restart after a crash (README section 61). settings.json "autoStart", off by default.
    bool autoStart = false;
    juce::ToggleButton autoStartToggle { "Start RigBench when Windows starts, and restart it after a crash" };
    void applyAutoStart (bool fromSwitch);
    juce::ToggleButton showPlayToggle { "Show the Play tab   (hidden when off; nothing is deleted)" };
    StageView stageView;

    // ---- Master output volume (README section 39): per interface output, outside scenes, in settings.json.
    OutputStrips stageStrips { engine, OutputStrips::Style::stage };
    OutputStrips setupStrips { engine, OutputStrips::Style::setup };
    std::vector<float> masterDb = std::vector<float> ((size_t) AudioEngine::maxOutputs, 0.0f);
    std::vector<float> loggedMasterDb = masterDb;
    juce::StringArray lastOutputNames;
    bool masterDirty = false;
    void setMasterDb (int channel, float db);
    void refreshOutputChannels();
    // The footswitch layout (README section 55): rows, columns, the larger row and the labels, in settings.json.
    stage::FootswitchLayout footswitch = stage::FootswitchLayout::fromSettings (juce::var());
    int slotCount = 8;   // footswitch.count()

    // ---- The Setup tab's cards (docs/mockups/setup.png) ----------------------------------------------------
    theme::Card audioCard { "Audio device", "The interface, its channels, and the MIDI inputs to listen to. Saved on every change." };
    theme::Card volumeCard { "Master output volume", "Kept for every scene; the same faders as the Stage strips. Linear in dB." };
    theme::Card timesCard { "Switching times", "How part changes and on/off switches fade. Global, not per scene." };
    theme::Card monitorCard { "MIDI monitor", "Press a switch to see what it sends." };
    FootswitchLayoutCard footswitchCard { midiRouter };
    RigSwitchesCard rigSwitchesCard { midiRouter };
    GuitarTagsCard guitarTagsCard;
    // Guitar tags (README section 56): badges on Stage and the Setlist, and the guitar-change warning. settings.json.
    stage::GuitarTags guitarTags = stage::GuitarTags::defaults();
    juce::Viewport selectorViewport;
    // Global switching times (Setup tab), saved in settings.json.
    juce::Label captureFadeLabel, connectionFadeLabel;
    juce::Slider captureFadeSlider, connectionFadeSlider;

    // What the Play tab's top row is showing: a setlist's entries, or just the scenes.
    bool playUsesSetlist = false;
    int lastPlayRevision = -1;
    juce::String lastPlaySetlist;
    int lastPlayEntries = -1;
    juce::StringArray playNames, playIds;

    juce::TabbedButtonBar tabs { juce::TabbedButtonBar::TabsAtTop };
    PlayView playView;
    std::unique_ptr<LevelMeter> playMeter;

    // The Edit tab: the graph picture, a toolbar, and the settings of whatever is selected.
    GraphView graphView;
    juce::TextButton addNodeButton { "Add node..." }, connectButton { "Connect..." };
    juce::TextButton resetLayoutButton { "Reset layout" };
    juce::Label editHint;

    StatusStrip statusStrip;
    juce::String lastMidiLine;
    juce::Time lastMidiTime;

    juce::Viewport viewport;
    std::unique_ptr<NodesPanel> nodesPanel;
    std::map<std::string, std::unique_ptr<PluginWindow>> pluginWindows;   // a VST3 node's own window, by node ID
    void openPluginWindow (const std::string& nodeId);
    void prunePluginWindows();
    std::unique_ptr<LevelMeter> meter;

    juce::TextButton resetButton { "Reset stats" };
    juce::ToggleButton loopback { "Loopback latency test (replaces the rig signal)" };
    juce::Label loopInLabel, loopOutLabel;
    juce::ComboBox loopInBox, loopOutBox;

    // Scene bar
    juce::Label sceneLabel, scenePresetLabel;
    juce::ComboBox sceneBox, scenePresetBox;
    juce::TextButton newSceneButton { "New scene..." }, saveScenePresetButton { "Save preset..." };
    juce::TextButton deleteSceneButton { "Delete scene" }, deleteScenePresetButton { "Delete preset" };
    juce::TextButton scenePresetLearn { "MIDI" }, scenePresetClear { "x" };
    juce::Label recallLabel;
    juce::TextButton recallLearn { "MIDI" }, recallClear { "x" };   // recall the preset chosen above
    juce::StringArray sceneIds, scenePresetIds;
    int lastLibraryRevision = -1;
    int lastGraphRevision = -1;
    juce::String lastDefaultsScene;
    juce::String lastShownScene, lastShownPreset;

    juce::TextEditor statsBox;
    juce::TextEditor midiBox;
    juce::StringArray midiLines;
    juce::String midiNotice;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::String buildError;

    juce::Time statsStart;
    juce::File logFile;
    int tickCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
