# The REAPER FX chain format (.RfxChain)

A community description of REAPER's FX chain files, copied from the web and
put in order here, with what we found in our own files (section "Pin
mappings and VST3 state", checked on `chain1.RfxChain` and
`chain2.RfxChain`, saved by REAPER 7). It does not cover MIDI and OSC links,
learn, DirectX or AU plugins in detail.

A chain file can be placed anywhere. REAPER's standard folder is `FXChains/`
in its resource folder (or in its application folder, for a portable
installation). `Default_Track_Chain.RfxChain` in that folder is the chain
REAPER gives every new track (not the master track).

## Structure

Sections start with `<` and end with `>`; other entries are one line each.

### First entry

```
REQUIRED_CHANNELS val
```

The number of track channels the chain needs (absent when it needs 2).

### One plugin

Every plugin's entry starts with `BYPASS` and ends with `WAK`:

```
BYPASS a b [c]
```

- `a`: bypass (0: no, 1: yes).
- `b`: offline (0: online, 1: offline).

Then one of the sections below (VST, JS, DX, AU, video), then the optional
entries of "After the plugin section", then `WAK`.

### VST plugins (VST2 and VST3)

```
<VST "Name" filename 0 "alias" id{GUID} ""
  base64 lines: REAPER's pin header, then the plugin's state
>
```

- `"Name"`: `VST:` for VST2 effects, `VSTi:` for VST2 instruments, `VST3:`
  for VST3 effects, `VST3i:` for VST3 instruments, then the name and vendor:
  `"VST3: FxmeGate (FX-Mechanics)"`.
- `filename`: the plugin's file (`FxmeGate.vst3`).
- `0`: unknown.
- `"alias"`: the name the user gave the plugin in REAPER (empty: none).
- `id{GUID}`: for a VST3, a number of REAPER's and the class ID (the
  component's TUID in hexadecimal), for example
  `1853659042{ABCDEF019182FAEB46584D4547415445}`. A VST2 has its numeric ID.
- The base64 lines must not be changed by hand (see below).

### JS plugins (JSFX)

```
<JS [path/]filename "name"
  val1 val2 ... val64 [presetname]
>
<JS_SER
  base64: what the script's @serialize writes
>
```

- `[path/]filename`: the script, relative to the resource folder's
  `Effects/`, always with `/`.
- `"name"`: shown instead of the script's own name (empty: its own).
- `val1` to `val64`: the sliders' values, in the script's units; `-` for a
  slider that does not exist (also between values). `presetname`: the
  preset to use ("no preset" when it is not found).
- `JS_SER`: the script's serialized data, for scripts that have some.

The slider line is what the JSFX engine's `sx_saveState` writes (REAPER's
code, also in the open-source JSFX engine FxmeNet uses), and `sx_loadState`
reads it back; `JS_SER` is what `sx_saveSerState` writes, in base64.

A JS entry's pin connector is a section of its own, after `<JS` (seen on
`doc/chain3.RfxChain`, absent when the pins were never touched, which means
pin i on channel i):

```
<JS_PINMAP
  base64
>
```

little-endian: `int32 1000`, then for the inputs and then the outputs:
`int32 size` (of what follows), `int32 1000`, `int32 words per mask` (2:
64 channels), `int32 pins`, then each pin's mask in that many 32-bit
words (bit 0: channel 1). For guitar/chorus (1 input, 2 outputs):
`1000, 20, {1000, 2, 1, 0x1}, 28, {1000, 2, 2, 0x1, 0x2}`.

### DirectX plugins

```
<DX "DX: name" ""
  plugin settings
>
```

### AU plugins

```
<AU "AU: name" "name2" "alias" d e f
```

`AU:` for effects, `AUi:` for instruments; `alias` as for VST; the other
fields are unknown.

### Video processor

```
<VIDEO_EFFECT "Video processor" "Name"
  <CODE
  |code, every line starting with |
  >
  CODEPARM v1 ... v16
>
```

`CODEPARM`: the 16 knobs of the video effect.

### After the plugin section

These seem to work only for VST and JS plugins.

| Entry | Meaning |
|---|---|
| `FXID {GUID}` | REAPER's identifier of this plugin instance. |
| `WET value` | Wet amount, 0 to 1 (0.31: 31 %). |
| `MIDIPRESET id` | Channel for "Link to MIDI program change". |
| `PRESETNAME "name"` | Name of the preset; no effect, the state is in the base64. |
| `PARMALIAS a newname` | Parameter `a` (0 to max) shown as `newname`. |
| `PARM_TCP id1 [id2 ...]` | Parameters shown in the track controls. |
| `<COMMENT ... >` | The plugin's comment, encoded (written by REAPER only). |
| `WAK a b` | Ends the plugin: `a` sends all keyboard input to the plugin (0, 1); `b` unknown (0 or 1). |

### Parameter modulation and MIDI links

One section per modulated parameter:

```
<PROGRAMENV a[:name] b
  ...
>
```

- `a`: the parameter's index; `name`: its name; `b`: modulation on (0) or
  off (1).

| Entry | Meaning |
|---|---|
| `PARAMBASE val` | Baseline value, 0 to 2 (1: middle). |
| `LFO val` | LFO off (0) or on (1). |
| `LFOWT a b` | LFO strength (0 to 1) and direction (-1 negative, 0 centred, 1 positive). |
| `LFOSHAPE val` | 0 sine, 1 square, 2 saw L, 3 saw R, 4 triangle, 5 random. |
| `LFOSYNC a b c` | Tempo sync (0, 1); unknown; phase reset (0 on sync or loop, 1 free running). |
| `LFOSPEED a b` | Speed (0.124573: 1 Hz; 1: 8 Hz) and phase (0 to 1). |
| `AUDIOCTL val` | Audio control signal (sidechain) off (0) or on (1). |
| `AUDIOCTLWT a b` | Unknown; direction (-1, 0, 1). |
| `CHAN val` | Track channel of the control signal (-1: 1, 1: 2, 0: 1 and 2). |
| `STEREO val` | Unknown. |
| `RMS a b` | Attack and release, 0 to 1000. |
| `DBLO a`, `DBHI b` | Minimum (-60 to 11.9 dB) and maximum (-59.9 to 12 dB), minimum below maximum. |
| `X2 val`, `Y2 val` | Shaping curve point, 0 to 1 (0.5: centre). |
| `PLINK a b c d` | Link from MIDI or a parameter: scale (-1 to 1), unknown, unknown, offset (-1 to 1). |
| `MIDIPLINK a b c d` | MIDI link; fields unknown. |

## Pin mappings and VST3 state (found 2026-11-28)

The first base64 line of a `<VST` section is REAPER's header, little-endian:

```
int32   REAPER's id of the plugin
uint32  0xfeed5eee (magic)
int32   number of input pins, then one uint64 per input pin
int32   number of output pins, then one uint64 per output pin
int32   size of the state that follows
int32   1
int32   0x0000ffff (unknown)
```

**The pin connector is here.** Each pin has a 64-bit mask of track channels
(bit 0: channel 1). An input pin receives the sum of the track channels in
its mask. An output pin writes to the track channels in its mask (several
bits: copies). The pins are every bus of the plugin as REAPER set it up,
sidechains included: in `chain1`, FxmeGate and FxmeCompressor have 4 input
pins (main and sidechain), each mapped to its own channel (1 to 4) on a
4-channel track (`REQUIRED_CHANNELS 4`); TeAr, an instrument, has 0 input
pins. A pin with an empty mask is not connected. (Tracks of more than 64
channels need more than one mask per pin: not seen yet.)

The next lines are the VST3 state:

```
int32   size
int32   1
char[4] "VC2!"
int32   size of the component's state, then that state (IComponent::getState)
        then the controller's state (IEditController::getState)
```

then a few zero bytes (the last base64 line, `AAAAAAAA`). JUCE's VST3 host
keeps the same two states, in its own wrapping (an XML `VST3PluginState`
holding `IComponent` and `IEditController`, in base64), so one converts into
the other without loading the plugin.

The `{GUID}` of the `<VST` line identifies a VST3 exactly. REAPER's number
before it (also the first field of the pin header) is FNV-1a (32 bits) over
the GUID's 16 bytes in COM order (the first three groups byte-swapped:
bytes 3 2 1 0 5 4 7 6 8 ... 15); checked on three plugins. JUCE's
`uniqueId`, which the server's catalog uses, is `value = value * 31 + word`
over the GUID's four 32-bit words as written (`getNormalisedTUID`).

After the controller's state, REAPER adds a tail: 8 bytes, then the last
base64 line (6 bytes, or the preset's name and zeros: `\0Default\0...`).
