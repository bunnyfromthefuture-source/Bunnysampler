#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <functional>
#include <memory>
#include <vector>

// ---- Catalog (cheap: built from file names only) -------------------------
struct SampleDef
{
    juce::File file;
    int root = 60;        // MIDI note parsed from the file name (pitched)
    int key = -1;         // fixed key (unpitched sounds)
    int layer = 0;        // 0 = single, 1 = mf/soft, 2 = ff/loud
    juce::String label;
};

struct VariationDef
{
    juce::String name;
    bool pitched = true;
    std::vector<SampleDef> samples;
};

// One entry in the instrument list (an instrument folder, or one articulation of it).
struct PatchDef
{
    juce::String name;
    juce::String family;
    juce::File folder;
    VariationDef variation;
};

std::vector<PatchDef> scanLibrary (const juce::File& root);
const juce::StringArray& familyNames();

// ---- Loaded audio ----------------------------------------------------------
struct Sample
{
    juce::AudioBuffer<float> audio;   // 1 or 2 channels
    double sampleRate = 44100.0;
    int root = 60;
    int lowKey = 0, highKey = 127;
    int velLo = 1, velHi = 127;
    int layer = 0;
    bool hasLoop = false;
    int loopStart = 0, loopEnd = 0;   // [start, end) - the loop stored in the file

    // Rebuilt, seamless sustain (see SustainBuilder.h). Used when SMOOTH is on.
    bool hasSmooth = false;
    juce::AudioBuffer<float> smoothAudio;
    int smoothStart = 0, smoothEnd = 0;

    // How fast a held note should fade while looping (dB/s). 0 for sustained instruments;
    // measured from the recording for piano, plucked and struck sounds.
    float loopDecayDbPerSec = 0.f;
};

struct Patch
{
    juce::String name;
    bool pitched = true;
    std::vector<std::unique_ptr<Sample>> samples;
};

std::shared_ptr<Patch> loadPatch (const PatchDef& def, const std::function<bool()>& shouldCancel);

juce::String midiNoteName (int midi);   // C4 = 60
