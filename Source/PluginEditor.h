#pragma once
#include "PluginProcessor.h"

class MumsAudioProcessorEditor : public juce::AudioProcessorEditor,
                                 private juce::ChangeListener
{
public:
    explicit MumsAudioProcessorEditor (MumsAudioProcessor&);
    ~MumsAudioProcessorEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refreshLists();

    MumsAudioProcessor& proc;

    juce::TextButton browse { "Choose sample folder..." };
    juce::Label pathLabel, statusLabel;
    juce::ComboBox patchBox, variationBox, channelBox;
    juce::ToggleButton loopButton { "Sustain loop" };
    juce::Slider gain, attack, release;
    juce::Label gainL { {}, "Gain" }, attackL { {}, "Attack" }, releaseL { {}, "Release" };
    juce::TextEditor info;
    std::unique_ptr<juce::FileChooser> chooser;

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SA> gainA, attackA, releaseA;
    std::unique_ptr<CA> channelA;
    std::unique_ptr<BA> loopA;
};
