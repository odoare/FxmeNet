/*
  ------------------------------------------------------------------------------
    Tooltips.h

    Every hover-help string of FxmeNet. No tooltip literal anywhere else.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

namespace fxmenet::plugin::tips
{
    inline constexpr auto server     = "The server: pick one found on the network, or type host or host:port.";
    inline constexpr auto find       = "Look for FxmeNet servers on the local network (broadcast).";
    inline constexpr auto connect    = "Connect to the server, or disconnect (the audio then passes dry).";
    inline constexpr auto catalog    = "The plugins installed on the server. Double-click one, or select it and press Add.";
    inline constexpr auto add        = "Add the selected server plugin at the end of the chain.";
    inline constexpr auto compactLists = "Narrow the plugin lists to the plugins' names, leaving more room to the tabs (the details stay in the hover help). Click again to widen them.";
    inline constexpr auto chainFile = "Save the chain to a file (its plugins with their settings, the routing and the mapping), or replace it with a saved one.";
    inline constexpr auto filter     = "Show only the plugins whose name or vendor contains these letters (several words: all of them). Return adds the selected one, Escape clears.";
    inline constexpr auto chain      = "The chain, processed on the server from top to bottom.";
    inline constexpr auto moveUp     = "Move the selected plugin up the chain.";
    inline constexpr auto moveDown   = "Move the selected plugin down the chain.";
    inline constexpr auto bypass     = "Bypass the selected plugin (on the server).";
    inline constexpr auto remove     = "Remove the selected plugin from the chain.";
    inline constexpr auto statistics = "Latency reported to the host, network round trip, blocks played as silence because their reply came too late, and blocks saved by waiting a little for them.";
    inline constexpr auto tooltips   = "Hover help on the controls: on or off (all instances).";
    inline constexpr auto gear       = "Settings: the GUI size (all instances).";

    inline constexpr auto paramSlider   = "The parameter's value on the server (normalised). Double-click for the default.";
    inline constexpr auto paramPool     = "The automation parameter of this plugin it is mapped to, as the DAW lists it.";
    inline constexpr auto learn         = "Learn: then move any of FxmeNet's automation parameters in the DAW, and it controls this parameter.";
    inline constexpr auto map           = "Map to the first free automation parameter, or unmap.";
    inline constexpr auto mappingList   = "Every automation parameter in use and what it controls. Select some, then Unmap.";
    inline constexpr auto unmap         = "Free the selected automation parameters.";
    inline constexpr auto unmapAll      = "Free every automation parameter.";
    inline constexpr auto blockSize     = "Samples per block sent to the server: smaller gives less latency, more packets.";
    inline constexpr auto budget        = "Blocks of time a reply has to come back: more survives a busier network, at more latency.";
    inline constexpr auto processing    = "Where the chain plays. Server: on the server (silence while there is none). Local: on this computer, with the plugins installed here (no connection; plugins missing here are passed through). Auto: on the server, and on this computer while the server is lost.";
    inline constexpr auto autoReturn    = "Auto: once the server is back, play there again by itself (a short crossfade). Off: keep playing here until you press Back to the server.";
    inline constexpr auto backToServer  = "The server is back: play there again (a short crossfade).";
    inline constexpr auto mainLayouts   = "Channels of the plugin's main input and output, among the counts it accepts. Some plugins adapt to it: the IEM ambisonic plugins set their order from it (4 channels: order 1, 16: order 3).";
    inline constexpr auto preload       = "Auto: keep every plugin's local copy loaded while the server plays, so that losing it switches at once (memory on this computer, no processing). Off: load them only when the server is lost (silence while they load).";
    inline constexpr auto editorView    = "Switch between the plugin's own editor (a local copy, its audio still on the server) and generic controls.";
    inline constexpr auto lastTouched   = "The control last moved in the plugin's editor: map it to an automation parameter, unmap it, or learn one moved in the DAW.";
    inline constexpr auto rescan        = "Look for plugins installed or changed on this computer since the last scan.";
    inline constexpr auto fullRescan    = "Scan every plugin on this computer again, ignoring the cache.";
    inline constexpr auto flushOnReset  = "When the DAW resets the plugin (start, stop, seek), drop the audio on its way back from the server: silence for the latency, as a local plugin clearing its delay line. For every FxmeNet instance.";
    inline constexpr auto logEvents     = "Write what the audio thread sees around transport events (resets, play / stop, jumps, concealed blocks) to fxmenet-client-events.log in the FX-Mechanics settings folder. For every FxmeNet instance.";
    inline constexpr auto jsfxRescan    = "Look again for JSFX scripts on this computer.";
    inline constexpr auto jsfxFolders   = "Folders searched for JSFX scripts besides REAPER's Effects folder. A folder is laid out as REAPER's: scripts in subfolders, their data in a Data folder next to it.";
    inline constexpr auto pluginFolders = "Folders searched for plugins besides the standard VST3 ones (with their subfolders).";
}
