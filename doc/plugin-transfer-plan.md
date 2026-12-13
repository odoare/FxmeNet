# Plugins sent from the server to the client: design and plan (draft)

Written 2026-12-11, for todo item 10 (Phase 6, plugin distribution, first
step; user request 2026-12-11): a plugin installed only on the server is
sent to the client and kept in a folder of FxmeNet's own, so that it can
be used there as if it were installed.

## What it gives

A plugin that is only on the server is tier 0 today: generic controls, no
editor, and it is passed through in local play (Local, or Auto while the
server is lost). With a copy sent over:

- its own editor (tier 1), with the server's meters and displays when it is
  FxmeNet-aware (tier 2);
- local play and the fallback with the very same binary (same sha256), so
  the two sides sound the same;
- one place to install plugins: the server.

## What exists already

- The catalog entry (protocol.md 4.3) has `platforms` (the platform folders
  in the server's bundle) and the `sha256` of the server's binary.
- `LocalCatalog` scans the client's folders and the user's extra folders,
  matches a server plugin by uid, name and vendor, and compares version and
  sha256. A plugin put in a folder it scans becomes tier 1 or 2 with
  nothing else to change. Its "dead man's pedal" already guards against a
  plugin that crashes the scan.
- `HELLO` has a `role` (`"monitor"` for fxmenet-top): a second kind of
  connection is already handled by the server.
- protocol.md section 9: "Anything that installs code needs pairing and
  signed packages, and is off by default."

## What limits it

1. **Platform.** The client can only use a copy if the server's bundle
   holds the client's platform folder (`platforms` says so). Vendors' VST3
   bundles usually hold one platform: a Linux server with Windows clients
   can send nothing unless the server's administrator put multi-platform
   bundles there. Server and clients on the same OS is the case that works
   out of the box. Later (Phase 6 proper): a folder on the server for
   other platforms' builds of its plugins.
2. **Licences.** Copying a commercial plugin to another computer may break
   its licence, and often does not work anyway: activation, iLok, licence
   files outside the bundle, tied to the machine. So the server sends
   nothing unless its administrator allowed it: off, a list of vendors and
   plugins, or everything. FX-Mechanics and open-source plugins (LSP,
   IEM, ...) are the expected uses.
3. **Security.** A plugin is native code. Accepting one runs code from the
   server on the DAW's computer, with the DAW's rights. On a LAN with no
   pairing, a machine pretending to be the server could send its own code.
   For this first step:
   - off by default on the server, and asked on the client: the first time
     per server, then per plugin, with the plugin, the server's name and
     address, the size and the sha256;
   - the received files checked against the sha256 announced in the
     catalog before anything loads them;
   - kept out of the system's VST3 folders, so the DAW never loads them
     outside FxmeNet;
   - signed packages and pairing stay Phase 6 proper. Until then the
     manual says plainly what accepting means.
4. **What is not in the bundle.** Presets or samples in the user's
   folders, shared libraries the binary links (a Linux plugin built on a
   newer distribution, see the 0.5.0 glibc fix), licence files. The copy may
   then fail to load or run without its data. That shows like any copy
   that fails to load: the slot stays tier 0, with the reason.
5. **Size.** A bundle can hold many plugins (LSP: 194 in one) and weigh
   hundreds of MB. The bundle is the unit sent (its other plugins come
   along, which is fine), but only its `Contents/<client platform>`,
   `Contents/Resources` and `moduleinfo.json`, not the other platforms'
   binaries.

## Design

**Server.**
- A transfer setting, kept with the plugin folders and set from
  fxmenet-top: `off` (default), `list` (vendors and uids), `all`.
- In the catalog entry: `transferable` (the setting allows it and the
  bundle holds at least one platform) and `transferBytes` per platform.
- A third connection role, `"fetch"`: `HELLO` (role fetch, the session's
  token, so only a client with an open session can fetch), then
  `PLUGIN_FETCH` {uid, sha256, platform}; the server answers with a
  manifest (each file's path, size, sha256), then the files in chunks of
  1 MiB, then an end frame. A connection of its own, so a long transfer
  never holds back parameters or `JSFX_SYNC` on the control channel. The
  server reads the files on a thread of its own, one transfer at a time per
  client, and logs each transfer.
- Paths in the manifest follow the JSFX bundle's rules (relative, no `..`,
  ...), checked again by the client.

**Client.**
- The store: `<user data>/FX-Mechanics/FxmeNet/Plugins/<platform>/`, one
  folder per bundle, named `<bundle>-<version>-<first 8 of sha256>`.
  Files are written to a temporary folder, checked, then renamed in place,
  so a cut transfer leaves nothing half-written.
- `LocalCatalog` always scans the store, besides the other folders, and
  marks those entries "from the server".
- In the Parameters tab of a tier 0 slot whose entry is transferable:
  *Get from the server (N MB)*, with progress, then the copy is loaded and
  the slot moves to tier 1 or 2 without reloading the chain. In the CHAIN
  header: *Get the missing plugins* for the whole chain (what Local and Auto
  need).
- The Settings tab lists the stored plugins with their size, and removes
  them. A newer version on the server is fetched as a new folder; the old
  one stays until removed (an older project may still match it).

## Phases

Each ends usable; the user tests and commits between them.

1. **Server and protocol.** The setting (server file and fxmenet-top), the
   catalog fields, the fetch role and its messages, protocol.md. Tested
   with `fxmenet-wavclient --fetch <uid>` (writes the bundle to a folder and
   checks every sha256) and in FxmeNetProtocolTests (manifest, paths
   refused, a cut transfer).
2. **Client.** The store, its scan, the confirmations, the button and the
   chain-wide action, the Settings list. Check in REAPER: a plugin only on
   the server (an FxmeFX plugin removed from the client) fetched, its editor
   shown, its meters following the server; then Local plays it.
3. **Docs.** The manual (what accepting a plugin means, the setting on the
   server, licences), the README, the CHANGELOG.

Later, Phase 6 proper: pairing, signed packages, a folder of other
platforms' builds on the server, telling clients when the catalog changes
(todo 23).

## Open questions for the user

- Default on the server: `off` (proposed), or FX-Mechanics plugins
  allowed by default?
- Ask on the client once per server, or once per plugin (proposed: per
  server, then per plugin)?
- Fetch plugins of a loaded chain only on demand (proposed), or by itself
  when Auto mode is on and a plugin is missing locally?
- Keep the store per user (proposed) or shared by all users of the
  computer?
