#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
#include "Params.h"

class MicrodoseProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    MicrodoseProcessor();
    ~MicrodoseProcessor() override { stopTimer(); }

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
    std::atomic<double> blkT0 { 0 }, blkSr { 44100 }; std::atomic<long long> blkAbs { 0 }; std::atomic<int> blkN { 0 };   // last block: wall clock, first sample, size
    std::atomic<double> editorScale { 0.75 };
    std::atomic<bool> hasSidechain { false };
    std::atomic<float> uiPkL { 0 }, uiPkR { 0 };   // output peaks since the panel last read them (for the level meter)
    md::Lfo lfoModel;
    std::atomic<int> uiNoteCount { 0 }, uiNoteDeg { 0 }; std::atomic<bool> uiNoteAcc { false };   // last MIDI note-on, for the waves on screen    // a sidechain signal is connected (for the panel)   // plugin window size, saved with the set

private:
    static BusesProperties makeBuses();
    // all eight pattern slots, built from the panel state; the audio thread picks one with the Pattern parameter
    std::array<md::Model, 8> slots {}, audioSlots {}; std::atomic<bool> modelDirty { true }; juce::SpinLock modelLock;
    int audioSlot = -1;
    juce::var uiState;                        // panel state (S), saved with the project
    // MIDI sequence mode (audio thread)
    int keys[16] {}; int nKeys = 0; bool seqWas = false;
    // panel controls that are also host parameters: indices into paramDefs, and the last value the processor resolved
    enum Link { LPattern, LSteps, LMeter, LOct, LScale, LKarar, LKarOct, LBpmLock, LNum };
    std::array<size_t, LNum> link {}; std::array<float, LNum> lastSeen {};
    size_t iMidiMode = 0, iPattern = 0;
    void timerCallback() override;
    void applyLinked (int l, float v);        // write a parameter value into the panel state S
    void stateToParams();                     // S -> parameters (after the panel changed something)
    void paramsToState();                     // parameters -> S (after loading a set)
    void rebuildModels();
    juce::var curPat();
    static std::vector<int> parseMeter (const juce::String& txt);
    std::vector<std::atomic<float>*> raw;
    std::vector<float> uiKnown;
    std::vector<float> monoR, scMono;
    std::atomic<int> stateVer { 0 };

    struct NoteMsg { int d; bool accent; bool on; };
    juce::AbstractFifo noteFifo { 128 }; std::array<NoteMsg, 128> noteBuf {};
    void pushNote (int d, bool a, bool on);

    void setParamFromUi (size_t index, float value);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MicrodoseProcessor)
};
