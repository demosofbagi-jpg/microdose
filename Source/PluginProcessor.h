#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
#include "Params.h"

class MicrodoseProcessor : public juce::AudioProcessor
{
public:
    MicrodoseProcessor();
    ~MicrodoseProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MICRODOSE"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //============================================================================== UI bridge (message thread)
    void handleUiMessage (const juce::var& msg);
    juce::var stateForUi();                   // the panel's saved state with current parameter values, or void
    juce::var collectAutomationChanges();     // parameters the host changed since the panel last saw them
    int stateVersion() const { return stateVer.load(); }

    juce::AudioProcessorValueTreeState apvts;
    md::Engine engine;
    std::atomic<bool> internalPlay { false }, hostPlaying { false };
    std::atomic<double> hostBpm { 128.0 };
    std::atomic<double> editorScale { 0.75 };   // plugin window size, saved with the set

private:
    md::Model model, audioModel; std::atomic<bool> modelDirty { true }; juce::SpinLock modelLock;
    std::atomic<double> internalBpm { 128.0 };
    juce::var uiState; juce::String engJson;  // panel state (S) and engine snapshot, saved with the project
    std::vector<std::atomic<float>*> raw;
    std::vector<float> uiKnown;
    std::vector<float> monoR;
    std::atomic<int> stateVer { 0 };

    struct NoteMsg { int d; bool accent; bool on; };
    juce::AbstractFifo noteFifo { 128 }; std::array<NoteMsg, 128> noteBuf {};
    void pushNote (int d, bool a, bool on);

    void parseEngine (const juce::var& eng);
    void setParamFromUi (size_t index, float value);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MicrodoseProcessor)
};
