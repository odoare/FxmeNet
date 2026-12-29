# FxmeNet done

Newest first. Numbers are those of `todo.md`.

## 2026-12-29

- Parameter names follow the plugin (not a todo item; asked for M.E.M.E.'s
  players, whose presets name their macros). New message `PARAM_INFO` (36),
  `chain::NameWatcher` on the server's instance and on the shadow in local
  play, `SlotModel::infoVersion`; see `architecture.md` and `protocol.md` 4.4.
  Only the renamed parameters are sent: Meme FX Player has 2113, most of them
  JUCE's MIDI controllers.
  Checked with the plugin's processor (no DAW), a server process on the same
  machine and the VST3 of Meme FX Player: names in the pool about 40 ms after
  the preset, the host told once per preset, nothing sent when the names are
  the same, pool values unchanged, a saved project opened with the right
  names, three presets in a row end on the last, local play and back.
  Not checked: a real DAW, two machines, the panels on screen.

## 2026-12-19

- GUI size (not a todo item; the same feature as the other FX-Mechanics
  plugins, FxmeTools `components/ScalableEditor.h`). The editor derives from
  `fxme::ScalableEditor` on `appProperties()`, a `fxme::GuiScaleGearButton`
  sits between the "?" switch and the info button. A plugin's native editor
  in the Parameters tab is dropped and built again when the scale changes
  (`ParameterPanel::rebuildNativeEditor`, from the timer), since JUCE's
  hosted VST3 window does not follow an ancestor's new transform. FxmeTools
  pin moved to afeb13d. Not yet tried with a native editor open.

## 2026-12-11 (moved from todo.md)

Items written, committed and shipped in a release, moved in one go. The
release that carries each is given; where a "To check" list in todo.md was
never marked as gone through, this says so.

- 27, done (0.4.0): per-slot channel counts of the main buses, plan in
  `bus-width-plan.md`. Phases 1 (server and protocol: `SLOT_LAYOUT`, the
  widths in `SLOT_ADD` and `SLOT_READY`), 2 (client: the *in* / *out*
  lists in the Parameters tab and on the routing boxes, saved with the
  project, applied to the local copies) and 3 (docs). The IEM plugins work
  at any order (README).
- 14, done (0.4.0): local fallback, plan in `fallback-plan.md`, phases 1
  to 5. *Processing* Server / Local / Auto, the latency the DAW sees
  unchanged, JSFX in local play, local copies loaded in advance, the local
  load in the statistics line, an export that switched sides marked. Not
  done, by choice: a global default mode for new instances (they get
  Server), and latency matching between the local and server chains (taken
  as equal, which they are with the same plugins).
- 11, done (0.2.0, then 0.2.1 and 0.3.0): JSFX scripts as plugins of the
  chain, plan in `jsfx-plan.md`, phases 1 to 5, tried by the user in a DAW
  on Linux and Windows (2026-11-12 to 11-17): the engine (fork
  `odoare/jsfx`, pinned in `cmake/Dependencies.cmake`), scripts sent in
  `SLOT_ADD`'s state, the `@gfx` display read-only then interactive,
  strings, `gmem[]`, lists, images, menus, drag and drop. What is left
  stays in todo.md (11, remaining; 26).
- 8, done (0.1.0): Phase 4, shadow editors and telemetry. 8c, telemetry
  into the shadows (GainPan's meters follow the server's audio; the server
  stops sending when the editor closes or shows generic controls). 8d,
  Compressor, Equalizer, Freeze and Cab ported in FxmeFX (then all 14
  FxmeFX plugins, see 2026-11-05).
- 24, done (0.1.0): the "Stream & channels" tab split into "Routing" and
  "Settings". The listed check at the default and the grown window size
  was not recorded.
- 23, done (0.1.0): `fxmenet-top` (`Tools/Top`), the server in a
  terminal, with the plugin folders kept by the server across runs;
  protocol.md 4.7. Windows and macOS builds fixed 2026-11-12. Its list of
  checks (under load, folders, remote, Windows and macOS figures, stopping
  during a full rescan) was not recorded as gone through. The "later, if
  wanted" part (telling clients that the catalog changed) stays in
  todo.md as 23, remaining.
- 22, done (0.1.0): the server's plugins sorted T2, T1, T0, then by name,
  with a filter field above the list (it also matches the vendor since
  0.5.0).
- 21, done (0.2.0): network buffers, `transport/SocketBuffers.h`. The
  server asks for 4 MB send and receive buffers on its UDP socket and logs
  what it got, with the sysctl to raise on Linux; the client's audio
  socket asks for 256 KB / 1 MB. The 28-track re-run of
  `Tests/stress-tests.md` with the limits raised was not recorded.
- 18, done (checked 2026-11-06): telemetry frames dropped by the client's
  UDP reassembler. The message limit is at least
  `AudioLink::maxTelemetryMessage`; a message over its limit counts once
  as `tooLarge`; the statistics line shows "UDP dropped N (M too large)".
  The Equalizer's spectrum on PulseAudio with a large buffer now moves as
  with JACK.
- 16, done (0.1.0): tier 1 plugins send their non-parameter state to the
  server (`Shadow::takeStateReference` / `takeStateChange`): the state is
  read at 5 Hz while a tier 1 editor is open and once when it closes, and
  is sent when it differs from the reference by more than the parameters
  (so a knob move or automation does not reload the state on the server).
  Seen with Mango's lanes and blocks.

## 2026-11-27

- 17, done: ModalDish as a tier 2 plugin, in three parts, checked in
  Reaper (shape drawn and computed in the mirror, presets, MIDI and input
  audio, clicks on the plate, MIDI learn, all meters).
  - a. ModalDish: a `NetBridge`; `notifyStateChanged()` at each geometry
    edit, each completed computation and each preset load, so the server
    gets the whole state with its modal cache and restores the modes
    without solving. On the server a state without modes (an edit before
    Compute) starts no solve, the previous plate keeps sounding; it solves
    only when nothing sounds yet.
  - b. Events from a mirror to its source: FxmeTools `NetAbi.h` ABI 2
    (`readEvents` / `writeEvents`, called only on plugins that answer 2),
    `NetBridge::postEvent` / `onEvent`; FxmeNet `SLOT_EVENTS` (35, no
    reply, protocol.md 4.2 and 8), read from each shadow at the client's
    50 Hz timer after the state check, dropped for a slot not loaded and
    across a switch to or from local play; `Tools/Loopback` pumps them too.
  - c. ModalDish: clicks (`requestStrike`), the pickup panel's meter and
    MIDI learn go as events; the server's instance applies a learn capture
    itself (its own timer) and the parameter comes back as a parameter
    change. Telemetry: output and pickup meters, the hit ring for the
    markers, the count of learn captures. Not sent, by choice: the
    animated displacement and velocity view.
  Lesson: client and server only change once installed (`make`), the
  first test ran against binaries from before the change.

## 2026-11-06

- 15, done: routing between the chain's plugins (design, decisions and
  internals in `routing.md`). Model with its rules (default routing as the
  old serial chain, manual pins, chain edits) in
  `Common/FxmeNet/chain/Routing.h`; protocol (buses in SLOT_READY,
  ROUTING, the "routing" capability; protocol.md 4.5 and 4.6); server
  engine (`RoutingEngine.h`: a buffer per plugin, sums, delay lines for
  latency compensation taken over across rebuilds, aux buses switched by
  muting the slot, latency changes followed); client (model over 64-wide
  ends, resolved on the server's chain, saved with the project, unused
  inputs and outputs left out of each block, shadows given the same
  buses); the view in the "Stream & channels" tab (drag pins or bus
  names, shift-click removes, right-click an input pin, Reset routing,
  two "ROUTING DEFAULTS" switches). FxmeNetRoutingTests: 44,629 checks,
  among them the default routing against the old serial buffer on random
  chains. Checked in Reaper: the view, save and reload, and with LSP's
  linear-phase EQ the latency reported and compensated (it adds to
  FxmeNet's latency in Reaper; the input summed with the output directly
  gives a true sum, no comb filtering). Also fixed on the way: the
  server's scan of a bundle holding many plugins (LSP's 194: an 80 kB
  report filled the pipe, the scan was killed as hung and the bundle
  cached as failed).

## 2026-11-05

- FxmeFX, written (FxmeFX and FxmeTools working trees): every one of the
  14 FxmeFX plugins is FxmeNet-aware, and their panels moved to a new look.
  Telemetry: Compressor "gr", Limiter "gr", Transient "gain", Equalizer
  "in" / "out", Freeze "display", Chorus / Flanger / Phaser "phase" (the
  LFO's master phase, an atomic the DSP updates per block), StereoDelay
  "bpm", "timeL", "timeR", "note" (its read-out, now published by the
  audio thread instead of recomputed from audio-thread state); Cab, Tube,
  ConvolReverb, Oct and Reverb draw nothing from their DSP (IR plots come
  from the mirror's own loader, started by prepare). `isOn()` of
  Compressor, Limiter and Transient read the On parameter, so a mirror
  greys its meter right. New in FxmeTools: the console fader style, a
  segmented `GainReductionMeter`, an `LfoPhaseDisplay`; the panel
  background is darker. New in FxmeFX: `Common/Theme.h` (each effect's
  accent, spread along its family's gradient) and `Common/Controls.h`
  (shared fader set-up). Checked: syntax of every changed file.

## 2026-11-04

- Phase 5, first step (written): host resets reach the server's chain.
  Reported: 10 Windows-client instances (8 FxmeFX plugins each) against
  the Linux server over gigabit, no glitch at 128x2 or 1024x2, but local
  and remote pairs stopped cancelling after start, stop or seek: JUCE calls
  `reset()` when the host stops processing, the local plugins cleared
  their state, the server's kept it. Now `FxmeNetAudioProcessor::reset()`
  counts resets (`ClientEngine::reset`), each request carries the count's
  parity (`requestFlags::resetParity`, bit 3), and the server's worker
  resets every slot (`Chain::process (..., reset)`) before the first block
  whose parity changed. Counts: "resets" in the client's status line and
  in the server's session log. protocol.md 5.2 and 5.4 amended. Checked:
  syntax of the changed plugin, server and wavclient sources.
- Tested: no change; but 10 to 13 blocks concealed at each start, stop or
  seek (1024x2), the actual cause of the difference: Reaper refills its
  render-ahead buffer in a burst, faster than any reply can come back, and
  the real-time wait (a quarter of a callback) was too short. Now
  `ClientEngine::measureAhead` measures how far ahead of real time the
  host runs (audio delivered since an anchor minus wall-clock time; anchor
  again at a reset, play / stop, a play-head jump, or the host falling
  behind) and a callback may also wait half that margin (at most 250 ms):
  never more than the host has buffered, nothing more at real-time pace.
  "host ahead" in the client's status line. protocol.md 5.4 amended.
- Tested: no concealment left at play start; a shorter, weaker difference
  remained after each reset, scaling with the block size: the replies in
  flight (processed before the reset). Part 2: on a host reset the client
  flushes its stream (`BlockStream::flush`: as reset() but the latency
  kept, aligned or not, so no latency change per transport event), clears
  its dry and sent block marks, and rebases the link (older replies
  refused). Silence for the latency, then the new audio, as a local plugin
  with latency does. ClientTests: a flush test (aligned and not), 976
  checks pass. Syntax of the plugin and wavclient checked.
- Tested: start fixed, a glitch still at stop and seek. Suspect: Reaper's
  reset reaching the plugin after it already processed audio of the new
  position, so the flush would cut new audio. Diagnostics added (written):
  the engine records, per callback, a reset seen (and how long after
  `reset()`), play / stop changes, play-head jumps and concealed blocks
  (`ClientEngine::AudioEvent`, a 256-entry ring drained by the processor's
  timer) into FX-Mechanics/fxmenet-client-events.log; switches in the
  Stream & channels tab, machine-wide (AppSettings): "Silence in-flight
  audio at reset" (the flush, on by default) and "Log transport events"
  (off by default).
- Events log read: resets arrive in the callback of the play-head jump
  (0.2 to 4.6 ms after `reset()`), none at stop, no concealment; the
  late-reset suspicion is ruled out. Added
  `Tools/Reaper/FxmeNet latency reference.jsfx`, a pure delay reporting its
  latency, to test REAPER's latency compensation without FxmeNet.
- Concluded: the JSFX pair shows the same glitches at stop and seek, so
  they come from REAPER's handling of any plugin with latency, not from
  FxmeNet. Kept: reset forwarding, the wait while the host runs ahead, the
  flush at reset (on by default, as a local plugin clearing its delay
  line), the events log and both switches.

- 16 (written): extra plugin folders for the client's local scan. Kept in
  FxmeNet.settings (`localPluginFolders`, shared by every instance), edited
  with "Folders..." in the Stream & channels tab (add with a folder chooser,
  remove from a submenu), listed below the scan status. `LocalCatalog`
  searches them besides the VST3 default folders; plugins outside the
  search path leave the list. Its scan thread now stays alive and waits
  for requests, so a rescan asked for during a scan (a folder added) runs
  after it instead of being dropped. The server already had
  `--plugin-path DIR` (repeatable). Checked: syntax of Panels.cpp and
  LocalCatalog.cpp.
- The "not installed here" text now names a uid mismatch (same name and
  vendor, another uid), with both uids.

## 2026-11-03

- Fix: the client's local scan kept a plugin's old version after a new
  build was copied over its bundle (FxmeFX 0.5.1 seen as 0.5.0, so T0).
  JUCE's scanner looks at the bundle folder's date, which a copy into it
  leaves unchanged. `LocalCatalog` now drops cached plugins whose binary
  changed size or date, as the server's catalog already did.

- 8d (written, FxmeFX working tree): four plugins made FxmeNet-aware.
  Compressor, Equalizer, Cab: the NetBridge member, `getVST3ClientExtensions`
  and their registrations (3 to 6 lines each, behind `FXME_PD_BUILD`, as
  the plan estimated). Freeze needed a small DSP change: its display fed a
  private AbstractFifo, not a tap; now an `fxme::SpectrumTap` drained with
  `readSince` (same `pullDisplaySamples` API), and `isEngaged()` reads the
  On parameter, so it is right in a mirror. FxmeFX's FxmeTools pin bumped
  from 0b46947 to 94e4e4d. Checked: syntax of the eight changed files
  (FxmeNet's GainPan flags, FxmeFX include folders, a stub for the
  generated asset header).

- 8b complete ("Last touched" passes).
- 8c (written): `TelemetryMailbox` (receive thread to message thread,
  per-slot queue), TELEMETRY_ACTIVE with the slot's editor (kept in the
  model, re-sent after rebuild or resume), frames written into the shadows
  by the processor's timer. Checked: syntax.

- Pool reuse fix passes; Dynette and TAL Reverb 4 null against local
  plugins, so `Buses.h` (default bus layout) stays.
- 8b, user request (written): a "Last touched" button in the plugin-editor
  view of the Parameters tab (a plugin's own editor has no way to reach
  FxmeNet's mapping): shows the control last moved or grabbed there and its
  pool entry; its menu maps it to a new entry, unmaps it, or starts a learn.
  Checked: syntax.

- Dynette's loudness found by the user: a new plugin's parameters were
  auto-mapped to pool entries just freed by a removed plugin, whose
  automation lanes in the DAW then drove them (Dynette's input gain at
  +24 dB). Fixed: automatic allocation and Map take only pool entries never
  used in the project (`everUsed`, saved as `usedPool`; mapped entries count
  as used in older states); freed ones are reused by Learn, or once all 256
  have been used. Checked: syntax.
- 8b passes in Reaper, except two plugins with aux inputs processed on the
  server: Dynette very loud, TAL Reverb 4 sounding different from local.
  First suspected cause (not the actual one for Dynette, see above): the server called `enableAllBuses()`, activating
  their aux / sidechain inputs, which are silent there, while a DAW keeps a
  plugin's default layout (aux inactive); such plugins switch their
  detector or mix to that input. Fixed: `Common/FxmeNet/catalog/Buses.h`,
  `useDefaultBuses` (default layout, main buses enabled), used by the
  server's chain, the shadows, the wavclient's local reference and spike 3.
  Checked: syntax.

- 8a passes in Reaper (GainPan T2 once the "FxmeNet*" filter, which hid it,
  was narrowed to FxmeNet itself and its spike).
- 8b (written): `Shadow.h` (mirror role, quiet values, editor changes and
  gestures out), shadows in the processor (created on demand, state from
  the server, values synced at 50 Hz, state changes sent, removed with
  their slot), the slot's own editor in the Parameters tab with a switch to
  generic controls and the window fitted to it. Engine: `fetchState`,
  `setSlotState`. Checked: syntax with JUCE's warning flags and `-Wshadow`.

- 8a (written): `Common/FxmeNet/catalog/PluginFiles.h` (bundle folder,
  binary, sha256; the server's catalog uses it now), `LocalCatalog` in the
  plugin (shared background scan with dead man's pedal, cache with hashes,
  tier matching), tiers in the editor's lists with reasons on hover, local
  scan status and Rescan / Full rescan in the Stream & channels tab. The
  plugin now builds with `JUCE_PLUGINHOST_VST3` and links
  `juce_cryptography`. Checked: syntax of the plugin sources and the
  server's catalog.

- 3: spike 3 passes in Reaper on Linux: the editors of every plugin tried,
  from several vendors, embed and work (display, mouse, keyboard, resizing,
  reopening). Phase 4's shadow editors can be shown this way. The file
  dialog was replaced by a menu of the plugins found (JUCE's browser opens
  a .vst3 bundle instead of selecting it). Open: TAL Reverb 4 shows its
  editor but passes the sound dry in the spike; suspected cause, a bus
  wider than the spike's stereo buffer (the spike then skipped processing);
  the spike now processes such plugins in a scratch buffer and traces each
  plugin's buses. Confirmed: TAL Reverb 4 has two aux inputs, and works
  with the scratch buffer. Spike 3 closed. The server is not affected (its
  64-channel work buffer is cleared every block, the aux inputs get
  silence); explicit routing of extra buses is optional item 15.

- 3 (written): spike 3, `Spikes/NestedEditor` (FxmeNetSpikeNested): loads a
  VST3 chosen in a file dialog, processes the audio through it, shows its
  editor under a small bar, follows its size both ways, recreates it on
  demand, remembers the plugin and its state. Checked: syntax.

- 7 (Phase 3) complete: 7d passes in Reaper (parameter view, learn and
  manual mapping, Mapping tab, N / D with the latency, channel toggles).
  Phase 3's exit criterion met: in Reaper, a chain on the server is
  automated, saved, reloaded, bounced offline, and survives a server
  restart.
- 7d (written): editor with three tabs (`Panels.h/.cpp`): Parameters (one
  row per slot parameter with slider, value text, pool entry, Learn,
  Map / Unmap), Mapping (list, Unmap, Unmap all, learn status), Stream &
  channels (N, D, latency, channel toggles). Processor: mapping API
  (`mapPool`, `mapToFreePool`, `unmapPool`, `findPoolFor`), learn, slot
  parameter edits through the pool with gestures, stream settings
  get / set. Engine: `getSlotInfos` (no state blobs for displays),
  `currentValue`, values kept across a state refresh, server OS. Checked:
  syntax of the plugin sources and the wavclient.

- 7c complete: DAW bypass (dry, no timing jump) and server restart while
  playing (dry meanwhile, then processed again) pass in Reaper; this also
  closes the 7b restart check.
- Offline render passes in Reaper after the fix below: identical to the
  local render from the first sample, no stale blocks.
- Offline render in Reaper: the beginning differed from a local render and
  the server counted "stale" blocks. Cause: Reaper calls `prepareToPlay` at
  the start and end of each render; the engine restarted its stream at
  block 0 on the session still running (the server dropped those blocks as
  older than expected), then reconfigured, playing dry meanwhile, which an
  offline render races through. Fixed: a prepare makes the current link
  unusable at once (generation counter) until a CONFIGURE that saw it is
  done; offline, the audio thread waits for the new session (5 s at most
  per episode); `AudioLink::rebase` keeps wire numbers increasing across
  stream restarts. Every prepare still re-sends CONFIGURE, so the server's
  plugins are re-prepared like local ones. Checked: syntax.

- 7c passes in Reaper after the fixes below: no lost or concealed blocks,
  automation of pool parameters, session save and restore, and a null test
  (network chain against the same chain local, one polarity inverted)
  gives silence, so the reported latency is exact.
- 7c first run in Reaper: chopped sound. Server log: every lost block was
  "queue full" (the request queue held 15 blocks); Reaper's anticipative FX
  processing calls the plugin in bursts up to 200 ms ahead, which also left
  the client's replies no wall-clock time. Fixed: the server queue holds
  half a second of blocks (sized at CONFIGURE, the UDP thread kept out
  meanwhile); in real time the client waits for a missing reply up to a
  quarter of the callback's duration (`rescued` in the statistics);
  protocol.md 5.4 amended. Checked: syntax.

## 2026-11-02

- 7c (written): FxmeNetPlugin (`Plugin/`): buses up to 64 channels,
  transport and offline flag to the engine, bypass as delayed dry, latency
  reporting, 256-parameter pool with automatic mapping of newly loaded
  slots and echo-free two-way values, XML state (chain with states fetched
  from the server, mapping, server, stream settings), minimal editor.
  Engine: `setParameters` (one `PARAM_SET` per batch), values set while
  disconnected re-sent on resume. Protocol: parameter `value` in
  `SLOT_READY` (section 4.4), server and control test updated. Checked:
  syntax of the plugin, server `Chain.cpp`, control test and wavclient
  with JUCE's warning flags.

- 7a and 7b pass: `FxmeNetClientTests`, and `fxmenet-wavclient --engine`
  bit-identical with local processing for host buffers of 512, 128, 100 and
  random sizes offline, and 512 in real time with nothing concealed (round
  trip under 0.6 ms on loopback). First run showed a wavclient bug, not an
  engine one: a shorter last host buffer switched aligned streams to the
  larger latency at the end, and the output was realigned with that final
  latency; now whole buffers, latency taken after the first.

- 6f: out-of-process scan, cache, ABI and sha256 in the catalog, offline
  blocks, peer following: built and tested (committed). 6g (two machines)
  and 13 (mDNS) postponed.
- 7a (written): client audio-thread core, `BlockStream` and `ReplyRing`, and
  `FxmeNetClientTests` (962 checks, compiled and run standalone with g++,
  all pass). Found while writing it: the latency formula of protocol.md
  section 5.1 gave a reply no time when the host block is larger than N;
  amended to `D*N + B - N` (blocks multiples of N) or `D*N + B + N - 1`.
  Concealment holds the last sample and ramps it down (a lazily filled
  jitter buffer has nothing left to fade out when a reply is missing).
- 7b (written): `AudioLink` (one session's UDP audio, offline retries,
  statistics), `ClientEngine` (client-authoritative chain, connection thread
  with resume, rebuild and reconnection, hazard-pointer link for the audio
  thread, dry path when not connected or bypassed), `fxmenet-wavclient
  --engine [--host-block N] [--random-blocks]`. Checked: syntax with JUCE's
  warning flags and `-Wshadow`.

- 6e: telemetry, `PARAM_CHANGED` and discovery pass (committed).
- 6f (written, not yet built): out-of-process plugin scan with a cache,
  catalog sha256 and FxmeNet ABI, `setNonRealtime` from the offline flag,
  the client's UDP address followed across a resume. mDNS dropped from
  version 1 (protocol.md section 7), kept as optional item 13. Checked:
  syntax of every server source, configure.

- 6e (written, not yet built): server step 2. Telemetry pump and
  `PARAM_CHANGED` on a per-session timer (message thread), `ParamWatcher`
  with atomics only, discovery responder (broadcast) with the shared
  `Common/FxmeNet/control/Discovery.h`, options `--discovery-port` and
  `--no-discovery`. `fxmenet-wavclient` gains `--telemetry` and
  `--discover`. Checked: syntax with strict warnings.

- 6c step 1: `fxmenet-server` builds and runs (scan, listening, clean stop).
  Binary named `fxmenet-server` with `OUTPUT_NAME` (juce_add_console_app
  ignores `PRODUCT_NAME` for the file).
- 6d: `fxmenet-wavclient` builds and passes on loopback: offline runs
  bit-identical with local processing (Compressor, Compressor + Equalizer,
  Dede), real-time run without late or lost blocks. Not yet run between two
  machines.

- 6b: control channel tests pass (committed).
- 6c step 1 (written, not yet built): `fxmenet-server` in `Server/`:
  catalog scan, control handshake with resume, sessions, chain with
  lock-free snapshot swaps, per-session audio thread with ordering, offline
  hold, reply cache, `UdpPeer` sends. Checked: syntax of every source with
  strict warnings, configure. Protocol completed: acknowledgements (an empty
  frame of the request's type) and `STATE_GET`'s payload.

- 6a: protocol and transport tests pass (committed).
- 6b (written, not yet built): the control channel in
  `Common/FxmeNet/control/` (frames and binary payloads JUCE-free, JSON
  messages, `ControlConnection`), frame tests added to
  `FxmeNetProtocolTests`, new `FxmeNetControlTests` (JSON round trips, TCP
  exchange with a 1 MB state). Protocol amended: plugins are identified by
  JUCE's VST3 `uniqueId` (a 32-bit hash of the normalised class id) plus name
  and vendor, because JUCE's hosting API does not expose the 16-byte class
  id.

- Protocol reviewed, no changes. 6 (part, written, not yet built):
  `Common/` with the wire format (`Wire.h`), fragmentation
  (`Fragmentation.h`), `AudioTransport` and `UdpTransport`, and two test
  programs: `FxmeNetProtocolTests` (JUCE-free: round trips, malformed input,
  fragments in order, reversed, duplicated, interleaved, lost) and
  `FxmeNetTransportTests` (200 requests of 16 channels x 256 samples through
  loopback UDP to an echo thread, sample-exact; a wrong-token datagram
  ignored). Checked: syntax with strict warnings, configure.

- Protocol draft, `doc/protocol.md`: UDP audio (decided) with fragmentation,
  sequence-numbered blocks, a server reply cache and offline retries; TCP
  control with JSON and binary frames; latency in every audio reply;
  transport and MIDI in the request; channel masks; telemetry; discovery;
  reconnection with resume. Transport-neutral by rule, so a TCP audio
  transport stays about a day's work if tests call for it (section 11).

- 4: AudioGridder read (streamer, processor, audio worker, sandbox, message
  format). Findings in `doc/audiogridder-notes.md`: ideas adopted (latency in
  every reply, bypass delayed by the latency, sandbox with a direct port),
  practices avoided (blocking and allocating on the audio thread, raw-struct
  wire format), and the case for UDP with sequence-numbered retries. Its
  code is not reused.

- 5 (Phase 1 done): GainPan and the loopback harness built and run on
  Linux. The mirror's meters follow the source's and freeze with telemetry
  off, parameters follow both ways, schema `inL inR outL outR`, frames of
  104 bytes (8-byte header, 4 meter channels of 24). This also settles
  spike 2 on Linux: the VST3 side channel works. FxmeTools pin bumped to
  94e4e4d.

- 5a: `FxmeCoreNetTelemetryTests` pass (FxmeTools d8b0cff, "Additions for
  FxmeNet").
- 5b, 5c (written, not yet built): `Examples/GainPan` (the howto plugin, full
  shell, NetBridge with four meters) and `Tools/Loopback` (the harness). In
  FxmeTools: `fxme::net::queryNetPlugin()` and `UnknownCompatible` in
  `NetAbi.h`, so a host needs no VST3 SDK headers; `doc/fxmenet-howto.md`.
  Checked: syntax of GainPan (with a stand-in JuceHeader) and the harness
  with `-Wshadow -Wconversion -Wsign-conversion -Wfloat-equal`, clean; CMake
  configure.

- 5 (part, written, not yet built): FxmeTools telemetry. Core:
  `net/TelemetryCodec.h`, `net/TelemetryRegistry.h`, `net/NetAbi.h`, the
  `VuMeter` / `SpectrumTap` / `WaveformTap` additions, tests
  (`CoreNetTelemetryTests.cpp`). Module: `net/NetBridge.h`. Checked: syntax
  with `-Wconversion -Wsign-conversion -Wfloat-equal` (clean apart from three
  existing `VuMeter.h` lines), the core JUCE guard, and `NetBridge.h` against
  both JUCE 9.0.4 and 8.0.12. Logged in FxmeTools `doc/api-changes.md`.

- 1 (done): spike 1 with the settle step. AmbiRR2 bit-identical once the
  message loop runs (0 ms: 0.014 off; 1000 and 3000 ms: identical). In a
  `debian:stable-slim` container with only fontconfig and freetype (no X11,
  xcb or GL libraries), all four plugins load, process and reload
  bit-identical. The server needs no X11. Also found: JUCE's plugin
  identifier string hashes the file path, so it cannot match plugins across
  machines.

- Repository scaffold: root CMake (macOS settings before `project()`),
  `cmake/FxmeDeps.cmake` copied from FxmeFX, `cmake/Dependencies.cmake`
  pinning JUCE 9.0.4 and FxmeTools 1a767df, doc triplet. Configure checked:
  both dependencies resolve to the sibling clones, at their pins.
- 1 (first run): `Spikes/HeadlessHost` built and run on Compressor,
  Equalizer, SpectralDede and AmbiRR2 with no display. All load, process and
  round-trip their state; three bit-identical, AmbiRR2 not (its 30 Hz
  parameter timer never fired: the spike did not run the message loop).
  Results and consequences in `plan.md`, Phase 0. Then: settle step added
  (`settleMs`, message loop run after `prepareToPlay`), `-Wfloat-equal`
  warning fixed, binary name corrected in the docs.
- Plan written and reviewed (`plan.md`): tiers 0/1/2, shadow instances,
  telemetry, the case against just using AudioGridder, porting costs, channel
  masks. Decisions confirmed: VST3 only, client-authoritative state, 256
  parameters with learn mapping, own repo with sibling clones.
