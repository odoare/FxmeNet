/*
  ------------------------------------------------------------------------------
    PluginProcessor.h

    FxmeNetPlugin, tier 0: a chain of plugins processed on an fxmenet-server.
    The work is ClientEngine's (Common/FxmeNet/client); this class is the DAW
    glue:

      - buses of 1 to 64 channels in and out; each channel can be left out
        of the stream (the masks: a disabled input reaches the chain as
        silence, a disabled output is silent);
      - processBlock hands the buffers, the play head and isNonRealtime() to
        the engine; the DAW's bypass plays the input dry, delayed by the
        reported latency, as does a missing server;
      - the latency (re-blocking, network budget, the chain's own) is
        reported again whenever it changes;
      - the 256 pool parameters (ParameterPool.h): a slot's parameters are
        mapped to free pool parameters when it first loads, values travel
        both ways (PARAM_SET, PARAM_CHANGED) from a 50 Hz timer;
      - the state is the chain (each slot's state, fetched from the server
        when the DAW saves), the mapping, the server and the stream settings.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <JuceHeader.h>

#include <FxmeNet/client/ClientEngine.h>
#include <FxmeNet/reaper/RfxChain.h>

#include "JsfxLibrary.h"
#include <FxmeNet/jsfx/JsfxAudio.h>
#include "LocalCatalog.h"
#include "ParameterPool.h"
#include "LocalChain.h"
#include <FxmeNet/jsfx/JsfxSync.h>
#include "Shadow.h"

#include <array>
#include <map>
#include <mutex>
#include <set>
#include <utility>

namespace fxmenet::jsfx { class JsfxInstance; }

class FxmeNetAudioProcessor : public juce::AudioProcessor,
                              private juce::Timer
{
public:
    FxmeNetAudioProcessor();
    ~FxmeNetAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override                    { engine.reset(); }   // passed on to the server's chain
    static BusesProperties defaultBuses();
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                         { return true; }

    const juce::String getName() const override             { return JucePlugin_Name; }
    bool acceptsMidi() const override                       { return true; }   // passed on to the server's chain
    bool producesMidi() const override                      { return false; }
    bool isMidiEffect() const override                      { return false; }
    double getTailLengthSeconds() const override            { return 0.0; }

    int getNumPrograms() override                           { return 1; }
    int getCurrentProgram() override                        { return 0; }
    void setCurrentProgram (int) override                   {}
    const juce::String getProgramName (int) override        { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** Saves the chain (slots with their states, routing, mapping) to a
        chain file (.fxmechain, doc/chain-files-plan.md). Message thread: it
        waits for the slots' states, as a project save does. */
    bool saveChain (const juce::File& file, juce::String& error);

    /** Replaces the chain with a chain file's. False with the reason when
        the file is refused; true, with a warning in `message` or none,
        when loaded. Message thread. */
    bool loadChain (const juce::File& file, juce::String& message);

    /** Replaces the chain with a REAPER FX chain's (.RfxChain,
        doc/chain-files-plan.md): its VST3 plugins with their states and
        bypass, then, once their buses are known (loaded on the server or
        here), REAPER's pin connector as routing. False with the reason
        when nothing can be loaded; true with what was left out or
        changed in `report` (empty: nothing). Message thread. */
    bool importReaperChain (const juce::File& file, juce::String& report);

    /** What the routing of the last REAPER chain could not translate
        exactly, once it has been applied (then empty until the next). */
    juce::String takeImportNotes()   { return std::exchange (importNotes, {}); }

    //==============================================================================
    // Message thread (the editor).

    fxmenet::client::ClientEngine& getEngine() noexcept     { return engine; }
    fxmenet::plugin::LocalCatalog& getLocalCatalog() noexcept { return *localCatalog; }

    /** How a server plugin compares with the local plugins (its tier). */
    fxmenet::plugin::LocalMatch matchLocal (const fxmenet::control::PluginEntry& e) const   { return localCatalog->match (e); }

    //==============================================================================
    // Shadows (Shadow.h): local copies showing a slot's own editor.

    /** The slot's shadow, created on first request when the slot is loaded
        and its plugin is compatible here (tier 1 or 2). Null otherwise, with
        the reason in `why`. */
    fxmenet::plugin::Shadow* getShadow (std::uint32_t slotId, juce::String* why = nullptr);

    /** The last parameter moved (or grabbed) in a shadow's editor, slotId 0
        when none: what "Map last touched" acts on, since a plugin's own
        editor has no FxmeNet controls of its own. */
    fxmenet::plugin::Mapping getLastTouched() const noexcept   { return lastTouched; }
    /** A slot parameter moved from somewhere else than a shadow's editor (a
        JSFX script's display). */
    void setLastTouched (fxmenet::plugin::Mapping m) noexcept   { lastTouched = m; }

    /** A slot's own editor was shown or closed: the server sends its
        telemetry only while shown (TELEMETRY_ACTIVE). */
    void setEditorShown (std::uint32_t slotId, bool shown)   { engine.setTelemetryActive (slotId, shown); }

    /** The shadow of a slot if it exists (never creates one). */
    fxmenet::plugin::Shadow* findShadow (std::uint32_t slotId) const;

    /** Called before a shadow is deleted (its slot is gone or reloaded), so
        an editor showing its view can drop it first. Set by the editor. */
    std::function<void (std::uint32_t slotId)> beforeShadowRemoved;

    /** The server's catalog entry of a slot; false when the catalog does not
        have it (not received yet, or the plugin is gone from the server). */
    bool findCatalogEntry (const fxmenet::client::SlotModel&, fxmenet::control::PluginEntry& out) const;

    //==============================================================================
    // Local play (doc/fallback-plan.md).

    /** Where the chain is processed: on the server, on this computer with
        the slots' local copies (no connection then), or automatic (the
        server, and this computer while the server is lost). Saved with the
        project. */
    enum class Processing { server, local, automatic };

    Processing getProcessing() const noexcept   { return processing; }
    void setProcessing (Processing);

    /** Local play: the chain's load on this computer, the worst block of the
        last second against a block's duration, in percent (-1: not
        playing here). Message thread. */
    double getLocalLoad() const noexcept        { return playingLocal ? localLoad : -1.0; }

    /** A non-empty text when an export (an offline render) switched sides
        during its course (Auto): it is not what either side alone gives. */
    juce::String getRenderWarning() const       { return renderWarning; }

    /** True while the chain plays here: Local, or Auto with the server lost. */
    bool isPlayingLocal() const noexcept        { return playingLocal; }

    /** Auto: back to the server by itself once it is back (true), or when
        asked (returnToServer). Saved with the project. */
    bool getAutoReturn() const noexcept         { return autoReturn; }
    void setAutoReturn (bool shouldReturn)      { autoReturn = shouldReturn; }

    /** Auto: every plugin's local copy loaded while the server plays, for an
        immediate switch (true), or loaded when the server is lost, nothing
        loaded meanwhile but silence while they load (false). Saved with the
        project. */
    bool getPreloadCopies() const noexcept      { return preloadCopies; }
    void setPreloadCopies (bool preload);

    /** Auto, playing here: the server is back (and has been for a while). */
    bool isServerBack() const noexcept          { return serverBack; }
    /** Auto: back to the server now (when it is back). */
    void returnToServer()                       { returnAsked = true; }

    /** Local play: why a slot plays without its plugin (bridged), or {}. */
    juce::String getLocalProblem (std::uint32_t slotId) const;

    /** "host" or "host:port"; empty disconnects. Remembered for new instances. */
    void connectTo (const juce::String& hostAndPort);
    juce::String getServer() const;

    /** Adds a server plugin at the end of the chain. */
    void addPlugin (const fxmenet::control::PluginEntry&);

    /** The JSFX scripts of this machine. */
    fxmenet::plugin::JsfxLibrary& getJsfxLibrary() noexcept   { return *jsfxLibrary; }

    /** Adds a JSFX script at the end of the chain: packs it with what it
        imports and sends it. False, with the reason, when it cannot be
        packed (a file it imports is missing). `notes`: what was left out. */
    bool addScript (const fxmenet::jsfx::Script&, juce::String& error, juce::StringArray* notes = nullptr);

    /** A slot that holds a JSFX script. */
    /** Its parameters are known: loaded on the server, or described from its
        local copy (local play). */
    static bool isDescribed (const fxmenet::client::SlotModel& s)   { return s.loaded || s.localInfo; }

    static bool isJsfx (const fxmenet::client::SlotModel& s)
    {
        return s.uid == fxmenet::jsfx::jsfxUid && s.vendor == fxmenet::jsfx::jsfxVendor;
    }

    /** How many pool parameters are mapped. */
    int getNumMapped() const;

    //==============================================================================
    // Stream settings: N and D (the channels sent and received follow the
    // routing). Changing them reconfigures the session (a moment of dry audio).

    struct StreamSettings
    {
        int blockSize = 128, budgetBlocks = 2;   // the channels sent and received follow the routing

        bool operator== (const StreamSettings& o) const noexcept
        {
            return blockSize == o.blockSize && budgetBlocks == o.budgetBlocks;
        }
    };

    StreamSettings getStreamSettings() const;
    void setStreamSettings (const StreamSettings&);

    /** The host block size and channel counts last prepared (0 before). */
    int getPreparedBlockSize() const;
    int getPreparedInputs() const;
    int getPreparedOutputs() const;

    //==============================================================================
    // The pool mapping (ParameterPool.h).

    using Mapping = fxmenet::plugin::Mapping;

    Mapping getMapping (int poolIndex) const;
    fxmenet::plugin::PoolParameter& getPoolParameter (int poolIndex)   { return *pool[(std::size_t) poolIndex]; }

    /** The pool entry mapped to a slot parameter, or -1. */
    int findPoolFor (Mapping target) const;

    /** Maps pool entry `poolIndex` to `target`: whatever the entry pointed to
        is dropped, and so is any other entry pointing to `target` (one pool
        entry per slot parameter). The entry takes the parameter's name and
        current value. */
    void mapPool (int poolIndex, Mapping target);
    void unmapPool (int poolIndex);

    /** Maps `target` to a free pool entry (pickFreePool); its index, or -1
        when the pool is full. */
    int mapToFreePool (Mapping target);

    /** Learn: the next pool parameter the DAW moves (automation, or its
        generic controls) is mapped to `target`. */
    void startLearn (Mapping target);
    void cancelLearn();
    Mapping getLearnTarget() const     { return learnTarget; }

    /** A slot parameter set from the editor: through its pool entry when it
        has one (so the DAW records it), else straight to the server. The
        gesture calls frame a drag, for the DAW's automation. */
    void setSlotParameter (Mapping target, float value);
    void beginSlotParameterGesture (Mapping target);
    void endSlotParameterGesture (Mapping target);

    static constexpr int stateVersion = 1;
    static constexpr int chainVersion = 1;   ///< of chain files

    /** The chain's part of the state (slots, routing, mapping), shared by
        the project's state and chain files. */
    void writeChain (juce::XmlElement& root);
    void readChain (const juce::XmlElement& xml);

private:

    void process (juce::AudioBuffer<float>&, bool bypassed, const juce::MidiBuffer* midi = nullptr);
    void timerCallback() override;

    /** Message thread: the engine's audio events, into the events log when
        it is on (AppSettings); the machine-wide switches followed. */
    void handleAudioEvents();
    int settingsPollTicks = 0;
    bool logEvents = false;

    /** Re-prepares the engine with new stream settings, the audio suspended. */
    void applyStreamSettings (const StreamSettings&);

    // Timer jobs, message thread.
    void sendDirtyParameters();
    void applyServerParameterChanges();
    void followChain();

    /** A REAPER chain's routing, applied once its slots' buses are known. */
    void applyPendingImport();
    struct PendingImport
    {
        bool active = false;
        std::vector<std::pair<std::uint32_t, fxmenet::reaper::Plugin>> slots;   ///< without their states
    };
    PendingImport pendingImport;
    juce::String importNotes;
    void syncShadows();
    static constexpr int statePollTicks = 10;   ///< tier 1 states read at 5 Hz (the timer runs at 50)
    int statePollTick = 0;
    void deliverTelemetry();
    void removeShadow (std::uint32_t slotId);

    // Local play, message thread.
    Processing processing = Processing::server;
    bool playingLocal = false;    ///< the chain plays here (Local, or Auto with the server lost)
    bool autoReturn = true, serverBack = false, returnAsked = false;
    bool preloadCopies = true;
    double localLoad = 0.0;               ///< percent, see getLocalLoad
    juce::uint32 localLoadMs = 0;
    std::uint32_t localPeakMicros = 0;
    juce::String renderWarning;
    bool wasRendering = false;
    /** Notes an Auto switch made while the DAW renders offline. */
    void noteSwitch (const juce::String& what);
    /** Auto, copies loaded when needed: the copies no editor shows go
        (memory back), out of local play only. */
    void dropUnshownCopies();
    juce::uint32 lostSince = 0, backSince = 0, repliesMs = 0, requestsMs = 0;
    std::uint64_t repliesSeen = 0, requestsSeen = 0;   ///< the engine's counts at the last tick
    static constexpr juce::uint32 lostAfterMs = 2000;   ///< no session, or no reply while sending, this long
    static constexpr juce::uint32 backAfterMs = 3000;   ///< the session up this long: the server is back

    /** Auto: watches the server, switches sides (timer). */
    void followAuto();
    void goLocal();          ///< Auto: the server is lost, the copies play
    void startReturn();      ///< Auto: back to the server, crossfading
    void finishReturn();     ///< Auto: the crossfade is over
    fxmenet::plugin::LocalChain localChain;
    std::map<std::uint32_t, juce::String> localProblems;   ///< slots bridged, and why
    juce::String localSignature;                          ///< what localChain was last built from

    /** A local copy for `slot`, told it processes; null with the reason. */
    fxmenet::plugin::Shadow* createLocalShadow (const fxmenet::client::SlotModel& slot, juce::String& why);

    /** Local play: every slot's local copy, the parameters and states in
        step with the model, the chain republished when it changed. */
    void syncLocal();

    /** Publishes the local chain (all slots but `without`). */
    void publishLocal (std::uint32_t without = 0);

    /** Local play: a JSFX slot's local script (null for other slots). */
    fxmenet::jsfx::JsfxInstance* findLocalScript (std::uint32_t slotId) const;
    /** Local play: the local scripts' frames for their shown displays. */
    void pumpLocalJsfx();
    std::set<std::uint32_t> localDisplays;   ///< scripts whose display got its reset
    fxmenet::jsfx::SyncFrame localJsfxFrame;
    std::vector<std::uint8_t> localJsfxPayload;

    /** Prepares the shadows and the local chain for the current format. */
    void prepareLocal (double sampleRate, int streamBlock);

    /** With mappingLock held: names a mapped entry after its parameter;
        returns the parameter's current value (or -1 if not found). */
    float describeMapped (int poolIndex, const std::vector<fxmenet::client::SlotModel>& slots);

    Mapping learnTarget;   ///< message thread; slotId 0: not learning
    Mapping lastTouched;   ///< message thread

    std::array<fxmenet::plugin::PoolParameter*, fxmenet::plugin::poolSize> pool {};

    mutable std::mutex mappingLock;   ///< the mapping, read by getStateInformation on any thread
    std::array<fxmenet::plugin::Mapping, fxmenet::plugin::poolSize> mapping {};
    std::array<float, fxmenet::plugin::poolSize> lastSent {};   ///< echo suppression, message thread
    std::set<std::uint32_t> autoMapped;    ///< slots whose parameters were given pool entries already

    /** Pool entries ever mapped in this project (saved with it). The DAW's
        automation belongs to pool entries, not to what they control: an
        entry freed by a removed plugin keeps its lanes, so automatic
        allocation never hands it to another plugin (a new plugin's input
        gain once got the old one's automation, +24 dB). Only an explicit
        Learn reuses it, or allocation once all 256 have been used. */
    std::array<bool, fxmenet::plugin::poolSize> everUsed {};

    /** With mappingLock held: a free entry, never used if possible; -1 when
        none is free. */
    int pickFreePool() const;
    std::map<std::uint32_t, std::uint32_t> syncedSlots;   ///< loaded slots whose values the pool shows, and the
                                                          ///< SlotModel::infoVersion its names come from
    juce::String lastSlotsSignature;

    std::mutex serverChangesLock;
    std::vector<fxmenet::control::ParamChange> serverChanges;   ///< PARAM_CHANGED, from the connection thread

    mutable std::mutex settingsLock;
    juce::String server;
    StreamSettings stream;
    double preparedRate = 0.0;
    int preparedBlock = 0, preparedInputs = 0, preparedOutputs = 0;
    std::atomic<bool> catalogRequested { false };

    // Audio thread.
    std::array<const float*, 64> inPointers {};
    std::array<float*, 64> outPointers {};
    static constexpr int maxMidiEvents = 2048;   ///< per host callback; more are not sent
    std::array<fxmenet::client::MidiInput, maxMidiEvents> midiEvents {};

    juce::AudioPluginFormatManager shadowFormats;
    std::map<std::uint32_t, std::unique_ptr<fxmenet::plugin::Shadow>> shadows;   ///< message thread

    // One scan for every instance in the process.
    juce::SharedResourcePointer<fxmenet::plugin::LocalCatalog> localCatalog;
    juce::SharedResourcePointer<fxmenet::plugin::JsfxLibrary> jsfxLibrary;

    // Last, so it is destroyed first: its connection thread calls back into
    // the members above until it stops.
    // The name the server logs and fxmenet-top shows: which variant opened the session.
   #if FXMENET_INSTRUMENT
    fxmenet::client::ClientEngine engine { "FxmeNet Instrument" };
   #else
    fxmenet::client::ClientEngine engine { "FxmeNet" };
   #endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FxmeNetAudioProcessor)
};
