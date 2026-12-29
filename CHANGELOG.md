# Changelog

All notable changes to FxmeNet (the FxmeNet and FxmeNet Instrument plugins,
`fxmenet-server` and `fxmenet-top`). The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/).

To release: rename `[Unreleased]` to `[X.Y.Z] - YYYY-MM-DD`, start a new empty
`[Unreleased]` above it, commit, then tag `vX.Y.Z`. The release workflow
publishes that section as the release notes, and stops before building if the
tag has no section here (`.github/changelog-notes.sh`).

## [Unreleased]

### Added

- **GUI size.** The gear in the top bar sets the size of the window, from
  50 to 200 % in steps of 10. It is saved for this computer and applies to
  every open FxmeNet window at once. A plugin's own editor shown in the
  *Parameters* tab keeps its size (it is built again at the new scale); a
  JSFX display is scaled with the rest.
- **Parameter names that change.** When a plugin renames its parameters, as
  Meme Player does with the macros of each preset, the automation parameters
  in the DAW, the *Mapping* tab and the generic controls take the new names,
  on the server and in local play. The client and the server must both be
  updated.

## [0.5.0]

### Added

- **Chain files.** A *File* menu in the CHAIN header saves the chain to a
  `.fxmechain` file and loads one in its place (after a confirmation when the
  chain is not empty). The file holds each plugin with its settings, channel
  counts and bypass, JSFX scripts with their files, the routing with its
  options, and the automation mapping; the stream settings, the server and
  *Processing* stay the instance's. Files go to `Documents/FxmeNet Chains` by
  default, and the last folder used is remembered.
- **Importing REAPER FX chains.** *File*, *Import REAPER chain...* replaces
  the chain with a `.RfxChain` file's (REAPER's FXChains folder is offered
  when found):
  - VST3 plugins with their settings and bypass, found by their id on the
    server (or on this computer in Local); one that is missing stays in the
    chain, passed through;
  - JSFX scripts, from the JSFX folders or REAPER's Effects folder, with
    their sliders and saved data;
  - REAPER's pin connector (VST3 pin headers and JSFX pin maps) as routing,
    applied once the plugins are loaded: only the pins that differ from the
    default routing become manual (a plain serial chain stays on the
    default), sidechains included;
  - a report of what is left out: VST2, AU and CLAP plugins, REAPER's
    modulation, wet amount and other settings, connections to pins FxmeNet
    does not have.
  Writing `.RfxChain` files will follow (doc/chain-files-plan.md).
- **Two more kinds of telemetry for FxmeNet-aware plugins** (FxmeTools,
  first used by Camshaft): stereo taps, for scopes and vectorscopes, and
  blocks of up to 16384 floats in one channel, for displays with many values
  (voice ranges, playheads, modulated knob positions). FxmeNet carries
  telemetry to the plugin's editor as it is, so nothing changes on its side;
  `fxmenet-wavclient` lists the new channels in its telemetry summary. A
  plugin built with an older FxmeTools is unaffected. FxmeTools is pinned at
  `3fc3820`.
- `FxmeNetReaperTests`: REAPER chain files read on three chains saved by
  REAPER (`doc/chain1` to `chain3.RfxChain`).
- **Narrower plugin lists.** The *<<* button, right of the CHAIN title,
  narrows the server's plugins and the chain to the plugins' names, leaving
  more room to the tabs (*>>* widens them again; kept on this computer).
- The plugin filter also matches the vendor: `iem` lists the IEM plugins.
- The README lists the IEM Plug-in Suite (ambisonics at any order, its
  visualisers stay still) and ModalDish among the tested plugins, and says
  that any plugin whose editor has only controls works without change.

### Changed

- Built with JUCE 9.0.5 (was 9.0.4).
- The Auto options of the Settings tab (*Back to the server by itself*,
  *Local copies loaded in advance*) are green toggle buttons, like the
  others.
- The manual is brought up to date with 0.4.0 (playing without the server,
  editor events, the server's MIDI figures in its log).

### Fixed

- The Linux programs and plugins did not start on Ubuntu 24.04
  (`GLIBC_2.43 not found`): they were built on the newest Ubuntu. They are
  now built on Ubuntu 24.04 and run on systems with glibc 2.39 or later;
  the .deb says so in its dependencies.
- In local play, changing a plugin's channel count did not update its pins:
  the Routing box, the *in* and *out* lists and the local chain's routing
  kept the old count when the slot's buses came from the project or from the
  server.
- A plugin's own editor (VST3) stayed in place when the plugin lists were
  narrowed or widened.
- The status line stayed on "Loading the chain on the server" after the
  chain was replaced while connected (a chain file or REAPER chain loaded, a
  project reloaded), although the chain was loaded.
- The manual said the audio passes through while the plugin is not
  connected; the track is silent.

## [0.4.0] - 2026-11-27

Client and server must be updated together: this version adds protocol
messages (`SLOT_LAYOUT`, `SLOT_EVENTS`) that a 0.3.0 server does not know.

### Added

- **Playing without the server.** A new *Processing* setting (Settings tab):
  - *Server*: as before.
  - *Local*: the chain plays on the DAW's computer with the plugins installed
    there, and FxmeNet does not connect.
  - *Auto*: the chain plays on the server, and locally while the server is
    lost (the session down for two seconds, or the server silent while audio
    is sent). It goes back to the server, with a crossfade of about 50 ms,
    once the server has stayed back for three seconds. That happens by itself
    or on *Back to the server*.
  - The latency the DAW sees does not change, so tracks keep their timing.
  - Each plugin plays through its local copy, the one that shows its editor.
    A plugin missing on this computer is passed through and counted in the
    status line.
  - JSFX scripts play locally too, with their display.
  - *Local copies loaded in advance* (on by default) keeps every copy
    loaded while the server plays, so the switch to local is immediate.
  - The statistics line shows the local load while the chain plays here.
  - The *Processing* setting is saved with the project.
- **Channel counts.** Plugins that accept several channel counts get *in* and
  *out* lists in their Parameters tab, and the same choice when you
  right-click their box in the Routing tab. Ambisonic plugins (IEM) take their
  order from it: 4 channels for order 1, 16 for order 3, up to 64. The choice
  is saved with the project, applied on the server and to the local copies,
  and the routing pins follow it. New protocol message `SLOT_LAYOUT`; the
  widths a plugin accepts are listed in `SLOT_READY`.
- **Events from a plugin's editor to the server.** FxmeNet-aware plugins
  built with FxmeTools' ABI 2 can send what their editor triggers that is
  neither a parameter nor state (a click on ModalDish's plate, its MIDI
  learn, its pickup meter) to their instance on the server. New protocol
  message `SLOT_EVENTS`. Plugins built against ABI 1 are unaffected.
- `FxmeNetLoopback` carries these events from the mirror to the source.
- `fxmenet-wavclient`: `--local` (the engine's local play, no server),
  `--return-test` (local play, then back to the server midway), `--layouts`
  and `--relayout` (main bus layouts).
- The manual covers playing without the server, channel counts and
  ambisonics, and exports made across a switch.

## [0.3.0] - 2026-11-25

## [0.2.1] - 2026-11-18

## [0.2.0] - 2026-11-17

## [0.1.0] - 2026-11-12

Releases up to 0.3.0 predate this file: their notes are on the
[releases page](https://github.com/odoare/FxmeNet/releases).

[Unreleased]: https://github.com/odoare/FxmeNet/compare/v0.4.0...HEAD
[0.4.0]: https://github.com/odoare/FxmeNet/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/odoare/FxmeNet/compare/v0.2.1...v0.3.0
[0.2.1]: https://github.com/odoare/FxmeNet/compare/v0.2.0...v0.2.1
[0.2.0]: https://github.com/odoare/FxmeNet/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/odoare/FxmeNet/releases/tag/v0.1.0
