# Orbit Sequencer

A software step + event sequencer, delivered as a VST3 plugin (and a standalone app).
It follows the workflow of a classic multi-track hardware sequencer: **instruments** (a MIDI port + channel),
**tracks** that play **patterns** on those instruments, and **scenes** that recall which pattern each track plays.
It is an original implementation: no hardware vendor code, branding or artwork.

## Features (v0.1)

- 16 tracks, 16 pattern slots per track, up to 32 instruments, 16 scenes.
- **P3 step patterns**: 1–16 bars × 16 steps. Per step: note, velocity, length (48ths of a step up to 96 steps, or *hold*),
  delay (0–47 ticks at 192 ppqn), 4 aux values, and gate / tie / skip / X (transpose defeat) flags.
  - Directions: forward, reverse A, reverse B, alternate, pendulum, random, brownian, eitherway.
  - Timebases: 1, 2, 4, 8, 16, 32, 64, 2T…64T and Prh (polyrhythm: steps spread evenly across the bar).
  - Per bar: last step, transpose (±60), repeats (1–99), global-bar sync. Bar loops.
  - Aux rows send CC (any number), pitch bend, channel aftertouch or program change.
  - Gang editing (ctrl-click knobs), slope editing (shift-drag the graph), rotate, randomise, COPY BAR, and right-click a bar number to copy / paste / clear that bar.
- **CK event patterns**: polyphonic event list with drum-grid editing, per-note velocity / length / delay (±half step),
  steps-per-bar, signature and view timebases, 1–64 bars or infinite (play once), muted notes, purge muted.
- Scene values: global bar length, transpose, force-to-scale (14 scales, pre/post transpose), 16th swing.
- Pattern and scene changes are queued to the next global bar, so everything stays in time.
- Track mute and solo mode.
- Syncs to the host transport (tempo, position, loop jumps). Patterns are placed correctly when you start mid-song.
- Per-instrument output: **Ableton (host)** or **direct to a MIDI interface port** on the instrument's channel.

Note names follow the hardware manual convention: MIDI note 0 = C 0, so note 60 = C 5 (Ableton calls it C3).

## Install in Ableton Live (Windows)

1. Download `OrbitSequencer-Windows.zip` from the repo's **Releases** page (release "latest" is rebuilt on every
   change to `main`) and unzip it.
2. Copy the folder `Orbit Sequencer.vst3` into `C:\Program Files\Common Files\VST3\`.
3. In Live: Options → Preferences → Plug-Ins. Turn on **Use VST3 Plug-in System Folders**, then click **Rescan**.
4. Find **Orbit Sequencer** under Plug-ins → Orbit Audio. Drop it on an empty **MIDI track**.
5. Press play in Live. The plugin follows Live's tempo and position.

### Getting MIDI out

**Option A – drive hardware synths directly (recommended for many synths).**
On the INSTR page, set each instrument's PORT to your MIDI interface output and its channel.
One plugin instance can then play all 16 tracks to different synths and channels.
If a port shows *busy*, open Live → Preferences → Link, Tempo & MIDI and switch **Track** off for that output port
(Windows MIDI ports can usually be opened by only one program). Use DIRECT OUT DELAY to line the
synths up with Live's audio (start with your audio buffer latency, e.g. 10–20 ms).

**Option B – through Live (soft synths, or one hardware synth per track).**
Leave PORT on *Ableton (host)*. Create another MIDI track, set **MIDI From** to the track holding Orbit Sequencer,
choose *Orbit Sequencer* in the second menu, and set Monitor to **In**. Put a synth on that track, or set its
MIDI To to your hardware. Note: Live merges MIDI channels when routing between tracks, so for several different
synths through Live use one Orbit Sequencer instance per destination, or use Option A.

## Using it

- **TRACKS** (F1): assign an instrument to each track, click a slot to create/select a pattern (right-click for copy/paste/clear).
  The 16 keys mute/unmute tracks (shift = solo), the knobs pick the pattern per track, click a knob to make it the edit track.
- **PATTERN** (F2): edit the edit track's pattern. P3: choose a row (NOTE, VELO, LENGTH, DELAY, AUX A–D); the knobs edit
  that row per step and the keys toggle gates (or TIE / SKIP / X from the left panel, or aux on/off on aux rows).
  CK: add note rows, click the grid or keys to add/mute notes, alt-click to delete; knobs edit velocity/length/delay.
- **SCENES** (F3): save the current patterns and mutes as a scene, recall scenes (switch at the next global bar).
- **INSTR** (F4): create instruments, set port, channel, no-transpose / no-FTS, default note and default pattern type.
- Up/Down arrows change the edit track. In the standalone app, RUN or space starts the internal clock.

Everything is saved inside your Live set.

## Building

Requires CMake ≥ 3.22 and a C++17 compiler. JUCE 8 is fetched automatically (or pass `-DJUCE_DIR=/path/to/JUCE`).

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release      # engine unit tests
```

The GitHub Actions workflow builds the Windows VST3 on every push to `main` and publishes the zip to the `latest` release (and to a matching release for `v*` tags).

Layout: `src/engine` is the sequencer (plain C++, no JUCE, unit tested in `tests/EngineTests.cpp`);
`src/plugin` is the JUCE plugin and UI; `tests/HostTest.cpp` loads the built VST3 like a DAW and checks its MIDI output.

## License note

JUCE is used under its own licence terms (JUCE 8: free personal/starter licence or AGPLv3). Check those terms before distributing builds.
