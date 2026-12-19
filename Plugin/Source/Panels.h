/*
  ------------------------------------------------------------------------------
    Panels.h

    The four tabs of FxmeNet's editor (7d):

      - ParameterPanel: the selected slot's parameters, one row each: name,
        a slider (normalised; stepped ones snap), the value text, the pool
        entry it is mapped to, Learn (the next pool parameter moved in the
        DAW is mapped to it) and Map / Unmap (the first free pool entry);
      - MappingPanel: every mapped pool entry, with Unmap, and the state of
        a learn in progress;
      - RoutingPanel: the routing between the chain's plugins (RoutingView),
        Reset routing, and the two options of the default routing;
      - SettingsPanel: block size N and budget D with the latency they give,
        the transport options, and the local plugin scan (its extra
        folders, rescans).

    Each is refreshed by the editor's timer from the processor; none keeps a
    copy of anything the processor owns beyond what it shows.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <JuceHeader.h>

#include "PluginProcessor.h"
#include "RoutingView.h"

namespace fxmenet::plugin
{

//==============================================================================
/** The selected slot: its own editor (through its shadow, tier 1 and 2), or
    the generic rows; a button switches between them. */
class ParameterPanel : public juce::Component,
                       private juce::ComponentListener
{
public:
    explicit ParameterPanel (FxmeNetAudioProcessor&);
    ~ParameterPanel() override;   // Row is complete in Panels.cpp only

    /** Shows `slot` (null: nothing selected). Message thread, from the timer. */
    void refresh (const client::SlotModel* slot);

    /** Moves the plugin's editor's children out and back, so that a native
        editor window (VST3) follows a move of the panel's parents: it is
        placed again only when its own component moves. */
    void nudgeEditor();

    /** After a change of the GUI size (gear) or of the host's scale: a
        plugin's native editor window does not follow a new transform of an
        ancestor (JUCE's hosted VST3 window measures itself only when it is
        resized), so it is dropped and built again by the next refresh, at
        the new scale. A JSFX display is drawn by JUCE and needs nothing. */
    void rebuildNativeEditor();

    /** Deletes the plugin editor if it shows `slotId` (0: whichever): its
        shadow is about to go. */
    void dropPluginEditor (std::uint32_t slotId = 0);

    /** The size the plugin editor needs below the panel's top row, or 0, 0
        when none is shown: the window adapts to it. */
    std::function<void (int width, int height)> onWantsSize;

    /** The height of the row above the plugin editor or the generic rows. */
    static constexpr int topRowHeight = 30;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Row;

    void showGeneric (const client::SlotModel* slot);
    /** The height of the sliders above a JSFX script's display, 0 otherwise. */
    int jsfxRowsHeight() const;
    void componentMovedOrResized (juce::Component&, bool, bool wasResized) override;

    /** The menu of the last touched control: map, unmap, learn. */
    void lastTouchedMenu();

    /** The slot's main bus layouts, when it offers a choice
        (doc/bus-width-plan.md). */
    void refreshLayouts (const client::SlotModel* slot);

    FxmeNetAudioProcessor& processor;
    juce::TextButton viewButton, lastTouchedButton;
    juce::ComboBox layoutIn, layoutOut;   ///< the main bus layouts
    std::vector<control::LayoutInfo> inLayouts, outLayouts;
    std::uint32_t layoutSlot = 0;
    juce::String layoutSignature;
    juce::Rectangle<int> infoArea, layoutLabelIn, layoutLabelOut;
    juce::String info;

    juce::Viewport viewport;
    juce::Component content;
    std::vector<std::unique_ptr<Row>> rows;
    std::vector<std::size_t> rowParams;   ///< the parameter each row shows (hidden ones have none)

    juce::Viewport editorViewport;
    std::unique_ptr<juce::Component> pluginEditor;   ///< a shadow's editor, or a JSFX script's display (JsfxView)
    bool editorIsJsfx = false;
    std::uint32_t jsfxFailedSlot = 0;   ///< a script whose display cannot run here: not tried again
    juce::String jsfxFailure;
    std::uint32_t editorSlot = 0;
    bool preferPluginEditor = true;

    std::uint32_t shownSlot = 0;
    juce::String shownSignature, message;
};

//==============================================================================
class MappingPanel : public juce::Component,
                     private juce::ListBoxModel
{
public:
    explicit MappingPanel (FxmeNetAudioProcessor&);

    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    int getNumRows() override   { return (int) entries.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;

    FxmeNetAudioProcessor& processor;
    std::vector<int> entries;   ///< mapped pool indices
    juce::ListBox list { "Mapping", this };
    juce::TextButton unmapButton { "Unmap" }, unmapAllButton { "Unmap all" }, cancelLearnButton { "Cancel learn" };
    juce::String learnText;
    juce::Rectangle<int> learnArea;
};

//==============================================================================
class RoutingPanel : public juce::Component
{
public:
    explicit RoutingPanel (FxmeNetAudioProcessor&);

    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    FxmeNetAudioProcessor& processor;
    RoutingView routingView;
    juce::TextButton resetRoutingButton { "Reset routing" };
    juce::TextButton aroundButton { "Channels go around plugins that lack them" },
                     extraOutputsButton { "Connect extra outputs" };
    juce::Rectangle<int> routingLabel, routingHint, defaultsLabel;
};

//==============================================================================
class SettingsPanel : public juce::Component
{
public:
    explicit SettingsPanel (FxmeNetAudioProcessor&);

    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void apply();

    /** The menu of the extra plugin folders: add one, remove one. */
    void foldersMenu();
    /** The same for the JSFX script folders. */
    void jsfxFoldersMenu();

    FxmeNetAudioProcessor& processor;
    juce::ComboBox blockBox, budgetBox, processingBox;
    juce::TextButton autoReturnButton { "Back to the server by itself" };
    juce::TextButton preloadButton { "Local copies loaded in advance" };
    juce::TextButton backButton { "Back to the server" };
    juce::TextButton rescanButton { "Rescan" }, fullRescanButton { "Full rescan" }, foldersButton { "Folders..." };
    juce::TextButton flushButton { "Silence in-flight audio at reset" }, logButton { "Log transport events" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextButton jsfxRescanButton { "Rescan" }, jsfxFoldersButton { "Folders..." };
    juce::String latencyText, localText, foldersText, jsfxText, jsfxFoldersText;
    juce::Rectangle<int> streamLabel, blockLabel, budgetLabel, processingLabel, latencyArea, localArea, foldersArea, diagnosticsLabel,
                         jsfxArea, jsfxFoldersArea;
};

} // namespace fxmenet::plugin
