# FxmeNet todo

Numbered items keep their number when they move to `done.md`. Phases refer to
[`../plan.md`](../plan.md) section 5.

## Phase 0: spikes

2. Spike 2, remaining: the side channel works on Linux (Phase 1) and on
   Windows (tested by the user 2026-11-28); run the loopback harness on
   macOS.
12. Not FxmeNet's code, to report to AmbiRR2: when `isNonRealtime()`, wait for
    the image-source recompute instead of processing with stale taps, so
    offline bounces are deterministic.

## Phase 1 onwards

6. Phase 2, remaining: 6g, the wavclient runs between two machines (offline
   and `--realtime`, also `--engine`); needs a second machine.
9. Phase 5: hardening, measurements, CI.
10. Phase 6: plugin distribution. First step (user request 2026-12-11):
    send a plugin installed only on the server to the client, into a
    folder of FxmeNet's own, so that a slot gets its own editor (tier 1
    or 2) and can play locally. Plan: `doc/plugin-transfer-plan.md`.
11. JSFX, remaining (the rest is in done.md): presets (`.rpl`), a script
    editor in the plugin, the manual's JSFX chapter; try `fxjsfx` on macOS
    (built by the release workflow, never run).
13. Later, optional: mDNS publishing (`_fxmenet._tcp`) for system browsers.
19. Low priority. A slot's plugin editor in its own window, as DAWs do (user request
    2026-11-05). Today `ParameterPanel::refresh` (Panels.cpp) puts the
    shadow's editor in a viewport. Plan:
    - a. Basic (about half a day): a "Window" button beside "Generic
      controls" / "Plugin editor" opens the editor in a
      `juce::DocumentWindow` that follows the editor's size; one window per
      slot, several open at once (`setEditorShown (slotId, ...)` is already
      per slot, so each gets its telemetry). A processor has one active
      editor, so a slot's editor is in the panel or in its window, never
      both: the panel then says so, with a button to bring it back, and
      keeps "Map last touched". The windows belong to FxmeNet's editor and
      close with it; `beforeShadowRemoved` closes a slot's window too (it
      only reaches the panel today). Always on top by default: on Linux a
      window opened from a plugin is not tied to the DAW's window and can
      fall behind it. Check text entry in such a window
      (`fxme::TextEntryFocusFixer`).
    - b. Later: which windows were open and where, saved in FxmeNet's
      state and reopened with the project.
    - c. Later, optional: windows that outlive FxmeNet's editor (owned by
      the processor, as Reaper's floating FX windows), with the lifetime
      cases that brings (slot removed, session lost, processor deleted).
20. Left to check (the rest was settled 2026-11-17: the automatic mapping
    skips non-automatable parameters, and no ZAM meter was mapped or
    shown): how the generic controls show a read-only parameter, if one
    shows at all. Background: DPF plugins (Zam and others) declare meters
    as `kParameterIsOutput`, read-only in VST3; they reach the shadow as
    PARAM_CHANGED. If they show as movable controls: show them as
    read-outs (a `readOnly` flag in SLOT_READY may be needed). Faust's
    bargraphs (29) would use the same read-out.
23. fxmenet-top, remaining, if wanted: tell connected clients that the
    catalog changed (an unsolicited `PLUGIN_LIST`), so their list follows a
    rescan. Also useful for 10.
25. (draft) The user manual, `doc/manual` (LaTeX, PDF and HTML for
    fx-mechanics.com; user request 2026-11-10). 13 chapters written from
    the code and the notes; every gap is a visible `[TODO]`, listed in
    `doc/manual/README.md`: screenshots, the final compatible-plugin mark
    (the two logos are drafts: opaque JPEG, a 64 px icon) with the
    conditions of use, installation and packaging, the server as a
    service, and checking each statement against the running software.
    Keep it in step when the plugin or the server change.
26. Only when a script needs it (user, 2026-11-17): JSFX variables that
    the audio code assigns inside functions. `JsfxView` puts back, before
    each frame, the server's value of the variables assigned in `@sample`
    and `@block` (jsfx-plan.md, phase 5), found by a lexical scan that
    misses assignments inside functions called from there. Extend the scan
    to the bodies of the functions those sections call (and what they
    call), if a script's display stays still because of it.
28. Low priority, a test convenience only: Loopback copies the mirror's state to
    the source (user, 2026-11-29).
    `Tools/Loopback` pumps telemetry (source to mirror), events (mirror to
    source) and parameters (both ways), but never the state, so a change
    an FxmeNet-aware plugin reports with `notifyStateChanged()` (a region
    added in Mango, a ModalDish shape) stays in the mirror there, while the
    real client sends it (`STATE_SET`). Do as the client does: at each tick,
    when the mirror's `getStateChangeCount()` moves, copy its whole state
    into the source (`getStateInformation` / `setStateInformation`). About
    twenty lines; then such plugins can be checked without a server. The real
    client already does this, so nothing changes for users: it only saves a
    server restart and a DAW when developing an FxmeNet-aware plugin.
29. Faust scripts as plugins of the chain, used like JSFX (user request
    2026-12-11). Concept questioned and plan proposed in
    `doc/faust-plan.md`; waiting for the user's answers to its open
    questions.
30. Writing `.RfxChain` files (the CHANGELOG of 0.5.0 says it will follow;
    `doc/chain-files-plan.md`).
