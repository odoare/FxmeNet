/*
  ------------------------------------------------------------------------------
    Session.cpp

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#include "Session.h"
#if FXMENET_JSFX
 #include <FxmeNet/jsfx/JsfxInstance.h>
#endif
#include "Log.h"
#include "Server.h"

#include <FxmeNet/jsfx/JsfxBundle.h>
#include <FxmeNet/jsfx/JsfxSync.h>

namespace fxmenet::server
{

using control::ErrorMessage;
using control::Frame;
using control::Type;

//==============================================================================
/** Reads one connection's frames and posts them to the message thread. */
class Session::Reader : public juce::Thread
{
public:
    Reader (std::weak_ptr<Session> s, std::shared_ptr<control::ControlConnection> c, int gen)
        : juce::Thread ("FxmeNet control"), session (std::move (s)), connection (std::move (c)), generation (gen) {}

    void run() override
    {
        while (! threadShouldExit())
        {
            Frame frame;
            const auto r = connection->read (frame, 200);
            if (r == control::ControlConnection::ReadResult::timeout)
                continue;

            auto weak = session;
            const int gen = generation;
            if (r == control::ControlConnection::ReadResult::closed)
            {
                juce::MessageManager::callAsync ([weak, gen]
                {
                    if (auto s = weak.lock())
                        s->onConnectionClosed (gen);
                });
                return;
            }

            juce::MessageManager::callAsync ([weak, gen, frame]
            {
                if (auto s = weak.lock())
                    s->handleFrame (frame, gen);
            });
        }
    }

private:
    std::weak_ptr<Session> session;
    std::shared_ptr<control::ControlConnection> connection;
    const int generation;
};

//==============================================================================
Session::Session (Server& owner, std::uint32_t id, std::uint64_t token,
                  PluginCatalog& pluginCatalog, const juce::DatagramSocket& udpSocket)
    : server (owner), sessionId (id), sessionToken (token), catalog (pluginCatalog),
      worker (chain, udpSocket), udp (udpSocket)
{
    telemetryFrame.resize (1 << 16);
    telemetryBody.reserve (1 << 16);
    startTimerHz (config.telemetryHz);
}

Session::~Session()
{
    stopTimer();
    detach();
    worker.stop();
    chain.clear();   // instances destroyed here, on the message thread
    log ("session " + juce::String ((int) sessionId) + " closed");
}

void Session::attach (std::shared_ptr<control::ControlConnection> newConnection)
{
    detach();
    connection = std::move (newConnection);
    reader = std::make_unique<Reader> (weak_from_this(), connection, ++generation);
    reader->startThread();
}

void Session::detach()
{
    if (connection != nullptr)
        connection->close();   // unblocks the reader
    if (reader != nullptr)
        reader->stopThread (2000);
    reader.reset();
    connection.reset();
    orphanedSince = juce::Time::getMillisecondCounter();
}

void Session::onConnectionClosed (int gen)
{
    if (gen != generation || connection == nullptr)
        return;   // an older connection, already replaced
    log ("session " + juce::String ((int) sessionId) + ": control connection lost, kept "
         + juce::String (server.getConfig().orphanGraceSeconds) + " s for a resume");
    detach();
}

void Session::sendWelcome (std::uint32_t requestId, bool resumed)
{
    control::Welcome w;
    w.sessionId = sessionId;
    w.token = sessionToken;
    w.udpPort = server.getConfig().udpPort;
    w.serverName = server.getConfig().name;
    w.os = juce::SystemStats::getOperatingSystemName();
    w.resumed = resumed;
    w.capabilities.add (control::capabilityRouting);
    if (connection != nullptr)
        connection->sendJson (Type::welcome, requestId, w.toVar());
}

juce::String Session::describeActivity()
{
    const auto& s = worker.getStatistics();
    const auto processed = s.processed.load();
    if (processed == lastProcessed)
        return {};
    lastProcessed = processed;

    const auto window = tenSeconds;
    tenSeconds = {};
    const auto count = [] (const std::atomic<std::uint64_t>& a) { return juce::String ((juce::int64) a.load()); };
    const auto micros = [] (std::uint32_t us) { return juce::String ((juce::int64) us) + " us"; };

    // Counts are since the session started; "10 s" values are over the
    // last line's interval. Turnaround: request arrival to reply sent.
    return "session " + juce::String ((int) sessionId)
         + ": " + juce::String ((juce::int64) processed) + " blocks"
         + ", lost " + count (s.lostBlocks)
         + " (MIDI recovered " + count (s.midiRecovered) + ", late notes dropped " + count (s.notesDropped) + ")"
         + ", stale " + count (s.stale)
         + ", from cache " + count (s.fromCache)
         + ", queue full " + count (s.queueFull)
         + ", send errors " + count (s.sendErrors)
         + ", resets " + count (s.resets)
         + " | process " + micros (s.lastProcessMicros.load())
         + ", max 10 s " + micros (window.maxProcessMicros)
         + ", max " + micros (s.maxProcessMicros.load())
         + " | turnaround max 10 s " + micros (window.maxTurnaroundMicros)
         + ", over 1 block " + count (s.overOneBlock)
         + ", over 2 blocks " + count (s.overTwoBlocks)
         + " | chain latency " + juce::String (chain.getLatency())
         + ", telemetry frames " + juce::String ((juce::int64) telemetrySent)
         + ", parameter changes " + juce::String ((juce::int64) paramChangesSent);
}

void Session::setClient (const juce::String& peerHost, const juce::String& name, const juce::String& operatingSystem)
{
    clientHost = peerHost;
    clientName = name;
    clientOs = operatingSystem;
}

void Session::sampleSecond()
{
    const auto& s = worker.getStatistics();
    const auto now = juce::Time::getMillisecondCounter();
    const auto blocks = s.processed.load();
    const auto in = bytesReceived.load();
    const auto out = s.bytesSent.load() + telemetryBytes.load();
    const auto window = worker.takeWindow();

    if (sampledAt != 0 && now != sampledAt)
    {
        const double seconds = (now - sampledAt) / 1000.0;
        second.blocks = (double) (blocks - sampledBlocks) / seconds;
        second.inBytes = (double) (in - sampledIn) / seconds;
        second.outBytes = (double) (out - sampledOut) / seconds;
    }
    second.maxProcessMicros = window.maxProcessMicros;
    second.maxTurnaroundMicros = window.maxTurnaroundMicros;
    tenSeconds.maxProcessMicros = std::max (tenSeconds.maxProcessMicros, window.maxProcessMicros);
    tenSeconds.maxTurnaroundMicros = std::max (tenSeconds.maxTurnaroundMicros, window.maxTurnaroundMicros);

    sampledAt = now;
    sampledBlocks = blocks;
    sampledIn = in;
    sampledOut = out;
}

juce::var Session::describeStatus() const
{
    const auto& s = worker.getStatistics();
    const auto count = [] (const std::atomic<std::uint64_t>& a) { return juce::var ((juce::int64) a.load()); };

    auto* o = new juce::DynamicObject();
    o->setProperty ("id", (int) sessionId);
    o->setProperty ("peer", clientHost);
    o->setProperty ("client", clientName);
    o->setProperty ("os", clientOs);
    o->setProperty ("orphan", isOrphan());
    o->setProperty ("seconds", (juce::int64) ((juce::Time::currentTimeMillis() - openedAt) / 1000));
    o->setProperty ("configured", configured);
    if (configured)
    {
        o->setProperty ("sampleRate", config.sampleRate);
        o->setProperty ("blockSize", config.blockSize);
        o->setProperty ("inputs", config.numInputs);
        o->setProperty ("outputs", config.numOutputs);
        o->setProperty ("realtime", worker.isRealtime());
    }
    o->setProperty ("chainLatency", chain.getLatency());

    juce::Array<juce::var> slots;
    chain.forEachSlot ([&slots] (const Chain::Slot& slot)
    {
        auto* x = new juce::DynamicObject();
        x->setProperty ("id", (int) slot.slotId);
        if (slot.instance != nullptr)
        {
            const auto d = slot.instance->getPluginDescription();
            x->setProperty ("name", d.name);
            x->setProperty ("vendor", d.manufacturerName);
            x->setProperty ("version", d.version);
            x->setProperty ("latency", slot.instance->getLatencySamples());
        }
        x->setProperty ("bypassed", slot.bypassed.load());
        x->setProperty ("fxmenet", slot.net != nullptr);
        slots.add (x);
    });
    o->setProperty ("slots", slots);

    auto* c = new juce::DynamicObject();
    c->setProperty ("processed", count (s.processed));
    c->setProperty ("lost", count (s.lostBlocks));
    c->setProperty ("stale", count (s.stale));
    c->setProperty ("fromCache", count (s.fromCache));
    c->setProperty ("queueFull", count (s.queueFull));
    c->setProperty ("malformed", count (s.malformed));
    c->setProperty ("sendErrors", count (s.sendErrors));
    c->setProperty ("resets", count (s.resets));
    c->setProperty ("overOneBlock", count (s.overOneBlock));
    c->setProperty ("overTwoBlocks", count (s.overTwoBlocks));
    o->setProperty ("counters", c);

    o->setProperty ("processMicros", (int) s.lastProcessMicros.load());
    o->setProperty ("processMaxMicros", (int) second.maxProcessMicros);      // the last second
    o->setProperty ("processPeakMicros", (int) s.maxProcessMicros.load());   // since it started
    o->setProperty ("turnaroundMaxMicros", (int) second.maxTurnaroundMicros);
    o->setProperty ("blocksPerSecond", second.blocks);
    o->setProperty ("inBytesPerSecond", second.inBytes);
    o->setProperty ("outBytesPerSecond", second.outBytes);
    return o;
}

//==============================================================================
void Session::timerCallback()
{
    chain.refreshLatencies();
    pumpTelemetry();
    flushParamChanges();
    flushParamNames();
}

void Session::pumpTelemetry()
{
   #if FXMENET_JSFX
    pumpJsfxSync();
   #endif

    const auto* peer = worker.getPeer();
    if (peer == nullptr)
        return;   // no datagram from the client yet: nowhere to send

    chain.forEachSlot ([this, peer] (Chain::Slot& s)
    {
        if (! s.telemetryActive || s.net == nullptr)
            return;

        int n = s.net->readTelemetry (telemetryFrame.data(), (std::int32_t) telemetryFrame.size());
        if (n < 0)
        {
            telemetryFrame.resize ((std::size_t) -n);   // the frame is kept by the plugin until read
            n = s.net->readTelemetry (telemetryFrame.data(), (std::int32_t) telemetryFrame.size());
        }
        if (n <= 0)
            return;

        telemetryBody.clear();
        wire::ByteWriter w (telemetryBody);
        wire::writeTelemetry (w, s.slotId, s.telemetryFrame++, telemetryFrame.data(), (std::size_t) n);

        wire::DatagramHeader h;
        h.kind = wire::Kind::telemetry;
        h.sessionId = sessionId;
        h.token = sessionToken;
        h.messageId = telemetryMessageId++;
        telemetryFragmenter.split (h, telemetryBody.data(), telemetryBody.size(),
                                   [this, peer] (const std::uint8_t* d, std::size_t size)
                                   {
                                       if (! peer->send (udp, d, size))
                                           return false;
                                       telemetryBytes += size;
                                       return true;
                                   });
        ++telemetrySent;
    });
}

#if FXMENET_JSFX
void Session::pumpJsfxSync()
{
    // Over the control connection, in order (deltas): budgets bound it, per
    // slot and for the whole session, at each tick of the telemetry rate.
    if (connection == nullptr)
        return;
    std::size_t left = jsfx::defaultFrameBudget * 4;
    chain.forEachSlot ([this, &left] (Chain::Slot& s)
    {
        if (! s.telemetryActive || left == 0)
            return;
        auto* script = dynamic_cast<jsfx::JsfxInstance*> (s.instance.get());
        if (script == nullptr || ! script->hasGfx())
            return;
        if (! script->syncCollect (s.slotId, juce::jmin (left, jsfx::defaultFrameBudget), jsfxFrame))
            return;
        jsfx::encode (jsfxFrame, jsfxPayload);
        left -= juce::jmin (left, jsfxPayload.size());
        connection->send (Type::jsfxSync, 0, 0, jsfxPayload.data(), jsfxPayload.size());
        telemetryBytes += jsfxPayload.size();   // fxmenet-top counts it with the telemetry
    });
}
#endif

void Session::flushParamChanges()
{
    if (connection == nullptr)
        return;

    paramChanges.clear();
    chain.forEachSlot ([this] (Chain::Slot& s)
    {
        if (s.watcher != nullptr)
            s.watcher->collect (s.slotId, paramChanges);
    });

    if (! paramChanges.empty())
    {
        connection->sendBinary (Type::paramChanged, 0, encode (paramChanges));
        paramChangesSent += paramChanges.size();
    }
}

/** The parameters that have another name (a preset that names its macros):
    described again, for the client's controls and the DAW's automation. */
void Session::flushParamNames()
{
    if (connection == nullptr)
        return;

    chain.forEachSlot ([this] (Chain::Slot& s)
    {
        if (s.names == nullptr)
            return;
        auto renamed = s.names->takeChanges();
        if (! renamed.empty())
            connection->sendJson (Type::paramInfo, 0, control::ParamInfoList { s.slotId, std::move (renamed) }.toVar());
    });
}

//==============================================================================
void Session::onDatagram (const std::uint8_t* data, std::size_t size,
                          const juce::String& senderHost, int senderPort)
{
    bytesReceived.fetch_add (size, std::memory_order_relaxed);

    const std::lock_guard<std::mutex> lock (udpLock);
    if (reassembler == nullptr)
        return;   // not configured yet

    wire::Reassembler::Message m;
    if (! reassembler->add (data, size, m))
        return;

    worker.updatePeer (senderHost, senderPort);

    if (m.header.kind == wire::Kind::audioRequest)
        worker.enqueue (m.header.flags, m.body, m.size);
}

//==============================================================================
void Session::handleFrame (const Frame& f, int gen)
{
    if (gen != generation || connection == nullptr)
        return;

    switch (f.type)
    {
        case Type::configure:   handleConfigure (f); break;
        case Type::slotAdd:     handleSlotAdd (f); break;
        case Type::paramSet:    handleParamSet (f); break;

        case Type::stateSet:
        case Type::stateGet:    handleState (f); break;
        case Type::slotEvents:  handleSlotEvents (f); break;

        case Type::ping:
            connection->send (Type::pong, 0, f.requestId, f.payload.data(), f.payload.size());
            break;

        case Type::listPlugins:
            connection->sendJson (Type::pluginList, f.requestId,
                                  control::pluginListToVar (catalog.getEntries()));
            break;

        case Type::slotRemove:
        case Type::slotMove:
        case Type::slotBypass:
        {
            control::SlotValue v;
            if (! decode (f.payload, v))
                return fail (f, ErrorMessage::badRequest, "malformed slot message");

            const bool ok = f.type == Type::slotRemove ? chain.removeSlot (v.slotId)
                          : f.type == Type::slotMove   ? chain.moveSlot (v.slotId, (int) v.value)
                                                       : chain.setBypass (v.slotId, v.value != 0);
            if (! ok)
                return fail (f, ErrorMessage::noSuchSlot, "no slot " + juce::String ((int) v.slotId));
            ack (f);
            break;
        }

        case Type::chainClear:
            chain.clear();
            ack (f);
            break;

        case Type::routing:
            handleRouting (f);
            break;

        case Type::slotLayout:
            handleSlotLayout (f);
            break;

        case Type::telemetryActive:
            handleTelemetryActive (f);
            break;

        case Type::jsfxSubscribe:
        {
            std::uint32_t slotId = 0;
            std::vector<std::uint32_t> blocks;
            if (! jsfx::decodeSubscribe (f.payload, slotId, blocks))
                return fail (f, ErrorMessage::badRequest, "malformed JSFX_SUBSCRIBE");
           #if FXMENET_JSFX
            if (auto* slot = chain.findSlot (slotId))
                if (auto* script = dynamic_cast<jsfx::JsfxInstance*> (slot->instance.get()))
                    script->syncSubscribe (blocks);
           #endif
            break;   // no answer: the next JSFX_SYNC is it
        }

        case Type::jsfxWrite:
        {
            jsfx::SyncFrame w;
            if (! jsfx::decode (f.payload.data(), f.payload.size(), w) || w.reset)
                return fail (f, ErrorMessage::badRequest, "malformed JSFX_WRITE");
           #if FXMENET_JSFX
            if (auto* slot = chain.findSlot (w.slotId))
                if (auto* script = dynamic_cast<jsfx::JsfxInstance*> (slot->instance.get()))
                    script->syncWrite (w);
           #endif
            break;   // no answer
        }

        case Type::bye:
            log ("session " + juce::String ((int) sessionId) + ": bye");
            server.removeSession (sessionId);   // destroys this session: nothing after this line
            return;

        case Type::hello:
        case Type::welcome:
        case Type::pong:
        case Type::error:
        case Type::pluginList:
        case Type::slotReady:
        case Type::paramChanged:
        case Type::paramInfo:
        case Type::state:
        case Type::jsfxSync:
        case Type::monitorStatus:
        case Type::monitorPaths:
        case Type::monitorRescan:
        default:
            fail (f, ErrorMessage::unsupported, "unexpected message type " + juce::String ((int) f.type));
            break;
    }
}

void Session::handleConfigure (const Frame& f)
{
    const auto c = control::Configure::fromVar (control::fromPayload (f.payload));
    if (c.sampleRate < 8000.0 || c.sampleRate > 384000.0
        || c.blockSize < 16 || c.blockSize > 4096
        || c.numInputs < 1 || c.numInputs > wire::maxChannels
        || c.numOutputs < 1 || c.numOutputs > wire::maxChannels
        || c.datagramBudget < 512 || c.datagramBudget > 65000
        || c.telemetryHz < 1 || c.telemetryHz > 120)
        return fail (f, ErrorMessage::badRequest, "configuration out of range");

    {
        // No datagram reaches the worker while it is stopped and resized.
        const std::lock_guard<std::mutex> lock (udpLock);
        reassembler.reset();
    }
    worker.stop();
    chain.prepare (c.sampleRate, c.blockSize, c.numInputs, c.numOutputs);
    config = c;
    configured = true;
    worker.start (config, sessionId, sessionToken);
    {
        const std::lock_guard<std::mutex> lock (udpLock);
        reassembler = std::make_unique<wire::Reassembler> ((std::size_t) c.datagramBudget,
                                                           AudioWorker::maxRequestSize (c));
    }
    telemetryFragmenter = wire::Fragmenter ((std::size_t) config.datagramBudget);
    startTimerHz (config.telemetryHz);

    log ("session " + juce::String ((int) sessionId) + ": " + juce::String (c.sampleRate) + " Hz, block "
         + juce::String (c.blockSize) + ", " + juce::String (c.numInputs) + " in / "
         + juce::String (c.numOutputs) + " out"
         + (worker.isRealtime() ? ", real-time audio thread" : ""));
    if (! worker.isRealtime())
        log ("session " + juce::String ((int) sessionId) + ": warning: real-time priority refused, "
             "the audio thread runs as an ordinary thread (on Linux: give the user an rtprio limit, "
             "for example @audio - rtprio 95 in /etc/security/limits.d/audio.conf)");
    ack (f);
}

void Session::handleTelemetryActive (const Frame& f)
{
    control::SlotValue v;
    if (! decode (f.payload, v))
        return fail (f, ErrorMessage::badRequest, "malformed TELEMETRY_ACTIVE");

    auto* slot = chain.findSlot (v.slotId);
    if (slot == nullptr)
        return fail (f, ErrorMessage::noSuchSlot, "no slot " + juce::String ((int) v.slotId));

    slot->telemetryActive = v.value != 0;
    if (slot->net != nullptr)
        slot->net->setTelemetryActive (v.value != 0 ? 1 : 0);
   #if FXMENET_JSFX
    // A JSFX script's display: on (also on again) starts its mirror anew.
    if (v.value != 0)
        if (auto* script = dynamic_cast<jsfx::JsfxInstance*> (slot->instance.get()))
            script->syncReset();
   #endif
    ack (f);   // also for a plugin with no telemetry: there is simply nothing to send
}

void Session::handleSlotAdd (const Frame& f)
{
    control::SlotAdd add;
    if (! decode (f.payload, add))
        return fail (f, ErrorMessage::badRequest, "malformed SLOT_ADD");

    juce::String error, label;
    std::unique_ptr<juce::AudioPluginInstance> instance;
    if (add.uid == jsfx::jsfxUid && add.vendor == jsfx::jsfxVendor)
    {
        // A JSFX script: it comes with the message, in the state (JsfxBundle.h).
        label = "JSFX " + juce::String::fromUTF8 (add.name.c_str());
       #if FXMENET_JSFX
        instance = jsfx::JsfxInstance::create (add.state, config.sampleRate, error);
       #else
        error = "this server was built without JSFX";
       #endif
        if (instance == nullptr)
            return fail (f, ErrorMessage::pluginLoadFailed, juce::String::fromUTF8 (add.name.c_str()) + ": " + error);
    }
    else
    {
        const auto* description = catalog.find (add.uid, add.name, add.vendor);
        if (description == nullptr)
            return fail (f, ErrorMessage::pluginNotFound, juce::String (add.name) + " is not on this server");

        label = description->name;
        instance = catalog.createInstance (*description, config.sampleRate, config.blockSize, error);
        if (instance == nullptr)
            return fail (f, ErrorMessage::pluginLoadFailed, "cannot load " + description->name + ": " + error);
    }

    control::SlotReady ready;
    error = chain.addSlot (add.slotId, (int) add.position, std::move (instance), add.state, ready,
                           juce::String::fromUTF8 (add.inputLayout.c_str()), juce::String::fromUTF8 (add.outputLayout.c_str()));
    if (error.isNotEmpty())
        return fail (f, ErrorMessage::pluginLoadFailed, error);

    log ("session " + juce::String ((int) sessionId) + ": slot " + juce::String ((int) add.slotId) + " = "
         + label + (ready.fxmenetAbi > 0 ? " (FxmeNet-aware)" : "") + (ready.jsfxGfx ? " (with @gfx)" : ""));
    connection->sendJson (Type::slotReady, f.requestId, ready.toVar());
}

void Session::handleParamSet (const Frame& f)
{
    std::vector<control::ParamChange> changes;
    if (! decode (f.payload, changes))
        return fail (f, ErrorMessage::badRequest, "malformed PARAM_SET");

    for (const auto& c : changes)
        if (auto* slot = chain.findSlot (c.slotId))
        {
            const auto& params = slot->instance->getParameters();
            if (juce::isPositiveAndBelow ((int) c.index, params.size()))
                params[(int) c.index]->setValue (juce::jlimit (0.0f, 1.0f, c.value));
        }
}

void Session::handleState (const Frame& f)
{
    control::SlotState s;
    if (! decode (f.payload, s))   // STATE_GET carries a SlotState with an empty state
        return fail (f, ErrorMessage::badRequest, "malformed state message");

    auto* slot = chain.findSlot (s.slotId);
    if (slot == nullptr)
        return fail (f, ErrorMessage::noSuchSlot, "no slot " + juce::String ((int) s.slotId));

    if (f.type == Type::stateSet)
    {
        slot->instance->setStateInformation (s.state.data(), (int) s.state.size());
        ack (f);
        return;
    }

    juce::MemoryBlock block;
    slot->instance->getStateInformation (block);
    control::SlotState reply;
    reply.slotId = s.slotId;
    reply.state.assign ((const std::uint8_t*) block.getData(),
                        (const std::uint8_t*) block.getData() + block.getSize());
    connection->sendBinary (Type::state, f.requestId, encode (reply));
}

void Session::handleSlotEvents (const Frame& f)
{
    // No reply, as for PARAM_SET: an event is a moment, and a slot removed
    // meanwhile simply does not get it.
    control::SlotState m;
    if (! decode (f.payload, m))
        return fail (f, ErrorMessage::badRequest, "malformed SLOT_EVENTS");

    auto* slot = chain.findSlot (m.slotId);
    if (slot == nullptr || slot->net == nullptr || slot->net->getAbiVersion() < 2)
        return;
    if (slot->net->writeEvents (m.state.data(), (std::int32_t) m.state.size()) != fxme::net::resultOk)
        log ("session " + juce::String ((int) sessionId) + ": slot " + juce::String ((int) m.slotId)
             + " refused its events");
}

void Session::handleSlotLayout (const Frame& f)
{
    control::SlotLayout m;
    if (! decode (f.payload, m))
        return fail (f, ErrorMessage::badRequest, "malformed SLOT_LAYOUT");
    const auto in = juce::String::fromUTF8 (m.inputLayout.c_str()), out = juce::String::fromUTF8 (m.outputLayout.c_str());

    control::SlotReady ready;
    const auto error = chain.setMainLayouts (m.slotId, in, out, ready);
    if (error == "refused")
    {
        log ("session " + juce::String ((int) sessionId) + ": slot " + juce::String ((int) m.slotId) + " refused \""
             + in + "\" / \"" + out + "\"");
        return fail (f, ErrorMessage::layoutRefused, "the plugin keeps " + juce::String (ready.numInputs) + " in / "
                                                       + juce::String (ready.numOutputs) + " out");
    }
    if (error.isNotEmpty())
        return fail (f, ErrorMessage::noSuchSlot, error);
    log ("session " + juce::String ((int) sessionId) + ": slot " + juce::String ((int) m.slotId) + " now "
         + juce::String (ready.numInputs) + " in / " + juce::String (ready.numOutputs) + " out");
    connection->sendJson (Type::slotReady, f.requestId, ready.toVar());
}

void Session::handleRouting (const Frame& f)
{
    std::vector<control::Route> routes;
    if (! decode (f.payload, routes))
        return fail (f, ErrorMessage::badRequest, "malformed ROUTING");

    chain.setRouting (control::fromRoutes (routes));
    ack (f);
}

void Session::ack (const Frame& f)
{
    connection->send (f.type, 0, f.requestId, nullptr, 0);
}

void Session::fail (const Frame& f, int code, const juce::String& text)
{
    log ("session " + juce::String ((int) sessionId) + ": " + text);
    connection->sendError (f.requestId, code, text);
}

} // namespace fxmenet::server
