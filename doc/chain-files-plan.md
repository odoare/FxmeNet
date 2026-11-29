# Saving and loading a chain in a file: design and plan (draft)

Written 2026-11-28, at the user's request: save the chain of an FxmeNet
instance to a file and load it into another, ideally in REAPER's format
(`.RfxChain`, doc/RfxChain_doc.md), so that chains move between REAPER and
FxmeNet. The condition for full compatibility: FxmeNet's routing must be
expressible in REAPER's. This document checks that, then proposes a plan.

## The two routing models

**REAPER: a bus of track channels, in series.** A track has N channels (up
to 128). Each plugin, in turn, reads and writes them through its pin
connector: an input pin receives the sum of the track channels in its mask,
an output pin writes to the track channels in its mask (several: copies).
Channels no output pin writes pass through unchanged, and a channel an
output pin writes is replaced, not mixed with what it held. A bypassed
plugin leaves every channel as it is. The masks are in each plugin's state
header (doc/RfxChain_doc.md, "Pin mappings").

**FxmeNet: a graph.** Inputs, the slots in chain order, Outputs. Any output
pin (of Inputs or of a slot above) may feed any input pin below, an output
may feed several inputs, several sources on one input are summed (on a
slot's input and on Outputs alike), parallel paths are aligned in time, and
a bypassed slot passes its input channel i to its output i. Default rule and
options (around, extra outputs) generate connections; aux buses are enabled
only when connected. The instance has 1 to 64 channels.

## REAPER into FxmeNet: always possible

Reading a chain is a simulation of REAPER's bus. Keep, for each track
channel, the set of output pins that last wrote it (Inputs' channel c at the
start). For each plugin in order: each input pin is connected to the
sources held by the channels of its mask (several: summed, as FxmeNet does);
then each channel in an output pin's mask now holds that pin (several pins
on one channel: both, summed). At the end, Outputs' channel c is connected
to what channel c holds.

Every REAPER chain becomes an FxmeNet routing that sounds the same, with
three differences to state:

- **Width.** A REAPER track may have up to 128 channels, an FxmeNet
  instance 64, and the extra channels a chain uses as "wires" need not be
  the instance's: only Inputs and Outputs take the instance's channels, the
  rest becomes connections. Refused only when a pin's mask needs channels
  above 64 (rare).
- **Bypass.** A bypassed plugin in REAPER leaves the bus untouched; in
  FxmeNet it passes input i to output i. They differ when its pins are
  mapped to other channels. On loading, a bypassed plugin whose mapping is
  not "pin i to channel i" keeps its bypass and gets a warning.
- **Delay compensation of parallel paths.** FxmeNet aligns the paths that
  meet; REAPER's behaviour for channels that go around a plugin with
  latency must be checked (to test in REAPER: a parallel path around a
  linear-phase EQ). If REAPER does not align them, FxmeNet's result is the
  "better" one, not the same one.

The chain's channel count (`REQUIRED_CHANNELS`) suggests the instance's
width; the instance keeps the DAW track's own (a mismatch is reported).

## FxmeNet into REAPER: mostly, not always

Writing is channel allocation: every output pin that something below uses
needs a track channel that keeps it until its last use. Slot outputs can go
to any free channel, and an output pin's mask may hold several channels
(it writes copies), so most graphs are expressible, with extra track
channels as wires (`REQUIRED_CHANNELS` above the instance's width; REAPER
then widens the track). The fixed points are the DAW's: Inputs are in
channels 1 to I at the start, Outputs must be in channels 1 to O at the end.
That leaves three cases REAPER cannot express without a utility plugin:

1. **Outputs summing several slots.** Outputs' channel c fed by two
   different slots (parallel paths mixed only at the end). REAPER replaces a
   channel, it does not add to it. (Several pins of one slot on one output
   are fine: REAPER sums pins mapped to the same channel.) Feeding a slot's
   input from several slots is fine too: an input pin sums its channels.
2. **A DAW input moved or kept too long.** An Input connected straight to
   another Output (input 1 to output 2), or a DAW input still needed by a
   slot after the slot that produces that Output channel has written it:
   nothing in REAPER copies a channel without a plugin.
3. **Bypass,** as above: the exported chain sounds different when a
   bypassed slot's pins are not mapped one to one.

Possible remedies, in order of preference: tell the user which connection
cannot be exported and export the rest; or insert REAPER's own JS utilities
(a channel mixer such as `JS: utility/channel_router`, which every REAPER
has) where a copy or a sum is needed. The second makes every graph
exportable but adds plugins the user did not put there; to decide.

**What REAPER cannot hold of FxmeNet's state:** the automation mapping
(256 entries), the routing options (around, extra outputs), the per-slot
channel-count keys (REAPER keeps only the number of pins, which gives the
count), and a JSFX script's packed files (REAPER finds scripts in its own
Effects folder). See "Two formats" below.

## The plugins' state

- **VST3.** REAPER and JUCE keep the same two states (the component's and
  the controller's), in different wrappings (`VC2!` for REAPER, an XML
  `VST3PluginState` for JUCE). Conversion both ways without loading the
  plugin, on the client. The slot's state on the server is JUCE's, so
  export needs no server round trip beyond what the client already holds.
- **Identity.** The `<VST` line's GUID identifies a VST3 exactly; JUCE's
  `uniqueId` is computed from it (`getHashForRange (getNormalisedTUID)`), so
  the server's catalog entry is found without ambiguity. Name and vendor
  are kept for messages.
- **JSFX.** `<JS path "name">`, its 64 slider values and `JS_SER` (the
  @serialize data) map to FxmeNet's JSFX slot: the script is looked up in
  the client's JSFX folders by that relative path, as REAPER does. To check:
  that the JSFX engine's serialized data has REAPER's layout (same EEL2
  semantics, so likely).
- **Not hosted by FxmeNet:** VST2, AU, CLAP, LV2, DX, video. On loading,
  each is reported and its place in the routing passed through (as a
  missing plugin is now), so the rest still works.
- **Ignored on loading, reported once:** envelopes and parameter modulation
  (`PROGRAMENV`, `PLINK`, `LFO...`), `WET` (could map to nothing in
  FxmeNet; a warning when not 1), `PARM_TCP`, `PARMALIAS`, comments,
  REAPER 7's "run in parallel with the previous FX" (where it is stored is
  to find, by saving such a chain in REAPER: it changes the routing, so it
  must be either translated or refused, not ignored).

## Two formats

The challenge to the idea: `.RfxChain` cannot hold all of an FxmeNet chain
(mapping, options, JSFX files, layout keys), and not every FxmeNet routing
fits it. Making it FxmeNet's only chain format would either lose things or
force REAPER-only restrictions on the routing. And it helps REAPER users
only; other DAWs' chain formats are closed.

Proposed:

- **A native format, `.fxmechain`**: the chain part of the instance's own
  saved state (slots with state, routing, options, layout keys, mapping,
  JSFX packs), the XML the project already stores. Complete by
  construction, cheap to write, and the default for Save.
- **`.RfxChain` import and export**, as a converter with a report:
  - Import (the valuable direction: take a chain built in REAPER and run
    it on the server) is complete for VST3 and JSFX, as shown above.
  - Export writes what REAPER can hold and lists what it could not
    (connections of cases 1 to 3, the mapping, plugins REAPER would not
    find). A chain exported then imported again must give the same
    routing when nothing was reported.

To check before relying on it: whether REAPER ignores unknown lines in a
chain file. If it does, the FxmeNet extras could ride in the `.RfxChain`
too (one format, still openable in REAPER); it must not be assumed.

## Interface

In the CHAIN header, a menu (or two buttons): **Load chain...**, **Save
chain...**, the file chooser offering both formats. Load replaces the chain
(after a confirmation when it is not empty) or appends it (an option of the
menu: "Add chain..."); the report (missing plugins, ignored entries,
connections not exported) appears in a dialog and in the status line. The
default folder: FxmeNet's own, with a shortcut to REAPER's `FXChains`
folder when it exists.

## Phases

State (2026-11-28): phase 1 written. The chain's part of the state
(`writeChain` / `readChain` in PluginProcessor.cpp: slots with state,
layout keys, bypass and buses, the routing pins and options, the mapping)
is shared by the project's state and the chain file; `saveChain` /
`loadChain` write and read `FxmeNetChain` XML (`chainVersion` 1, the
variant). A `File` menu in the CHAIN header (Load, Save; Load replaces,
after a confirmation when the chain is not empty). Not tested yet beyond
the build: no unit test, since the code lives in the plugin (JUCE); to try
in REAPER: save, load into a new instance, same sound and routing, with a
JSFX script and a routed sidechain in the chain.

Phase 2 written (2026-11-29). Common/FxmeNet/reaper/RfxChain.h
(JUCE-free: `parse`, the pin header, `juceUid` and `reaperId`,
`toRouting`: REAPER's channels simulated, the pins that differ from the
default rule made manual) and Vst3State.h (juce_core: REAPER's two VST3
states into JUCE's host state and back). FxmeNetReaperTests on
doc/chain1 and chain2 (chain1's sidechains become 4 manual pins, chain2
needs none). In the plugin: File, Import REAPER chain... (REAPER's
FXChains folder when found); `importReaperChain` builds the slots
(found by id in the catalog, else kept with REAPER's names and passed
through), and `applyPendingImport` sets the routing once every slot's
buses are known (loaded, or failed); a report, then the routing notes.
JSFX and other plugin kinds are reported and left out (phase 3 for
JSFX). Tried by the user in REAPER (2026-11-29): works.

Phase 3 written (2026-11-29). A `<JS` entry: the script found by REAPER's
path (with or without `.jsfx`) in the scanned JSFX folders, else in
REAPER's Effects folder, packed as when added from the list; its sliders'
line goes as it is into the slot's state (it is what our engine's
`sx_saveState` writes: the same code as REAPER's, 64 values, `-` for none,
then the preset), and `JS_SER` as the @serialize data. A plugin saved
without a pin header (a JS entry, as far as seen) is routed as REAPER's
default, pin i on channel i; a JS entry's `<JS_PINMAP` (found on
doc/chain3.RfxChain, made by the user) gives its pins otherwise, read as
the VST header's masks. To check in REAPER: whether `JS_SER` restores as
expected (a script with @serialize data).

Each ends usable; the user tests and commits between them.

1. **Native format.** Save and load `.fxmechain` (replace and append),
   with the slots, routing, options, layout keys and JSFX packs; the
   mapping on replace only. Tests: save, load into an empty instance,
   bit-identical audio (fxmenet-wavclient) and the same routing.
2. **RfxChain reading, VST3 only, in series.** The parser (sections,
   base64, pin header, `VC2!` state into JUCE's), the GUID lookup, the bus
   simulation into routing pins, the report. Tests in FxmeNetClientTests
   on `doc/chain1.RfxChain` and `chain2.RfxChain` (the 4-channel sidechain
   mapping of chain1 must give the sidechain connections), then in REAPER:
   the same chain on a REAPER track and through FxmeNet, compared.
3. **RfxChain reading: JSFX** (`<JS`, sliders, `JS_SER`) and the other
   entries (reported).
4. **RfxChain writing.** Channel allocation, the masks, the state
   conversion back, the report of what does not fit; round trip tests
   (FxmeNet, REAPER file, FxmeNet). Decide first whether to insert REAPER's
   JS utilities for cases 1 and 2.
5. **Docs.** The manual (Chain section, a chapter section on REAPER
   chains), the README.

## Open questions for the user

- A native format plus RfxChain import and export (proposed), or RfxChain
  only?
  > OK
- Export of graphs REAPER cannot express: report and leave out (proposed),
  or insert REAPER's JS channel utilities?
  > Insert JS channel utilities (optionnal)
- Load: replace only, or also append to the current chain?
> Replace
- To find out in REAPER (the user has it at hand): where "run in parallel
  with previous FX" is stored, and whether REAPER aligns a path around a
  plugin with latency with the path through it.
> OK
