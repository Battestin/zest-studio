<p align="center"><img src="packaging/icon.png" width="96" alt="Zest Studio icon"></p>

<h1 align="center">Zest Studio</h1>
<p align="center">A music studio for Windows and Linux: patterns, piano roll, playlist, mixer, recording and built-in plugins.</p>

<p align="center">
  <b>English</b> · <a href="README.pt-BR.md">Português (Brasil)</a>
</p>

<p align="center">
  <a href="https://github.com/Battestin/zest-studio/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/Battestin/zest-studio"></a>
  <a href="LICENSE"><img alt="License: AGPL-3.0" src="https://img.shields.io/badge/license-AGPL--3.0-blue"></a>
  <img alt="Platforms: Windows and Linux" src="https://img.shields.io/badge/platforms-Windows%20%7C%20Linux-lightgrey">
</p>

## Download

Get the installer from the [releases page](https://github.com/Battestin/zest-studio/releases/latest):

| System | File | How to install |
| --- | --- | --- |
| Windows 10 and 11 (64-bit) | `...-instalador.exe` | Open it and follow the steps. Windows may warn about an unknown publisher: "More info" → "Run anyway" |
| Windows, no install | `...-portatil.zip` | Unzip and open `Zest Studio.exe` |
| Ubuntu 22.04+, Debian 12+, Mint 21+ | `.deb` | `sudo apt install ./zest-studio_*.deb` |
| Other distributions | `.AppImage` | `chmod +x ZestStudio-*.AppImage`, then run it |

> The file names say `instalador` and `portatil` (Portuguese for "installer" and "portable").

## What it does

Zest Studio is an independent digital audio workstation with its own name, look and plugins. The interface is available in **English** and **Brazilian Portuguese** and follows your system language (change it in OPTIONS › Language).

**Composing**
- Channel Rack (F6), piano roll (F7), playlist (F5) and mixer (F9) in floating windows; several patterns; Pattern and Song modes.
- Piano roll with draw, paint, erase, mute, slice and select tools; quantize, humanize, flam, strum, arpeggiator, chord and scale detection, per-note chance, repeats and micro-timing.
- MIDI keyboard input with pitch bend, aftertouch, sustain pedal, mod wheel and MPE; import and export of `.mid` files.
- Automation of volume, pan, effect and instrument controls, with curves, LFOs, an envelope follower and four macros.
- Time signature and tempo changes (including gradual ramps) anywhere in the song.
- Performance mode: every pattern becomes a pad, with launch quantization, saved scenes and follow actions. In the playlist, clips placed before the Start marker are launched live and can be recorded into the song.

**Audio**
- Audio clips on the playlist with fades, crossfades, per-clip gain, tempo following, beat alignment and manual warp markers.
- Audio editor: zoom, trim, reverse, normalize, fades, loop points, slicing, time-stretch (with formant preservation) and pitch shift.
- Recording with count-in, punch-in/out, input monitoring and take comping.
- Sampler with ADSR, loop, slices, granular mode, filter and multisample.

**Mixer and effects**
- Master plus 500 inserts, 3-band EQ, up to 25 plugin slots per insert, sends, buses, sidechain and plugin delay compensation.
- Analyzer with spectrum, oscilloscope, RMS, stereo correlation and LUFS; an EQ drawn over the spectrum.
- 14 instruments (kick, snare, hi-hat, clap, tom, rim, cowbell, cymbal, synth, 808, FM, pluck, organ, sampler) and 35 effects: reverb, delay, compressors, multiband, limiter, maximizer, gate, de-esser, transient shaper, filter, parametric, graphic and dynamic EQ, distortion, saturator, amp, crusher, chorus, flanger, phaser, vibrato, tremolo, auto-pan, ring mod, pitch corrector, convolution reverb, vocoder, beat repeater and more.

**Plugins and connectivity**
- Hosts **VST3** and **CLAP** effects and instruments, each with its own plugin window, and an option to run every plugin in a separate process so a crash does not take the app down.
- Ableton Link, MIDI Clock and MIDI Timecode (MTC) in and out, ASIO on Windows and a sound-card latency measurement.
- Opens `.zest` projects from the web version of this project.

**Saving and exporting**
- Projects are saved as `.zestproj`, with samples inside, plus autosave.
- Export to WAV (16, 24 or 32-bit), FLAC, AIFF, OGG, MP3, M4A, MIDI and stems, or a `.zip` package with everything.

See [ROADMAP.md](ROADMAP.md) for the status of every planned feature.

## What's new in 0.10

- Choose a microphone on any mixer insert (Input), monitored through its effects
- **Zest Grand**, a sampled American grand piano
- FFmpeg comes with the installers: MP3 and M4A export just works

## What's new in 0.9

- Interface in English and Portuguese, following your system language (OPTIONS › Language)

## Build from source

The project has two parts:

- **`native/`**: the C++ version for Linux and Windows. This is the main product.
- **Repository root (`index.html`, `js/`)**: the original web version, kept as a reference.

### Engine and tests only (no GUI libraries)

```bash
cd native && make test
```

### Full app (CMake + JUCE)

The app needs [JUCE](https://juce.com) 9.0.7, [Ableton Link](https://github.com/Ableton/link) 4.1.1 and the [CLAP](https://github.com/free-audio/clap) headers in `native/external`:

```bash
git clone --depth 1 --branch 9.0.7 https://github.com/juce-framework/JUCE.git native/external/JUCE
git clone --depth 1 --branch Link-4.1.1 --recurse-submodules https://github.com/Ableton/link.git native/external/link
git clone --depth 1 --branch 1.2.7 https://github.com/free-audio/clap.git native/external/clap
```

On Linux, install the libraries first:

```bash
sudo apt-get install cmake libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libxi-dev libegl-dev libglu1-mesa-dev mesa-common-dev
```

Then, on Linux or Windows (with Visual Studio):

```bash
cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release
cmake --build native/build --config Release
ctest --test-dir native/build -C Release
```

Run it on Linux with:

```bash
"native/build/ZestStudio_artefacts/Release/Zest Studio"
```

MP3 and M4A export uses FFmpeg: the Windows installer, portable zip, AppImage and `.deb` all bring the same copy. Nothing to install by hand.

### Tests

`ctest` runs the engine, export, editing, UI (simulated clicks), VST3/CLAP and plugin-isolation tests. `"Zest Studio" --selftest` drives the real app window to check keyboard shortcuts.

## Web version

Plain JavaScript (Web Audio + Canvas), no dependencies and no build step:

```bash
node server.js
```

Then open http://localhost:5173.

## Current status and known limits

Everything in the roadmap is implemented, builds and passes its tests on Linux and Windows (GitHub Actions). Some parts have only been verified with simulated input or test plugins, not real hardware:

- MIDI devices and controllers, ASIO audio and the latency measurement.
- Third-party VST3 instruments and CLAP plugins (only four third-party VST3 effects and our own test plugins were used).
- Sound output on Windows, and Ableton Link between two machines.

Bug reports with the system and steps to reproduce are very welcome.

## Contributing and license

See [CONTRIBUTING.md](CONTRIBUTING.md). Licensed under [AGPL-3.0](LICENSE). Built with [JUCE](https://juce.com), [Ableton Link](https://github.com/Ableton/link) (GPL-2.0 or later), [CLAP](https://github.com/free-audio/clap) (MIT) and ASIO (GPL-3.0). The installers include [FFmpeg](https://ffmpeg.org) and [LAME](https://lame.sourceforge.io) (LGPL), and the Zest Grand piano uses the [University of Iowa Musical Instrument Samples](https://theremin.music.uiowa.edu/MISpiano.html) (Steinway model B, free to use). The interface uses the Open Sans, Share and Roboto Condensed (SIL OFL 1.1) and DejaVu Sans Mono (Bitstream Vera license) fonts. Zest Studio is an independent project and is not affiliated with Image-Line or any other DAW maker.
