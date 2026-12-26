#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

class MicrodoseEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int kPanelW = 1880, kPanelH = 1140;   // must match DW/DH in tools/make_plugin_ui.py
    explicit MicrodoseEditor (MicrodoseProcessor&);
    ~MicrodoseEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1d1c1a)); }

private:
    MicrodoseProcessor& proc;
    std::unique_ptr<juce::WebBrowserComponent> web;
    bool pageReady = false; int sentVersion = -1;
    bool sizeReady = false, lastSc = false;
    int lastNoteCount = 0; float lastLfoP = -1.0f, lastGR = -1.0f; bool meterIdle = false;
    int evR = 0, shownStep = -1;
    int lastStep = -2, lastBpm = -1; bool lastRun = false, lastHost = false, lastPlay = false;
    double nativeZoom = -1.0; bool nativeZoomOk = false; int sentZoomOk = -1, zoomTries = 0;
    void applyNativeZoom();
    std::unique_ptr<juce::FileChooser> chooser;
    void patternFile (bool saving, const juce::String& name, const juce::String& data);
    void timerCallback() override;
    void sendLoad();
    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MicrodoseEditor)
};
