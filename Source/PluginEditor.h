#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

class MicrodoseEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MicrodoseEditor (MicrodoseProcessor&);
    ~MicrodoseEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1d1c1a)); }

private:
    MicrodoseProcessor& proc;
    std::unique_ptr<juce::WebBrowserComponent> web;
    bool pageReady = false; int sentVersion = -1;
    void timerCallback() override;
    void sendLoad();
    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MicrodoseEditor)
};
