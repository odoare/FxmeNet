# Faust scripts as plugins of the chain: the concept questioned, and a plan (draft)

Written 2026-12-11, for todo item 29 (user request 2026-12-11): Faust
programs (`.dsp`) used in the chain the way JSFX scripts are. The client
sends the source, the server compiles it and runs it, and the program is
saved in the project.

## Is it worth it?

**What already works with no change.** Faust compiles to VST3
(`faust2juce`, `faust2vst`, the online IDE's export). A Faust effect built
that way and put in the server's folder is an ordinary plugin: tier 0 on
a client that lacks it, tier 1 on one that has it (todo 10 could send
it). So the question is not whether FxmeNet can run Faust, but whether
it should take Faust source.

**What source in the chain adds:**
- edit and hear: change the code, the server recompiles it, no build per
  OS, nothing to install on any computer;
- the program saved in the project and in chain files, as JSFX scripts are;
- the many Faust libraries' effects (`stdfaust.lib`: reverbs, filters,
  physical models, ...) from a few lines.

**What it costs:**
- **A compiler in both programs.** libfaust in the server, and in the
  client too (for local play and the fallback, as `fxjsfx` is linked in
  both today). With its LLVM backend, LLVM is a very large dependency to
  build on three OSes in CI. Its interpreter backend needs no LLVM but runs
  several times slower than compiled code (to be measured), which runs
  against what a server is for.
- **Licence.** The Faust compiler is under the GPL (check the exact version
  and any exceptions). Linking it may suit the AGPL build but not the
  `LicenseRef-FXME-Commercial` option of FxmeNet's dual licence. **This must
  be settled before anything else.**
- **Compile time.** LLVM takes from a fraction of a second to several
  seconds on a large program: `SLOT_ADD` already applies off the audio
  thread, but the slot is late, and every rebuild of the chain (a
  reconnection) compiles again unless the machine code is cached (libfaust
  can save it; key: the source's hash and the compiler's version).
- **The libraries' version.** `import("stdfaust.lib")` must give the same
  code on server and client: the libraries ship with FxmeNet, pinned with
  libfaust; a program's own `.lib` files travel in its bundle.

**What is simpler than JSFX:** Faust has no `@gfx`. Its interface is
declared widgets (sliders, knobs, buttons, check boxes, groups) with ranges
and metadata: exactly what `SLOT_READY` parameters with `rangeMin` /
`rangeMax` / `rangeStep` and the generic controls already show. No display
to mirror, no shared memory, no `JSFX_SYNC`. Bargraphs (meters) are the
only output: read-only values, the same need as todo 20 (DPF meters).

**The alternative to weigh: an FX-Mechanics plugin that hosts Faust.** A
VST3 (FxmeNet-aware) that keeps the source in its state, compiles it and
has a code editor. It runs in FxmeNet with no protocol change, and in any
DAW without FxmeNet. Against it: a VST3 declares its parameters at load,
so it would expose a fixed pool (`P1` to `P64`) renamed as the program
changes, which hosts handle badly; and FxmeNet would still not know it is
Faust. Built into FxmeNet, a program's widgets become the slot's real
parameters at each `SLOT_READY`.

**Recommendation.** Worth doing as a second kind of script, beside JSFX,
if the licence allows it, because most of the plumbing exists (the
script in `SLOT_ADD`'s state, the generic controls with real units, the
script library in the client, local play). Not before the licence is
settled, and starting with a measured spike, not the full feature.

## Design (if the answer is yes)

Modelled on JSFX (protocol.md 4.4b, `Common/FxmeNet/jsfx/`):

- **Slot.** `SLOT_ADD` with uid `0x46415553` ("FAUS"), vendor `"Faust"`,
  the program's path under the client's Faust folder as its name. State: a
  bundle (the main `.dsp`, its own `.lib` files and sound files, the
  current widget values), the same rules and limits as `JsfxBundle`.
  `SLOT_READY` with `"kind": "faust"`.
- **Engine** (`Common/FxmeNet/faust/FaustInstance`): compile (cached),
  build the widget list from the `UI` callbacks, process; usable by the
  server's chain and the client's `LocalChain`, as `JsfxInstance` is.
  A program that does not compile: `ERROR` with the compiler's message, as
  for JSFX.
- **Parameters.** Each input widget is a parameter (its path as the
  group, its label, range and step, `[style:menu{...}]` and
  `[style:radio{...}]` as lists, `[unit:...]` as the label). Bargraphs are
  read-only parameters sent back as `PARAM_CHANGED` at the timer rate
  (todo 20's read-outs).
- **Channels.** The program's inputs and outputs are the slot's main buses;
  no layout choice (`SLOT_LAYOUT` refused).
- **MIDI and voices.** Programs with `declare options "[midi:on]"` take
  the slot's MIDI; `[nvoices:n]` programs are instruments (FxmeNet
  Instrument), through libfaust's polyphonic wrapper. A later phase.
- **Client library.** A Faust folder in the Settings tab beside the JSFX
  ones; the programs listed with the scripts, under "Faust".
- **Chain files.** Saved like JSFX slots. REAPER has no Faust, so nothing
  to import.

## Phases

0. **Licence and spike** (no FxmeNet change). Settle the licence question.
   Build libfaust with the interpreter backend, and with LLVM, on Linux;
   compile and run three programs (a `stdfaust.lib` reverb, a filter, a
   physical model) at 48 kHz: compile time, CPU against the same program
   built as a VST3. Then decide: interpreter, LLVM, or both (LLVM on the
   server, the interpreter in the client).
1. **Engine and server.** `FaustInstance`, the bundle, the server's chain,
   the compile cache. Tested with fxmenet-wavclient (`--faust file.dsp`)
   and unit tests on the bundle and the widget list.
2. **Client.** The Faust folder and the list, the generic controls, local
   play, chain files. Check in REAPER: add a program, move its widgets,
   automate them, save and reopen the project, Local.
3. **Read-outs, MIDI, voices.** Bargraphs (with todo 20), MIDI programs,
   polyphonic instruments in FxmeNet Instrument.
4. **Docs.** protocol.md, the manual, the README, the CHANGELOG.

Not planned: a code editor in the plugin (as for JSFX: the user edits the
file, FxmeNet reloads it).

## Open questions for the user

- The licence: is a GPL compiler in FxmeNet acceptable, given the
  commercial option of its licence? (Blocks everything else.)
- Interpreter (simple builds, slower) or LLVM (fast, a heavy dependency),
  after the spike's figures?
- Built into FxmeNet (proposed), or an FX-Mechanics plugin that hosts
  Faust and also works without FxmeNet?
- Should the client watch a program's file and send it again when it is
  saved (edit and hear while it plays), or only on a *Reload* button?
