/*
  ------------------------------------------------------------------------------
    Vst3State.h

    A VST3's saved state, between REAPER's form and JUCE's. Both keep the
    same two blobs, the component's (IComponent::getState) and the
    controller's (IEditController::getState); JUCE's host wraps them as an
    XML "VST3PluginState" with two base64 children (IComponent,
    IEditController, in JUCE's own base64), written as
    AudioProcessor::copyXmlToBinary does. That is the state FxmeNet keeps
    for a slot, so a REAPER chain's plugins load without being opened here.

    juce_core only (copyXmlToBinary's format is written out here).

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>
#include <vector>

namespace fxmenet::reaper
{

/** JUCE's VST3 host state from the two blobs (an empty controller state is
    left out, as JUCE does when a controller has none). */
inline std::vector<std::uint8_t> toJuceVst3State (const std::vector<std::uint8_t>& component,
                                                  const std::vector<std::uint8_t>& controller)
{
    juce::XmlElement state ("VST3PluginState");
    state.createNewChildElement ("IComponent")
        ->addTextElement (juce::MemoryBlock (component.data(), component.size()).toBase64Encoding());
    if (! controller.empty())
        state.createNewChildElement ("IEditController")
            ->addTextElement (juce::MemoryBlock (controller.data(), controller.size()).toBase64Encoding());

    // AudioProcessor::copyXmlToBinary: a magic number, the text's length,
    // the text, a terminating zero.
    juce::MemoryOutputStream out;
    out.writeInt (0x21324356);
    out.writeInt (0);
    state.writeTo (out, juce::XmlElement::TextFormat().singleLine());
    out.writeByte (0);
    juce::MemoryBlock block = out.getMemoryBlock();
    const auto length = (juce::uint32) block.getSize() - 9;
    auto* bytes = static_cast<juce::uint8*> (block.getData());
    for (int k = 0; k < 4; ++k)
        bytes[4 + k] = (juce::uint8) ((length >> (8 * k)) & 0xff);
    return { bytes, bytes + block.getSize() };
}

/** The two blobs from JUCE's VST3 host state; false when it is not one. */
inline bool fromJuceVst3State (const std::vector<std::uint8_t>& state, std::vector<std::uint8_t>& component,
                               std::vector<std::uint8_t>& controller)
{
    component.clear();
    controller.clear();
    if (state.size() < 9)
        return false;
    juce::MemoryInputStream in (state.data(), state.size(), false);
    if (in.readInt() != 0x21324356)
        return false;
    const auto length = (std::size_t) (juce::uint32) in.readInt();
    if (8 + length > state.size())
        return false;
    const auto xml = juce::parseXML (juce::String::fromUTF8 ((const char*) state.data() + 8, (int) length));
    if (xml == nullptr || ! xml->hasTagName ("VST3PluginState"))
        return false;

    auto blob = [&xml] (const char* tag, std::vector<std::uint8_t>& out)
    {
        if (auto* e = xml->getChildByName (tag))
        {
            juce::MemoryBlock b;
            if (b.fromBase64Encoding (e->getAllSubText()))
                out.assign ((const std::uint8_t*) b.getData(), (const std::uint8_t*) b.getData() + b.getSize());
        }
    };
    blob ("IComponent", component);
    blob ("IEditController", controller);
    return ! component.empty();
}

} // namespace fxmenet::reaper
