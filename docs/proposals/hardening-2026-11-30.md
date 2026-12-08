# Hardening proposal: ready for a gig (2026-11-30)

Author: principal developer (agent). Branch `feature/agent-team`. For the tech lead to merge with the UX proposal.

**How this was checked.** I read the code. `tools/ci_check.sh /tmp/deps/juce/modules /tmp/deps/eigen` passes on the branch as it is. I also wrote scratch harnesses in `/tmp/pd-scratch` (not in the repository). They link the real `Graph.cpp`, `IoNodes.h`, `EffectNodes.h`, `AmpNodes.cpp`, `NamProcessor.cpp`, the pinned NAM core (`d3189ed`) and its `example_models`. They ran on a Linux Xeon VM (2 cores, 2.1 GHz), **not on the N97 and not on Windows**. Timings below are from that VM, so treat them as relative. Anything marked **hypothesis** I could not confirm, and each one says how the owner can confirm it on the rig. Nothing here has been heard.

## Top risks for the next gig (ranked)

| # | Risk | Status | Priority | Effort |
|---|------|--------|----------|--------|
| 1 | A crash or hang mid-set: nothing restarts the app, nothing records why, and after a manual restart the rig is at the start of the song (first part), not the part being played | code read | P1 | S+M |
| 2 | **One NaN/inf sample from any node latches the output limiter for good: that output sits at +0.98 DC (full scale) until restart** | **verified by harness** | P1 | S |
| 3 | The gig PC itself: OneDrive placeholders in Documents, Windows Update, Defender scans, power limits, login screen, startup delay | hypothesis, checklist | P1 | S |
| 4 | The MIDI Captain or FCB1010 unplugged and plugged back in (or its USB reset) may stay dead until restart, with no warning | hypothesis (JUCE code read) | P1 (test), fix S-M | S-M |
| 5 | CPU headroom has not been measured since the cab IR fix, and the dropout counters can be blind (driver xruns read 0 when the driver does not report them) | code read | P1 | S |
| 6 | Changing an amp's **Model size** rebuilds the NAM model on the audio thread (12.9 ms block, 5x the deadline, plus heap allocations) | **verified by harness** | P2 | S |
| 7 | MIDI addresses are given out automatically to nearly every CC (1-119) on the rig channel, so a stray switch or pedal message can switch nodes off or change levels | code read, hypothesis on stage | P2 | S |
| 8 | Saving is not safe on a full disk (a good file is replaced by a truncated one and the save reports success), and probably not on power loss. `settings.json` is rewritten at every song change | **disk full verified by harness**; power loss is a hypothesis | P2 | M |
| 9 | Song changes: each file load has its own fade (the outputs dip several times), the whole preset cache is dropped on every song change, and time-to-ready is neither measured nor logged | code read | P2 | M |
| 10 | Observability gaps: no build ID, no crash marker, no MIDI device events, no NaN events, no per-song CPU summary, no time-to-playable | code read | P2 | S |
| 11 | Transient when a capture is switched back on (no NAM state reset), more exposed since part changes stopped muting | known issue, not heard | P2 (test) | S-M |
| 12 | Old graph plans are freed after a fixed `sleep(60)`; an audio callback that stalls longer (a hung plugin) is a use-after-free | code read | P3 | S |
| 13 | Expression pedal and other MIDI setting changes wait in the control-thread queue behind fades (40-300 ms) and file loads (seconds) | code read | P3 | S |
| 14 | Small real-time items: `MidiBuffer` size, VST3 listener lock, delay buffer clear on switch-on, device-thread `prepare` racing the control thread | code read | P3 | S |

What is already good, and was checked: the built-in nodes made **no heap allocations on the audio thread** in a 20-second run with every setting moved at random and every node switched on and off (harness `h_rt`, 14 nodes including two NAM amps, IR, all effects and EQs, output). The only allocations came from `amp2/size` (item 6). Device reconnection, the footswitch debounce, the event log, per-key problems, atomic parameters and the output limiter are all in place.

---

## 1. Crash or hang mid-set: no auto-restart, no record, restart lands on the wrong part (P1, S+M)

**Risk.** A VST3 plugin, the ASIO driver or Windows can take the process down, and the roadmap engine/GUI split is a large change. Today:
- Nothing restarts RigBench. The owner needs a mouse or keyboard on stage, and the app needs several seconds to start and load the scene (not measured).
- `Main.cpp:10` returns `moreThanOneInstanceAllowed() == false`. So if the process **hangs** rather than crashes, starting it again only messages the hung instance and exits. The owner has to find it in Task Manager.
- A hang inside the audio callback (a plugin stuck in `processBlock`, `VstNode.cpp:394`) stops `engine.blocks`. After 3 s `MainComponent::checkAudioDevice` (`MainComponent.cpp:667-760`, the stall test at 696) calls `deviceManager.closeAudioDevice()` (719) on the message thread. **Hypothesis:** closing an ASIO device whose callback never returns blocks the message thread, so the whole app freezes, with no audio, no GUI, no log flush and no recovery.
- No crash handler is installed. The event log writes "RigBench started" (`MainComponent.cpp:26`) and "RigBench closed" (532), but nothing reports a session that ended without closing.
- Restart returns to the setlist **entry**, not the **part**. `logChanges` saves `entry` on song change only (`MainComponent.cpp:1727-1729`). `readStartupEntry` (1455) then starts that entry's *starting* preset, so a crash in the chorus restarts in the verse sound.
- Crash-loop risk: if a plugin in the current song crashes while it loads, every restart goes straight back to that song and crashes again.

**Evidence.** Code paths above. There are no `setApplicationCrashHandler`, watchdog or heartbeat anywhere in `Source/`.

**Fix.**
1. *Crash marker (S).* At startup, read the previous day's or today's log. If its last session has no "RigBench closed" line, write "Previous session ended without closing (crash, hang or power loss)" and raise a Stage warning for one song.
2. *Crash handler (S).* In `RigBenchApplication::initialise`, call `juce::SystemStats::setApplicationCrashHandler`. The handler appends "CRASH" plus `SystemStats::getStackBacktrace()` to the event log file through a file handle opened at startup (best effort). An optional later step writes a minidump with `MiniDumpWriteDump` (M).
3. *Resume the part (S).* Also store `entryPreset` (the current scene preset id) in the resume data. Write it at most every 2 s, through the safe write in item 8. `readStartupEntry` then uses it when it still belongs to that entry's scene.
4. *Watchdog launcher (M).* Add a small `RigBenchLauncher` (a second JUCE console target in `CMakeLists.txt`, or a PowerShell script in `tools/windows/` as a first step). It starts `RigBench.exe` and restarts it if the process exits with a non-zero code. It also kills and restarts it if a heartbeat goes stale for 5 s. For the heartbeat, the message-thread timer writes a counter to a named shared-memory block (or touches a file) only while `engine.blocks` is advancing or the device is legitimately reconnecting. After 3 restarts within 2 minutes, the launcher starts RigBench with `--safe`: no VST3 loads, a Stage banner, and the setlist still selected, which breaks a crash loop. The shortcut in `shell:startup` points at the launcher.

None of this touches the audio thread.

**Test.**
- Rig: during the soak test, end `RigBench.exe` in Task Manager in the middle of a chorus. Success: sound is back in under 10 s (measure it), on the same song **and part**, and the log shows the crash marker. Failure: nothing restarts, or it restarts on the verse.
- Rig: a test build that hangs the audio thread from a hidden key (debug only). Success: the launcher restarts within about 8 s.
- `tools/t8.cpp`: the log scan that finds a session with no "closed" line (pure `EventLog`/string code, like `t5`).

---

## 2. One NaN or inf latches the output limiter: permanent full-scale DC (P1, S) — verified

**Risk.** If any node writes a single non-finite sample, `OutputNode` (`Source/Nodes/IoNodes.h`) passes it into `juce::dsp::Limiter` (`IoNodes.h:92`). The limiter's compressor envelope then stays NaN for good. The hard clip that follows, `FloatVectorOperations::clip (..., -0.98f, 0.98f)` (`IoNodes.h:93`), turns every NaN into **+0.98**. That output then carries a constant DC level at almost full scale. On a DC-coupled output into the FOH or the power amp, that is a thump followed by DC; at best it is silence with the meter stuck red. It lasts until the app restarts or the output node is switched off and on again (`onActivate`, `IoNodes.h:100-104`, resets the limiter). The master volume and safety fade come after it and cannot help.

Likely sources: a VST3 plugin (the most likely), and NAM. An **LSTM capture never recovers from a NaN** at its input. A WaveNet capture recovers after its receptive field, about 85 ms.

**Evidence (harness `h_nan`, real `Graph` + real `OutputNode`, 128-sample blocks, 10 s).** A node writes one bad sample in block 10:
```
one NaN : samples stuck at the 0.98 clip: 478656 of 480000, blocks 10..3749 (to the end); before: max |y| 0.155
one +inf: samples stuck at the 0.98 clip: 478656, blocks 10..3749
one 1e30: 1 sample at the clip, then normal
clip(NaN, 2, -2, .5) -> 0.98 0.98 -0.98 0.5
```
Harness `h_nam` (the app's `NamProcessor`): after one NaN at the input, `lstm.nam` output stays non-finite to the end; `wavenet_a1_standard.nam` recovers after 32 blocks. A smaller related point: `PeakMeter::push` uses `findMinAndMax`, which can drop NaNs under SIMD min/max, so the meters cannot be relied on to show the fault.

**Fix (real-time safe: a fixed-cost scan, no allocation, no lock).**
- In `Graph::process`, after `node.run` (`Graph.cpp:434`), scan the node's buffer with a branch-free loop: `bad |= !(std::abs (x) <= 1.0e4f)` (NaN fails the comparison; do not use `findMinAndMax`). That is 128 compares per node per block. If it is bad, clear the buffer, increment an atomic `faults` counter on the node, and set a "reset me" flag.
  - Built-in nodes reset at the next block (`onActivate()`).
  - `VstNode` already has `needsReset`, which calls `plugin->reset()`.
  - `NamAmpNode` cannot reset on the audio thread (NAM `Reset` allocates and prewarms). It stays muted, and the control thread rebuilds the model through the existing `loadNodeFile (..., force = true)` path under a fade.
- In `OutputNode::process`, as a second line of defence, run the same scan before the limiter and again after it. If the post-limiter scan is bad, call `limiter.reset()` and clear the buffer.
- The UI timer reads the counters: `rig.setProblem ("fault:<node>", "<name> produced invalid audio N times; it was muted and reset")`, plus an event log line.

**Test.**
- `tools/t9.cpp`: my `h_nan` with assertions. Inject NaN, +inf and 1e30. Expected: `stuck 0`, output finite, the node's fault count is 1, and audio resumes within 2 blocks. It only needs `Graph.cpp`, `IoNodes.h` and `juce_dsp` added to `tools/juce_unity.cpp` (about one minute more of CI build time).
- No rig test is needed beyond checking that the CPU change is negligible on the Diagnostics per-node list.

---

## 3. The gig PC itself (P1, S) — hypotheses, checklist

**Risk.** The library lives in `Documents\RigBench` (`MainComponent.cpp:18-21`, `Library`). On Windows 11, Documents is often backed up to **OneDrive**, with "Files On-Demand". A capture or IR that is only a cloud placeholder fails to load with Wi-Fi off: "file not found" or "model load failed", and that amp passes raw DI (code review A7). OneDrive or antivirus can also hold files open, which makes `ReplaceFile` fail after JUCE's 5 x 100 ms retries. Other risks:
- Windows Update restarting the PC.
- Defender scanning every capture read, which slows song changes.
- `shell:startup` apps start only after login and after Windows' startup delay. A password or PIN leaves the rig at the login screen.
- N97 mini PCs run with tight power limits, and a hot stage can throttle the CPU.

**Evidence.** Hypotheses. README section 34 covers power, USB suspend, Do Not Disturb, updates and Wi-Fi, but not OneDrive, Defender, login, startup delay or thermals.

**Fix.** Mostly the owner's checklist below. Code (S): at startup, log whether the library path is under a OneDrive folder (the `OneDrive` environment variable is a prefix of the path) and show a Stage warning if so. In Preflight (see item 9), report any captures that are cloud-only: the file attribute `FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS`, via `GetFileAttributesW` under `JUCE_WINDOWS`.

**Test (rig).** In Explorer, check the status column for `Documents\RigBench` (cloud icon = online-only). Turn Wi-Fi off, cold-boot, and time power-on to first sound with the Duo and MIDI Captain connected. Success: under 60 s with no login prompt and no warnings. During the 60-minute soak, run HWiNFO and note "thermal throttling" and the package power limit flags.

---

## 4. MIDI controller unplugged: may stay dead until restart, and nothing says so (P1 test, fix S-M) — hypothesis

**Risk.** A footswitch that silently stops working is the worst way to be confused on stage. RigBench gets MIDI through `deviceManager.addMidiInputDeviceCallback ({}, &midiRouter)` (`MainComponent.cpp:121`) and relies on JUCE to keep the inputs open. JUCE 8.0.6 reopens inputs on a device-list change (`juce_AudioDeviceManager.cpp:235-238`), but:
- it only reopens the ones listed in `midiDeviceInfosFromXml`, which is set from `device.xml` at `initialise` (`:497-504`). An input enabled during the current session is not in that list until the next start.
- `setMidiInputDeviceEnabled (id, true)` does nothing if JUCE still holds the old, now-dead `MidiInput` for that identifier (`:1115-1137`, "enabled == isEnabled"). Whether the Windows backend drops the stale handle on unplug is not clear from the code.
- RigBench has no "footswitch lost" warning and logs no MIDI input changes. `MidiOutNode` already looks up its port on every send (README 37), but the inputs have nothing like that.

**Evidence.** JUCE source read. Not tested on Windows.

**Fix (S-M, message thread only).** Keep a "wanted MIDI inputs" list (names) in `settings.json`, updated when an input is enabled on Setup. Use a `juce::MidiDeviceListConnection`, plus a 2 s check in the UI timer:
- A wanted input that has gone from `MidiInput::getAvailableDevices()` raises a problem, `"Footswitch lost: MIDI Captain"` (red on Stage), and an event log line.
- When it reappears, call `setMidiInputDeviceEnabled (id, false)` and then `true` to drop any stale handle, clear the problem, and log "back".

**Test (rig, P1 before the gig).** During the soak, unplug the MIDI Captain for 10 s, plug it back, and press Next. Repeat after enabling the input in the same session (no restart). Success: Next works within 2 s both times. Failure: no response until restart, which makes the fix a must.

---

## 5. Headroom unmeasured since the IR fix; dropout counters can be blind (P1, S)

**Risk.** The last measurement was a mean of 32.5% and a peak of 84.7% of the deadline before the IR fix (README 41). The peak is what causes a dropout. Two counters feed the status strip and the log:
- `engine.overruns`, counted when the callback's own run took longer than the deadline (`AudioEngine.cpp:127-128`). It misses dropouts that happen outside the callback (USB scheduling, DPCs before the callback runs).
- The driver's xrun count (`MainComponent.cpp:1195, 1752`). JUCE's ASIO wrapper sets it to **-1** when the driver does not support `kAsioCanReportOverload` (`juce_ASIO_windows.cpp:455-456`). RigBench shows `jmax (0, xruns)`, so "xruns 0" may only mean "not reported". Whether the M-Audio driver reports overloads is unknown.

The callback time is measured as wall-clock time (`getHighResolutionTicks`), so it also includes time the audio thread was pre-empted by DPCs or interrupts. **Hypothesis:** much of the peak comes from the OS (DPCs, frequency changes, a GUI repaint competing for the N97's shared L2), not from the DSP. Per-node peaks (README 38) will tell.

**Fix (S, real-time safe: two atomics).** In the callback, keep the previous start tick. If the interval exceeds 1.5 x the buffer period, count a "late callback" and keep the largest gap. Log it like overruns, and show "driver xruns: not reported" when the count is -1. Also log a per-song summary (item 10) so peaks can be tied to songs.

**Test (rig, before the gig).** The 60-minute soak on the real setlist, cycling through every song:
- Diagnostics: note the per-node mean and peak after Reset stats on Still into You.
- Note the status strip peak with the window on Stage, and with it minimised.
- Run LatencyMon for 10 minutes alongside, and HWiNFO for throttling.

Success: peak under about 70% for the whole hour, 0 late callbacks, 0 overruns. Failure: run the gig at 256 samples (5.3 ms) as the fallback, decided from data. Switching buffer size is a Setup change; the app reconnects at the new size.

---

## 6. Model size change rebuilds NAM on the audio thread (P2, S) — verified

**Risk.** `NamAmpNode::process` calls `nam->setSlimmableSize (size->get())` on every block (`AmpNodes.cpp:111`). That reaches `NamProcessor::setSlimmableSize` (`NamProcessor.cpp:109-116`), which calls into NAM whenever the value changes:
- `SlimmableWavenet::SetSlimmableSize` builds a whole new WaveNet: `_stage_rebuild_model`, `make_shared`, weight slicing, `Reset`, prewarm.
- `ContainerModel::SetSlimmableSize` takes a `std::mutex` and calls `Reset` on a submodel, which prewarms it.

All of this runs on the audio thread. The size changes with a preset or a MIDI binding (item 7 gives `amp/size` an automatic CC). An expression pedal on that CC would rebuild the model on every message. The generated library always uses `size: 1` (`gen_poppunk_library.py:215,218`), so the risk is only with slimmable/A2 captures that the owner sets by hand.

**Evidence (harness `h_nam`, VM; one 128-sample block including the size change, deadline 2667 us):**
```
A2.nam                  size -> 0.1: 12892 us, 6 heap allocations
slimmable_container     size -> 0.1:  2545 us, 6 allocations;  -> 0.5: 6 allocations
slimmable_wavenet       size -> 0.1:  1146 us, 57 allocations; -> 1.0: 39; -> 0.5: 58
```
Harness `h_rt` (full chain, random setting changes): the only allocations on the audio thread came after `amp2/size` changed.

**Fix (S).** Do not call `setSlimmableSize` from `process`. Treat a change of `size` like a file change instead. The control thread notices it (in `Rig::apply` for `SetParam`, in `applyScenePreset`'s write list, and with a cheap compare in `Rig::run`'s 200 ms wake-up). It then builds a fresh processor with `prepareModel`, applies the size there, and swaps it with `swapModel` under the existing fade. Size changes are rare and belong to presets, so a fade is acceptable. Also mark `size` as excluded from automatic MIDI addresses (item 7). The audio thread then never allocates or locks for NAM.

**Test.** `tools/t10.cpp` (needs the NAM objects in CI: about one minute of parallel compile, or a separate CI step). Load `example_models/A2.nam` through `NamAmpNode`, change `size` through the new path, then process 100 blocks with an allocation counter (as in `h_rt`). Expected: `allocs 0` and each block under 1 ms on the CI machine.

---

## 7. Automatic MIDI addresses on almost every CC (P2, S) — hypothesis on stage

**Risk.** `MidiRouter::ensureDefaults` (`MidiRouter.cpp:161-300`) gives every node and setting in the scene a CC on the rig's channel: node "set active" on CC 20-39 (a value below 64 switches the node **off**), toggles on 40-59, number settings on 60-99, other toggles on 100-119. When a block is full it takes any free CC from 1-119 (`:9-15`, `:186-202`). It runs whenever the graph or scene changes (the `MainComponent` timer). Any controller message on that channel that is not a learned footswitch therefore changes something: a MIDI Captain switch left on a factory CC, the FCB1010's expression pedals, a second controller. Global bindings win over scene bindings (README 40), so the learned footswitches are safe. Pedals and unlearned switches are not.

**Evidence.** Code read. Whether the owner's controllers send such CCs is unknown.

**Fix (S).** Add a Setup option, "Give new settings a MIDI address automatically", saved in `settings.json`. The default stays on, so nothing changes silently (AGENTS rule 6); recommend it off for gigs, with existing and learned bindings kept. Always exclude `amp/size`, output `level` and `passthrough` from automatic addresses (state this in the README).

**Test (soundcheck).** Open the MIDI monitor, press every switch and sweep every pedal on both controllers. Every line must show the intended action or "no binding". Any line that lands on a setting you did not learn is the failure.

---

## 8. Saves are not safe on a full disk, and probably not on power loss (P2, M) — disk full verified

**Risk.** Every library and settings save uses `juce::File::replaceWithText`:
- `Library.cpp:123` (scene files), `253` (node presets), `543` (scene presets), `670` (setlists)
- `MidiRouter.cpp:158` (`midi-map.json`)
- `MainComponent.cpp:1552` (`settings.json`)

`replaceWithText` (`juce_File.cpp:798-803`) writes a temporary file with `appendText`, **ignores whether that write succeeded**, and then calls `ReplaceFile` (`juce_Files_windows.cpp:372-378`). The temporary file is never flushed to disk: `FileOutputStream`'s destructor calls `flushBuffer`, not `flushInternal`/`FlushFileBuffers` (`juce_FileOutputStream.cpp:47-51` versus `82-86`).
- On a **full disk** the good file is replaced by a truncated one, and the call returns true, so the app thinks the save worked.
- **Hypothesis:** after a **power cut** right after a save, NTFS can keep the rename but not the data, which leaves an empty or zero-filled file.

`settings.json` is rewritten at **every song change** (`MainComponent.cpp:1727-1729`) and on every fader release. A corrupt `settings.json` makes `loadSettings` (1412) and `readStartupEntry` (1455) fall back to defaults, so the rig starts with no setlist, on the Edit tab, at master 0 dB. That is exactly the restart after someone kicks the power strip. A corrupt scene file is kept out by the A2 fix, but its contents are gone. `device.xml` uses `XmlElement::writeTo`, which does flush (`juce_XmlElement.cpp:430`); its return value is not checked (`MainComponent.cpp:645`).

**Evidence (harness `h_write2`; `setrlimit (RLIMIT_FSIZE, 4096)` stands in for a full disk):**
```
before: written 1, size 1553, valid JSON 1
after a write that ran out of space: replaceWithText returned 1, size 4096, valid JSON 0
```
This contradicts code review B ("saves are atomic, no change needed").

**Fix (M).** Add one `Library::safeWrite (file, text)` and use it at every call site above:
1. Write the temporary sibling with a `FileOutputStream`, then call `flush()`, which runs `FlushFileBuffers`.
2. Check `getStatus().wasOk()` and that the position equals the byte count.
3. If the current file parses, copy it to `<name>.bak`.
4. Call `replaceFileIn` and return false on any failure. Callers report "Could not save ... (disk full?)" through `setProblem`.

Readers of `settings.json`, `midi-map.json` and setlists fall back to `.bak` when the main file does not parse, and report it. Scene files get the same `.bak` fallback. Also: an optional "Back up library" button that zips `Documents\RigBench` (without the logs) to a dated file (P3).

**Test.** `tools/t11.cpp`: my `h_write2` with assertions. Expected on a write that runs out of space: `returned 0, original intact 1`, and the reader falls back to `.bak` when given a truncated main file. Linux CI can run this (`setrlimit`).

---

## 9. Song changes: several dips, cache thrown away, time-to-ready unknown (P2, M)

**Risk.** A song change runs `SceneManager::selectScene` (`SceneManager.cpp:118-171`):
1. `library.rereadFromDisk()` (132) drops every cached preset (`Library.h:184`), so the first part change of each song reads preset files from disk again (slower with Defender or OneDrive, item 3).
2. `ApplyGraph` (`Rig.cpp:232-364`) fades once for the layout (272-321, plus a `sleep (60)`).
3. Then every capture, IR and plugin that differs fades **again**: `loadNodeFile` at 402-404, 409-411 and 429-439. Each fade is 40 ms of silence plus a 20 ms ramp (`Rig::fade`, 150-169).
4. The starting preset may fade once more.

The outputs dip in and out several times, and nobody knows when the rig is ready. If the player starts the riff early, the first notes go through a half-switched rig. Rough sizes from `h_nam` on the VM: load plus prepare of an A1 standard capture takes about 25 ms, so on the N97 a 3-capture song change is probably 0.3-0.6 s of dips, and much more with a VST3. All of this is a hypothesis until it is logged.

**Fix (M).**
- Add a `Command::Type::SelectSong` (or a "batch" flag) that wraps `ApplyGraph`, the file loads and the starting preset in **one** fade (`fadeDepth` already nests; the outer call just needs to open it).
- Log "Song N ready in X ms".
- Replace the unconditional `rereadFromDisk()` with a cheap check of folder modification times, or only do it on Edit-tab selection and at startup.
- Optional (P3): preload the next setlist entry's captures into a path-keyed cache of built `NamProcessor`s on the control thread, so the next song swaps instantly.
- Add an in-app Preflight (code review D) that checks every setlist entry's files, plugins and MIDI ports, and the OneDrive check from item 3.

**Test.** Rig: switch through the whole setlist with the footswitch and read "ready in" from the log. Success: under 500 ms for amp-only songs, and one dip per change. Harness: extend `t7` with a fake library to assert that one `SelectSong` produces exactly one fade down and one fade up (count `fadeTarget` transitions).

---

## 10. Observability gaps (P2, S)

**Risk.** After a bad gig the owner cannot tell which build was running, whether the app crashed, whether a footswitch dropped out, or which song caused the peaks. The version is hard-coded as "0.1.0" (`Main.cpp:9`). The CSV `bench-*.csv` has CPU only.

**Fix (S, all off the audio thread except the counters from items 2 and 5).** Write these to the event log:
- **Build:** the git commit and build date, passed in by CMake as a compile definition (shown on Diagnostics too).
- **At startup:** the device, sample rate, buffer and library path.
- **"Playable":** the time from start to the first audio block with the starting preset applied.
- **MIDI:** inputs opened, lost and back (item 4).
- **Faults and timing:** the non-finite faults (item 2), late callbacks (item 5), and the crash marker (item 1).
- **Per-song summary** on each song change: "Song 7 Teenage Dirtbag: 3:42, CPU mean 31% peak 58%, late 0, overruns 0, warnings 0".

**Test.** `t5`-style: feed a fake sequence to the summary formatter and check the line. Rig: after the soak, the log alone should show where each event happened.

---

## 11. Transient when a capture comes back on (P2 test, fix S-M)

**Risk.** This is a known issue (`docs/status-and-roadmap.md`). `NamAmpNode` has no `onActivate` (`AmpNodes.h:54-66`), so a capture that is switched on starts from whatever was in its history, and part changes no longer mute (README 35). It cannot simply be reset on the audio thread: NAM `Reset` allocates and prewarms.

**Fix options, after hearing it.**
- (a) On the control thread, when a scene preset will switch an amp on, call `Reset`/prewarm on a spare processor and swap it in before the edge opens (S-M).
- (b) Keep feeding silence through inactive amps in the current scene for about 100 ms after they turn off, so their history drains (CPU cost; measure first).

**Test (rig).** Listen to part changes that switch between captures, at Capture fade 10 ms and then 30 ms. Note which song.

---

## 12. Plan retirement relies on `sleep(60)` (P3, S)

**Risk.** `Rig::applyGraph` and the VST load path wait 60 ms, then call `releaseRetired()` (`Rig.cpp:323-324, 437-438`), which frees old plans and possibly the nodes they hold. If an audio callback is still inside the old plan, for example a VST3 stuck in `processBlock` for 100 ms, the freed memory is still in use and the app crashes.

**Fix (S, real-time safe).** An atomic `processEpoch` that `Graph::process` increments on entry and on exit (odd = inside). `releaseRetired` records the epoch at commit and frees only once the epoch has moved past it and is even, or once the device is stopped. No locks on the audio thread.

**Test.** A `t3`-style harness: a node that sleeps 100 ms in `run` on a second thread while the main thread commits and releases. Assert that nothing is freed while it runs (count node destructor calls).

---

## 13. MIDI setting changes queue behind slow work (P3, S)

**Risk.** Every CC goes through `rig.submit` (`MidiRouter.cpp:604-657`) to the control thread's queue (`Rig.cpp:83-103`). That thread sleeps during fades (40 ms, `Rig.cpp:160`), waits for nodes going off (up to 300 ms, `:732`), and loads files (seconds for a plugin). An expression pedal (volume, wah, EQ) freezes during part and song changes, and the queued values then jump.

**Fix (S).** For `SetParam` from MIDI, write `Param::set` directly from the MIDI thread: the value is an atomic and `set` is thread-safe. Keep the queue for toggles, presets and loads, so ordering for those is unchanged.

**Test.** A unit test that a `SetParam` lands while the control thread is blocked in a fake slow load.

---

## 14. Small real-time items (P3, S)

- `Graph::prepare` sizes `blockMidi` to 4096 bytes (`Graph.cpp:307`), but a full `NoteBus` drain (1024 events at about 9 bytes each, `Graph.cpp:341`) needs about 9 KB, so a burst would allocate on the audio thread. Use `ensureSize (16384)`.
- `VstNode::process` calls `AudioProcessorParameter::setValue` on the audio thread (`VstNode.cpp:360`). JUCE then notifies listeners under a `CriticalSection`, which is only contended while listeners are added or removed (plugin load). Acceptable; note it.
- `DelayNode::onActivate` clears 2 s of buffer (96k floats) on the audio thread when the delay turns on. Fine at one delay; spread the clear over blocks if more are added.
- `audioDeviceAboutToStart` calls `Graph::prepare` (`AudioEngine.cpp:12`), which prepares every node on the device or message thread. It can run at the same time as a control-thread load during a reconnect (for example `IrNode::prepare` against `loadFile`). Add a `Rig` method that pauses the command queue around `prepare`.

---

## Harnesses to add to `tools/` (from the scratch versions in `/tmp/pd-scratch`)

| File | Proves | Build needs |
|------|--------|-------------|
| `t8.cpp` | crash marker found in the log | `EventLog.h` only |
| `t9.cpp` | NaN, inf and huge values never latch an output; the faulting node is reset | `Graph.cpp`, `IoNodes.h`, `juce_dsp` (+`juce_audio_formats`) in `juce_unity.cpp` |
| `t10.cpp` | zero audio-thread allocations across the whole built-in chain under random setting churn, including a `size` change on an A2 model | NAM objects + `AmpNodes.cpp` + `NamProcessor.cpp` (about 1 min parallel compile) |
| `t11.cpp` | `safeWrite` keeps the old file on a full disk; readers fall back to `.bak` | `juce_core`, `setrlimit` |

The scratch harnesses `h_nan.cpp`, `h_nam.cpp`, `h_rt.cpp` and `h_write2.cpp` are a starting point. They print numbers; the `tools/` versions must assert, as `ci_check.sh` expects.

---

## Gig-day checklist for the owner

**Windows (once, then check before each gig).** These have not been tried on your PC.
- Power: Control Panel > Power Options, **High performance** (or Ultimate). In its advanced settings: Processor power management, minimum and maximum processor state **100%**; USB selective suspend **Disabled**; PCI Express Link State Power Management **Off**; sleep and screen-off **Never**.
- **OneDrive:** in Explorer, right-click `Documents\RigBench` > **Always keep on this device**, or move the library out of OneDrive. Check that no file shows a cloud icon. Then pause OneDrive syncing for the gig.
- **Defender:** Windows Security > Virus & threat protection > Exclusions: add the `Documents\RigBench` folder and `RigBench.exe`.
- **Windows Update:** pause updates for the week of the gig.
- **Login:** set the gig user to sign in automatically (`netplwiz`, untick "Users must enter a user name and password"; turn off "Require Windows Hello sign-in" first if the box is missing). Otherwise the rig waits at the login screen.
- **Startup:** shortcut in `shell:startup`, or the launcher from item 1 once it exists. Time a cold boot to first sound.
- **Thermals:** the mini PC needs air. Clean the fan; do not put it in a closed rack drawer.
- Wi-Fi and Bluetooth off; notifications on Do Not Disturb.

**Backups (before every gig).**
- A USB stick with: the known-good `RigBench.exe` build folder (and its version or commit noted); a copy of the whole `Documents\RigBench` folder; `%APPDATA%\RigBench\device.xml`; the M-Audio ASIO driver installer.
- A plan B that does not need the PC: a cheap amp-sim pedal or DI path on the A/B switch, and know which cable to move.

**Soundcheck.**
- The status strip shows no warnings (no "file not found", no setlist problems).
- Diagnostics: load the heaviest song (Still into You), press Reset stats, play for 2 minutes. Peak under about 70%, 0 overruns, xruns 0 (check that the driver actually reports them, item 5).
- MIDI monitor: press every footswitch and sweep every pedal on both controllers. Each line does what you expect and nothing else (item 7).
- Step through the setlist once with the footswitch. Listen for dips and clicks, and check the SY-200 patch changes.
- Tuner on and off from the footswitch; master faders where you want them, then **minimise the strips** (a stray touch moves them, README 42).
- Do not leave the app on the **Setup** tab: device reconnection is paused there (README 33).

**After the gig.** Copy `Documents\RigBench\logs\rigbench-<date>.log` and the latest `bench-*.csv` and send them back, with the song and time of anything odd.
