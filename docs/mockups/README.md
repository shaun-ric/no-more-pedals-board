# RigBench mockups, 2026-12-08

Author: UX designer agent. Based on `docs/proposals/ux-2026-11-30.md` (proposal numbers below are from it), the plan and the owner's answers in `docs/proposals/plan-2026-11-30.md`, and the current GUI code. These are pictures to build from, not the app: I read the code and drew what it does at **1600 x 1000, maximised** (owner's screen), using the same layout arithmetic as `MainComponent::resized` and `StageView::resized`. Fonts are DejaVu Sans as a stand-in for JUCE's default sans (Verdana on Windows, which is a little narrower), so text widths are approximate.

Files: `src/stage.html` (all Stage states, chosen with `?s=playing|loading|tuner|intune`), `src/setup.html`, `src/setlist.html`, `src/edit.html`, `src/render.py` (re-renders every PNG: `python3 docs/mockups/src/render.py`). Each HTML file is self-contained: inline CSS and SVG, no network.

Data: songs and parts from `tools/gen_poppunk_library.py`. **One change to the order:** the generated set has Umbrella at 6 and Still into You at 7; the mockups swap them so the next song is Umbrella, as the brief asked. Footswitch CC numbers, device names, CPU figures and fader values are illustrative.

## Screens

**stage-playing.png** (proposals 2, 3, 5, 7; layout for 1600 x 1000). The footswitch grid has the MIDI Captain's shape: labels 1-4 on the top row and A-D on the bottom row, bottom row 60% of the height (362 px vs 242 px buttons, 320 px wide). Labels, rows, columns and which row is larger come from Setup, default plain 1-8 (owner's answer 3); the bank arrow switches are not shown. Empty buttons recede (dark fill, dashed 1 px border, no "-"). The active part is amber with a white 4 px inner border and the word PLAYING, so colour is never the only sign. The song's guitar tag is a badge (72 x 36 in the song box, 56 x 28 on the side tiles), drawn from the tag list in Setup, not hard-coded (answer 2). Next and Previous get a 3 px amber border and "Guitar change: HB" when the tag differs from the current song's. The health pill keeps its current place but grows to **200 x 40** (160 px cannot fit "DROPOUT 25 s" at 20 px bold). The Tuner button keeps its current place and size (84 x 30, bottom-right of the song box, owner's answer 5); only its colours change. The master strips get a dB scale, a 40 x 28 fader cap, a 20 px meter with -6/-18 marks, a 20 px value and a 48 x 48 minimise button. To fit, the strips are 232 px wide instead of 200 (2 x 108 + 16). The faders stay linear in dB and follow the pointer (owner's answer 4). Part names drop the "<song> - " prefix of the stored preset name ("Still into You - Verse" shows as "Verse"); this is display only, and the owner should confirm it.

**stage-loading-and-warning.png** (proposals 4, 5, 6). C was pressed. While the rig has not reported the new preset, C is drawn as **pending**: grey fill, 4 px amber border, a static ring icon and "Loading...". B keeps its amber fill and PLAYING until the change lands, so the screen never claims something that is not playing yet. The pill is amber, "DROPOUT 25 s", and the status strip says the same in words. The output strips are minimised to 64 px: a 48 x 48 reopen button and two meters labelled 1 and 2. The Stage view widens when they are minimised, as it does today, because the player pressed that button; nothing moves between songs.

**stage-tuner.png** and **stage-tuner-in-tune.png** (proposal 6, second half). The overlay covers the buttons and chips, as today. Top line: an amber TUNER label with a tuning-fork icon, "Outputs muted" with a speaker icon, and how to leave (18-20 px, readable when standing). The note is 290 px. The scale has FLAT/SHARP words, labelled ticks every 10 cents, a green band for ±3 cents and an amber band for ±10. The readout is 30 px and adds the direction ("8 cents flat · tune up"). In tune, a 6 px green border goes round the whole overlay, so it can be read at a glance. The output meters read empty because the outputs are muted while tuning.

**setup.png** (new sections; answers 2 and 3). Three 508 px columns of section cards. Column 1: Audio device (JUCE's selector, restyled only), Master output volume (rows as today), Switching times (the two fades and the part-change mute toggle). Column 2: **Footswitch layout**, with rows, columns, which row is larger on Stage, quick fills ("1 to 8", "1-4 top, A-D bottom"), and a grid in the same shape as Stage where each cell has an editable label and its MIDI learn button. **This moves the per-button learn from the Setlist tab (`SlotsPanel`) to Setup**, because the bindings are global. Below it, **Footswitches for the whole rig**: Tuner, All notes off (new), and Next/Previous song (also kept on the Setlist tab). Column 3: **Guitar tags** (tag text, badge label, colour, guitar name, remove; Add tag; a switch for the guitar-change warning), Display (Show the Play tab, off by default; hidden, not deleted, answer 4), and the MIDI monitor, which was the 460 px right-hand box.

**setlist.png** (proposals 8, 9). Rows are 44 px: number, guitar badge, song name (16 px bold, tag removed), scene, and the parts as "A Verse · B Pre-chorus + chorus + SY · C Lead boost", using the Setup labels. The playing row has a 4 px amber bar on the left and a PLAYING pill; the selected row is blue at 35%. Row 10 shows how a missing preset looks (warning triangle, amber text). **This row is illustrative: the generated set has no missing presets.** Below the list, the selected entry's assignments are laid out in the configured grid shape (1-4 above, A-D below, empty slots dashed). Remove now asks first, with the verb on a red button ("Remove entry") and Cancel beside it. **In the app the dialog is centred on the window;** here it is moved over the empty C/D cells so the rows stay visible.

**edit.png** (proposals 8, 11; low priority). Same rows and controls as today. Node boxes keep their type colours (`PlayView::colourForType`) and gain a 20 px drawn type icon. They are 176 x 60 with a two-line name, so "AC30 Top Boost V7 noon" is readable. Off nodes are dark with a grey outline; the selected node gets a 3 px blue (`select`) ring. Wires on are in the source colour; off wires are dashed grey. The node positions are as if dragged by the owner (the app saves dragged positions); the automatic layout would route the SY-200 return across the chain. The settings panel below shows the amp's rows as `NodesPanel` builds them, with destructive buttons outlined in red.

## Tokens used

| Token | Hex | Use |
|---|---|---|
| bg | `#101214` | window, Stage background, empty footswitch buttons, inputs |
| surface | `#1B1E22` | cards, panels, tab bar, tuner overlay `#181A1D`, strips `#17191C` |
| raised | `#2A2E34` | buttons, tiles, assigned footswitch buttons, selected tab |
| line | `#3A3D42` | borders, tracks, dashed empty-button border |
| text / textDim / textOff | `#F2F2F2` / `#B8BCC2` / `#6A6F76` | main / labels / disabled, empty labels |
| live | `#D9822B` | playing part, pending border, Tuner on, selected-tab underline. Also MIDI "Learning..." (off Stage only; the existing behaviour, kept on purpose) |
| ok / warn / danger | `#3FD06A` / `#E0B030` / `#E05A4A` | health, levels and tuner only; danger also for destructive buttons |
| select | `#4A90D9` | editor selection, checkboxes, switches; never on Stage |
| bound | `#2A6B5A` | a MIDI button that has a binding (unchanged) |
| guitar tags | `#8A6FD1` (HB), `#2FB5B0` (P90) | defaults; set in Setup |
| status strip | `#1F3A2A` / `#5A4515` / `#5A1F1F` | ok / warning / problem (unchanged) |

**Type:** 13 (editor detail, scale labels), 14 (editor body), 16 (Stage secondary, tab text, chips, status strip), 20 (pill, value, tuner text), 24 (footswitch labels, side-tile names), 26/30 (part names, top/bottom row), 40 (song), 290 (tuner note). All Stage text is bold and at least 16 px, except the fader scale labels (13 px, reference only).

**Spacing:** a 4 px grid. Gaps are 8 (inside a group), 12 (Stage gutters, between cards) and 24 (sections). Corner radius is 6 (controls), 8-10 (chips, tiles, cards) and 12 (Stage buttons, song box).

**Icons** (SVG paths in `stage.html`/`edit.html`; port them to `juce::Path` in `Theme.h`): tuning fork, warning triangle, chevrons, static loading ring, muted speaker, power, and node types (amp, cab/IR, drive, compressor, gate, chorus, delay, reverb, EQ, MIDI out, input, output). Chips on Stage show the icon only when a chip is at least 160 px wide. With this scene's 9 chips they are 139-157 px, so the name alone is shown and stays readable at 16 px.

## What the mockups cannot show

- **Touch behaviour.** The pressed state (fill lightened by 15% and a 2 px border while a finger is down) and "act only if the finger goes down and up on the same target" (plan step 8) are not drawn. One touch still does what it does today: no touch-twice (owner's answer 1).
- **Timing.** How long "Loading..." stays up (pending clears when the rig reports the preset, or after a timeout; on timeout it shows "Not loaded" in red for 5 s). The timeout needs the owner's slowest part-change time. The pill's 10 s red / 60 s amber windows are also not shown.
- **No animation anywhere.** The loading ring is static, and every state is drawn for as long as it is true.
- **Real fonts and metrics on Windows,** real device and port names, and how the screen looks under stage light. The owner should look at each tab after the build.
- **Assumptions for the owner to confirm:** shortening part names on Stage; strips 232 px wide; the health pill 200 px wide; moving per-button MIDI learn to Setup; whether 9 chips without icons are enough on Stage.
