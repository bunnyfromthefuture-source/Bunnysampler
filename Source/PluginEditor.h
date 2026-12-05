#pragma once
#include "PluginProcessor.h"
#include "VintageLookAndFeel.h"

class SamplePlayerEditor : public juce::AudioProcessorEditor
{
public:
    explicit SamplePlayerEditor (SamplePlayerProcessor&);
    ~SamplePlayerEditor() override;
    void resized() override;

private:
    class MainPanel;
    VintageLookAndFeel lnf;
    std::unique_ptr<MainPanel> panel;
};
