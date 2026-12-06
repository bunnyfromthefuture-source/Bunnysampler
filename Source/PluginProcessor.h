#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <cmath>
#include <mutex>
#include "SampleLibrary.h"
#include "Envelope.h"

class SamplePlayerProcessor : public juce::AudioProcessor,
                              public juce::ChangeBroadcaster
{
public:
    SamplePlayerProcessor();
    ~SamplePlayerProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Sample Player '87"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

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
    juce::String getStatus() const;
    bool isLoading() const { return loading.load(); }

    // ---- presets (stored as small XML files in Documents/Sample Player '87/Presets) ----
    static juce::File getPresetFolder();
    static juce::File presetFileFor (const juce::String& name);
    juce::Array<juce::File> listPresets() const;
    juce::String getPresetName() const { return apvts.state.getProperty ("presetName", "").toString(); }
    bool savePreset (const juce::String& name);
    bool loadPreset (const juce::File& file);
    void resetToDefaults();
    void clearPresetName();

    juce::AudioProcessorValueTreeState apvts;

    // output peak, written by the audio thread, read-and-reset by the editor's meter
    std::atomic<float> peakL { 0.f }, peakR { 0.f };

private:
    enum class Stage { Attack, Decay, Release };
    static constexpr int kEnvTick = 16;   // envelope is evaluated every 16 samples and ramped in between

    struct Voice
    {
        const Sample* s = nullptr;
        const juce::AudioBuffer<float>* buf = nullptr;   // original or rebuilt-sustain audio
        int ls = 0, le = 0;                              // loop points of that buffer
        bool hasLoop = false, smooth = false;
        float loopGain = 1.f, decayMul = 1.f;
        double pos = 0.0, ratio = 1.0;
        float velGain = 1.f;
        Stage stage = Stage::Attack;
        float phase = 0.f, env = 0.f, envStep = 0.f, relStart = 0.f, relSamples = 1.f, q = 1.f;
        int ctr = 0, note = -1;
        bool active = false, finished = false, ignoreOff = false, keyDown = false, pedalHeld = false;
        juce::uint64 age = 0;
    };

    struct EnvParams { float atkSamples = 0, decSamples = 1, susDb = 0, susGain = 1; int xfSamples = 0; };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    void handleMessage (const juce::MidiMessage&);
    void startVoice (int note, int velocity);
    void releaseVoice (Voice&);
    float tickEnvelope (Voice&, const EnvParams&);
    void renderVoices (juce::AudioBuffer<float>&, int start, int num);
    void setStatus (const juce::String&);

    std::array<Voice, 64> voices;
    juce::uint64 ageCounter = 0;
    double currentSR = 44100.0;
    bool pedalDown = false;
    double bendSemis = 0.0;

    std::shared_ptr<const Patch> current;     // accessed with std::atomic_load/store
    std::shared_ptr<const Patch> audioPatch;  // audio-thread copy
    std::vector<std::shared_ptr<const Patch>> retired;
    std::mutex retiredMutex;

    std::vector<PatchDef> catalog;
    int selectedPatch = -1;
    std::atomic<int> loadGen { 0 };
    std::atomic<bool> loading { false };

    mutable juce::CriticalSection statusLock;
    juce::String status { "No sample folder selected" };

    std::atomic<float>* pGain = nullptr;
    std::atomic<float>* pAttack = nullptr;
    std::atomic<float>* pDecay = nullptr;
    std::atomic<float>* pSustain = nullptr;
    std::atomic<float>* pRelease = nullptr;
    std::atomic<float>* pKnee = nullptr;
    std::atomic<float>* pXfade = nullptr;
    std::atomic<float>* pVelocity = nullptr;
    std::atomic<float>* pChannel = nullptr;
    std::atomic<float>* pLoop = nullptr;
    std::atomic<float>* pSmooth = nullptr;
    std::atomic<float>* pNatural = nullptr;

    juce::ThreadPool pool { 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SamplePlayerProcessor)
};
