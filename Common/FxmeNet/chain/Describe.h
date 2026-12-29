/*
  ------------------------------------------------------------------------------
    Describe.h

    A hosted plugin's buses and parameters as SLOT_READY carries them
    (protocol.md 4.4 and 4.5): from the server's instance, and, in local
    play (doc/fallback-plan.md), from the plugin's local copy when no
    server has described the slot. Header-only (Common is linked into
    several JUCE targets).

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <juce_audio_processors_headless/juce_audio_processors_headless.h>

#include <FxmeNet/catalog/Buses.h>
#include <FxmeNet/control/ControlMessages.h>

#include <atomic>
#include <functional>
#include <utility>
#include <vector>

namespace fxmenet::chain
{

/** The buses of an instance, each at its full width. */
inline std::vector<control::BusInfo> describeBuses (juce::AudioProcessor& instance)
{
    std::vector<control::BusInfo> out;
    for (const bool input : { true, false })
        for (int i = 0; i < instance.getBusCount (input); ++i)
            if (auto* bus = instance.getBus (input, i))
            {
                // Its full width even when disabled, so that the routing's
                // channel numbers do not move when it is enabled.
                int channels = bus->getNumberOfChannels();
                if (channels == 0)
                    channels = bus->getDefaultLayout().size();
                if (channels == 0)
                    channels = bus->getLastEnabledLayout().size();

                control::BusInfo b;
                b.name = bus->getName();
                b.input = input;
                b.channels = channels;
                b.main = i == 0;
                out.push_back (b);
            }
    return out;
}

/** The parameter list of an instance. `more` may add what only its owner
    knows (the server: a JSFX slider's range). */
inline std::vector<control::ParamInfo> describeParameters (
    juce::AudioPluginInstance& instance,
    const std::function<void (juce::AudioProcessorParameter&, control::ParamInfo&)>& more = {})
{
    std::vector<control::ParamInfo> out;
    auto* bypass = instance.getBypassParameter();

    for (auto* p : instance.getParameters())
    {
        control::ParamInfo i;
        i.index = p->getParameterIndex();
        if (auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*> (p))
            i.paramId = hosted->getParameterID();
        i.name = p->getName (256);
        i.label = p->getLabel();
        i.defaultValue = p->getDefaultValue();
        i.value = p->getValue();
        i.automatable = p->isAutomatable();
        i.isBypass = p == bypass;
        if (more)
            more (*p, i);

        const int steps = p->getNumSteps();
        const bool stepped = (p->isDiscrete() || p->isBoolean()) && steps > 1
                             && steps != juce::AudioProcessor::getDefaultNumParameterSteps();
        i.numSteps = stepped ? steps : 0;
        if (stepped && (steps <= 32 || (i.choices && steps <= 1024)))   // a list: every name
            for (int k = 0; k < steps; ++k)
                i.stepTexts.add (p->getText ((float) k / (float) (steps - 1), 64));

        out.push_back (i);
    }
    return out;
}

/** The main bus layouts an instance accepts (doc/bus-width-plan.md), as
    SLOT_READY reports them. Not prepared (catalog::acceptedMainLayouts). */
inline std::vector<control::LayoutInfo> describeLayouts (juce::AudioProcessor& instance, bool input, int maxChannels = 64)
{
    std::vector<control::LayoutInfo> out;
    for (auto& set : catalog::acceptedMainLayouts (instance, input, maxChannels))
    {
        control::LayoutInfo l;
        l.key = catalog::layoutKey (set);
        l.name = catalog::layoutName (set);
        l.channels = set.size();
        l.discrete = set.isDiscreteLayout();
        out.push_back (std::move (l));
    }
    return out;
}

/** What SLOT_READY says of an instance, apart from the server's own
    fields (FxmeNet-awareness, telemetry, JSFX). */
inline control::SlotReady describeSlot (std::uint32_t slotId, juce::AudioPluginInstance& instance)
{
    control::SlotReady ready;
    ready.slotId = slotId;
    ready.latency = instance.getLatencySamples();
    ready.numInputs = instance.getTotalNumInputChannels();
    ready.numOutputs = instance.getTotalNumOutputChannels();
    ready.buses = describeBuses (instance);
    ready.params = describeParameters (instance);
    ready.inputLayout = catalog::mainLayoutKey (instance, true);
    ready.outputLayout = catalog::mainLayoutKey (instance, false);
    return ready;
}

//==============================================================================
/** Tells when an instance renames its parameters, or changes their units: a
    preset that names its macros. The plugin says that something changed, on
    any thread, which only sets a flag; the owner asks from the message
    thread, and only then are the names compared. (A plugin says so for many
    other reasons, a new latency for one.) Goes before the instance. */
class NameWatcher : private juce::AudioProcessorListener
{
public:
    explicit NameWatcher (juce::AudioPluginInstance& i) : instance (i), names (read())
    {
        instance.addListener (this);
    }

    ~NameWatcher() override   { instance.removeListener (this); }

    /** The parameters whose name or unit differ from those of the last call,
        or of the start, described again. Only these: a VST3 made with JUCE
        may have two thousand more, for the MIDI controllers. */
    std::vector<control::ParamInfo> takeChanges()
    {
        if (! told.exchange (false))
            return {};
        auto now = read();
        std::vector<control::ParamInfo> changed;
        if (now != names)
            for (auto& p : describeParameters (instance))
                if ((std::size_t) p.index >= names.size() || now[(std::size_t) p.index] != names[(std::size_t) p.index])
                    changed.push_back (std::move (p));
        names = std::move (now);
        return changed;
    }

private:
    using Names = std::vector<std::pair<juce::String, juce::String>>;

    Names read() const
    {
        Names out;
        for (auto* p : instance.getParameters())
            out.emplace_back (p->getName (256), p->getLabel());
        return out;
    }

    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& details) override
    {
        if (details.parameterInfoChanged)
            told.store (true);
    }

    juce::AudioPluginInstance& instance;
    std::atomic<bool> told { false };
    Names names;

    JUCE_DECLARE_NON_COPYABLE (NameWatcher)
};

} // namespace fxmenet::chain
