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
    juce::String label;   // human-readable name
};

struct VariationDef
{
    juce::String name;
    bool pitched = true;
    std::vector<SampleDef> samples;
};

struct PatchDef
{
    juce::String name;
    juce::File folder;
    std::vector<VariationDef> variations;
};

std::vector<PatchDef> scanLibrary (const juce::File& root);

// ---- Loaded audio ----------------------------------------------------------
struct Sample
{
    juce::AudioBuffer<float> audio;   // 1 or 2 channels
    double sampleRate = 44100.0;
    int root = 60;
    int lowKey = 0, highKey = 127;
    int velLo = 1, velHi = 127;
    bool hasLoop = false;
    int loopStart = 0, loopEnd = 0;   // [start, end)
};

struct Variation
{
    juce::String name;
    bool pitched = true;
    std::vector<std::unique_ptr<Sample>> samples;
};

struct Patch
{
    juce::String name;
    std::vector<Variation> variations;
};

// Reads every file of the patch. Returns nullptr if cancelled.
std::shared_ptr<Patch> loadPatch (const PatchDef& def, const std::function<bool()>& shouldCancel);

// Note helper (C4 = 60)
juce::String midiNoteName (int midi);
