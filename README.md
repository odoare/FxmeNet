<p align="center">
  <img src="doc/FxmeNetLogo3.png" alt="FxmeNet logo" width="360">
</p>

# FxmeNet

FxmeNet lets your DAW run its effects and instruments on another computer. In
the DAW you insert one plugin, **FxmeNet** on an audio track or **FxmeNet
Instrument** on an instrument track (VST3, AU on macOS). Behind it, a chain of
VST3 plugins runs on a **server** (`fxmenet-server`) on the same local network.
The audio and MIDI go to the server and the audio comes back; the DAW sees one
ordinary plugin and compensates the latency it reports.

Use it when a session with many heavy plugins exhausts the CPU of the computer
that runs the DAW. In our tests, 24 tracks with 17 plugins each used 75 % of the
client's processor when processed locally, and just a few percent through FxmeNet
(the necessary calculations to send audio back and forth on the network).

Made by [FX-Mechanics](https://fx-mechanics.com).

![The FxmeNet plugin in a DAW: the server's plugin list, the chain, and the routing between the plugins](doc/img/fxme-net-routing-screen.png)

## Why FxmeNet exists

- Reaper once offered something similar directly in its distribution. It was removed, and I missed it.
- The [AudioGridder](https://github.com/apohl79/audiogridder) project exists and is
  a fine one, but it has a different philosophy. I needed something more
  reliable, which does not have to send video streams of the plugin windows over
  the network: FxmeNet opens each plugin's own editor on the client instead, and
  only audio and control data travel.
- Something for the open source world: Commercial companies such as Waves or
  UAD offer ways to run effects on dedicated hardware. I wanted to offer
  something similar, using a simple computer system.

## What it does

- **Native editors.** If a plugin is installed on the client too, its own editor
  opens locally and stays in step with the server's copy. Plugins made for
  FxmeNet also show their real meters and analysers. Others get a generic panel
  of sliders.
- **Chains and routing.** Each plugin instance in the DAW is one session on the
  server, with its own chain, a routing patchbay and latency compensation.
- **Latency against reliability.** Audio travels in blocks of N samples (32 to
  1024) over UDP, and each reply has D blocks (1 to 8) to come back. A late block
  is concealed with a short fade. The added latency is about N × D samples.
- **Instruments.** FxmeNet Instrument plays the server's synthesizers and
  samplers from the track's MIDI, followed by effects in the same chain.
- **Playing without the server.** The chain can play on the DAW's computer with
  the plugins installed there, by choice (Local) or automatically while the
  server is lost (Auto), with the same latency so that tracks keep their
  timing.
- **JSFX scripts.** REAPER's JSFX effects, from this computer's REAPER folder or
  your own, run in the server's chain like plugins, with their sliders and their
  own display. REAPER is not needed.
- **Monitoring.** `fxmenet-top` is a terminal program that shows sessions, CPU,
  network and the server log, and manages the server's plugin folders (Linux,
  macOS and Windows).


Please note:

- Even if the addedlatency stays small, this system is not for live playing. Expect a few milliseconds at best.
  It is however perfect for mixing and production.
- This is for a local network you control. The traffic is not encrypted and there is no
  password...
- Instruments are played with the chain's latency: fine for MIDI tracks played back (the DAW
  compensates it), late when playing live. Synthesizers' own on-screen keyboards do not sound
  (use a MIDI track or controller), and samplers need their sample libraries on the server.

## Requirements

- **Server:** a computer with spare CPU and a wired network. Linux is the
  reference platform (tested on Ubuntu 24.04).
- **Client:** a DAW that hosts VST3 (or AU on macOS), on Windows, macOS or Linux.
  The tests used Reaper on Windows.
- **Network:** wired gigabit. A stereo track at 44.1 kHz uses about 3 Mbit/s in
  each direction. The firewall must allow UDP 54320 and 54321, and TCP 54322.

## Install

Download the files for your system from the
[Releases](https://github.com/odoare/FxmeNet/releases) page.

| System  | Installer                                   | Without installer                    |
| ------- | ------------------------------------------- | ------------------------------------ |
| Windows | `FxmeNet-X.Y.Z-Windows-Setup.exe`           | `FxmeNet-X.Y.Z-Windows-x86_64.zip`   |
| macOS   | `FxmeNet-X.Y.Z-macOS.pkg`                   | `FxmeNet-X.Y.Z-macOS-universal.zip`  |
| Linux   | `fxmenet_X.Y.Z_amd64.deb`                   | `FxmeNet-X.Y.Z-Linux-x86_64.tar.gz` (run `./install.sh`) |

Each installs both plugins, **FxmeNet** and **FxmeNet Instrument**, with the
server and `fxmenet-top` (the Windows and macOS installers let you choose the
parts). The installers are not signed and, on macOS, not notarized, so the system may
warn you the first time. The Audio Unit has not been tested yet. The PDF manual
is installed with the programs.

## Quick start

1. Install the server on the processing computer, and the plugins on the DAW
   computer (they can be the same machine).
2. Install the VST3 effects and instruments you want on the server.
3. Start the server: `fxmenet-server`
4. In the DAW, add **FxmeNet** to a track (or **FxmeNet Instrument** to an instrument track), click **Find**, choose the server,
   click **Connect**, then add plugins from the server's list.

## Build from source

You need a C++17 compiler and CMake 3.22 or newer. JUCE and FxmeTools are fetched
at the versions pinned in `cmake/Dependencies.cmake` (or taken from sibling
clones, unless you pass `-DFXME_USE_SIBLINGS=OFF`).

```
cmake -S . -B build
cmake --build build --target FxmeNetServer -j2
cmake --build build --target FxmeNetPlugin_VST3 -j2
cmake --build build --target FxmeNetInstrument_VST3 -j2
cmake --build build --target FxmeNetTop -j2
```

## Tested plugins

From the most to the least compatible. A plugin installed on the client too
shows its own editor there, kept in step with the server's copy (tier 1). A
plugin made for FxmeNet also shows its real meters and analysers (tier 2).

In general, any VST3 plugin whose editor has only controls (knobs, sliders, buttons, menus, and no
meters, spectra or other displays of the audio) works fully, without modification. The lists below
are the plugins tried so far.

### Fully compatible, made for FxmeNet (tier 2)

- [FxmeFX](https://github.com/odoare/FxmeFX): a series of 19 plugins (compressor, equalizer, tube,
  transient shaper, delay, reverbs, cabinet, limiter, gate, de-esser, neural amp modeller, and more).
- [Stairwell to Heaven](https://github.com/odoare/StairwellToHeaven): a versatile reverberation, with
  fancy shimmer features (not publicly released yet, coming soon).
- [AmbiRR2](https://github.com/odoare/AmbiRR2): a virtual room simulator with up to 16 virtual sources
  in space, for physically and sonically correct scenes.
- [ModalDish](https://github.com/odoare/ModalDish): a plate modelled by finite elements, played as an
  instrument or used as an effect. Strikes on its plate in the editor play on the server.

More to come.

### Fully compatible, monitoring through parameters (tier 1)

These plugins send their meters as plugin parameters, so their editors show them as on the server.

- [ZAM plugins](https://zamaudio.com/).

### Working, without monitoring animations (tier 1)

Sound and controls work, but meters, oscilloscopes and spectrum displays stay still, since they are
drawn from audio the client's copy never processes.

- [IEM Plug-in Suite](https://plugins.iem.at/): the ambisonic plugins work, at any order (choose
  their channel count in the Parameters tab or on their box in the Routing tab: 16 channels for
  order 3). The visualisers (EnergyVisualizer and the like) stay still.

### Instruments (FxmeNet Instrument)

- **Neckobi**: plays from the track's MIDI, no problem found.

### Not compatible

- **plugdata**: a message sent in the patch (a number into the inlet of `[*~ 1]`, for example) never
  reaches the server, since it is neither a parameter nor part of the saved patch. Each edit of the
  patch also reloads it whole on the server.
- **Native Instruments FM8 and Reaktor 6** (Windows): they fail to load on the server
  (`cannot resolve resource: application_ENG`), and Reaktor makes the server crash.

Any feedback on other plugins is welcome. To make your own plugin compatible, see the developer
chapter of the manual.

## Documentation

The user manual is a LaTeX project in [`doc/manual`](doc/manual) that builds a
PDF and an HTML version (`make pdf`, `make html`). Design and protocol notes are
in [`doc`](doc): `architecture.md`, `protocol.md`, `routing.md`.

## Feedback

This is a first release. More testing is planned, and feedback is welcome,
especially on performance on other systems, on the Audio Unit, and on running the
server as a service. Please open an issue on GitHub.

The manual was written with the help of Claude, an AI assistant made by
Anthropic.

## License

AGPL-3.0-or-later, or a commercial license from FX-Mechanics
(`AGPL-3.0-or-later OR LicenseRef-FXME-Commercial`).
