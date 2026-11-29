/*
  ------------------------------------------------------------------------------
    RfxChain.h

    REAPER's FX chain files (.RfxChain), JUCE-free: reading them, and what
    an FxmeNet chain needs from them (doc/chain-files-plan.md, the format in
    doc/RfxChain_doc.md).

      - parse(): the file's entries, plugin by plugin: its kind (VST3, VST2,
        JS, other), names, GUID, bypass, REAPER's pin connector (a 64-bit
        mask of track channels per pin) and, for a VST3, the component's and
        the controller's states (REAPER's "VC2!" wrapping undone);
      - juceUid(): the VST3's id as JUCE (and so the server's catalog)
        computes it from the GUID; reaperId(): REAPER's own number;
      - toRouting(): REAPER's pin connector as FxmeNet routing. REAPER runs
        the plugins in series over the track's channels: an input pin gets
        the sum of the channels in its mask, an output pin replaces the
        channels in its mask, a channel no output writes passes through.
        Simulating that gives, for each input pin (of a slot, and of
        OUTPUTS), the output pins it is fed by; the pins whose sources
        differ from FxmeNet's default rule become manual pins.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <FxmeNet/chain/Routing.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace fxmenet::reaper
{

//==============================================================================
// Base64 (REAPER's: the standard alphabet, each line padded on its own).

inline std::vector<std::uint8_t> base64Decode (const std::string& text)
{
    auto value = [] (char c) -> int
    {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::vector<std::uint8_t> out;
    std::uint32_t acc = 0;
    int bits = 0;
    for (char c : text)
    {
        if (c == '=')
            break;
        const int v = value (c);
        if (v < 0)
            continue;   // whitespace
        acc = (acc << 6) | (std::uint32_t) v;
        bits += 6;
        if (bits >= 8)
        {
            bits -= 8;
            out.push_back ((std::uint8_t) ((acc >> bits) & 0xff));
        }
    }
    return out;
}

inline std::string base64Encode (const std::uint8_t* data, std::size_t size)
{
    static const char* chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve ((size + 2) / 3 * 4);
    for (std::size_t i = 0; i < size; i += 3)
    {
        const std::uint32_t n = ((std::uint32_t) data[i] << 16)
                              | (i + 1 < size ? (std::uint32_t) data[i + 1] << 8 : 0)
                              | (i + 2 < size ? (std::uint32_t) data[i + 2] : 0);
        out += chars[(n >> 18) & 63];
        out += chars[(n >> 12) & 63];
        out += i + 1 < size ? chars[(n >> 6) & 63] : '=';
        out += i + 2 < size ? chars[n & 63] : '=';
    }
    return out;
}

//==============================================================================
// Identifiers.

/** The 16 bytes of a GUID written as 32 hexadecimal digits (as REAPER and
    the VST3 SDK's FUID::toString write it); false when it is not one. */
inline bool guidBytes (const std::string& hex, std::uint8_t (&out)[16])
{
    if (hex.size() != 32)
        return false;
    for (int i = 0; i < 16; ++i)
    {
        int byte = 0;
        for (int k = 0; k < 2; ++k)
        {
            const char c = hex[(std::size_t) (2 * i + k)];
            const int v = (c >= '0' && c <= '9') ? c - '0'
                        : (c >= 'a' && c <= 'f') ? c - 'a' + 10
                        : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
            if (v < 0)
                return false;
            byte = byte * 16 + v;
        }
        out[i] = (std::uint8_t) byte;
    }
    return true;
}

/** The VST3's id as JUCE computes it (PluginDescription::uniqueId: a hash
    of the GUID's four 32-bit words), which the server's catalog uses. */
inline std::uint32_t juceUid (const std::string& guidHex)
{
    std::uint8_t b[16];
    if (! guidBytes (guidHex, b))
        return 0;
    std::uint32_t value = 0;
    for (int w = 0; w < 4; ++w)
    {
        const std::uint32_t word = ((std::uint32_t) b[4 * w] << 24) | ((std::uint32_t) b[4 * w + 1] << 16)
                                 | ((std::uint32_t) b[4 * w + 2] << 8) | (std::uint32_t) b[4 * w + 3];
        value = value * 31 + word;
    }
    return value;
}

/** REAPER's number before the GUID on a VST3's line (and first in its pin
    header): FNV-1a over the GUID's bytes in COM order. Found 2026-11-29 on
    three plugins of doc/chain1 and chain2. */
inline std::uint32_t reaperId (const std::string& guidHex)
{
    std::uint8_t b[16];
    if (! guidBytes (guidHex, b))
        return 0;
    const std::uint8_t com[16] = { b[3], b[2], b[1], b[0], b[5], b[4], b[7], b[6],
                                   b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15] };
    std::uint32_t h = 2166136261u;
    for (auto c : com)
        h = (h ^ c) * 16777619u;
    return h;
}

//==============================================================================
struct Plugin
{
    enum class Kind { vst3, vst2, js, other };

    Kind kind = Kind::other;
    std::string type;          ///< "VST3", "VST3i", "VST", "VSTi", "JS", "AU", "CLAP", ...
    std::string name, vendor;  ///< from REAPER's display name, "VST3: Name (Vendor)"
    std::string alias;         ///< the name the user gave it in REAPER (empty: none)
    std::string fileName;      ///< VST: the plugin's file; JS: the script's path under Effects/
    std::string guid;          ///< VST3: 32 hexadecimal digits
    bool bypassed = false, offline = false;

    bool hasPins = false;
    std::vector<std::uint64_t> inputPins, outputPins;   ///< track channels per pin (bit 0: channel 1)

    std::vector<std::uint8_t> component, controller;    ///< VST3: IComponent and IEditController states
    std::vector<std::uint8_t> vstChunk;                 ///< VST2: the plugin's chunk (not hosted)

    std::string jsState;                                ///< JS: the sliders' line, as sx_saveState writes it (64 values, "-": none, then the preset)
    std::vector<std::uint8_t> serialized;               ///< JS: @serialize data (JS_SER)

    std::string presetName;
    double wet = 1.0;
    std::vector<std::string> ignored;                   ///< entries FxmeNet has no use for (once each)

    /** The name shown in messages. */
    std::string label() const   { return alias.empty() ? name : alias; }
};

struct Chain
{
    int requiredChannels = 2;
    std::vector<Plugin> plugins;
};

namespace detail
{
    inline std::string trim (const std::string& s)
    {
        const auto a = s.find_first_not_of (" \t\r\n");
        if (a == std::string::npos)
            return {};
        const auto b = s.find_last_not_of (" \t\r\n");
        return s.substr (a, b - a + 1);
    }

    /** A line's tokens: separated by spaces, a token starting with " ' or `
        running to the same character. */
    inline std::vector<std::string> tokens (const std::string& line)
    {
        std::vector<std::string> out;
        std::size_t i = 0;
        while (i < line.size())
        {
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t'))
                ++i;
            if (i >= line.size())
                break;
            const char q = line[i];
            if (q == '"' || q == '\'' || q == '`')
            {
                const auto end = line.find (q, i + 1);
                out.push_back (line.substr (i + 1, end == std::string::npos ? std::string::npos : end - i - 1));
                i = end == std::string::npos ? line.size() : end + 1;
            }
            else
            {
                auto end = line.find_first_of (" \t", i);
                if (end == std::string::npos)
                    end = line.size();
                out.push_back (line.substr (i, end - i));
                i = end;
            }
        }
        return out;
    }

    /** A section: its first line's tokens ("<VST" ...), its lines, and the
        sections inside it. */
    struct Block
    {
        std::vector<std::string> header;
        std::vector<std::string> lines;
        std::vector<Block> children;
    };

    /** An entry of the file, in order: a line, or a section. */
    struct Item
    {
        std::vector<std::string> line;   ///< tokens, when not a section
        Block block;
        bool isBlock = false;
    };

    inline void readBlock (const std::vector<std::string>& lines, std::size_t& i, Block& block)
    {
        while (i < lines.size())
        {
            const auto t = trim (lines[i++]);
            if (t == ">")
                return;
            if (! t.empty() && t[0] == '<')
            {
                Block child;
                child.header = tokens (t);
                readBlock (lines, i, child);
                block.children.push_back (std::move (child));
            }
            else if (! t.empty())
            {
                block.lines.push_back (t);
            }
        }
    }

    inline std::uint32_t u32 (const std::vector<std::uint8_t>& b, std::size_t at)
    {
        return at + 4 <= b.size() ? (std::uint32_t) b[at] | ((std::uint32_t) b[at + 1] << 8)
                                        | ((std::uint32_t) b[at + 2] << 16) | ((std::uint32_t) b[at + 3] << 24)
                                  : 0;
    }

    inline std::uint64_t u64 (const std::vector<std::uint8_t>& b, std::size_t at)
    {
        return (std::uint64_t) u32 (b, at) | ((std::uint64_t) u32 (b, at + 4) << 32);
    }

    /** "VST3: Name (Vendor)": the type before the colon, the vendor in the
        last parentheses. */
    inline void splitDisplayName (const std::string& display, Plugin& p)
    {
        auto rest = display;
        if (const auto colon = display.find (": "); colon != std::string::npos)
        {
            p.type = display.substr (0, colon);
            rest = display.substr (colon + 2);
        }
        rest = trim (rest);
        if (! rest.empty() && rest.back() == ')')
            if (const auto open = rest.rfind (" ("); open != std::string::npos)
            {
                p.vendor = rest.substr (open + 2, rest.size() - open - 3);
                rest = rest.substr (0, open);
            }
        p.name = rest;
    }

    /** A <VST section: names, the GUID, the pin header, the states. */
    inline bool readVst (const Block& block, Plugin& p, std::string& error)
    {
        const auto& h = block.header;
        if (h.size() < 2)
        {
            error = "a VST entry without a name";
            return false;
        }
        splitDisplayName (h[1], p);
        if (h.size() > 2) p.fileName = h[2];
        if (h.size() > 4) p.alias = h[4];
        p.kind = (p.type == "VST3" || p.type == "VST3i") ? Plugin::Kind::vst3 : Plugin::Kind::vst2;
        if (p.kind == Plugin::Kind::vst3 && h.size() > 5)
        {
            const auto open = h[5].find ('{'), close = h[5].find ('}');
            if (open != std::string::npos && close != std::string::npos && close > open)
                p.guid = h[5].substr (open + 1, close - open - 1);
        }
        if (block.lines.empty())
            return true;

        // The pin header (doc/RfxChain_doc.md).
        const auto head = base64Decode (block.lines[0]);
        if (u32 (head, 4) == 0xfeed5eeeu)
        {
            std::size_t at = 8;
            const auto numIn = (int) u32 (head, at);
            at += 4;
            for (int k = 0; k < numIn && at + 8 <= head.size(); ++k, at += 8)
                p.inputPins.push_back (u64 (head, at));
            const auto numOut = (int) u32 (head, at);
            at += 4;
            for (int k = 0; k < numOut && at + 8 <= head.size(); ++k, at += 8)
                p.outputPins.push_back (u64 (head, at));
            p.hasPins = true;
        }

        // The state: each line is base64 padded on its own.
        std::vector<std::uint8_t> body;
        for (std::size_t k = 1; k < block.lines.size(); ++k)
        {
            const auto part = base64Decode (block.lines[k]);
            body.insert (body.end(), part.begin(), part.end());
        }
        if (p.kind == Plugin::Kind::vst3)
        {
            // int32 size, int32 1, "VC2!", int32 component size, the
            // component, the controller (to the end of `size`), REAPER's tail.
            if (body.size() < 16 || std::memcmp (body.data() + 8, "VC2!", 4) != 0)
            {
                error = p.name + ": its VST3 state is not in the expected form";
                return false;
            }
            const std::size_t size = u32 (body, 0), componentSize = u32 (body, 12);
            const std::size_t end = std::min (body.size(), 8 + size);
            if (16 + componentSize > end)
            {
                error = p.name + ": its VST3 state is cut short";
                return false;
            }
            p.component.assign (body.begin() + 16, body.begin() + (std::ptrdiff_t) (16 + componentSize));
            p.controller.assign (body.begin() + (std::ptrdiff_t) (16 + componentSize), body.begin() + (std::ptrdiff_t) end);
        }
        else
        {
            p.vstChunk = std::move (body);
        }
        return true;
    }

    /** A JS entry's <JS_PINMAP: int32 1000, then for the inputs and the
        outputs: int32 size, then { int32 1000, int32 words per mask (2: 64
        channels), int32 pins, the masks }. Found 2026-11-29 on
        doc/chain3.RfxChain (guitar/chorus: 1 input on channel 1, 2 outputs
        on channels 1 and 2). Channels above 64 are not read. */
    inline bool readJsPinMap (const Block& block, Plugin& p)
    {
        std::vector<std::uint8_t> b;
        for (auto& l : block.lines)
        {
            const auto part = base64Decode (l);
            b.insert (b.end(), part.begin(), part.end());
        }
        if (u32 (b, 0) != 1000)
            return false;
        std::size_t at = 4;
        std::vector<std::uint64_t> sides[2];
        for (auto& pins : sides)
        {
            const std::size_t size = u32 (b, at);
            const std::size_t start = at + 4;
            if (start + size > b.size() || size < 12 || u32 (b, start) != 1000)
                return false;
            const std::size_t words = u32 (b, start + 4), count = u32 (b, start + 8);
            if (words == 0 || 12 + count * words * 4 > size)
                return false;
            for (std::size_t k = 0; k < count; ++k)
            {
                const auto first = start + 12 + k * words * 4;
                pins.push_back (words >= 2 ? u64 (b, first) : (std::uint64_t) u32 (b, first));
            }
            at = start + size;
        }
        p.inputPins = std::move (sides[0]);
        p.outputPins = std::move (sides[1]);
        p.hasPins = true;
        return true;
    }

    inline void addIgnored (Plugin& p, const std::string& what)
    {
        if (std::find (p.ignored.begin(), p.ignored.end(), what) == p.ignored.end())
            p.ignored.push_back (what);
    }
} // namespace detail

/** Reads a chain file's text. False, with the reason, when it is not one. */
inline bool parse (const std::string& text, Chain& chain, std::string& error)
{
    using namespace detail;
    chain = {};

    std::vector<std::string> lines;
    {
        std::size_t start = 0;
        while (start <= text.size())
        {
            auto end = text.find ('\n', start);
            if (end == std::string::npos)
                end = text.size();
            lines.push_back (text.substr (start, end - start));
            start = end + 1;
        }
    }

    std::vector<Item> items;
    for (std::size_t i = 0; i < lines.size();)
    {
        const auto t = trim (lines[i++]);
        if (t.empty())
            continue;
        Item item;
        if (t[0] == '<')
        {
            item.isBlock = true;
            item.block.header = tokens (t);
            readBlock (lines, i, item.block);
        }
        else
        {
            item.line = tokens (t);
        }
        items.push_back (std::move (item));
    }

    Plugin* current = nullptr;
    for (auto& item : items)
    {
        if (item.isBlock)
        {
            const auto tag = item.block.header.empty() ? std::string() : item.block.header[0].substr (1);
            if (current == nullptr)
            {
                error = "a <" + tag + " section outside a plugin (not an FX chain file?)";
                return false;
            }
            if (tag == "VST")
            {
                if (! readVst (item.block, *current, error))
                    return false;
            }
            else if (tag == "JS")
            {
                current->kind = Plugin::Kind::js;
                current->type = "JS";
                const auto& h = item.block.header;
                if (h.size() > 1) current->fileName = h[1];
                if (h.size() > 2) current->alias = h[2];
                current->name = current->fileName;
                if (! item.block.lines.empty())
                    current->jsState = item.block.lines[0];
            }
            else if (tag == "JS_PINMAP")
            {
                if (! readJsPinMap (item.block, *current))
                    addIgnored (*current, tag + " (not understood)");
            }
            else if (tag == "JS_SER")
            {
                for (auto& l : item.block.lines)
                {
                    const auto part = base64Decode (l);
                    current->serialized.insert (current->serialized.end(), part.begin(), part.end());
                }
            }
            else if (tag == "AU" || tag == "DX" || tag == "CLAP" || tag == "LV2" || tag == "VIDEO_EFFECT")
            {
                current->kind = Plugin::Kind::other;
                current->type = tag;
                if (item.block.header.size() > 1)
                    splitDisplayName (item.block.header[1], *current);
                current->type = tag;
            }
            else
            {
                addIgnored (*current, tag);   // PROGRAMENV, COMMENT, ...
            }
            continue;
        }

        const auto& t = item.line;
        const auto& key = t[0];
        if (key == "REQUIRED_CHANNELS" && t.size() > 1)
        {
            chain.requiredChannels = std::max (1, std::atoi (t[1].c_str()));
        }
        else if (key == "BYPASS")
        {
            chain.plugins.emplace_back();
            current = &chain.plugins.back();
            current->bypassed = t.size() > 1 && t[1] == "1";
            current->offline = t.size() > 2 && t[2] == "1";
        }
        else if (current == nullptr)
        {
            continue;   // something before the first plugin
        }
        else if (key == "PRESETNAME" && t.size() > 1)
        {
            current->presetName = t[1];
        }
        else if (key == "WET" && t.size() > 1)
        {
            current->wet = std::atof (t[1].c_str());
        }
        else if (key != "FXID" && key != "WAK")
        {
            addIgnored (*current, key);   // PARM_TCP, PARMALIAS, MIDIPRESET, ...
        }
    }

    if (chain.plugins.empty())
    {
        error = "no plugin in this file (not an FX chain file?)";
        return false;
    }
    return true;
}

//==============================================================================
/** One slot of the chain as REAPER mapped it: its box (its buses, as
    FxmeNet knows them) and REAPER's pin masks. `pins` null: a slot REAPER
    did not see as such (not hosted here); it leaves the channels as they
    are, as a REAPER plugin that is not there. */
struct MappedSlot
{
    chain::Box box;
    const Plugin* pins = nullptr;
};

/** REAPER's pin connector as FxmeNet routing over `width` channels (the
    model's INPUTS and OUTPUTS, wire::maxChannels): the manual pins to set,
    the rest following `options`' default rule. `notes` gets what does not
    translate exactly. */
inline std::vector<chain::ManualInput> toRouting (const std::vector<MappedSlot>& slots, chain::Options options,
                                                  int width, std::vector<std::string>& notes)
{
    using chain::Pin;
    width = std::max (1, std::min (64, width));

    // What each track channel holds: the output pins that last wrote it.
    std::vector<std::set<Pin>> holders ((std::size_t) width);
    for (int c = 0; c < width; ++c)
        holders[(std::size_t) c].insert ({ chain::inputsBox, c });

    std::vector<std::pair<Pin, std::vector<Pin>>> wanted;
    auto channelsOf = [width] (std::uint64_t mask)
    {
        std::vector<int> out;
        for (int c = 0; c < width; ++c)
            if ((mask >> c) & 1)
                out.push_back (c);
        return out;
    };

    std::vector<Plugin> identities;   // plugins saved without a pin header
    identities.reserve (slots.size());
    for (auto& slot : slots)
    {
        const auto* p = slot.pins;
        if (p == nullptr)
            continue;
        const auto& box = slot.box;
        if (! p->hasPins)
        {
            // No pin connector saved (a JS entry without <JS_PINMAP):
            // REAPER's default, pin i on channel i.
            identities.push_back (*p);
            auto& q = identities.back();
            for (int i = 0; i < box.numInputs(); ++i)
                q.inputPins.push_back (i < 64 ? (std::uint64_t) 1 << i : 0);
            for (int o = 0; o < box.numOutputs(); ++o)
                q.outputPins.push_back (o < 64 ? (std::uint64_t) 1 << o : 0);
            q.hasPins = true;
            p = &q;
        }
        const auto label = p->label();

        // Pins REAPER connected that FxmeNet does not have are lost: said.
        // (FxmeNet's extra inputs are left unconnected below, as REAPER has
        // nothing on them; its extra outputs feed nothing.)
        bool lost = false;
        for (std::size_t i = (std::size_t) std::max (0, box.numInputs()); i < p->inputPins.size(); ++i)
            lost = lost || p->inputPins[i] != 0;
        for (std::size_t o = (std::size_t) std::max (0, box.numOutputs()); o < p->outputPins.size(); ++o)
            lost = lost || p->outputPins[o] != 0;
        if (lost)
            notes.push_back (label + ": REAPER connected " + std::to_string (p->inputPins.size()) + " in / "
                             + std::to_string (p->outputPins.size()) + " out pins, FxmeNet has "
                             + std::to_string (box.numInputs()) + " / " + std::to_string (box.numOutputs())
                             + ": the pins in common are connected");
        if (width < 64)
            for (auto m : p->inputPins)
                if (m >> width)
                    notes.push_back (label + ": channels above " + std::to_string (width) + " left out");

        const int ins = std::min ((int) p->inputPins.size(), box.numInputs());
        for (int i = 0; i < ins; ++i)
        {
            std::set<Pin> sources;
            for (int c : channelsOf (p->inputPins[(std::size_t) i]))
                sources.insert (holders[(std::size_t) c].begin(), holders[(std::size_t) c].end());
            wanted.push_back ({ { box.id, i }, std::vector<Pin> (sources.begin(), sources.end()) });
        }
        for (int i = ins; i < box.numInputs(); ++i)
            wanted.push_back ({ { box.id, i }, {} });   // no such pin in REAPER: nothing on it

        // Several pins written to one channel are summed; a written channel
        // is replaced.
        std::vector<std::set<Pin>> written ((std::size_t) width);
        std::vector<bool> touched ((std::size_t) width, false);
        const int outs = std::min ((int) p->outputPins.size(), box.numOutputs());
        bool oneToOne = true;
        for (int o = 0; o < outs; ++o)
        {
            const auto mask = p->outputPins[(std::size_t) o];
            if (mask != (o < 64 ? (std::uint64_t) 1 << o : 0))
                oneToOne = false;
            for (int c : channelsOf (mask))
            {
                written[(std::size_t) c].insert ({ box.id, o });
                touched[(std::size_t) c] = true;
            }
        }
        for (int i = 0; i < ins; ++i)
            if (p->inputPins[(std::size_t) i] != ((std::uint64_t) 1 << i))
                oneToOne = false;
        for (int c = 0; c < width; ++c)
            if (touched[(std::size_t) c])
                holders[(std::size_t) c] = std::move (written[(std::size_t) c]);

        if (p->bypassed && ! oneToOne)
            notes.push_back (label + " is bypassed with its pins not mapped one to one: FxmeNet's bypass "
                             "passes input i to output i, REAPER's leaves the channels as they are");
    }

    for (int c = 0; c < width; ++c)
        wanted.push_back ({ { chain::outputsBox, c },
                            std::vector<Pin> (holders[(std::size_t) c].begin(), holders[(std::size_t) c].end()) });

    // Keep only what the default rule does not give.
    chain::Routing model;
    model.setOptions (options);
    std::vector<chain::Box> boxes { chain::Box::makeInputs (width) };
    for (auto& slot : slots)
        boxes.push_back (slot.box);
    boxes.push_back (chain::Box::makeOutputs (width));
    model.setBoxes (boxes);

    std::vector<chain::ManualInput> manual;
    for (auto& [pin, sources] : wanted)
    {
        auto automatic = model.sourcesOf (pin);
        std::sort (automatic.begin(), automatic.end());
        if (automatic != sources)
            manual.push_back ({ pin, sources });
    }
    return manual;
}

} // namespace fxmenet::reaper
