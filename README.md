# RigBench: Phase 1 benchmark

A small JUCE app that answers one question: **can the GMKtec mini PC (Intel N97) run a NAM A2 amp model plus a cab IR on two outputs, with safe CPU headroom and low latency, through the M-Audio Duo?**

```
guitar -> gate -> compressor -> overdrive -> amp -> chorus -> delay -> reverb -+-> cab IR -> Output 1 (FOH)
                                             |                                 |
                                             +--(dry amp, off by default)------+-> Output 2 (stage cab)
```

This version (phase 1 of the roadmap) is no longer a fixed chain. It is a small version of the real architecture: a graph of nodes, a parameter registry, and a command queue. The same rig as before is defined in code in `Source/Core/Rig.cpp`, and the window builds its controls from the parameter registry rather than from hand-written GUI code.

> **Status: written but not yet compiled.** The code was written without access to a compiler or to the JUCE and NAM sources, so expect a few build errors on the first attempt. Paste any errors back and they will be fixed. The NAM-specific calls are all isolated in `Source/NamProcessor.cpp`.

## 1. Prerequisites (Windows 11)

- Visual Studio 2022 (or Build Tools) with the "Desktop development with C++" workload
- CMake 3.22 or newer, and Git
- The M-Audio Duo's own ASIO driver installed (from M-Audio's website)
- The Steinberg ASIO SDK, unzipped somewhere (for example `C:\sdk\asiosdk`). Without it the app still builds but only uses WASAPI, so latency numbers will not be representative. Check the SDK's licence terms before ever distributing a build.
- A NAM A2 model (`.nam`) and a cab IR (`.wav`) to test with

## 2. Build

From a Developer PowerShell in this folder:

```powershell
# 1. NAM core, with its submodules (Eigen, nlohmann json). It is a git submodule pinned to a tested
#    commit, so a fresh `git clone --recursive` of this repository already has it; otherwise:
git submodule update --init --recursive

# 2. Configure (JUCE is downloaded automatically) and build
cmake -S . -B build -DASIO_SDK_DIR=C:/sdk/asiosdk
cmake --build build --config Release

# 3. Run
.\build\RigBench_artefacts\Release\RigBench.exe
```

Notes:

- **A2 support:** use the newest NAM core. If loading an A2 model reports an unknown architecture, the core you cloned is too old.
- **CPU flags:** the build uses AVX2, which the Intel N97 supports. If you ever build for another machine, add `-DRIGBENCH_AVX2=OFF`.
- **If `NAM/get_dsp.h` or the fast-tanh call fails to compile**, add `-DRIGBENCH_NAM_FAST_TANH=OFF` and tell me which error you got.
- The JUCE version is pinned in `CMakeLists.txt` (`GIT_TAG`). If that tag is not found, change it to the latest JUCE 8 release tag.

## 3. Before you start: safety

- **Output 2 feeds a power amp and a real cab.** It is **off by default**. Turn the power amp volume down before enabling it, and bring the Output 2 level up slowly.
- Both outputs have a hard clip at about -0.2 dBFS, but that is not a substitute for care.
- For the loopback test, **disconnect Output 2 from the power amp**, and mute or disconnect the FOH feed.

## 4. Test procedure

Set the Windows power plan to **High Performance** and close other applications first.

1. Pick the Duo's ASIO driver, set **48000 Hz**, and note the buffer sizes it offers.
2. Load the NAM model. The app warns if the model's training rate differs from the device rate.
3. Load a cab IR.
4. Plug in the guitar, play, and confirm sound on Output 1. Leave Output 2 off for now.
5. For each buffer size you care about (try 64, 128 and 256 samples), click **Reset stats**, play for two minutes, and note mean CPU, peak CPU and overruns.
6. **Loopback latency:** disconnect Output 2 from the power amp, connect a cable from Output 1 to the selected input (use a line-level input, not the Hi-Z instrument input), tick **Loopback latency test**, wait for ten clicks, and read the round-trip time. Untick it afterwards.
7. **Soak test:** at your preferred buffer size, play (or leave running with the guitar plugged in) for 60 minutes. Output 2 can be enabled for this once you are happy with the levels.
8. A CSV log is written every 10 seconds to `Documents\RigBench\bench-<timestamp>.csv`.

## 5. What the numbers mean

| Reading | Meaning |
| --- | --- |
| Callback CPU, mean | Average time spent per audio block, as a percentage of the buffer's duration. The proposed target is under 60%. |
| Callback CPU, peak | Worst single block. If it approaches 100%, a dropout is near. |
| Overruns | Blocks that took longer than the buffer allows. Should be 0. |
| Driver xruns | Dropouts counted by the driver, if it reports them. |
| Reported latency | What the driver claims, plus IR latency. Not measured. |
| Loopback | The measured round trip, including converters and driver buffers. Use this one. |

## 6. What to send back

- Mean and peak CPU and overruns at each buffer size you tested
- The loopback round-trip time at each buffer size
- The model and IR used (file names, and roughly how large they are)
- Whether the 60-minute soak ran clean
- Any build errors, pasted in full

## 7. How this version is organised

| Folder or file | What it is |
| --- | --- |
| `Source/Core/Param.h` | The parameter registry. Every parameter has a stable ID such as `amp/size`, a range, a default and a value. |
| `Source/Core/Node.h` | The one interface every node implements. Every node has an `active` parameter. |
| `Source/Core/Graph.*` | The graph: nodes, edges (each with its own level and on/off), dependency-ordered processing, and summing of several inputs. |
| `Source/Core/Rig.*` | The control layer. It applies commands on its own thread, makes the live graph match a scene's graph, and does the slow model and IR loads off the audio thread. |
| `Source/Nodes/` | The node types: input, output, NAM amp, IR, and the effects (gate, compressor, overdrive, chorus, delay, reverb), and the factory that makes them by name. |
| `Source/NodesPanel.h` | Builds a control for every visible parameter automatically. |
| `Source/AudioEngine.*` | The audio device callback, timing statistics and the loopback test. |

**Things to try**
- **Output 2 source:** in the Routing section, "Reverb -> Output 2" feeds the stage cab with the effects, and "Amp -> Output 2" feeds it the dry amp. Switch one on and the other off. (If both are on they add together.)
- **Active switches:** the tick box at the top of each node's group turns the node on or off. Effects start off. Output 2 starts off because it feeds a power amp.
- **New compressor:** threshold, ratio, attack, release and makeup gain, between the gate and the overdrive.

**Output safety** (unchanged from the last version)
- Loading a model or an IR fades both outputs out (about 20 ms), swaps, and fades back in.
- Every output node has a limiter (about -1 dB) and a hard clip behind it.

**Effects CPU test.** At the buffer size you plan to play at (64 samples):
1. Click **Reset stats** with all effects off, play for a minute, and note the mean and peak CPU. Compare with your earlier baseline of 26.7% mean and 54.1% peak, to see what the graph itself costs.
2. Turn on one effect at a time, including the new compressor, click **Reset stats**, play for a minute, and note the change.
3. Turn everything on at once and check mean CPU stays under about 60% and overruns stay at 0. Your earlier all-on result was 27.4% mean and 51.6% peak.
4. Load a different model and a different IR while playing, and listen for clicks. With Output 2 enabled, do this with the power amp turned down first.

## 8. Level meter and loudness matching

**Level meters** (above the controls, on the right). Six bars show peak level in dBFS: the guitar input before and after the app's input gain, the amp's output after loudness matching, the cab IR's output, and each output after its limiter. Peaks fall back at about 20 dB per second. "CLIP" shows for two seconds if the interface input reaches full scale, and "LIMIT" shows on an output when its signal reaches the limiter's threshold (about -1 dBFS). Aim for input peaks of about -12 to -6 dBFS when playing hard. Set the Duo's own gain first, and use the app's Input gain for fine adjustment. The amp and output rows show where the level is gained or lost, and whether an output is being limited.

**Loudness matching.** NAM files record their loudness. The amp node now trims its output so each model reaches a target loudness (default -18 dB), which stops the volume jumping when you switch models. It reads the loudness of whichever submodel the Model size slider selects, and limits the trim to 12 dB either way. Turn it off with "Match loudness" in the Amp group, or change "Target loudness". A model with no loudness data gets no trim.

**Model information.** The stats box now shows what the file says about itself: its gear type (amp, or amp with cab) and its tone tag. These are hints from whoever published the model, and the tone tag in particular can be wrong. If the gear type says the model includes a cab, the app suggests switching the Cab IR off.

## 9. Input calibration and the amp's Input level

NAM models are captured at a particular input level, and a signal that is too hot pushes even a clean capture into breakup. The amp node now has:

- **Input level** (-60 to +12 dB): drive into the model, saved with the amp's settings. Use it to set how hard each model is driven.
- **Calibrate input** (on by default): if the model records an `input_level_dbu` (the analog level at which it reached 0 dBFS when captured), the amp trims its input automatically so a guitar signal reaches it at a realistic level. Models without that field get no calibration.
- **Interface level at 0 dBFS** (in the new Rig settings group, default +12 dBu): the analog level at which your audio interface reaches full scale at its current gain setting. Higher interface gain means a lower number. Lowering this number increases the attenuation applied to calibrated models, so it is also the quickest way to quieten a model that is still too hot.

The input gain slider on the guitar input now goes down to -48 dB.

## 10. Cab IR level

JUCE normalises each IR to a fixed energy, which makes a typical cab IR about 10 dB quieter than the signal going in. The Cab IR node now has a **Level** control (-24 to +24 dB, default +10 dB) to make that back up, and a meter row shows its output. If the IR still sounds too quiet or too loud, adjust it by the meters. Switching the IR off passes the amp's signal through unchanged.

## 11. MIDI switching

**Connect the controller.** Plug in the MIDI Captain by USB, start the app, and tick it under **MIDI Inputs** in the device panel on the left. The choice is remembered. The monitor at the bottom right shows every message it receives, and what the message did.

**The map.** Every scene has its own MIDI bindings, saved in its scene file: a default address for every node and setting in the scene's graph (added automatically as nodes are added, and never renumbered), plus anything you learn. A readable copy to print and program the controller from is written to `Documents\RigBench\scenes\<scene>.midi-map.txt`. **Everything uses one MIDI channel**, set by `"channel"` in `Documents\RigBench\midi-map.json` (1 by default), so other devices can keep their own channels. Functions are told apart by CC number:

| CC numbers | What they do |
| --- | --- |
| 20 to 39 | Node n on (64 or more) or off. n counts from 0 in signal order, so the noise gate is CC 20. |
| 40 to 59 | Toggle node n. Any value of 64 or more toggles it, and a release (0) is ignored, so a single press toggles. The noise gate is CC 40. |
| 60 to 99 | Numeric settings. 0 to 127 spans the setting's range. |
| 100 to 109 | Other on/off settings, such as Match loudness and the stage output's routing. |
| 110 to 119 | The same settings as 100 to 109, as toggles. |

If a block fills up, extra settings take the next free number between 20 and 119. CC 0, 32 and 120 and above are never used.

**Programming the FCB1010 (stock firmware).** Set the MIDI channel of CC1, CC2, the two expression pedals and the program changes to the app's channel. For each switch, set CC1 (and CC2 if you want a second action) to the toggle number of the node, for example 42 for the overdrive, with a value of 127. One press then toggles that node. Point an expression pedal at a numeric setting's CC number to move it across its range.

Messages from one switch press are applied in order. Program Changes show in the monitor, but scenes are not built yet, so they do nothing.

**Editing.** Change a number in `midi-map.json` to move an address. Delete an entry to unbind it. Several entries can share one address, so one message can drive several settings. Notes can be bound by setting `"type": "note"`. New settings added in later builds are appended without renumbering anything. If the file is not valid JSON, the app tells you in the monitor, and deleting the file makes it write a fresh one.

## 12. MIDI learn and scene files

**MIDI learn.** Every control has a **MIDI** button on its right. Click it, then press a switch or move a pedal on the controller. The first controller or note message received is bound to that control, the button shows the address (for example `Ch1 CC2 tgl`), and the monitor confirms it. While learning, other messages are ignored. Click the button again to cancel, or the small **x** beside it to clear the binding.

- On/off controls learn as a **toggle** by default: any press with a value of 64 or more flips the setting, and a release is ignored. Hold **Shift** while clicking to bind it as on/off by value instead (64 or more = on, below 64 = off).
- Numeric controls bind so that 0 to 127 spans the control's range, which is what an expression pedal needs.
- Learning is one to one. The new message replaces anything already on its address, and any earlier binding of that control.

**Bindings belong to the scene.** Learned bindings are saved in the scene file, `Documents\RigBench\scenes\default.scene.json`, not in the global map. Each scene has its own bindings, so the same switch can do different things in different scenes.

## 13. Scenes, scene presets and node presets

**Files.** Everything is one JSON file per item, under `Documents\RigBench\`:

| Path | What it is |
| --- | --- |
| `presets\<node type>\<id>.preset.json` | A node preset: the settings of one kind of node (for example a chorus), with a slot number. It does not include whether the node is on. |
| `scenes\<id>.scene.json` | A scene: its name, its Program Change number, its graph (nodes, the capture or IR each uses, and connections) and its MIDI bindings. |
| `scenes\<id>\presets\<id>.preset.json` | A scene preset: for each node, which node preset it uses and whether the node is on, plus the on/off and level of each edge. It holds no parameter values of its own. |

**Using them.**
- **Node presets.** Every node has a Preset row. Choose a saved preset to load its settings, or **Save...** to save the node's current settings under a name. Saving over a name replaces it. The slot number shown is what a MIDI CC value selects.
- **Scene presets.** In the scene bar at the top of the right-hand column, **Save preset...** captures the whole rig. For each node it links to a saved node preset with identical settings, or creates a new one named after the scene preset and the node (for example "Verse - Chorus"). Choosing a scene preset applies it behind a short fade, so nothing thumps. Any node it does not list returns to its defaults and is switched off.
- **Scenes.** **New scene...** asks for a name and a Program Change number, and starts from a copy of the current scene's MIDI bindings. A Program Change on the app's channel selects the scene with that number, loads its bindings, and applies its first scene preset. Each scene has its own scene presets. Until the graph engine exists, every scene uses the same graph.
- **MIDI.** The scene preset selector and each node's preset selector are bindable like any other control (the MIDI button beside them), and the default map gives them addresses too. A CC value picks the preset with that slot number. Messages that arrive while a scene is switching are held and applied afterwards in order, so a press that sends a Program Change and then a CC lands the CC on the new scene.

**The graph belongs to the scene.** A scene file holds its own graph: which nodes it has, what each uses (a NAM capture or a cab IR is a property of its amp or IR node), and how they connect. Selecting a scene changes the live graph to match, adding and removing only what differs, so nodes the two scenes share keep their loaded models and nothing reloads. A scene file from an earlier version has no graph, so it gets the starting rig (the same nodes and connections as before), with the model and IR it used. A new scene starts as a copy of the current one. Paths are stored as they are on disk, so moving a file breaks the link and a "file not found" warning shows in the stats box. A scene preset changes settings, not the model, so two captures that you want to switch between in a song live in the same scene as parallel nodes (see section 15).

**Program numbers.** The first scene is called "Default scene" and has program number 0. Scene files from before this version may have no program number. Edit the file and add `"pc": <number>`, or use New scene.

## 14. Known limits of this version

- All nodes are mono. The graph's buffers can carry more channels, but stereo effects need per-channel state and arrive with the first stereo node.
- There is no delay compensation yet. Connections switch on and off abruptly (a short fade is next), so a switch may click.
- Edge levels are not smoothed, so changing one during play could click. Nothing in the GUI changes them yet.
- Turning an effect off cuts its tail instantly.
- The overdrive is not oversampled, so very high drive can sound slightly harsh.

## 15. Building a scene's graph

The right-hand panel is the editor. Every node is a group of controls with a **Remove** button, and the **Connections** section lists every connection with its on/off switch, a level, and an **x** to disconnect it. At the bottom, **Add node...** asks for a kind and a name, and **Connect...** asks for two nodes.

- **A new node starts switched off,** so adding one changes nothing you hear. Switch it on from its tick box. A new connection starts on.
- **Amps and IRs** have a **Capture** or **IR file** row with a **Load...** button. The file belongs to that node in this scene, so a scene can hold any number of amps and IRs, each with its own file.
- **Inputs and outputs** have an **Interface channel** setting, so the SY-200 is just a second input node on channel 2, and any output can feed any interface output.
- **Parallel paths.** Connect one node to several, and connect several into one. Signals into a node are summed, each with its own level. For example, a clean amp and a distorted amp can sit side by side, both fed by the guitar, both feeding the cab IR. To switch between them, switch one connection off and the other on, or save a scene preset for each: a scene preset stores every node's on/off and every connection's on/off and level.
- **Muting a path.** An inactive node passes its input through, so deactivating an amp node alone would let the dry guitar into the mix. Mute a path by switching off its connection. Leave its node active, so it keeps processing and switching back never drops out. Every active amp costs CPU all the time, so the number of amps a scene can hold depends on your machine.
- **Loops** are refused with a message.
- **Removing a node** removes its connections. Scene presets that mention it keep working and ignore it.
- Adding, removing and connecting happen behind the same short fade as a model load, so they do not click or thump.

## 16. Upgrading from the previous version

On first start the app gives each existing scene the starting rig as its graph (same node and connection names as before, so your saved presets still work), with the model and IR the scene used. Your scene bindings stay. Default MIDI addresses are now written into each scene, in the same blocks as before. The global map file now only holds the channel, so its old entries are dropped.


## 17. Tabs and the playing view

The window is now split into four tabs so the playing screen is not cluttered:

- **Play**: scene buttons along the top and one big tile per processing node (inputs, outputs and IRs are shown too if they are nodes other than input and output). A bright tile is on, a dim tile is bypassed. Touch a tile to toggle it. The output meters sit along the bottom. Nothing else can be changed here.
- **Edit**: the scene and scene preset bar, the full meters, and the node panel (add, remove, connect, files, parameters, MIDI learn). The app opens on this tab for now.
- **Setup**: the audio device selector and the MIDI monitor.
- **Diagnostics**: stats, reset, and the loopback latency test.

Tile colours come from the node type for now (PlayView::colourForType). A per-node colour and label property is the next step.

## 18. Fades, per-input interface level and the two-amp test

**Click-free switching.** Every connection's gain now moves to its target over about 10 ms, whether you switch it on or off or change its level. Switching a node on or off crossfades over 10 ms between the processed signal and its bypass (silence for inputs and outputs), and the processed signal keeps running during the fade so tails die away naturally. A new connection or a newly loaded scene starts at its target level (no fade-in), because scene changes already fade the outputs.

**Interface level per input.** The single rig-wide "Interface level at 0 dBFS" is gone. Each input node now has its own `Interface level at 0 dBFS` setting (default +12 dBu), saved with the scene. An amp calibrates against the nearest input that feeds it (following connections upstream, whether or not they are switched on). Set the guitar input to what your Duo gives at 0 dBFS with its gain knob where you have it, and the SY-200 input to the SY-200's line level. If an amp has no input upstream, calibration is skipped.

**Two-amp stress test (do this on the mini PC).**
1. On the Edit tab, add a second Amp node. Load a large capture on each amp.
2. Connect Input 1 to both amps, and both amps to the IR(s) and outputs as you would for a clean/dirty pair.
3. Switch one amp's connection off, then on, and listen for clicks.
4. Open Diagnostics, press Reset stats, and play for five minutes with both amps feeding the outputs. Then try with the small submodel size on both.
5. Report mean and peak CPU, overruns and driver xruns, at 64 samples.

Both amps always run, whichever one you can hear, so this is the real cost of parallel paths. The earlier single-amp figure was about 27% mean and 54% peak.

## 19. Fixes: silent capture nodes, and stale controls on a re-used node ID

- **A switched-off NAM capture node is silent.** It no longer passes the dry signal through. Before, with a clean and a dirty capture in parallel, the capture that was off still passed the guitar through, so you heard the clean guitar whenever the other capture was on. Every other node type still passes through when off. Inputs and outputs are silent when off, as before. (This is a rule for capture nodes only; an IR node, for example, still bypasses.)
- **Stale controls.** If you removed a node and then added a different type of node whose name gave the same ID (a capture node named "Drive" after removing the Overdrive, which also has the ID `drive`), the new node showed the old node's controls, which did nothing. The parameter registry never deletes parameters, so the old ones were still listed under that ID. They are now hidden when a node with that ID is created, so only the new node's own controls appear. Existing MIDI bindings to those old controls stay in the scene file but do nothing.

## 20. Recalling a particular scene preset from a switch

The existing **Scene preset** MIDI button is a *selector*: one CC address where the CC value is the preset's slot number. That suits a pedal that can send different values on one CC, but a stock FCB1010 switch sends one fixed message, so it could only ever reach one preset.

The Edit tab now has a second row, **Recall preset**. Pick a preset in the box above it, click the MIDI button on that row, then press the switch you want. That switch now recalls that preset, whatever value it sends (a value of 0 is ignored, so a release does nothing). Do the same for each preset ("Drive", "Clean", ...). The binding is saved in the scene file against the preset's name, so each preset keeps its own switch. The x beside it clears the binding for the selected preset. Both kinds can be used together.

Note that selecting a preset in the box also loads it, as before.

## 21. The graph view (Edit tab)

The Edit tab now opens with a picture of the scene's signal path above the settings:

- Nodes are boxes coloured by type, arranged in columns from the inputs (left) to the outputs (right). The layout is automatic and is worked out again whenever the graph changes, so nothing about it is saved. (Saved, draggable positions can come later.)
- Wires are the connections. A bright wire is switched on, and its brightness follows its level. A grey dashed wire is switched off. An arrow shows the direction.
- A dim box is a node that is switched off. The round button on a box switches it on or off.
- **Click a node or a wire** to select it. The panel underneath then shows only that item: for a node, its preset, file, settings and the connections that touch it (with a Remove button and the MIDI buttons); for a wire, its on/off, level and a button to delete it.
- **Drag from the dot on a node's right edge** onto another node to connect them. Loops are refused with a message.
- **Add node...** and **Connect...** are on the toolbar above the picture (Connect... is a list-based fallback to dragging).

Other changes: the level meters moved to the Diagnostics tab (the Play tab still shows the outputs), and node types that are not in the scene are not shown anywhere except in the Add node list.

## 22. Pedal captures (pass through when off) and three EQ nodes

**Pass audio through when off.** Every NAM capture node now has a `Pass audio through when off` setting, off by default. With it off, a switched-off capture is silent (the rule from section 19, right for amps sitting in parallel). With it on, a switched-off capture passes its input through unchanged, which is what you want for a capture of a pedal in a chain. It is an ordinary setting, so it is saved in node presets, shows in the node's settings, and has its own MIDI address. Switching still crossfades over 10 ms. While a capture is switched off its model is not run, so it costs no CPU.

**EQ nodes** (Add node... lists them):
- `EQ: bass, mid, treble`: bass is a low shelf at 100 Hz, mid a broad peak at 700 Hz, treble a high shelf at 3 kHz. Each is plus or minus 15 dB.
- `EQ: 10-band graphic`: octave bands at 31 Hz, 62, 125, 250, 500, 1 kHz, 2, 4, 8 and 16 kHz, each plus or minus 12 dB.
- `EQ: high and low shelf`: a low shelf (40 to 400 Hz) and a high shelf (1 to 12 kHz), each with its own gain of plus or minus 15 dB.

Bands set to 0 dB are skipped and cost nothing. Like the other effects they pass the signal through when off. Changing a setting while playing can give a very faint zipper; smoothing the coefficients is a small later job if you hear it.

## 23. Setlists, dragging connection ends, grouped Add node, and fade times

**Setlists.** A group is just a scene preset, so a setlist is a saved, ordered list of scene and scene preset pairs. The new **Setlist** tab lets you:
- create (New...) and delete setlists, and choose the current one;
- add an entry by picking a scene and one of its presets (or "(first preset)"), or press **Add current** to add the scene and preset you are in now;
- move entries up and down, remove them, and double-click one (or press **Go to entry**) to jump to it;
- bind two switches with the **Next entry** and **Previous entry** MIDI buttons. These two bindings are global, kept in `midi-map.json`, because they have to work whichever scene is playing. They respond to any value above 0, so a release does nothing, and they stop at the ends of the list rather than wrapping round.

On the Play tab, the buttons along the top become the current setlist's entries (scene on the first line, preset on the second), with the playing one highlighted. With no setlist chosen they are the scenes, as before. The current setlist is remembered in `Documents\RigBench\settings.json`. Setlists are files in `Documents\RigBench\setlists\`. If the scene is changed some other way (a Program Change, say), no entry is highlighted, and Next continues from the first entry that uses the new scene.

**Dragging connection ends.** In the graph view, drag from the arrow end of a wire (the dot on a node's left edge) and let go on another node to move the wire there, or in empty space to break it. The line turns red when letting go will break it. A moved wire keeps its level and on/off state. If a node has several incoming wires, the selected one is picked up, else the first. **Shift-drag from a node's right dot** does the same with the source end of a wire (the selected one, or the node's only outgoing one). A plain drag from the right dot still starts a new connection.

**Add node menu** is grouped under headings: Inputs and outputs, Amps and cabs, Dynamics, Drive, EQ, Modulation and time. The amp entry is now called "Amp or pedal (NAM capture)".

**Switching times.** The **Setup** tab has two global settings, in milliseconds (0 switches at once, up to 250): **Capture on/off fade** (a NAM capture node being switched on or off) and **Connection on/off fade** (a connection being switched on or off, or its level changing). Both default to 10 ms and are saved in `settings.json`. They are not part of any scene or preset.

## 24. Library files, saved positions, node labels and colours, the status strip

**No mouse wheel on settings.** The wheel no longer changes any slider or drop-down, including the ones inside the audio device selector. It only scrolls.

**Setlist entry names.** Each setlist entry has a name (a song title, say). A new entry starts with its preset's name, or its scene's. Press **Rename...** on the Setlist tab to change it. The name is the button's label on the Play tab. Entries from before have no name and keep showing the scene and preset.

**Library files.** Scenes now refer to a capture or IR inside the library folder by a path relative to it (`lib:NAM/amp.nam`), so you can move or copy `Documents\RigBench` to another machine and the scenes still find their files. A file outside the library keeps its full path. If a file is not where the scene says, RigBench looks for the same file name anywhere in the library's `NAM` (or `IR`) folder. Scenes you already have are converted the first time they are saved. If a file cannot be found, the node keeps working without it and the status strip shows a warning.

**File browser.** **Load...** on a capture or IR node opens a list of the files in the library's `NAM` or `IR` folder, with a filter box. For captures it shows gear type, the tone tag (which can be wrong), loudness, input level and size. Double-click or press **Use this one**. **Browse elsewhere...** opens an ordinary file chooser for a file outside the library.

**Saved positions.** Drag a box in the graph view by its body to put it where you like. Its place is saved in the scene. Boxes you have not moved stay in the automatic layout. **Reset layout** puts them all back.

**Node name and colour.** Each node's header has **Name...** and **Colour...** buttons (Edit tab, select the node). The label and colour are saved in the scene, so the same node can look different in different scenes. They show in the graph view and on the Play tab. **Colour...** offers ten colours or Default (by kind of node).

**Status strip.** A strip along the bottom of every tab shows the scene (and setlist position), CPU mean and peak, sample rate, buffer size and xruns, and then the latest warning or, for five seconds, the latest MIDI message. It is green when all is well, amber for a warning or CPU over 60%, and red for an overrun, an xrun or no audio device.

## 25. Delay compensation

When one path through the graph is slower than another (a node that reports latency, such as a future VST plugin or a look-ahead processor), the paths no longer line up when they meet, and parallel paths would comb-filter. RigBench now fixes this in the graph:
- Each node can report its latency in samples (`latencySamples()`; none of the current nodes has any, so nothing changes yet).
- When the graph is committed, every path into a node is delayed to match the slowest path into it, and all outputs are aligned to the slowest output, so Output 1 and Output 2 stay in time with each other.
- Delay lines run all the time, even for connections that are switched off, so switching a connection on never changes timing and never has to fill a delay line first.
- Compensation is whole samples, on every channel of the source. Connections that are switched off still count towards the longest path.
- The graph exposes `compensatedLatency()`: the extra time, in samples, that the outputs wait for the slowest path.

Tested with a stand-alone harness: two parallel paths with 100 and 0 samples of latency, plus a second output fed by the fast path only. All three arrive on the same sample (100), and the two paths sum to 2.0.

Not yet built: stereo (N-channel) edges. No node needs them yet, so they wait until one does.

## 26. VST3 plugins

**Add node → Plugins → VST3 effect plugin** adds a node that hosts one VST3 effect. Select it on the Edit tab and press **Load...** to choose a `.vst3` file (the file chooser opens in `C:\Program Files\Common Files\VST3` if it exists; a plugin that is a folder works too). The plugin is the node's file property: it is saved in the scene like a capture or an IR (`lib:` path if it sits inside `Documents\RigBench`, so a plugin copied to a `VST3` folder there travels with the library).

- **Plugin window.** Press **Window** on the node to open the plugin's own editor. Moving a control there moves the matching setting in RigBench, and the other way round.
- **Settings.** The plugin's first 64 automatable parameters appear as settings of the node, from 0 to 1 (the plugin's window shows the real values). They save in node presets and scene presets, and can be bound to MIDI like any other setting.
- **Signal.** The graph is mono at the moment: the signal is fed to both inputs of a stereo plugin and the plugin's outputs are averaged back to one channel.
- **On and off.** A switched-off plugin is not run. Like other effects it passes audio through when off; untick **Pass audio through when off** to make it silent instead (for a send to a reverb, say). It is reset when switched on, so no old tail comes back. The on/off uses the global capture fade time.
- **Latency.** The plugin's reported latency is used by delay compensation (section 25), so parallel paths stay in time. The graph is recommitted after a plugin loads.
- **Loading.** The plugin is created on the message thread (plugins expect that), so the window may pause for the second or so a plugin takes to load. The outputs are faded during the swap.
- **Limits for now.** The plugin runs inside RigBench, so a plugin that crashes takes the app with it (the engine/GUI split on the roadmap addresses that). State that is not a parameter (a sample, a loaded preset file inside the plugin) is not saved. There is no MIDI input yet (instruments are on the roadmap). Plugins are not scanned in a separate process.

Build: the project defines `JUCE_PLUGINHOST_VST3=1` and links `juce_audio_processors`. Needs no extra SDK.

## 27. VST3 instruments (notes in)

**Add node → Plugins → VST3 instrument (notes in)** adds a node that hosts a VST3 instrument (a synth, a sampler). Load it like an effect plugin (**Load...**, then **Window** for its editor). An effect loaded into an instrument node, or an instrument into an effect node, is refused with a message saying which node to use.

- **Notes.** Notes that arrive on the global MIDI channel are played by every instrument node that is switched on. Also passed on: pitch bend, aftertouch, the mod wheel (CC 1), the sustain pedal (CC 64), all sound off (CC 120) and all notes off (CC 123). They reach the plugin as channel 1 whatever the global channel is. The Setup tab's MIDI monitor shows notes with "-> instruments".
- **Bindings win.** A note or one of those CCs that is bound to a setting (including by default addresses or MIDI learn) controls the setting and does not play. Other CCs (such as an FCB1010 expression pedal) never reach instruments.
- **Signal.** An instrument makes sound from nothing, so it normally starts a path: connect it to an amp, effect or output like any other node. It has a **Level** control (dB). The signal is mono for now (the plugin's channels are averaged).
- **On and off.** Switched off, an instrument is silent (**Pass audio through when off** is off by default for it) and is not run. Notes that arrive while it is off are not remembered, and when it is switched on the plugin is reset, so no stuck notes come back.
- **Timing.** Notes are delivered at the start of the next audio block (one buffer, about 1.5 ms at 64 samples).
- Everything else is as for effect plugins (section 26): settings, presets, MIDI learn, latency, the same limits.

## 28. Files in presets, deleting, naming entries

**The model or IR is part of a preset.** Saving a node preset (and so a scene preset) also records the capture, cab IR or plugin the node has loaded. Recalling the preset loads that file, but only if it is not the one already loaded, so moving between presets that share a model never reloads it. When a preset does need a different file, the new model is built while the old sound keeps playing, and only the swap itself is faded. A scene preset loads all its files first, then fades the outputs briefly while the settings change. The file is stored as `lib:NAM/...` when it lives in the library, so presets travel with it. Presets saved before this have no file and leave whatever is loaded alone: load the model you want and save the preset again to add it. When a scene is selected, its own file for a node is skipped if the preset about to be applied supplies one, so a model is never loaded twice.

**Deleting.** **Delete** beside a node's preset box deletes that preset. **Delete preset** and **Delete scene** on the Edit tab's scene bar delete the selected scene preset, and the scene together with its scene presets. Each asks first and says how many scene presets or setlist entries use the item (they are left, and show as missing). Node presets, captures and IRs are never deleted along with a scene. The last remaining scene cannot be deleted. Deleting the playing scene moves to another one first.

**Naming entries.** Adding an entry to a setlist (**Add** or **Add current**) now asks for its name first, with the preset or scene name filled in. Use it for a song title. **Rename...** changes it later.

## 29. Songs and footswitch buttons, and the Stage tab

**The idea.** A setlist entry is a song: one scene, a start scene preset, and what each footswitch *button* does in that song. The pedal only ever sends "button 1, button 2 ...", always the same switches, and the song decides which scene preset each one recalls. You do not need to remember which songs use which page of the pedal.

**Setting up the buttons (Setlist tab, lower part).**
1. **Footswitch buttons** sets how many buttons your pedal has (1 to 20; the MIDI Captain 8, the FCB1010 10). It is saved in `settings.json`.
2. Click **1: MIDI**, press the first switch on the pedal, then the same for each of the others. These are global (kept in `midi-map.json` with Next and Previous) and work in every scene. Learning replaces whatever was on that address.
3. Select a setlist entry in the list above and choose, for each button, the scene preset it recalls (or nothing). Each entry has its own assignments. Buttons recall their scene preset when pressed with a value above 0, so releases are ignored.

**Playing.** Going to an entry (Next and Previous, double-click, or the Setlist tab) selects its scene, recalls its start preset and makes its assignments live. With no song playing, button *n* recalls the current scene's scene preset in slot number *n - 1*, so a scene still works from the pedal on its own. A binding of the same address in a scene (for example "recall this scene preset") is replaced when you learn it as a button, and the other way round.

**Stage tab (new, second tab).** An alternative playing view for A/B testing against Play: the previous, current and next song across the top (touch the sides to step), a large button for each footswitch slot showing the scene preset it recalls in this song (the playing one is highlighted; touch to recall), and a strip of node chips along the bottom (touch to switch a node). Play is unchanged.

Setlist files gain a `slots` list per entry; older setlists load with no assignments.

## 30. MIDI output node

**Add node → MIDI → MIDI output (sends messages).** A node with no audio that sends MIDI out of a port when a scene preset (or the node's own preset) is recalled, so one press can change the amp *and* the SY-200's patch.

- **Port and channel.** Choose the MIDI output on the node (the port is saved in the scene) and set the MIDI channel. A port that is not plugged in stays in the list and is reported when you try to send.
- **Messages.** The list starts empty. **Add message** adds a row: choose **Program Change** (a patch number, 0 to 127) or **Control Change** (a controller number and a value, 0 to 127), and set the numbers. **Delete** removes a row and the rows below move up. Up to 16 messages are sent in the order shown (so a Bank Select CC 0 / CC 32 row can come before a Program Change). Numbers are exactly what goes on the wire, so if your device counts patches from 1, subtract one.
- **Presets.** The list, like the other settings, is saved in the node's presets, so each scene preset can recall its own set of messages (for example "Sk8er Boi verse": Program Change 12). A scene preset sends them when it is applied, after the settings are in place; recalling a node preset on its own sends them too. A node preset with no messages sends nothing.
- **Off.** A switched-off MIDI output node sends nothing, which disables it for a song.
- **Send now** sends the list straight away (even with the node off), and shows what went wrong if the port is missing. Use it to check your device answers.
- **Nothing is sent** at startup or when a scene is merely loaded without a preset being applied, and messages never go through the audio path, so they cannot click.
- It can be on the Play tab like any node, and has no MIDI-learn addresses of its own.

## 31. Automatic checks and the Windows build (GitHub Actions)

Every pull request to `main`, every push to `main`, and a manual run (Actions tab > **Check and build** > **Run workflow**) start two stages:

1. **Validate (Linux)** runs by itself, in a few minutes. It syntax-checks every source file against JUCE 8.0.6 and NAM core, builds and runs the graph harnesses and compares their output with the known-good results (delay compensation, the note path), and generates and validates the Pop-Punk library. The same checks run locally with `tools/ci_check.sh <JUCE modules folder>`.
2. **Build RigBench.exe (Windows)** starts only if validation passed, and **waits for your approval**. GitHub shows "Review deployments" on the run (and emails you); approve it and the build runs, taking roughly 15 to 30 minutes. The ASIO SDK is downloaded from Steinberg during the build and never stored in the repository.

**Getting the exe.** Open the finished run on the Actions tab; `RigBench-exe-<run number>` is under **Artifacts** at the bottom. It downloads as a zip containing `RigBench.exe`, and is kept for 30 days. Because the repository is public, anyone signed in to GitHub can download these builds.

**One-time setup (before the first run):** Settings > Environments > **New environment**, name it exactly `windows-build`, tick **Required reviewers**, add yourself, and **Save protection rules**. Without that, GitHub creates the environment by itself with no approval step and the build runs straight away.

What it does not do: it does not run the app, play audio, or test on the rig. A green build means the code compiles with Visual Studio, nothing more.

## 32. Fixes: presets keep their files, broken scene files are left alone, SY-200 input in the song library

**Presets keep their capture, IR or plugin (as section 28 describes).** Saving a node preset now records the file the node has loaded, and so does every node preset a **Save preset...** creates. When a scene preset is saved, an existing node preset is only reused if its settings *and* its file both match. Before, an amp saved at default settings could be linked to a library preset for a different capture (all generated amp presets share the same settings), and recalling the scene preset then loaded that other capture.
- Scene presets you saved from the app before this fix may still point at the wrong amp preset. If a part loads the wrong capture, load the right one and save the scene preset again.

**A scene file with a typo is never overwritten.** If a scene file is not valid JSON (a missing comma after editing it by hand, say), RigBench no longer replaces it with the starting rig, so its name, program number, MIDI bindings and graph are kept for you to fix. Instead:
- at startup, the scene is left out of the scene list and the status strip says which file is broken;
- selecting it from a setlist or a Program Change does nothing (the current scene keeps playing) and the status strip says why;
- if the file breaks while RigBench is running, newly learned MIDI bindings and graph edits are not saved until it is fixed, and the status strip and MIDI monitor say so.

These messages stay on the status strip until RigBench is restarted, so fix the file and restart.

**SY-200 input in the Pop-Punk library.** The generated scene presets for the five SY-200 parts (Sk8er Boi "Guitar + SY" and "Lead boost", Still into You "Pre-chorus + chorus + SY", I Don't Care "Solo + SY", Just a Girl "Verse + SY") now switch the SY-200 input node on. Before, the input stayed off, and an input that is off is silent, so the SY-200 was never heard. `tools/validate_library.py` now fails on any preset that enables a connection from an input it leaves off.
- To get the fix, regenerate and install the library (this **overwrites** presets and setlist names you edited in the app), or edit those five scene presets by hand: select the SY-200 in node, switch it on, and save the scene preset.

## 33. Stage hardening: device recovery, startup on the Stage tab, footswitch debounce, event log

**The audio device reconnects by itself.** The app keeps to the device chosen on the Setup tab (saved in `device.xml` the moment you change it, not only when the app closes). If that device closes (a USB cable knocked out, say), stops delivering audio for 3 seconds, or the driver opens a different device in its place, the status strip turns red with "Audio device lost: reconnecting to ...", and the app tries to open it again every 2 seconds with the same settings. When it is back, the outputs fade in over 20 ms instead of starting with a thump. Nothing needs pressing.
- While the **Setup** tab is open, reconnection is paused, so it never fights a change you are making there. Choosing a different device on the Setup tab makes that the one to keep. Choosing no device turns reconnection off.
- If the device you chose is not plugged in when the app starts, the app waits for it rather than playing through another one. Pick another device on the Setup tab if you are away from the rig.

**The app starts where you left off.** It remembers the setlist entry that was playing and, at the next start, selects that song's scene and starting scene preset straight away and opens on the **Stage** tab. Without a setlist it opens on Edit, as before. (The entry is stored in `settings.json` as `entry` and `entrySetlist`.)

**Footswitch debounce.** A second press of the same switch within 150 ms is ignored, so a bouncing switch can no longer skip a song, toggle a node on and straight off, or recall a scene preset twice. This applies to Next and Previous, the footswitch buttons, "recall this scene preset" bindings and toggles. Expression pedals and other settings set by value are not affected. Ignored presses show in the MIDI monitor as "(ignored: repeat within 150 ms)".

**Event log.** `Documents\RigBench\logs\rigbench-YYYYMMDD.log` records, with the time to the millisecond: the app starting and closing; the audio device opened, lost, reconnection failures and back; late audio blocks and driver dropouts; warnings appearing and clearing; every song, scene and scene preset change; footswitch presses for Next, Previous, buttons and preset recalls, and ignored bounces. Logs older than 30 days are deleted at startup. After a gig, open the day's file in Notepad to see what happened and when.

What this does not cover yet: an app crash (a crashing VST plugin takes the app with it; the separate engine process on the roadmap is the answer), and the Windows side (section 34).

## 34. Setting up the gig PC (Windows 11 checklist)

These are Windows settings, not part of RigBench, and have not been tried on your PC. Menu names can differ between Windows updates.

- **Power.** Settings > System > Power & battery: Power mode **Best performance**; Screen and sleep: **Never** for both when plugged in.
- **USB power saving off** (it can cut the Duo or the MIDI Captain). Control Panel > Hardware and Sound > Power Options > Change plan settings > Change advanced power settings > USB settings > USB selective suspend setting: **Disabled**.
- **Start RigBench with Windows.** Press Win+R, type `shell:startup`, press Enter, and put a shortcut to `RigBench.exe` in the folder that opens.
- **No interruptions.** Settings > System > Notifications: turn on **Do not disturb**. Settings > Windows Update: **Pause updates** before a gig (and set active hours), so the PC never restarts or installs during a show.
- **Nothing else running.** Close other apps; turn off Wi-Fi and Bluetooth for the show if you do not need them (they can cause audio dropouts on some PCs).
- **Then test it:** run the 60-minute soak test (section 4, step 7) with the setlist loaded, unplug and re-plug the Duo once during it, and read the day's log afterwards.

## 35. Part changes without a gap

**What changed.** Recalling a scene preset used to mute both outputs every time: a 20 ms fade out, the change, and a fade back in, at least 60 ms of silence in the middle of a song. Now the outputs are only muted when the preset has to **load** something (a different capture, cab IR, plugin, or a plugin's saved state). Your song library keeps every capture a song needs loaded in its own node, so its part changes load nothing and are no longer muted:
- the nodes and connections that switch on or off crossfade over their own fade time (10 ms by default, the two settings on the Setup tab), as they always did when switched by hand;
- only the settings that differ between the two parts are written, so anything that stays the same keeps sounding without a break (delay and reverb tails carry over if those nodes stay on);
- EQ settings now glide to their new values over 10 ms, and the delay's mix and feedback move across one audio block, so those changes do not click;
- a node that is being switched off keeps its old settings while it fades out.

Presets are also kept in memory after they are first read, so a footswitch press reads no files. Files edited by hand, or a library copied in while RigBench is running, are picked up the next time a scene is selected (or at restart).

**If a part change clicks.** Tick **Mute the outputs during part changes** on the Setup tab. That brings back the old behaviour for every scene preset change, and is saved in `settings.json` (`presetMute`). Please report which song and which change clicked: nobody has heard this yet. The most likely place is a part change that switches from one amp capture to another, because the capture that comes on has not been running and starts from stale history; the 10 ms fade-in is there to cover that. Raising **Capture on/off fade** on the Setup tab to 20 to 30 ms is the first thing to try.

Also in this change: the Stage tab no longer re-reads the library from disk four times a second (it uses the same memory), and switching a node off and on again quickly continues the fade from where it was instead of jumping.

## 36. Tuner

A tuner with the outputs muted while you tune.
- **Turning it on and off:** the **Tuner** button in the corner of the song box on the Stage tab, or a footswitch. To bind a footswitch, open the Setup tab, click **MIDI** beside **Tuner footswitch**, and press the switch (it is a global binding, like Next and Previous, and is debounced). Touching the tuner display also turns it off.
- **While it is on:** both outputs fade to silence (20 ms), the app shows the Stage tab, and the display covers the footswitch buttons: the note name (E2, A2, D3, G3, B3, E4 for standard tuning), a needle from 50 cents flat to 50 cents sharp, and the distance in cents. Green is within 3 cents, amber within 10.
- **Leaving it:** pressing Next, Previous or any footswitch button turns the tuner off and does what the switch normally does, so a forgotten tuner cannot leave a song silent.
- It listens to the dry signal from the lowest-numbered interface input the scene uses (the guitar on Input 1), before any gain or effects. It reads from about 62 Hz upwards, so drop D and lower tunings down to B work, with A = 440 Hz. The pitch is worked out on the user-interface thread, not the audio thread.

The pitch detection is tested on synthetic guitar-like tones (within 1.5 cents); it has not been tried with a real guitar.

## 37. Fixes: warnings that stay, dry-signal leak, IR swaps, plugin state, MIDI output port

- **Warnings no longer disappear.** Each problem is now kept separately until the thing it is about works again: a capture, IR or plugin that could not be found or loaded (per node), a missing node preset, a missing scene preset, a plugin state that could not be applied, and a MIDI output that could not send. Before, one file loading successfully wiped a "file not found" for another. The status strip shows all current problems.
- **A MIDI output that cannot send is reported.** If a scene preset's patch change (the SY-200, say) cannot go out because no port is chosen or the port is unplugged, the status strip says so; before, it failed without a word. The port is opened again by itself when it comes back.
- **A switched-on amp with no capture is reported** ("no capture loaded, so the signal passes through it unprocessed"). The signal still passes through, as before: silencing it would mute the whole chain if the missing capture were a boost pedal, and a missing capture cannot tell the app whether it was an amp or a pedal.
- **No dry guitar from a node added later.** A connection that a scene preset does not list takes its default, as before, except a connection **out of a node the preset does not know about**: that one is left off if the node it feeds already has a connection switched on. So an amp added in parallel to a scene no longer mixes the dry guitar into older presets, while a pedal put into the chain (where it is the only way through) still passes the signal. Saving the preset again records the connections explicitly, as always.
- **IR changes are quicker.** Loading a cab IR waited for the IR's length to change, which never happens when the new IR is as long as the old one (usual within one pack), so each swap muted the outputs for a third of a second. JUCE crossfades to the new IR by itself when it is ready, so the wait is gone.
- **A plugin's own state is saved in presets.** A node preset for a VST3 effect or instrument now also holds the plugin's own state (its patch, loaded samples, anything beyond the 64 exposed settings), and recalling the preset gives it back to the plugin behind an output fade. This is what a VSTi patch (Since U Been Gone) needs. Presets saved before this have no state and behave as before; save them again to add it.

## 38. Per-node CPU in Diagnostics

The Diagnostics tab now lists every node with its mean and peak time per audio block, as a percentage of the buffer deadline, the costliest first, since **Reset stats** was last pressed. It shows which node is behind a high peak (the 54% peak measured earlier has not been explained yet). Measuring costs two clock reads per node per block.

To use it: load the heaviest song (Still into You), press Reset stats, play for two minutes, and note the top three lines. If a Cab IR's peak is far above its mean, that points at the IR's block size (see `docs/code-review-2026-11-11.md`, section C).

## 39. Master output volume

A master volume for each interface output, kept outside scenes: it stays where you put it whatever song, scene or part is playing, and is remembered between runs (`settings.json`, `masterDb`).

- **Stage tab:** channel strips on the right, one per output, each with the output's name, a level meter, a vertical fader and its value. The **>** button at the top minimises them to thin level meters; touch them (or **<**) to open them again. Whether they are minimised is remembered.
- **Setup tab:** the same volumes as one row per output (name, slider, level meter), above the switching times. Moving either one moves the other.
- **The range is Off (bottom) to 0 dB (top).** It can only turn an output down: every output already has a limiter, and the master comes after it, so it can never push an output past the limiter. The default is 0 dB, so nothing changes until you move a fader.
- **Faders:** since section 42 they are linear in dB and follow the pointer (touching the track moves the fader there). Double-tap a fader to return it to 0 dB. The mouse wheel does not move it. Changes are ramped over one audio block, so moving a fader does not click.
- The meters show what actually leaves each output, after the master. They turn red at -3 dBFS and stay red for two seconds after the output reaches its limiter (-1 dBFS).
- Each change is written to the event log when the fader is let go ("Master volume, Output 1: -6.0 dB").
- The loopback latency test (Diagnostics) ignores the master volume, so its click always reaches the input at the same level.
## 40. Steadier tuner, one job per switch, setlist checks

- **The tuner is steadier.** Each reading is now the median of the last seven (about half a second), eased towards rather than jumped to, so a single wild reading (the pick attack, or an octave jump as the string dies away) no longer moves the needle. A new note takes over after three readings agree on it, and the last reading is held for about half a second after the string stops. The cost is that the needle takes about half a second to settle after a pluck.
- **A switch does one job.** Learning a switch or pedal for anything (a footswitch button, Next or Previous, the tuner, or a setting in a scene) now takes that message away from whatever it did before, and the MIDI monitor says what it no longer does. Before, learning the tuner on a message that a scene setting already used left both bound. If a scene saved earlier still uses a message that a footswitch, setlist or tuner switch now sends, the switch wins and the monitor lists the scene setting that is not used.
- **Setlist entries are checked.** When a setlist is loaded or edited, every entry is checked for a scene that does not exist, or a starting or footswitch preset that its scene does not have. Problems are shown on the status strip (the first three) and written to the event log in full, and the warning clears once the setlist is put right. The warning for a missing scene preset now also names the scene it looked in ("No scene preset the-middle-main in scene Marshall").

## 41. Cab IRs cost about a fifth as much CPU

Each Cab IR node was using about 6.5% of the buffer deadline on average (Diagnostics, Still into You, 16 November), because JUCE's convolution was set up for 2048-sample blocks and does a full transform of that size on every 128-sample callback. It is now set up for 128 samples and fed in pieces of that size, which gives the same sound for about a fifth of the work (measured on a desktop CPU with IRs of 2048 to 48000 samples: 120 to 125 microseconds per callback before, 17 to 39 after). On the rig, the two cabs in Still into You should drop from about 13% of the deadline together to around 3%. Nothing else changes: the IR still has no latency, and changing IR still crossfades.

## 42. Instrument MIDI channel, linear master faders, blank new scenes

- **An instrument can listen to its own MIDI channel.** A VST3 instrument node has a new setting, **Listens to MIDI channel**, on the Edit tab. At 0 it shows **The rig's channel** and plays the notes on the rig's MIDI channel, as before (the default, so existing scenes behave the same). Set 1 to 16 to play only that channel's notes, for example two instruments in one scene played from different channels. Notes on any channel now reach the instruments (unless that note or controller is bound to a setting, which always wins), and each instrument takes only its own channel. The setting is saved with the scene, like an interface channel, not in presets.
- **The master output faders are linear in dB and follow the pointer.** The middle of the fader is -30 dB (it was about -18 dB, with more travel near the top). Touching the track moves the fader there, and dragging keeps it under your finger. This replaces section 39's "touching the track does not move it": a stray touch on the strips on stage will now change the volume, so minimise them during a gig if that is a risk. Double-tap still returns a fader to 0 dB.
- **A new scene is a blank page.** **New scene...** on the Edit tab now makes a scene with no nodes, no connections and no MIDI bindings, instead of a copy of the scene you were on. Use **Add node...** to build it.

## 43. A bad sample can no longer leave an output stuck at full scale

**The bug (confirmed by a test, not heard).** If any node (most likely a VST3 plugin, or a NAM capture) produced a single invalid sample (NaN or infinity), it reached the output's limiter, which then stayed broken for good, and the hard clip after it turned the output into a constant level at almost full scale (DC). That lasted until the app was restarted. On a DC-coupled path into the FOH or the power amp that is a thump and then DC.

**Now:**
- After every node runs, its audio is checked for NaN, infinity or anything above +80 dBFS. A bad block is replaced by silence before it reaches anything else, and the node resets itself at the next block (as it does when it is switched on; a VST3 plugin is reset through the plugin). The guitar is back on the next block (2.7 ms at 128 samples).
- Every output also checks the audio before and after its limiter, and resets the limiter if anything invalid ever gets that far.
- A NAM capture cannot be reset while audio runs. If a capture is still producing invalid audio a quarter of a second later (an LSTM capture never recovers by itself; a WaveNet capture usually does within about 85 ms), the app reloads it, under the usual short output fade. At most once every 5 seconds.
- The status strip shows "<node> produced invalid audio (NaN/inf); it was muted and reset", and the event log gets a line (at most one every 10 seconds per node, with the number of silenced blocks). The warning clears after 60 seconds without another fault.

The check costs one integer comparison per sample per node. Nothing else changes. **To test on the rig:** nothing to hear; check on Diagnostics that the per-node CPU figures are where they were. If a warning like the one above ever appears, note the song and node and send the log.

## 44. A record of crashes

- **At startup** the app reads the end of the event log. If the last session has no "RigBench closed" line (the app crashed, hung and was ended in Task Manager, or the power went), it writes "Previous session ended without closing (crash, hang or power loss)" to the log and shows a warning on the status strip, which goes away at the first song change.
- **If the app crashes**, it tries to write "CRASH: RigBench stopped unexpectedly" and a stack trace to the event log, together with any lines not yet written. A crashed program cannot always do this; the warning at the next start does not depend on it.

Nothing restarts the app by itself yet (see the questions in `docs/proposals/plan-2026-11-30.md`).

**To test on the rig:** end `RigBench.exe` in Task Manager, start it again: the warning shows and the log has the line. Close it normally and start it again: no warning.

## 45. Saves that survive a full disk, with a backup

**The bug (confirmed by a test on Linux).** Every save used JUCE's `replaceWithText`, which does not check whether the data was written. On a full disk a good file was replaced by a cut-off one, and the app believed the save had worked. `settings.json` is saved at every song change, so a full disk (or, probably, a power cut just after a save) could leave the rig starting with no setlist, on the wrong tab, at master 0 dB.

**Now** every save (settings, MIDI map, scenes, node presets, scene presets, setlists) writes a temporary file first, makes sure it is on the disk and complete, and only then replaces the old file. If anything fails, the old file stays as it was and the save reports failure ("Could not save settings.json (disk full?)" on the status strip for settings).

**Backups.** Before `settings.json`, `midi-map.json`, a setlist or a scene file is replaced, the previous good version is kept next to it as `<name>.bak` (for example `settings.json.bak`). If `settings.json` or `midi-map.json` cannot be read at startup (damaged), the app uses the `.bak` and says so on the status strip and in the event log. For a damaged scene or setlist, rename its `.bak` by hand. The `.bak` files are new in `Documents\RigBench`; they can be deleted at any time.

**To test on the rig:** change a master fader and a song, close and reopen: everything as you left it, and `settings.json.bak` exists. Power-cut safety is likely better but has not been tested.

## 46. After a crash, the rig comes back on the part you were playing

Before, a restart always came back on the song that was playing, but on its **first** part: a crash in the chorus restarted in the verse sound.

Now `settings.json` also remembers the part (scene preset) playing in the current song (`entryPreset`, `entryPresetFor`; saved at most every 2 seconds). It is used **only when the last session ended without closing** (a crash, a hang ended in Task Manager, or a power cut; see section 44): the rig then starts on that song and that part, and the event log says "Resuming the part that was playing before the unclean exit". If that part no longer exists in the song's scene, it starts on the song's first part as before.

**A normal start is unchanged:** after closing the app normally, it comes back on the last song's first part.

**To test on the rig:** play a song, switch to its chorus, end `RigBench.exe` in Task Manager and start it again: same song, chorus sound. Then close it normally and start it again: same song, first part.

## 47. A MIDI controller that is unplugged is reported, and works again when it is back

Before, if the MIDI Captain or the FCB1010 was unplugged (or its USB connection reset), nothing said so, and it could stay dead after being plugged back in until the app was restarted.

- Every MIDI input that was switched on (on the Setup tab, now or in an earlier session) is watched. If one disappears, the status strip shows **"MIDI controller lost: <name>"** and the event log says "MIDI input lost".
- When it is plugged back in, the app closes and reopens it (so no dead connection is left behind), the warning clears, and the log says "MIDI input back". If Windows gives it a new identity on another USB port, it is found by name.
- Whenever the list of MIDI devices changes (anything plugged in or out), every watched controller that is present is reopened the same way, so a quick unplug and replug is covered too. This takes a few milliseconds per controller.
- A controller you switch off on the Setup tab is no longer watched.

**To test on the rig (important before the gig):** unplug the MIDI Captain for 10 seconds: the warning shows. Plug it back and press Next: it works within about 2 seconds and the warning clears. Do the same once more after switching the input on in the same session (without restarting). If a switch does nothing after replugging, that is a failure: note it and restart the app.

## 48. Dropout counters that cannot be blind

- **Late callbacks.** The app now also measures the time between one audio callback and the next. If it is more than one and a half buffer lengths, it counts a **late callback** and remembers the longest gap. This catches dropouts that happen outside RigBench's own processing (USB scheduling, the driver, Windows), which the existing "late audio blocks" count cannot see. The status strip shows `late N`, Diagnostics shows the count and the longest gap, and the event log gets a line ("Late audio callbacks: 2 (longest gap 6.1 ms, buffer 2.67 ms)"). The first callback after the device starts is not counted.
- **Driver xruns "not reported".** Some ASIO drivers cannot report dropouts; JUCE then gives -1, which used to show as `xruns 0`. The status strip now shows `xruns n/r` and Diagnostics "not reported by this driver", so a 0 really means 0. Whether the M-Audio driver reports them is not known yet.
- The Diagnostics "Proposed targets" check now reads "no dropouts" and includes late callbacks.

**To test on the rig:** during the 60-minute soak, late callbacks should stay at 0. Note whether xruns show `n/r`. If late callbacks appear when you minimise or restore the window or open Task Manager, the cause is Windows, not the rig's processing: please send the log.

## 49. A health light that means "now"

Before, the status strip turned red after the first dropout and stayed red until **Reset stats**, so one dropout in the soundcheck left it red for the whole gig and a real problem later looked the same.

- **The colour now follows what happened recently.** Red while there is no audio device, the device is being reconnected, a MIDI controller is lost (section 47), or a dropout (a late audio block, a late callback or a driver xrun) happened in the last 10 seconds. Amber for the next 50 seconds ("Dropout 25 s ago" on the strip), while any warning is shown, or when the mean CPU is above 60%. Green otherwise. The totals since start are still on the Diagnostics tab and in the event log.
- **Stage health pill.** The song box on the Stage tab has a pill in its top-right corner with a word as well as a colour: **OK** (green), **DROPOUT 25 s** or **WARNING** (amber), **DROPOUT**, **NO AUDIO** or **MIDI LOST** (red). Touching it does nothing. The song name moves down a little to make room.
- The status strip text is larger (16 px) and the strip slightly taller.

**What changes for you:** a dropout is no longer shown in red for the rest of the gig; it is red for 10 seconds and amber for a minute. Check the Diagnostics totals or the log after the set.

**To test on the rig:** unplug the Duo: the pill shows NO AUDIO in red. Plug it back: the pill should go green (or amber for a minute if the reconnection caused a dropout).

## 52. An instrument's MIDI channel is always the first setting

On the Edit tab, a node's graph settings (an instrument's **Listens to MIDI channel**, an input or output node's interface channel) are now always listed first, before the node's other settings. Before, the list followed the order the settings were created in, so a VST3 instrument with many settings of its own could push the MIDI channel to the bottom, off the screen. Nothing else about the list changes. (Sections 50 and 51 are on the `fix/plugin-midi-to-instrument` and `fix/stuck-notes` branches.)

## 53. Stage touches act only when you lift on the same button

On the Stage tab, a touch now acts only if your finger goes down and comes up **on the same thing**: a footswitch button, the Previous or Next tile, a node chip, the Tuner button or the tuner display. While your finger is down, that button is drawn pressed (lighter, with a white border); slide off it and the pressed look goes. Lift somewhere else and nothing happens. Before, the touch acted on whatever was under the finger when it lifted, so a finger that slid from a part button onto Next changed the song.

One touch still does what it did; nothing asks for a second touch. If the song changes (by a footswitch) while a finger is down, that touch does nothing.

**What changes for you:** a sloppy tap that ends just outside a button no longer counts.

**To test on the rig:** put a finger on a part button, slide onto the Next tile and lift: nothing happens. Tap Next: the next song, as before. Failure looks like a song change after the slide, or a tap that does nothing.

## 54. A new look, and the Stage tab redrawn for a 1600 x 1000 screen

The designer's mockups (`docs/mockups/`, approved) are now the app's look. Everything is drawing only: no setting, file or MIDI binding changes.

- **One theme for every tab** (`Source/Theme.h`): the mockup's colours, text sizes and spacing, used by a RigBench look for buttons, menus, sliders, switches and tabs. The tab bar is a dark bar with the selected tab raised and underlined in amber. On/off settings are drawn as switches instead of tick boxes. Amber now always means "live" (the playing part, the Tuner while on, a MIDI button that is waiting for a switch); green, amber and red are used only for health, levels and the tuner.
- **Stage, to `stage-playing.png`:**
  - Previous and Next tiles with a chevron, the song name in 24 px; the song box with the name in 40 px, the health pill (now 200 x 40, so "DROPOUT 25 s" fits) and "Scene: ... · Song 6 of 24". The **Tuner button stays where it was**, same size.
  - The footswitch buttons show the switch's label top left (1-8 for now; section 55 lets you set them). **With two rows of buttons, the bottom row is now 60% of the height** (the row used first; the top row 40%). Empty buttons recede: dark, with a dashed outline and no "-". The playing part is amber with a white inner border and the word **PLAYING**, so colour is never the only sign.
  - **Part names drop the song's name**: a preset stored as "Still into You - Verse" shows as "Verse" (also "<scene name> - "). Display only; the stored names do not change.
  - Node chips: on = the node's colour, off = dark with an outline.
  - **Output strips:** 232 px wide for two outputs (108 px each), a dB scale beside each fader (0, -6, -12, -20, -30, -40, -50, Off), a 20 px meter with marks at -6 and -18 dBFS, a 40 x 28 fader cap, the value in 20 px, and a 48 x 48 minimise button (64 px wide when minimised, with the outputs numbered under the meters). **The faders are still linear in dB and still follow your finger** (section 42).
- The window opens at 1600 x 1000 instead of 1400 x 1000 (it is maximised on stage anyway).

**What changes for you:** the bottom row of footswitch buttons is larger than the top row when there are two rows; part names are shorter. Nothing moves between songs.

**To test on the rig:** look at the Stage tab full screen and compare it with `docs/mockups/stage-playing.png`. Drag each output fader: the cap stays under your finger and the value follows the scale. Minimise and reopen the strips. Look at each other tab for anything unreadable (dark text on dark, clipped labels). Fonts on Windows are a little narrower than in the mockup. Failure looks like a fader whose cap is not where its value is on the scale, or text that cannot be read.

## 55. Footswitch layout and labels on the Setup tab

Your controller is now described once, on the **Setup** tab, in the **Footswitch layout** card (`docs/mockups/setup.png`):

- **Rows** and **Columns** (up to 4 x 8, at most 20 buttons). The Stage buttons are drawn in this shape. This replaces the "Footswitch buttons" count that was on the Setlist tab.
- **Larger row on Stage**: the bottom row (the default with two rows, section 54), the top row, or all rows the same.
- **A label for each button**, as printed on the switch. Click the label and type (up to 6 characters, Enter to keep it). **Fill labels** has two quick fills: "1 to 8", and "1-4 top, A-D bottom" for the MIDI Captain (numbers on the upper rows, letters on the bottom row). The default is plain 1 to 8; set "1-4 top, A-D bottom" yourself for the MIDI Captain. The arrow (bank) switches are not RigBench buttons and are left out.
- **MIDI learn for each button** sits in its cell (click MIDI, press the switch; x clears it). **This moved here from the Setlist tab.** The bindings are the same ones (button n is still `slot:n` in `midi-map.json`), so switches you already learned keep working; nothing is migrated or renamed. A label is only what is drawn: button 5 is button 5 whether it says "5" or "A".

A second card, **Footswitches for the whole rig**, has the Tuner switch (moved from the old Setup row) and Next song / Previous song (the same bindings as the Setlist tab, which keeps its own buttons for them).

The Setlist tab still assigns a scene preset to each button of each song; its rows now show the button labels.

The Setup tab is laid out in three columns of cards: Audio device, Master output volume and Switching times; Footswitch layout and the rig's switches; the MIDI monitor. The audio device selector scrolls inside its card if it needs more room.

**Stored in** `settings.json` as `"footswitch": {"rows", "columns", "largerRow", "labels"}`. `"slots"` (the number of buttons) is still written, so an older build reads the right count; if `"footswitch"` is missing (a settings file from before), the old count is used in the shape the Stage tab always drew it.

**To test on the rig:** on Setup, choose 2 rows x 4 columns and press "1-4 top, A-D bottom": the Stage tab shows 1-4 above and A-D below, the bottom row larger. Press each MIDI Captain switch: the right Stage button acts (they were learned before and should still be). Learn one again from its Setup cell to check learning there. Failure looks like a switch that no longer works after this update (please send `midi-map.json`).

## 56. Guitar tags: badges, and a warning when the guitar changes

The `[HB]` / `[P90]` at the end of a song's name now has its own list on the **Setup** tab, **Guitar tags**, instead of being fixed in the code:

- Each tag has the **tag** as typed at the end of the setlist entry's name (`[HB]`), the **badge** text (`HB`), a **colour** (`#8A6FD1`), and the **guitar** it means (for you; not drawn on Stage). Change a field and press Enter (or click elsewhere) to keep it; **+ Add tag** adds one; **x** removes one (the setlist names are not changed).
- The list starts with your two: `[HB]` purple, Les Paul (humbuckers), and `[P90]` teal, Tele (P-90s). **With no tags at all, nothing is drawn and nothing is warned about.** Tags are matched only at the end of the name, ignoring case and spaces.
- **Badges** replace the tag text: on the Stage tab in the song box (top left) and on the Previous and Next tiles, and in the Setlist tab's list. The stored names are unchanged.
- **Guitar change warning**: when the previous or next song has a different tag from the current one, its tile gets an amber border and "Guitar change: HB". There is no warning when either song has no tag. The switch **Warn on Next / Previous when the guitar changes** turns it off.

**Stored in** `settings.json` as `"guitarTags": {"warnOnChange", "tags": [{"tag", "badge", "colour", "guitar"}]}`. A settings file without it gets the two defaults above.

**To test on the rig:** step through the setlist: each song's badge matches its guitar, the side tiles warn exactly where the guitar changes. On Setup, change P90's colour: Stage and the Setlist follow. Failure looks like a tag still shown as text in a name, or a warning between two songs on the same guitar.

## 57. A part or song that is still loading says so

Before, pressing a part button showed nothing until the part was playing; on a slow change (a capture or plugin to load) the screen still showed the old part as if nothing had happened.

- **Part buttons.** The button you pressed gets an amber border, a ring and **Loading...** until the rig reports that part as playing; then it turns amber with PLAYING as before. The part that was playing keeps PLAYING until then, so the screen never claims something that is not playing yet (`docs/mockups/stage-loading-and-warning.png`).
- **Songs.** After Previous / Next (on Stage or a footswitch), the song box shows **Loading...** in place of the scene line until the new song's first part is playing.
- **If it has not arrived after 3 seconds**, the button (or song box) shows **Not loaded** in red for 5 seconds, and the event log gets "Part change not confirmed after 3 s: button C (...)" or "Song change not confirmed after 3 s: ...". The usual cause is a setlist entry or button that points at a preset the scene does not have (the status strip says which). If it does arrive later (a very slow load), the red clears at once and the log says how long it took.
- The ring does not spin: nothing on the Stage tab is animated.

**What changes for you:** nothing in what the buttons do; only what they show while a change is on its way.

**To test on the rig:** press a part: a short "Loading..." (it may be too quick to see on parts that load nothing). Change song with Next: the song box shows Loading until the song is ready. To see "Not loaded", assign a button to a preset, then delete that preset on the Edit tab and press the button. Failure looks like Loading that never goes away, or "Not loaded" on a part that is in fact playing.

## 58. The tuner display, redrawn

The tuner on the Stage tab looks like `docs/mockups/stage-tuner.png` and `stage-tuner-in-tune.png`. It behaves exactly as before (section 36): the outputs are muted, and a touch on it, the tuner switch or a part change leaves it.

- A top line you can read standing up: an amber **TUNER** label with a tuning-fork sign, a muted-speaker sign and **Outputs muted**, and how to leave.
- The note is larger. The scale has **FLAT** and **SHARP** at its ends, labelled ticks every 10 cents (-50 to +50), a green band for 3 cents either side and an amber band for 10.
- The reading says which way to turn: "8 cents flat · tune up" with an arrow, or "6 cents sharp · tune down". Within 3 cents it says **In tune** (before, only at exactly 0) and a thick green border goes round the whole display, so it can be read at a glance.

**To test on the rig:** turn the tuner on and tune a string from flat to sharp: the needle, the colours and the words follow, and the green border appears when the string is in tune. Failure looks like a needle on the wrong side of the scale, or "tune up" on a sharp string.

## 59. No more automatic MIDI addresses: only what you learn responds

**Behaviour change (your answer of 2026-12-01).** Until now, every node and setting in a scene was given a MIDI CC number automatically (CC 20-59 for node on/off, 60-99 for settings and preset selectors, 100-119 for other switches), so a controller sending one of those numbers on the rig's channel changed something even if you never learned it. From this version:

- **Nothing new is given an address.** A node or setting you add has no MIDI binding until you learn one (click its MIDI button, press the switch).
- **Learned bindings are marked** in the scene file (`"learned": true`), so they can be told apart from now on. Footswitch buttons, Next/Previous and the Tuner switch (in `midi-map.json`) were always learned and are unchanged.
- **Entries already in your scene files are kept, and still work.** An automatic address and one you learned on the rig's channel look exactly the same in the file (same channel, same kind of number, same description), so the app cannot tell which ones you meant, and it does not delete or switch off anything of yours. The readable map (`Documents\RigBench\scenes\<scene>.midi-map.txt`) now marks each such older entry with `*`. Any MIDI button on the Edit tab that shows a CC number has a binding; **x** beside it clears it.

**To test on the rig:** add a new node to a scene: its MIDI button says "MIDI" (no number). Learn one setting, then open the scene's `.midi-map.txt`: the learned line has no `*`, the older ones do. Press every MIDI Captain switch with the MIDI monitor open: each does only what you learned. Failure looks like a switch doing something you never learned (note the line in the MIDI monitor).

**Question for you:** should the app switch off the older `*` entries (the ones from before this version) so that only bindings learned from now on respond? That would also switch off any binding you learned before this version, which you would then learn again. Until you say, they stay as they are.

## 60. The Play tab is hidden (switch it back on in Setup)

You do not use the Play tab, so it is no longer in the tab bar: the tabs are **Stage, Edit, Setlist, Setup, Diagnostics**. Nothing is deleted. To bring it back, switch on **Setup > Display > Show the Play tab**; it appears first in the tab bar again, as before. The choice is kept in `settings.json` (`"showPlayTab"`, off when missing).

**What changes for you:** the Play tab is not there by default. The app still opens on the Stage tab (or Edit when there is no setlist).

**To test on the rig:** the tab bar starts with Stage. Switch "Show the Play tab" on: Play appears, works as before, and is still there after a restart. Switch it off while on another tab: you stay where you are.

## 61. Start with Windows, and restart after a crash (opt-in)

Your answer: yes, if possible. **Setup > Display and start-up > Start RigBench when Windows starts, and restart it after a crash.** It is **off** until you switch it on. Kept in `settings.json` (`"autoStart"`).

When it is on:
- **At login**, Windows starts RigBench. This is a value named `RigBench` under `HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run` holding the path of the `RigBench.exe` you are running; it is rewritten at every start, so a rebuilt exe is still the one started. Turning the switch off removes it. (You can also see it in Task Manager > Startup apps.)
- **After a crash or a hang**, Windows' own Application Restart starts RigBench again. Windows does this only if RigBench had been running for at least 60 seconds, so a crash at startup cannot loop. The event log then says "Started again by Windows after a crash or hang", and as before (sections 44 and 46) the crash is reported and the rig comes back on the song and part you were playing.
- Not after a Windows update or reboot: the login start covers those.

There is no second program and no watchdog: both are Windows features. On other systems the switch is greyed out.

**Honest status:** the Windows part could not be compiled here (the checks run on Linux). It was syntax-checked only against a stand-in for the JUCE and Windows declarations, with a Windows compiler target; the real check is the Windows build. Whether Windows shows a "RigBench stopped working" box before restarting depends on Windows' error reporting settings; it should restart either way.

**To test on the rig:** switch it on. Sign out of Windows and in again: RigBench starts (on the Stage tab at your last song). Ending RigBench in Task Manager is **not** a crash, so Windows will not restart it then; the restart can only be seen after a real crash or hang that happens more than a minute after start (note in the event log whether "Started again by Windows" appears if one ever happens). Switch it off and sign out and in: RigBench does not start. Failure looks like RigBench not starting at login with the switch on, or an entry in Startup apps after the switch is off.
## 50. A plugin's MIDI reaches the instrument it is connected to

A plugin that turns guitar into MIDI, such as Jam Origin MIDI Guitar 3, can now play a VST3 instrument through the connection in the scene: connect the plugin's node to the instrument's node (as with audio) and the notes it makes go straight to the instrument. No virtual MIDI port is needed.

- Before, a connection carried audio only and the plugin's notes were thrown away, so the instrument never heard them whatever the channel settings. The workaround was to send them out through a virtual MIDI port (PaintAudio MIDI) and back into RigBench's MIDI input; that still works.
- The notes keep their own MIDI channel and timing. The instrument's **Listens to MIDI channel** setting does not filter them: it only applies to notes from MIDI controllers.
- They only go through a connection that is on, and only while the plugin's node is on, so a scene preset can switch them on and off like any connection.
- **Use one route, not both.** If Jam still sends to the PaintAudio port as well, the instrument hears each note twice (once through the connection, once through the MIDI input, if it listens on that channel). Turn Jam's MIDI output port off, or set the instrument to listen to a channel Jam does not send on.
- Notes from a connection are never taken by a footswitch binding, unlike notes arriving at the MIDI input.

If the instrument stays silent, check in Jam's settings that its plugin MIDI output is enabled (the plugin has to hand its notes to the host, not only to a MIDI port).

## 51. No stuck notes from the instruments, and an All notes off footswitch

A note that never stops happens when an instrument hears a note-on but never the matching note-off. RigBench had several ways to lose a note-off; they are closed now:
- **An instrument switched off while a note was held** (by a part change or a footswitch). The note-off arrived while it was off and never reached the plugin; switching it back on only reset the plugin, which not every plugin takes as "stop all notes". Now each instrument keeps track of the notes it is sounding, and when it is switched off it sends a note-off for each one, lifts the sustain pedal and sends All Notes Off, so the release fades out with the node.
- **Its listening channel changed while a note was held** (README section 42): the old channel's note-off no longer got through. The held notes are now released when the channel changes.
- **A block in which the plugin could not run** (for a moment while it is swapped or its window reads it): that block's MIDI was thrown away. It is now kept and given to the plugin in the next block, 2.7 ms later.

**All notes off footswitch.** On the Setup tab, in **Footswitches for the whole rig**: click **MIDI** beside **All notes off** and press a switch. Pressing it makes every instrument in the scene stop all its notes and lift its sustain pedal, on all 16 channels. It is written to the event log. Nothing is bound until you learn it.

A note can still stick if the note-off never reaches RigBench at all: for example Jam Origin losing track of a string, or a MIDI cable or virtual port dropping a message. That is what the footswitch is for.
