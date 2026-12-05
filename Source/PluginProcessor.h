#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <mutex>
#include "SampleLibrary.h"

class MumsAudioProcessor : public juce::AudioProcessor,
                           public juce::ChangeBroadcaster
{
public:
    MumsAudioProcessor();
    ~MumsAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MUMS Sampler"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- library API (message thread) ----
    void setLibraryFolder (const juce::File& folder);
    juce::File getLibraryFolder() const;
    const std::vector<PatchDef>& getCatalog() const { return catalog; }
    void selectPatch (int index);
    int getSelectedPatch() const { return selectedPatch; }
    void setVariation (int v);
    int getVariation() const { return variation.load(); }
    juce::String getStatus() const;

    juce::AudioProcessorValueTreeState apvts;

private:
    struct Voice
    {
        const Sample* s = nullptr;
        double pos = 0.0, ratio = 1.0;
        float velGain = 1.f, env = 0.f, atkInc = 1.f, relDec = 0.001f;
        bool active = false, releasing = false, ignoreOff = false, loop = false;
        int note = -1, chanMode = 0;
        juce::uint64 age = 0;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    void handleMessage (const juce::MidiMessage&);
    void startVoice (int note, int velocity);
    void renderVoices (juce::AudioBuffer<float>&, int start, int num);
    void setStatus (const juce::String&);

    std::array<Voice, 32> voices;
    juce::uint64 ageCounter = 0;
    double currentSR = 44100.0;

    std::shared_ptr<const Patch> current;     // accessed with std::atomic_load/store
    std::shared_ptr<const Patch> audioPatch;  // audio-thread copy
    std::vector<std::shared_ptr<const Patch>> retired;
    std::mutex retiredMutex;

    std::vector<PatchDef> catalog;
    int selectedPatch = -1;
    std::atomic<int> variation { 0 };
    std::atomic<int> loadGen { 0 };

    mutable juce::CriticalSection statusLock;
    juce::String status { "No sample folder selected" };

    std::atomic<float>* pGain = nullptr;
    std::atomic<float>* pAttack = nullptr;
    std::atomic<float>* pRelease = nullptr;
    std::atomic<float>* pChannel = nullptr;
    std::atomic<float>* pLoop = nullptr;

    juce::ThreadPool pool { 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MumsAudioProcessor)
};
