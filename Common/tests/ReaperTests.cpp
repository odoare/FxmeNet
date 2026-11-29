/*
  ------------------------------------------------------------------------------
    ReaperTests.cpp

    REAPER FX chain files (Common/FxmeNet/reaper, doc/chain-files-plan.md),
    on the two chains REAPER saved in doc/:

      - chain1.RfxChain: a 4-channel track, FxmeGate and FxmeCompressor
        with their sidechains on channels 3 and 4, then FxmeNeuralAmp and
        FxmeCab;
      - chain2.RfxChain: TeAr and Camshaft (instruments), FxmeStereoDelay.

    Checked: the entries, names, GUIDs, pins and states read; the ids
    (JUCE's, as in the server's catalog, and REAPER's own); the VST3 state
    into JUCE's form and back; the routing: chain1's sidechains become
    manual pins and nothing else does, chain2 needs none.

    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include <juce_core/juce_core.h>

#include <FxmeNet/reaper/RfxChain.h>
#include <FxmeNet/reaper/Vst3State.h>

#include <cstdio>

namespace
{
    int failures = 0, checks = 0;

    bool check (bool condition, const char* what, int line)
    {
        ++checks;
        if (! condition)
        {
            ++failures;
            std::printf ("  FAIL (line %d): %s\n", line, what);
        }
        return condition;
    }

    #define CHECK(cond) check ((cond), #cond, __LINE__)

    namespace reaper = fxmenet::reaper;
    namespace chain = fxmenet::chain;

    bool load (const char* name, reaper::Chain& out)
    {
        const auto file = juce::File (FXMENET_DOC_DIR).getChildFile (name);
        std::string error;
        const bool ok = reaper::parse (file.loadFileAsString().toStdString(), out, error);
        if (! ok)
            std::printf ("  %s: %s\n", name, error.c_str());
        return ok;
    }

    chain::Box box (std::uint32_t id, std::vector<chain::Bus> ins, std::vector<chain::Bus> outs)
    {
        chain::Box b;
        b.id = id;
        b.inputs = std::move (ins);
        b.outputs = std::move (outs);
        return b;
    }

    void testBase64()
    {
        const std::uint8_t bytes[] = { 0, 1, 2, 250, 251, 252, 253 };
        for (std::size_t n = 0; n <= sizeof (bytes); ++n)
        {
            const auto text = reaper::base64Encode (bytes, n);
            const auto back = reaper::base64Decode (text);
            CHECK (back == std::vector<std::uint8_t> (bytes, bytes + n));
        }
    }

    void testChain1()
    {
        std::printf ("chain1.RfxChain\n");
        reaper::Chain c;
        if (! CHECK (load ("chain1.RfxChain", c)))
            return;
        CHECK (c.requiredChannels == 4);
        if (! CHECK (c.plugins.size() == 4))
            return;

        const auto& gate = c.plugins[0];
        CHECK (gate.kind == reaper::Plugin::Kind::vst3);
        CHECK (gate.type == "VST3");
        CHECK (gate.name == "FxmeGate");
        CHECK (gate.vendor == "FX-Mechanics");
        CHECK (gate.fileName == "FxmeGate.vst3");
        CHECK (gate.guid == "ABCDEF019182FAEB46584D4547415445");
        CHECK (! gate.bypassed);
        CHECK (gate.hasPins);
        CHECK ((gate.inputPins == std::vector<std::uint64_t> { 1, 2, 4, 8 }));
        CHECK ((gate.outputPins == std::vector<std::uint64_t> { 1, 2, 4, 8 }));
        CHECK (reaper::juceUid (gate.guid) == 0x1a5ac12au);   // the server's catalog
        CHECK (reaper::reaperId (gate.guid) == 1853659042u);  // the number on its line
        CHECK (reaper::reaperId (c.plugins[1].guid) == 439120954u);

        // The component's state is the plugin's (a JUCE plugin: its XML).
        CHECK (gate.component.size() == 754);
        CHECK (gate.controller.size() == 61);
        CHECK (juce::String::fromUTF8 ((const char*) gate.component.data(), 5) == "<?xml");

        CHECK (c.plugins[2].name == "FxmeNeuralAmp");
        CHECK ((c.plugins[2].inputPins == std::vector<std::uint64_t> { 1, 2 }));
        CHECK (c.plugins[2].component.size() > 170000);   // its model, embedded
        CHECK (c.plugins[3].name == "FxmeCab");

        // The state into JUCE's form, and back.
        const auto juceState = reaper::toJuceVst3State (gate.component, gate.controller);
        std::vector<std::uint8_t> component, controller;
        CHECK (reaper::fromJuceVst3State (juceState, component, controller));
        CHECK (component == gate.component);
        CHECK (controller == gate.controller);

        // The routing, with the buses FxmeNet would report: the gate and the
        // compressor have a main and a sidechain input, then stereo plugins.
        // (REAPER saw 4 outputs on each: on a 4-channel track it gives the
        // plugins that many; the boxes here take its counts.)
        std::vector<reaper::MappedSlot> slots;
        slots.push_back ({ box (1, { { "Main", 2, true }, { "Sidechain", 2, false } }, { { "Main", 4, true } }), &c.plugins[0] });
        slots.push_back ({ box (2, { { "Main", 2, true }, { "Sidechain", 2, false } }, { { "Main", 4, true } }), &c.plugins[1] });
        slots.push_back ({ box (3, { { "Main", 2, true } }, { { "Main", 4, true } }), &c.plugins[2] });
        slots.push_back ({ box (4, { { "Main", 2, true } }, { { "Main", 4, true } }), &c.plugins[3] });
        std::vector<std::string> notes;
        const auto manual = reaper::toRouting (slots, {}, 64, notes);
        CHECK (notes.empty());
        for (auto& n : notes)
            std::printf ("  note: %s\n", n.c_str());

        // The sidechains only: the gate's from channels 3 and 4 of the
        // track (the DAW's inputs), the compressor's from the gate's outputs
        // 3 and 4 (which replaced those channels).
        if (CHECK (manual.size() == 4))
        {
            CHECK ((manual[0].input == chain::Pin { 1, 2 }));
            CHECK ((manual[0].sources == std::vector<chain::Pin> { { chain::inputsBox, 2 } }));
            CHECK ((manual[1].input == chain::Pin { 1, 3 }));
            CHECK ((manual[1].sources == std::vector<chain::Pin> { { chain::inputsBox, 3 } }));
            CHECK ((manual[2].input == chain::Pin { 2, 2 }));
            CHECK ((manual[2].sources == std::vector<chain::Pin> { { 1, 2 } }));
            CHECK ((manual[3].input == chain::Pin { 2, 3 }));
            CHECK ((manual[3].sources == std::vector<chain::Pin> { { 1, 3 } }));
        }

        // A plugin not hosted here (null pins) leaves the channels as they
        // are: the compressor's sidechain then comes from the DAW's inputs.
        slots[0].pins = nullptr;
        notes.clear();
        const auto without = reaper::toRouting (slots, {}, 64, notes);
        bool found = false;
        for (auto& m : without)
            if (m.input == chain::Pin { 2, 2 })
                found = (m.sources == std::vector<chain::Pin> { { chain::inputsBox, 2 } });
        CHECK (found);

        // Fewer pins in FxmeNet than in REAPER: noted, the common ones kept.
        slots[0].pins = &c.plugins[0];
        slots[0].box = box (1, { { "Main", 2, true } }, { { "Main", 2, true } });
        notes.clear();
        reaper::toRouting (slots, {}, 64, notes);
        CHECK (notes.size() == 1);
    }

    void testChain2()
    {
        std::printf ("chain2.RfxChain\n");
        reaper::Chain c;
        if (! CHECK (load ("chain2.RfxChain", c)))
            return;
        CHECK (c.requiredChannels == 2);
        if (! CHECK (c.plugins.size() == 3))
            return;
        CHECK (c.plugins[0].type == "VST3i");
        CHECK (c.plugins[0].name == "TeAr");
        CHECK (c.plugins[0].inputPins.empty());
        CHECK ((c.plugins[0].outputPins == std::vector<std::uint64_t> { 1, 2 }));
        CHECK (c.plugins[1].name == "Camshaft");
        CHECK (c.plugins[1].presetName == "Default");
        CHECK (reaper::reaperId (c.plugins[0].guid) == 413857905u);
        CHECK (c.plugins[2].name == "FxmeStereoDelay");

        // A plain serial chain: the default rule does it all.
        std::vector<reaper::MappedSlot> slots;
        slots.push_back ({ box (1, {}, { { "Main", 2, true } }), &c.plugins[0] });
        slots.push_back ({ box (2, {}, { { "Main", 2, true } }), &c.plugins[1] });
        slots.push_back ({ box (3, { { "Main", 2, true } }, { { "Main", 2, true } }), &c.plugins[2] });
        std::vector<std::string> notes;
        CHECK (reaper::toRouting (slots, {}, 64, notes).empty());
        CHECK (notes.empty());
    }

    void testJs()
    {
        std::printf ("JS entry\n");
        const std::string text =
            "BYPASS 0 0\n"
            "<JS utility/volume \"\"\n"
            "  -6 0 - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -\n"
            ">\n"
            "<JS_SER\n"
            "  AAAgQQ==\n"
            ">\n"
            "FXID {00000000-0000-0000-0000-000000000000}\n"
            "WAK 0 0\n";
        reaper::Chain c;
        std::string error;
        if (! CHECK (reaper::parse (text, c, error)) || ! CHECK (c.plugins.size() == 1))
            return;
        const auto& js = c.plugins[0];
        CHECK (js.kind == reaper::Plugin::Kind::js);
        CHECK (js.fileName == "utility/volume");
        CHECK (js.jsState.rfind ("-6 0 - -", 0) == 0);   // the line as it is, for sx_loadState
        CHECK ((js.serialized == std::vector<std::uint8_t> { 0, 0, 0x20, 0x41 }));   // 10.0f
        CHECK (! js.hasPins);

        // No pin header: pin i on channel i, as REAPER's default, so a
        // stereo script in series needs no manual pin.
        std::vector<reaper::MappedSlot> slots;
        slots.push_back ({ box (1, { { "Main", 2, true } }, { { "Main", 2, true } }), &js });
        std::vector<std::string> notes;
        CHECK (reaper::toRouting (slots, {}, 64, notes).empty());
        CHECK (notes.empty());
    }

    void testChain3()
    {
        std::printf ("chain3.RfxChain\n");
        reaper::Chain c;
        if (! CHECK (load ("chain3.RfxChain", c)) || ! CHECK (c.plugins.size() == 3))
            return;
        CHECK (c.plugins[0].kind == reaper::Plugin::Kind::js);
        CHECK (c.plugins[0].fileName == "sstillwell/3x3");
        CHECK (c.plugins[0].jsState.rfind ("0 0 0 0 0 0 240 2400 -", 0) == 0);
        CHECK (! c.plugins[0].hasPins);
        CHECK (c.plugins[1].fileName == "IX/StereoPhaseInvert");

        // guitar/chorus: its pin map read (1 input on channel 1, 2 outputs).
        const auto& chorus = c.plugins[2];
        CHECK (chorus.fileName == "guitar/chorus");
        CHECK (chorus.hasPins);
        CHECK ((chorus.inputPins == std::vector<std::uint64_t> { 1 }));
        CHECK ((chorus.outputPins == std::vector<std::uint64_t> { 1, 2 }));
        CHECK (chorus.ignored.empty());

        // FxmeNet gives the script a second input REAPER does not have: it
        // stays unconnected (one manual pin, empty), without a note.
        std::vector<reaper::MappedSlot> slots;
        slots.push_back ({ box (1, { { "Main", 2, true } }, { { "Main", 2, true } }), &c.plugins[0] });
        slots.push_back ({ box (2, { { "Main", 2, true } }, { { "Main", 2, true } }), &c.plugins[1] });
        slots.push_back ({ box (3, { { "Main", 2, true } }, { { "Main", 2, true } }), &chorus });
        std::vector<std::string> notes;
        const auto manual = reaper::toRouting (slots, {}, 64, notes);
        CHECK (notes.empty());
        if (CHECK (manual.size() == 1))
        {
            CHECK ((manual[0].input == chain::Pin { 3, 1 }));
            CHECK (manual[0].sources.empty());
        }
    }

    void testErrors()
    {
        reaper::Chain c;
        std::string error;
        CHECK (! reaper::parse ("", c, error));
        CHECK (! reaper::parse ("<VST \"VST3: X (Y)\" x.vst3 0 \"\" 1{00} \"\"\n>\n", c, error));   // no BYPASS
        CHECK (reaper::parse ("BYPASS 1 0\n<AU \"AU: Thing (Apple)\" \"\" \"\"\n>\nWAK 0 0\n", c, error));
        CHECK (c.plugins.size() == 1 && c.plugins[0].kind == reaper::Plugin::Kind::other && c.plugins[0].bypassed);
        CHECK (c.plugins[0].type == "AU" && c.plugins[0].name == "Thing");
    }
}

int main()
{
    testBase64();
    testChain1();
    testChain2();
    testJs();
    testChain3();
    testErrors();
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
