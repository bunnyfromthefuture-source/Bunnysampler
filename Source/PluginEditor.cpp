#include "PluginEditor.h"

MumsAudioProcessorEditor::MumsAudioProcessorEditor (MumsAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setSize (680, 440);

    addAndMakeVisible (browse);
    addAndMakeVisible (pathLabel);
    addAndMakeVisible (statusLabel);
    addAndMakeVisible (patchBox);
    addAndMakeVisible (variationBox);
    addAndMakeVisible (channelBox);
    addAndMakeVisible (loopButton);
    addAndMakeVisible (info);

    info.setMultiLine (true);
    info.setReadOnly (true);
    info.setCaretVisible (false);
    info.setFont (juce::Font (juce::FontOptions (13.f)));

    for (auto* s : { &gain, &attack, &release })
    {
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
        addAndMakeVisible (*s);
    }
    for (auto* l : { &gainL, &attackL, &releaseL })
    {
        l->setJustificationType (juce::Justification::centred);
        addAndMakeVisible (*l);
    }

    channelBox.addItemList ({ "Stereo", "Left (dry)", "Right (ambient)", "Mono" }, 1);

    gainA    = std::make_unique<SA> (proc.apvts, "gain", gain);
    attackA  = std::make_unique<SA> (proc.apvts, "attack", attack);
    releaseA = std::make_unique<SA> (proc.apvts, "release", release);
    channelA = std::make_unique<CA> (proc.apvts, "channel", channelBox);
    loopA    = std::make_unique<BA> (proc.apvts, "loop", loopButton);

    browse.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Select the folder containing the instrument folders",
                                                       proc.getLibraryFolder());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f.isDirectory()) proc.setLibraryFolder (f);
                              });
    };

    patchBox.onChange = [this]
    {
        const int idx = patchBox.getSelectedId() - 1;
        if (idx >= 0 && idx != proc.getSelectedPatch()) proc.selectPatch (idx);
    };
    variationBox.onChange = [this]
    {
        const int idx = variationBox.getSelectedId() - 1;
        if (idx >= 0) { proc.setVariation (idx); refreshLists(); }
    };

    proc.addChangeListener (this);
    refreshLists();
}

MumsAudioProcessorEditor::~MumsAudioProcessorEditor()
{
    proc.removeChangeListener (this);
}

void MumsAudioProcessorEditor::changeListenerCallback (juce::ChangeBroadcaster*) { refreshLists(); }

void MumsAudioProcessorEditor::refreshLists()
{
    pathLabel.setText (proc.getLibraryFolder().getFullPathName(), juce::dontSendNotification);
    statusLabel.setText (proc.getStatus(), juce::dontSendNotification);

    const auto& cat = proc.getCatalog();
    patchBox.clear (juce::dontSendNotification);
    for (int i = 0; i < (int) cat.size(); ++i)
        patchBox.addItem (cat[(size_t) i].name, i + 1);
    const int sel = proc.getSelectedPatch();
    if (sel >= 0) patchBox.setSelectedId (sel + 1, juce::dontSendNotification);

    variationBox.clear (juce::dontSendNotification);
    info.clear();
    if (sel >= 0 && sel < (int) cat.size())
    {
        const auto& vars = cat[(size_t) sel].variations;
        for (int i = 0; i < (int) vars.size(); ++i)
            variationBox.addItem (vars[(size_t) i].name, i + 1);
        const int v = juce::jlimit (0, juce::jmax (0, (int) vars.size() - 1), proc.getVariation());
        variationBox.setSelectedId (v + 1, juce::dontSendNotification);

        if (! vars.empty())
        {
            const auto& var = vars[(size_t) v];
            juce::String text;
            if (var.pitched)
            {
                text << "Sampled notes: ";
                for (auto& s : var.samples) text << s.label << (s.layer == 1 ? "(mf) " : s.layer == 2 ? "(ff) " : " ");
            }
            else
                for (auto& s : var.samples) text << midiNoteName (s.key) << "  =  " << s.label << "\n";
            info.setText (text, false);
        }
    }
}

void MumsAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff20242b));
    g.setColour (juce::Colours::white);
    g.setFont (juce::Font (juce::FontOptions (20.f, juce::Font::bold)));
    g.drawText ("MUMS Sampler", 16, 6, 300, 28, juce::Justification::left);
}

void MumsAudioProcessorEditor::resized()
{
    auto r = getLocalBounds().reduced (16);
    r.removeFromTop (26);

    auto row = r.removeFromTop (28);
    browse.setBounds (row.removeFromLeft (190));
    pathLabel.setBounds (row.reduced (8, 0));

    r.removeFromTop (8);
    statusLabel.setBounds (r.removeFromTop (22));

    r.removeFromTop (6);
    row = r.removeFromTop (28);
    patchBox.setBounds (row.removeFromLeft (r.getWidth() / 2 - 4));
    row.removeFromLeft (8);
    variationBox.setBounds (row);

    r.removeFromTop (10);
    row = r.removeFromTop (110);
    const int w = 90;
    gainL.setBounds (row.getX(), row.getY(), w, 16);
    gain.setBounds (row.getX(), row.getY() + 16, w, 94);
    attackL.setBounds (row.getX() + w, row.getY(), w, 16);
    attack.setBounds (row.getX() + w, row.getY() + 16, w, 94);
    releaseL.setBounds (row.getX() + 2 * w, row.getY(), w, 16);
    release.setBounds (row.getX() + 2 * w, row.getY() + 16, w, 94);
    channelBox.setBounds (row.getX() + 3 * w + 20, row.getY() + 20, 160, 26);
    loopButton.setBounds (row.getX() + 3 * w + 20, row.getY() + 56, 160, 26);

    r.removeFromTop (8);
    info.setBounds (r);
}
