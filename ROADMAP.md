# Zest Studio roadmap

[English](ROADMAP.md) · [Português (Brasil)](ROADMAP.pt-BR.md)

The feature list requested for the project, item by item, with the real status of each one.

- ✅ **Done**: the whole item works.
- 🟡 **Partial**: part of it works; the "Missing" column says what is left.
- ⬜ **Planned**: does not exist yet.

The [web parity checklist](#parity-with-the-web-version) at the end is complete. The priority now is the items below, following the [phases](#phases).

"Web" is the JavaScript version at the repository root. "Native" is the C++ version in `native/`, which is the direction of the project. The native version builds and passes its tests on Linux and Windows (GitHub Actions); nobody has listened to its sound on a real Windows machine yet.

**Summary of the 43 items: 43 done, 0 partial, 0 not started.**

## 1. Audio engine, sync and transport

| Item | Status | Today | Missing | Phase |
| --- | --- | --- | --- | --- |
| Transport control | ✅ | Web and native: play, pause, stop, recording notes from the keyboard, pattern loop. Native: loop a section of the song (drag on the playlist ruler), record the microphone in Song mode, punch-in/out on the marked section, input monitoring | — | — |
| Clock and tempo | ✅ | Web and native: BPM, metronome. Native: tap tempo, one-bar count-in before recording, three click sounds with volume | — | — |
| Time signatures | ✅ | Native: 2/4, 3/4, 4/4, 5/4, 6/8 and 7/8, changeable mid-song; tempo changes, instant or gradual (right-click the ruler) | — | — |
| External sync | ✅ | Native: Ableton Link (tempo, play and stop); send and follow MIDI Clock and MTC timecode (OPTIONS menu). Tested with a second simulated program on the same machine, not with real devices | — | — |
| Hardware management | ✅ | Native: driver, sample rate, buffer and input screen; ASIO on Windows; real sound-card latency measurement (OPTIONS menu), compensated in recordings. ASIO and the measurement were not tested on a real sound card. CoreAudio: out of scope | — | — |

## 2. Arrangement and timeline

| Item | Status | Today | Missing | Phase |
| --- | --- | --- | --- | --- |
| Tracks | ✅ | Web and native: pattern tracks and Master; audio and patterns on any track. Native: 500 tracks with name, color, size, solo and collapsible groups (right-click the header); audio tracks tied to a mixer insert and instrument tracks tied to a channel; several arrangements per project, which can be cloned and merged; MIDI output channel for an external device (ADD menu, not tested with a real device); a reverb return in the mixer | — | — |
| Clips and regions | ✅ | Web and native: insert, move, resize, delete, mute track. Native: nine tools (draw, paint, delete, mute, slip, slice, select, zoom, playback), focus on audio, automation or patterns, a clip picker, clip groups, and a menu on each clip to chop, stretch, reverse, merge, make unique and quantize; gain, pan and pitch per clip | — | — |
| Fades and crossfades | ✅ | Native: fade in and out with adjustable tension, dragged on the clip itself; overlapping audio on the same track crossfades by itself, or by hand | — | — |
| Grid and snap | ✅ | Web and native: piano roll snap, horizontal zoom. Native: 14 snap modes, from triplets to bars, events and markers; hold Alt to move freely; the wheel changes the zoom and the track height | — | — |
| Structure markers | ✅ | Native: name parts of the song on the ruler (right-click), drag them and jump between them; markers for time signature and key; markers that start, loop, skip or pause the playback, or turn recording on and off | — | — |

## 3. Performance mode

| Item | Status | Today | Missing | Phase |
| --- | --- | --- | --- | --- |
| Scene and clip matrix | ✅ | Native: one pad per pattern (VIEW → Performance mode); several play together; scenes saved in the project; an audio loop can play along with a pad; launch from the MIDI controller. The playlist has its own performance mode (TOOLS → Prepare for performance mode, Ctrl+P): clips before the Start marker are launched with the mouse, the typing keyboard or a MIDI pad, each track has its press, motion and sync settings, and launches can be recorded into the song | — | — |
| Launch quantization | ✅ | Native: immediately, on the beat, on the bar, every 2 or 4 bars, sample-accurate; own grid per pad; switch restarting or in legato | — | — |
| Follow actions | ✅ | Native: after some loops, repeat, next, previous, random or stop; own rule, loop count and chance per pad | — | — |

## 4. MIDI and piano roll

| Item | Status | Today | Missing | Phase |
| --- | --- | --- | --- | --- |
| Editing tools | ✅ | Web and native: pencil, brush, eraser, rectangle select, knife, mute. Native: glue (EDIT menu) and lasso (Alt+drag with the select tool) | — | — |
| Rhythmic manipulation | ✅ | Web and native: quantize start, swing. Native: quantize the end or only halfway, humanize, arpeggiator, strum, flam (EDIT menu) | — | — |
| Melodic and harmonic manipulation | ✅ | Web and native: transpose an octave. Native: build chords, invert, mirror, legato, highlight scales and snap notes to them, detect the scale and the name of the selected chord | — | — |
| Expression and controllers | ✅ | Web and native: velocity. Native: MIDI keyboard with held notes (recorded with the right length), pitch bend, aftertouch (volume), sustain pedal, mod wheel (vibrato), MPE (menu option), CC mappable to any knob; VST plugins receive the same messages. Tested with simulated messages, not with a physical controller; Zest Pluck does not follow the bend | — | — |
| Step sequencer | ✅ | Web and native: 16-step grid. Native: chance to play, repeats and micro-timing per note | — | — |

## 5. Audio editing

| Item | Status | Today | Missing | Phase |
| --- | --- | --- | --- | --- |
| Time-stretch and pitch-shift | ✅ | Native: change duration without changing pitch and pitch without changing duration, with an option that preserves the voice timbre (formants), in the audio editor; an audio clip follows the song BPM in real time | — | — |
| Warping and transients | ✅ | Native: finds the beats and stretches the audio so each one lands on the grid (1/4, 1/8 or 1/16); the markers can be dragged by hand on the clip | — | — |
| Sample editor | ✅ | Native: waveform with zoom, select a section, crop, delete, mute, reverse, normalize, volume, fades, trim silence, set loop, slice (one sound per key) | — | — |
| Take comping | ✅ | Native: recording over a looping section turns each pass into a take on a track; slice (Shift+click) and pick the best part of each with a double-click | — | — |

## 6. Mixer and routing

| Item | Status | Today | Missing | Phase |
| --- | --- | --- | --- | --- |
| Mixer channels | ✅ | Web and native: volume, mute, pan, EQ. Native: 500 inserts (16 in a new project) in 8 layouts, docked left, middle or right; several at once, groups, separators, track states; solo, lock, phase, swapped sides, stereo separation and manual delay on every track; inspector with the input, effects and equalizer; audio recorded from any point of the track | — | — |
| Flexible routing | ✅ | Native: any track sends to any number of others, each with its own level, loops blocked; cables on screen; submix and return from the menu; export a stem per bus or per track | — | — |
| Sidechain | ✅ | Native: the compressor and gate can react to another insert, also in exported stems | — | — |
| Plugin delay compensation (PDC) | ✅ | Native: the mixer aligns the paths by the delay each effect reports (Zest Maximizer, Convolver and VST plugins), including the sidechain signal | — | — |
| Visual metering | ✅ | Peak meter. Native: analyzer for the Master or any insert with spectrum, oscilloscope, RMS, stereo correlation and LUFS (now, 3 s and whole song) | — | — |

## 7. Automation and modulation

| Item | Status | Today | Missing | Phase |
| --- | --- | --- | --- | --- |
| Automation clips | ✅ | Native: automation of volume, pan, effect and instrument controls; 13 shapes between the points, with tension; playlist clips that can be moved, copied, sliced and merged; flip, scale, normalize and smooth the points; tempo is automated on the ruler (instant or gradual). In the sampler, an automated filter applies from the next note | — | — |
| Built-in modulators | ✅ | Native: live LFO (also in Pattern mode), follower of a channel's volume, waves generated in automation and 4 macros that move several controls at once (VIEW › Macros) | — | — |
| MIDI learn | ✅ | Native: right-click any knob or fader to bind a controller knob, with adjustable minimum and maximum; saved in the project | — | — |

## 8. Instruments

| Item | Status | Today | Missing | Phase |
| --- | --- | --- | --- | --- |
| Sampler | ✅ | Web and native: plays a file at several pitches. Native: play whole, follow the note (ADSR), loop, slices, granular, filter and multisample (several files, each on its own note range, in the audio editor) | — | — |
| Subtractive / wavetable synth | ✅ | 2 oscillators, ADSR. Native: wavetable, up to 7-voice unison, noise, low-pass, high-pass or band-pass filter, filter envelope and an LFO assignable to filter, pitch, volume or wavetable | — | — |
| FM / additive / granular | ✅ | FM, additive organ with adjustable harmonics and granular sampler (native) | — | — |

## 9. Effects

| Item | Status | Today | Missing | Phase |
| --- | --- | --- | --- | --- |
| Dynamics | ✅ | Web and native: compressor, limiter. Native: gate, FET/optical compressor, look-ahead maximizer, de-esser, multiband, transient shaper | — | — |
| EQ and filter | ✅ | 3-band EQ and filter. Native: parametric EQ, 8-band graphic EQ, dynamic EQ, auto-wah; each channel's EQ drawn over the spectrum, with draggable points | — | — |
| Space and time | ✅ | Reverb and delay. Native: ping-pong, tape delay; convolution reverb with an environment loaded from a file | — | — |
| Modulation and saturation | ✅ | Web and native: chorus, flanger, phaser, tremolo, auto-pan, distortion, crusher. Native: vibrato, ring mod, saturator, amplifier | — | — |
| Correction and utilities | ✅ | Native: gain, stereo width and mono (Zest Utility), pitch corrector, phase inversion and alignment, test signal generator, vocoder and beat repeater | — | — |
| MIDI effects | ✅ | Native, per channel and without changing the written notes: automatic chord, arpeggiator, scale lock, note echo and random velocity variation | — | — |
| Chord progressions | ✅ | Native (Alt+P in the piano roll): generates progressions in any key, reworks or analyses what is already there, presets, rhythms, typed or played chords, inversions, voicings, passing chords and performance patterns (arpeggio, chop, humanize, bass line) | — | — |

## 10. Library, export and ecosystem

| Item | Status | Today | Missing | Phase |
| --- | --- | --- | --- | --- |
| File browser | ✅ | Web and native: list of instruments, effects and samples. Native: tabs with a folder tree (current project with its history, plugins, presets, your folders), search, favorites, your own tags, three layouts, waveform preview at the song tempo, drag onto the playlist, channels, piano roll or mixer; Alt+F1 searches any command | — | — |
| Plugin hosting | ✅ | Native: VST3 and CLAP effects and instruments, each with the plugin's own window inside the app, settings saved in the project. Option to run every plugin in a separate process (OPTIONS; off by default): if one crashes, the app keeps running. VST3 tested on Linux with the 4 Dragonfly Reverb plugins; VST3 instruments, CLAP (including its window) and isolation only with our own test plugins. AU: out of scope | — | 6 |
| Export | ✅ | Native: WAV, FLAC, AIFF, MP3 and M4A (FFmpeg included), OGG, MIDI, several at once and without freezing the window; 16/24/32 bits; mono; dithering; resampling quality; markers, loops and tempo inside the WAV; stems per channel, mixer track or playlist track; whole song | — | — |
| Project management | ✅ | Web and native: save, open, undo, autosave, samples inside the project; export a .zip package with project, song, MIDI and audio | — | — |

## Phases

1. **Native base** (testable without a UI): parameters adjustable in real time; mixer graph with sends, buses, sidechain and PDC; timeline with tempo and time-signature map; project model with undo.
2. **Complete native interface** ✅: piano roll, playlist and mixer at the level of the web version.
3. **Audio**: sampler, audio clips, recording, editor, fades, time-stretch.
4. **Composition**: automation, modulators, MIDI input, piano roll tools, performance mode.
5. **Sound and library**: instruments, effects, meters, browser.
6. **Ecosystem**: external plugins, ASIO, external sync.

The built-in effects' parameters can already change while the music plays, without recreating the effect. Automation and modulators are built on top of that.

## Engineering requirements

| Requirement | Status in the native version |
| --- | --- |
| Modern C++, no garbage collection | ✅ C++17 |
| No allocation, lock or disk access on the audio thread | ✅ A test counts allocations in `process()`: zero |
| Lock-free communication between UI and audio | ✅ Single-producer single-consumer ring queue |
| Alias-free oscillators | 🟡 PolyBLEP oscillators; no oversampling in the distortion yet |
| Digital filters | 🟡 Biquads (RBJ); no FIR |
| Parameter smoothing and denormals | 🟡 Volume and pan smoothed, denormals flushed; the rest is not smoothed yet |
| Sample interpolation (cubic, sinc) | ✅ (cubic, in the native version) |
| FFT / STFT | 🟡 Own radix-2 FFT for analysis; no STFT engine |
| Multi-core processing | ⬜ |
| Drivers | 🟡 Through JUCE. ALSA tested; JACK and WASAPI not |
| MIDI 2.0 and MPE | 🟡 MPE per-note pitch bend (tested with simulated messages); no MIDI 2.0 |
| Undo/redo and serialization | 🟡 Project as JSON; undo with project copies (100 levels) |

## Parity with the web version

**46 of 46 done.** Everything the browser version does, line by line. An item is only ticked when it works in the C++ app.

### Windows and piano roll

- [x] Internal windows: drag, resize, close, bring to front
- [x] F5 Playlist, F6 Channel Rack, F7 piano roll, F9 mixer
- [x] Maximize window; Esc closes the active window
- [x] Piano roll: draw, paint, erase, mute, slice, select (P B D T C E)
- [x] Right-click erases; right edge resizes; Shift+drag duplicates
- [x] Snap (1/4, 1/2, step, beat, bar) and last note length remembered
- [x] Velocity lane
- [x] Ctrl+A, C, X, V, B, Q; Ctrl+arrows transpose an octave; Delete
- [x] Ctrl+wheel zooms; side keyboard plays the note; clicking the ruler moves the position
- [x] Playback cursor

### Channel Rack

- [x] Steps: turn on, turn off, paint by dragging
- [x] Mute channel; select channel; open in piano roll (♪ or right-click)
- [x] Solo (Ctrl+click)
- [x] Volume and pan knobs per channel; insert number
- [x] Add and delete channels (in C++, the last channel cannot be deleted)
- [x] Channel settings window (name, color, instrument parameters)

### Instruments

- [x] Kick, snare, hi-hat, clap
- [x] Synth (oscillators, filter, ADSR)
- [x] 808 available on screen
- [x] FM and Pluck
- [x] Sampler: import audio, drag files onto the window

### Patterns and playlist

- [x] Several patterns: create, clone, rename, switch (F4, F2, + and -)
- [x] Playlist: insert, move, resize and delete clips; mute tracks
- [x] Pattern / Song mode (L)

### Mixer and effects

- [x] Master + inserts with volume and meter
- [x] Pan, mute, insert name
- [x] 3-band EQ on screen
- [x] 25 plugin slots per insert: add, turn on, reorder, remove, adjust
- [x] Effects: reverb, delay, filter and distortion on screen
- [x] Effects: compressor, limiter, crusher, chorus, flanger, phaser, tremolo, auto-pan

### Transport, project and interface

- [x] Play, stop, BPM, position
- [x] Undo and redo (Ctrl+Z, Ctrl+Y)
- [x] Save, open, export
- [x] Pause
- [x] Master volume, pitch and swing
- [x] Play the computer keyboard as a piano (Ctrl+T)
- [x] Record what is played on the keyboard
- [x] New project (with confirmation)
- [x] Export the whole song (in Song mode)
- [x] Drag a project file onto the window to open it
- [x] Metronome (Ctrl+M)
- [x] Autosave and a warning when closing without saving
- [x] Side browser (Alt+F8)
- [x] Menus on top and shortcuts window (F1)
- [x] Access letters in menus and a "Manage shortcuts" window (F1): search, rebind keys, see conflicts and keep presets
- [x] Hint bar
- [x] Open `.zest` projects from the web version
