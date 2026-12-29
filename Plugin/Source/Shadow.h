/*
  ------------------------------------------------------------------------------
    Shadow.h

    A slot's local copy (Phase 4, step 8b; plan.md section 1): the same
    plugin as on the server, loaded on the client only to show its own
    editor. It never processes audio. FxmeNet-aware plugins are told so
    (INetPlugin role "mirror") before they are prepared, so they can skip
    heavy preparation; their meters are fed from the server in step 8c.

    The shadow's parameters mirror the server's, both ways:
      - its editor moving a parameter (and its gestures) is reported through
        onParameterChanged / onGesture, on the message thread;
      - values from elsewhere (the server, the DAW's automation, the generic
        view) are set with setQuietly(), which reaches the editor without
        telling anyone. A parameter the editor touched in the last
        `touchHoldMs` is left alone, so that a value on its way to the server
        does not snap the control back.

    Non-parameter state (a pattern, a loaded file, an internal preset)
    reaches the server as a whole state (STATE_SET). An FxmeNet-aware plugin
    says when it changes (getStateChangeCount). Any other plugin is watched
    by takeStateChange(), called a few times a second while its editor is
    open: its state compared with a reference taken when the server's state
    was applied (takeStateReference) and moved at each change. Parameters
    are part of that state but travel on their own (PARAM_SET), so a change
    that coincides with parameter moves is tested again with the
    reference's parameter values put back for a moment: when that state is
    the reference, the parameters were all that changed and nothing is
    sent (otherwise each knob move would reload the whole state on the
    server).

    Message thread only, apart from the parameter listener (which may be
    called on another thread, and then posts to the message thread).

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <JuceHeader.h>

#include <FxmeNet/catalog/Buses.h>
#include <FxmeNet/chain/Describe.h>
#include <FxmeTools/net/NetAbi.h>

#include <functional>
#include <memory>
#include <string_view>
#include <vector>

namespace fxmenet::plugin
{

class Shadow : private juce::AudioProcessorParameter::Listener
{
public:
    static constexpr juce::uint32 touchHoldMs = 300;

    /** Loads `description`; nullptr and `error` on failure. `local`: it
        will process (local play, doc/fallback-plan.md), so an FxmeNet-aware
        plugin is told `local` rather than `mirror`. */
    static std::unique_ptr<Shadow> create (juce::AudioPluginFormatManager& formats,
                                           const juce::PluginDescription& description,
                                           double sampleRate, int blockSize, juce::String& error,
                                           bool local = false, const juce::String& inputLayout = {},
                                           const juce::String& outputLayout = {})
    {
        auto instance = formats.createPluginInstance (description, sampleRate, blockSize, error);
        if (instance == nullptr)
            return nullptr;
        return std::unique_ptr<Shadow> (new Shadow (std::move (instance), sampleRate, blockSize, local,
                                                    inputLayout, outputLayout));
    }

    /** The main bus layouts it accepts (doc/bus-width-plan.md), found before
        it was prepared (as the server does). */
    const std::vector<control::LayoutInfo>& getInputLayouts() const noexcept    { return inputLayouts; }
    const std::vector<control::LayoutInfo>& getOutputLayouts() const noexcept   { return outputLayouts; }

    /** True when setMainLayouts (input, output) has something to try. */
    bool wantsMainLayouts (const juce::String& input, const juce::String& output) const noexcept
    {
        return input != askedIn || output != askedOut;
    }

    /** The slot's main bus layouts as keys (empty: as it is), as on the
        server: released, laid out, prepared again. Message thread, while the
        audio thread does not process it. False when the plugin refused (it
        keeps its own). */
    bool setMainLayouts (const juce::String& input, const juce::String& output)
    {
        askedIn = input;
        askedOut = output;
        instance->releaseResources();
        const bool ok = catalog::setMainLayouts (*instance, input, output);
        inputLayouts = chain::describeLayouts (*instance, true);
        outputLayouts = chain::describeLayouts (*instance, false);
        instance->prepareToPlay (preparedRate, preparedBlock);
        return ok;
    }

    /** Wraps an instance made elsewhere (a JSFX script's, for local play). */
    static std::unique_ptr<Shadow> fromInstance (std::unique_ptr<juce::AudioPluginInstance> instance,
                                                 double sampleRate, int blockSize, bool local)
    {
        return std::unique_ptr<Shadow> (new Shadow (std::move (instance), sampleRate, blockSize, local, {}, {}));
    }

    /** Local play starts (true) or ends (false) for it, in Auto: an
        FxmeNet-aware plugin is told its new role, which it takes when
        prepared again. Message thread, while the audio thread does not
        process it. */
    void setLocal (bool shouldBeLocal)
    {
        if (shouldBeLocal == local)
            return;
        local = shouldBeLocal;
        if (net == nullptr)
            return;   // an ordinary plugin: processed or not, nothing else changes
        instance->releaseResources();
        net->setRole ((std::int32_t) (local ? fxme::net::Role::local : fxme::net::Role::mirror));
        instance->prepareToPlay (preparedRate, preparedBlock);
        takeEvents();   // queued for a server it no longer plays on, or long ago
    }

    /** True when it processes (local play), false for a mirror. */
    bool isLocal() const noexcept                           { return local; }

    /** Prepares it again for another rate or block size. Message thread,
        with the audio stopped (or not processing it). */
    void prepare (double sampleRate, int blockSize)
    {
        if (juce::exactlyEqual (sampleRate, preparedRate) && blockSize == preparedBlock)
            return;
        preparedRate = sampleRate;
        preparedBlock = blockSize;
        instance->releaseResources();
        instance->prepareToPlay (preparedRate, preparedBlock);
    }

    ~Shadow() override
    {
        jassert (instance->getActiveEditor() == nullptr);   // the view goes first
        for (auto* p : instance->getParameters())
            p->removeListener (this);
        names.reset();
        if (net != nullptr)
            net->release();
        instance->releaseResources();
    }

    juce::AudioPluginInstance& getInstance() noexcept       { return *instance; }

    /** The side channel, or null (a plugin that is not FxmeNet-aware). */
    fxme::net::INetPlugin* getNet() const noexcept          { return net; }

    int getNumParameters() const                            { return instance->getParameters().size(); }

    /** A value from elsewhere: shown, nothing reported. False when the
        editor touched the parameter too recently. */
    bool setQuietly (int index, float value)
    {
        auto& params = instance->getParameters();
        if (! juce::isPositiveAndBelow (index, params.size()))
            return false;
        if (juce::Time::getMillisecondCounter() - touched[(std::size_t) index] < touchHoldMs)
            return false;
        auto* p = params[index];
        if (std::abs (p->getValue() - value) > 1.0e-6f)
            p->setValue (value);   // setValue: the listeners are not called
        return true;
    }

    float getValue (int index) const
    {
        auto& params = instance->getParameters();
        return juce::isPositiveAndBelow (index, params.size()) ? params[index]->getValue() : 0.0f;
    }

    /** Message thread: the editor moved parameter `index` / started or
        ended a gesture on it. */
    std::function<void (int index, float value)> onParameterChanged;
    std::function<void (int index, bool starting)> onGesture;

    /** The events an FxmeNet-aware mirror queued since the last call (ABI 2:
        clicks and the like from its editor, for the server's instance).
        Empty when there are none, or for a plugin built before ABI 2. */
    std::vector<std::uint8_t> takeEvents()
    {
        if (net == nullptr || netAbi < 2)
            return {};
        std::vector<std::uint8_t> bytes (256);
        auto n = net->readEvents (bytes.data(), (std::int32_t) bytes.size());
        if (n < 0)
        {
            bytes.resize ((std::size_t) -n);
            n = net->readEvents (bytes.data(), (std::int32_t) bytes.size());
        }
        bytes.resize ((std::size_t) juce::jmax (0, n));
        return bytes;
    }

    /** The state-change counter of an FxmeNet-aware plugin (0 otherwise). */
    std::uint32_t getStateChangeCount() const               { return net != nullptr ? net->getStateChangeCount() : 0; }

    std::uint32_t lastStateChangeCount = 0;   ///< what the processor last acted on
    bool stateReceived = false;               ///< the server's state was applied

    /** The parameters renamed since the last call (chain::NameWatcher). For
        local play: otherwise the server's instance tells them. */
    std::vector<control::ParamInfo> takeRenamed()           { return names->takeChanges(); }

    //==============================================================================
    /** Plugins that are not FxmeNet-aware: the current state becomes the
        reference, so nothing is to send. When the server's state was
        applied. */
    void takeStateReference()
    {
        juce::MemoryBlock block;
        instance->getStateInformation (block);
        referenceHash = hashOf (block);
        referenceValues = currentValues();
    }

    /** Plugins that are not FxmeNet-aware: true, and the state in `out`,
        when it changed since the reference in more than its parameters;
        the reference then moves to it (header comment). */
    bool takeStateChange (juce::MemoryBlock& out)
    {
        juce::MemoryBlock block;
        instance->getStateInformation (block);
        const auto hash = hashOf (block);
        if (hash == referenceHash)
            return false;

        const auto values = currentValues();
        bool parametersOnly = false;
        if (values != referenceValues)
        {
            // setValue: the listeners are not called, so nothing is reported.
            setValues (referenceValues, values);
            juce::MemoryBlock withReferenceValues;
            instance->getStateInformation (withReferenceValues);
            setValues (values, referenceValues);
            parametersOnly = hashOf (withReferenceValues) == referenceHash;
        }

        referenceHash = hash;
        referenceValues = values;
        if (parametersOnly)
            return false;
        out = std::move (block);
        return true;
    }

    bool editorWasOpen = false;   ///< processor: its last look (a last check when it closes)

    //==============================================================================
    /** The buses to enable, as on the server (doc/routing.md 5.7): main
        buses always, the others when the routing connects them. Prepares
        the instance again when the layout changes; asked once per change
        (a refused layout is not asked again). */
    /** True when setWantedBuses (in, out) would have something to do. */
    bool wantsBuses (const std::vector<bool>& in, const std::vector<bool>& out) const
    {
        return in != wantedIn || out != wantedOut;
    }

    void setWantedBuses (const std::vector<bool>& in, const std::vector<bool>& out)
    {
        if (in == wantedIn && out == wantedOut)
            return;
        wantedIn = in;
        wantedOut = out;

        auto layout = instance->getBusesLayout();
        bool changed = false;
        for (const bool input : { true, false })
        {
            const auto& wanted = input ? in : out;
            auto& sets = input ? layout.inputBuses : layout.outputBuses;
            for (int i = 0; i < sets.size() && i < (int) wanted.size(); ++i)
            {
                auto* bus = instance->getBus (input, i);
                if (bus == nullptr || wanted[(std::size_t) i] == ! sets[i].isDisabled())
                    continue;
                changed = true;
                if (! wanted[(std::size_t) i])
                    sets.getReference (i) = juce::AudioChannelSet::disabled();
                else
                    sets.getReference (i) = ! bus->getLastEnabledLayout().isDisabled() ? bus->getLastEnabledLayout()
                                                                                       : bus->getDefaultLayout();
            }
        }
        if (! changed)
            return;
        instance->releaseResources();
        instance->setBusesLayout (layout);   // refused: it keeps its own
        instance->prepareToPlay (preparedRate, preparedBlock);
    }

private:
    Shadow (std::unique_ptr<juce::AudioPluginInstance> loaded, double sampleRate, int blockSize, bool isLocalCopy,
            const juce::String& inputLayout, const juce::String& outputLayout)
        : instance (std::move (loaded)), local (isLocalCopy), preparedRate (sampleRate), preparedBlock (blockSize),
          askedIn (inputLayout), askedOut (outputLayout)
    {
        if (auto* vst3 = instance->getVST3Client())
            net = fxme::net::queryNetPlugin (vst3->getIComponentPtr());
        if (net != nullptr)   // before preparing
        {
            netAbi = net->getAbiVersion();
            net->setRole ((std::int32_t) (local ? fxme::net::Role::local : fxme::net::Role::mirror));
        }

        catalog::useDefaultBuses (*instance);   // as on the server (Buses.h)
        catalog::setMainLayouts (*instance, askedIn, askedOut);   // the slot's layouts, before preparing
        inputLayouts = chain::describeLayouts (*instance, true);
        outputLayouts = chain::describeLayouts (*instance, false);
        instance->prepareToPlay (sampleRate, blockSize);   // editors read the rate; a mirror is never processed
        lastStateChangeCount = getStateChangeCount();

        touched.assign ((std::size_t) instance->getParameters().size(), 0);
        for (auto* p : instance->getParameters())
            p->addListener (this);
        names = std::make_unique<chain::NameWatcher> (*instance);
    }

    void parameterValueChanged (int index, float value) override
    {
        post ([index, value] (Shadow& s)
        {
            if (juce::isPositiveAndBelow (index, (int) s.touched.size()))
                s.touched[(std::size_t) index] = juce::Time::getMillisecondCounter();
            if (s.onParameterChanged)
                s.onParameterChanged (index, value);
        });
    }

    void parameterGestureChanged (int index, bool starting) override
    {
        post ([index, starting] (Shadow& s)
        {
            if (s.onGesture)
                s.onGesture (index, starting);
        });
    }

    /** Runs `f` on the message thread: now if already there. */
    template <typename Function>
    void post (Function f)
    {
        if (juce::MessageManager::existsAndIsCurrentThread())
        {
            f (*this);
            return;
        }
        juce::WeakReference<Shadow> weak (this);
        juce::MessageManager::callAsync ([weak, f]
        {
            if (auto* s = weak.get())
                f (*s);
        });
    }

    static std::size_t hashOf (const juce::MemoryBlock& block)
    {
        return std::hash<std::string_view>() (std::string_view ((const char*) block.getData(), block.getSize()));
    }

    std::vector<float> currentValues() const
    {
        std::vector<float> v;
        for (auto* p : instance->getParameters())
            v.push_back (p->getValue());
        return v;
    }

    /** Sets the parameters whose value in `to` differs from `from`. */
    void setValues (const std::vector<float>& to, const std::vector<float>& from)
    {
        auto& params = instance->getParameters();
        for (int i = 0; i < params.size() && i < (int) to.size() && i < (int) from.size(); ++i)
            if (! juce::exactlyEqual (to[(std::size_t) i], from[(std::size_t) i]))
                params[i]->setValue (to[(std::size_t) i]);
    }

    std::unique_ptr<juce::AudioPluginInstance> instance;
    std::unique_ptr<chain::NameWatcher> names;
    fxme::net::INetPlugin* net = nullptr;
    std::uint32_t netAbi = 0;   ///< its getAbiVersion(): readEvents needs 2
    bool local = false;
    std::vector<juce::uint32> touched;   ///< when the editor last moved each parameter

    double preparedRate = 48000.0;
    int preparedBlock = 128;
    std::vector<bool> wantedIn, wantedOut;   ///< setWantedBuses

    juce::String askedIn, askedOut;      ///< the main layouts last asked for
    std::vector<control::LayoutInfo> inputLayouts, outputLayouts;

    std::size_t referenceHash = 0;       ///< takeStateReference / takeStateChange
    std::vector<float> referenceValues;

    JUCE_DECLARE_WEAK_REFERENCEABLE (Shadow)
    JUCE_DECLARE_NON_COPYABLE (Shadow)
};

} // namespace fxmenet::plugin
