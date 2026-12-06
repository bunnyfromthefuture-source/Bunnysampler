#include "PluginEditor.h"

namespace
{
constexpr int kW = 980, kH = 600;
constexpr float kRotStart = 1.2f * juce::MathConstants<float>::pi;
constexpr float kRotEnd   = 2.8f * juce::MathConstants<float>::pi;

// ------------------------------------------------------------ LCD selector
class LcdDisplay : public juce::Component
{
public:
    std::function<void()> onClick;

    LcdDisplay() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void setText (const juce::String& t) { text = t; repaint(); }
    void setFontSize (float s) { fontSize = s; repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (vin::bezel);
        g.fillRoundedRectangle (r, 7.f);
        auto in = r.reduced (4.f);
        g.setGradientFill (juce::ColourGradient::vertical (vin::lcdFill.brighter (0.08f), in.getY(),
                                                           vin::lcdFill.darker (0.10f), in.getBottom()));
        g.fillRoundedRectangle (in, 4.f);

        g.setColour (vin::lcdText);
        g.setFont (vin::boldFont (fontSize));
        g.drawFittedText (text, in.reduced (12.f, 2.f).toNearestInt().withTrimmedRight (26),
                          juce::Justification::centredLeft, 1, 0.7f);

        juce::Path tri;
        tri.addTriangle (in.getRight() - 28.f, in.getCentreY() - 4.f,
                         in.getRight() - 12.f, in.getCentreY() - 4.f,
                         in.getRight() - 20.f, in.getCentreY() + 5.f);
        g.fillPath (tri);
    }
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }

private:
    juce::String text;
    float fontSize = 22.f;
};

// ------------------------------------------------------------ knob + caption
struct Knob : public juce::Component
{
    explicit Knob (const juce::String& name)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setRotaryParameters (kRotStart, kRotEnd, true);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 78, 18);
        slider.setMouseDragSensitivity (180);
        addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (vin::boldFont (12.f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, vin::ink);
        addAndMakeVisible (label);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds (r.removeFromBottom (20));
        slider.setBounds (r);
    }

    juce::Slider slider;
    juce::Label label;
};

// ------------------------------------------------------------ envelope graph
class EnvelopeGraph : public juce::Component
{
public:
    explicit EnvelopeGraph (juce::AudioProcessorValueTreeState& a) : apvts (a) {}

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (vin::bezel);
        g.fillRoundedRectangle (r, 7.f);
        auto inner = r.reduced (4.f);
        g.setColour (vin::display);
        g.fillRoundedRectangle (inner, 4.f);
        auto plot = inner.reduced (10.f, 16.f);

        auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
        const float atk = get ("attack"), dec = get ("decay"), sus = get ("sustain"),
                    rel = get ("release"), knee = get ("knee");
        const float q = envelope::kneeToExponent (knee);
        const float susGain = envelope::dbToGain (sus);

        auto comp = [] (float v, float mx) { return std::sqrt (juce::jlimit (0.f, 1.f, v / mx)); };
        const float wa = 0.06f + 0.22f * comp (atk, 2000.f);
        const float wd = sus > -0.1f ? 0.05f : 0.08f + 0.25f * comp (dec, 10000.f);
        const float ws = 0.20f;
        const float wr = 0.10f + 0.38f * comp (rel, 10000.f);
        const float total = wa + wd + ws + wr;
        const float xa = wa / total, xd = xa + wd / total, xs = xd + ws / total;

        auto yOfDb = [&] (float db) { return plot.getBottom() - juce::jlimit (0.f, 1.f, (db + 60.f) / 60.f) * plot.getHeight(); };

        g.setColour (vin::displayText.withAlpha (0.12f));
        for (float db : { 0.f, -20.f, -40.f })
            g.drawHorizontalLine ((int) yOfDb (db), plot.getX(), plot.getRight());
        for (float f : { xa, xd, xs })
            g.drawVerticalLine ((int) (plot.getX() + f * plot.getWidth()), plot.getY(), plot.getBottom());

        juce::Path line;
        const int N = 200;
        for (int i = 0; i <= N; ++i)
        {
            const float f = (float) i / (float) N;
            float lin;
            if (f < xa)       lin = juce::jmax (0.0001f, f / xa);
            else if (f < xd)  lin = (sus > -0.1f) ? 1.f : envelope::decayGain ((f - xa) / (xd - xa), sus);
            else if (f < xs)  lin = susGain;
            else              lin = susGain * envelope::releaseGain ((f - xs) / (1.f - xs), q);

            const float px = plot.getX() + f * plot.getWidth();
            const float py = yOfDb (juce::Decibels::gainToDecibels (lin, -90.f));
            if (i == 0) line.startNewSubPath (px, py); else line.lineTo (px, py);
        }
        juce::Path fill (line);
        fill.lineTo (plot.getRight(), plot.getBottom());
        fill.lineTo (plot.getX(), plot.getBottom());
        fill.closeSubPath();
        g.setColour (vin::orange.withAlpha (0.18f));
        g.fillPath (fill);
        g.setColour (vin::orange);
        g.strokePath (line, juce::PathStrokeType (2.f));

        g.setColour (vin::displayText.withAlpha (0.55f));
        g.setFont (vin::boldFont (10.f));
        const char* names[4] = { "A", "D", "S", "R" };
        const float edges[5] = { 0.f, xa, xd, xs, 1.f };
        for (int i = 0; i < 4; ++i)
        {
            const float cx = plot.getX() + 0.5f * (edges[i] + edges[i + 1]) * plot.getWidth();
            g.drawText (names[i], juce::Rectangle<float> (cx - 8.f, inner.getY() + 1.f, 16.f, 13.f).toNearestInt(),
                        juce::Justification::centred);
        }
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
};

// ------------------------------------------------------------ LED meter
class LevelMeter : public juce::Component
{
public:
    void setLevels (float l, float r) { levelL = l; levelR = r; repaint(); }

    void paint (juce::Graphics& g) override
    {
        static const float thr[11] = { 6, 3, 0, -3, -6, -9, -12, -15, -18, -21, -24 };
        static const char* txt[11] = { "+6", "+3", "0", "-3", "-6", "-9", "-12", "-15", "-18", "-21", "-24" };
        const auto b = getLocalBounds().toFloat();
        const float rowH = b.getHeight() / 11.f;
        const float segW = 26.f;

        for (int row = 0; row < 11; ++row)
        {
            const float y = b.getY() + (float) row * rowH;
            for (int ch = 0; ch < 2; ++ch)
            {
                const float x = ch == 0 ? b.getX() + 4.f : b.getRight() - 4.f - segW;
                const bool on = (ch == 0 ? levelL : levelR) >= thr[row];
                g.setColour (on ? (thr[row] >= 0.f ? vin::ledOn : vin::orange) : juce::Colour (0xff2a2927));
                g.fillRect (x, y + 1.5f, segW, rowH - 3.f);
            }
            g.setColour (vin::ink);
            g.setFont (vin::boldFont (9.5f));
            g.drawText (txt[row], juce::Rectangle<float> (b.getX() + 4.f + segW, y, b.getWidth() - 8.f - 2.f * segW, rowH).toNearestInt(),
                        juce::Justification::centred);
        }
    }

private:
    float levelL = -100.f, levelR = -100.f;
};
} // namespace

// ============================================================================
class SamplePlayerEditor::MainPanel : public juce::Component,
                                      private juce::Timer,
                                      private juce::ChangeListener
{
public:
    explicit MainPanel (SamplePlayerProcessor& p)
        : proc (p), graph (p.apvts),
          attack ("ATTACK"), decay ("DECAY"), sustain ("SUSTAIN"), release ("RELEASE"), knee ("KNEE"),
          gain ("GAIN"), xfade ("XFADE"), velocity ("VELOCITY"), natural ("NATURAL")
    {
        for (auto* c : std::initializer_list<juce::Component*> { &lcd, &prev, &next, &folder, &presetLcd,
                                                                  &presetPrev, &presetNext, &saveButton,
                                                                  &presetEdit, &attack, &decay, &sustain,
                                                                  &release, &knee, &gain, &xfade, &velocity,
                                                                  &natural, &channel, &loop, &smooth,
                                                                  &graph, &meter, &info })
            addAndMakeVisible (*c);

        presetLcd.setFontSize (17.f);
        presetEdit.setVisible (false);

        lcd.onClick = [this] { showMenu(); };
        prev.onClick = [this] { step (-1); };
        next.onClick = [this] { step (+1); };

        presetLcd.onClick = [this] { showPresetMenu(); };
        presetPrev.onClick = [this] { stepPreset (-1); };
        presetNext.onClick = [this] { stepPreset (+1); };
        saveButton.onClick = [this] { saveClicked(); };

        presetEdit.setFont (vin::boldFont (17.f));
        presetEdit.setColour (juce::TextEditor::backgroundColourId, vin::lcdFill);
        presetEdit.setColour (juce::TextEditor::textColourId, vin::lcdText);
        presetEdit.setColour (juce::TextEditor::outlineColourId, vin::bezel);
        presetEdit.setColour (juce::TextEditor::focusedOutlineColourId, vin::orangeDark);
        presetEdit.setColour (juce::CaretComponent::caretColourId, vin::lcdText);
        presetEdit.setInputRestrictions (40);
        presetEdit.setIndents (14, 8);
        presetEdit.onReturnKey = [this] { commitSave(); };
        presetEdit.onEscapeKey = [this] { cancelSave(); };

        folder.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Select the folder containing the instrument folders",
                                                           proc.getLibraryFolder());
            auto* procPtr = &proc;
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                  [procPtr] (const juce::FileChooser& fc)
                                  {
                                      auto f = fc.getResult();
                                      if (f.isDirectory()) procPtr->setLibraryFolder (f);
                                  });
        };

        channel.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        channel.setRotaryParameters (kRotStart, kRotEnd, true);
        channel.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        channel.setMouseDragSensitivity (120);
        channel.getProperties().set ("stepped", true);
        channel.onValueChange = [this] { repaint(); };

        info.setMultiLine (true, true);
        info.setReadOnly (true);
        info.setCaretVisible (false);
        info.setScrollbarsShown (true);
        info.setFont (vin::plainFont (13.f));

        auto& a = proc.apvts;
        aAttack   = std::make_unique<SA> (a, "attack",   attack.slider);
        aDecay    = std::make_unique<SA> (a, "decay",    decay.slider);
        aSustain  = std::make_unique<SA> (a, "sustain",  sustain.slider);
        aRelease  = std::make_unique<SA> (a, "release",  release.slider);
        aKnee     = std::make_unique<SA> (a, "knee",     knee.slider);
        aGain     = std::make_unique<SA> (a, "gain",     gain.slider);
        aXfade    = std::make_unique<SA> (a, "xfade",    xfade.slider);
        aVelocity = std::make_unique<SA> (a, "velocity", velocity.slider);
        aNatural  = std::make_unique<SA> (a, "natural",  natural.slider);
        aChannel  = std::make_unique<SA> (a, "channel",  channel);
        aLoop     = std::make_unique<BA> (a, "loop",     loop);
        aSmooth   = std::make_unique<BA> (a, "smooth",   smooth);

        auto setDefault = [&] (Knob& k, const char* id)
        {
            auto* prm = a.getParameter (id);
            k.slider.setDoubleClickReturnValue (true, (double) prm->convertFrom0to1 (prm->getDefaultValue()));
        };
        setDefault (attack, "attack");   setDefault (decay, "decay");     setDefault (sustain, "sustain");
        setDefault (release, "release"); setDefault (knee, "knee");       setDefault (gain, "gain");
        setDefault (xfade, "xfade");     setDefault (velocity, "velocity"); setDefault (natural, "natural");

        setSize (kW, kH);
        proc.addChangeListener (this);
        refreshFromProcessor();
        startTimerHz (30);
    }

    ~MainPanel() override
    {
        stopTimer();
        proc.removeChangeListener (this);
    }

    void resized() override
    {
        // instrument + preset section
        lcd.setBounds (24, 34, 420, 46);
        prev.setBounds (456, 38, 38, 38);
        next.setBounds (508, 38, 38, 38);
        folder.setBounds (562, 38, 94, 38);

        presetLcd.setBounds (24, 92, 420, 40);
        presetEdit.setBounds (24, 92, 420, 40);
        presetPrev.setBounds (456, 94, 38, 36);
        presetNext.setBounds (508, 94, 38, 36);
        saveButton.setBounds (562, 94, 94, 36);

        // envelope section
        auto place = [] (Knob& k, int x, int y, int w = 88) { k.setBounds (x, y, w, 162); };
        place (attack, 16, 204);  place (decay, 104, 204);  place (sustain, 192, 204);
        place (release, 280, 204); place (knee, 368, 204);
        graph.setBounds (466, 210, 198, 150);

        // output section
        place (gain, 692, 204, 130);
        meter.setBounds (836, 212, 128, 148);

        // playback section
        channel.setBounds (46, 422, 100, 100);
        place (xfade, 176, 412, 80);
        place (velocity, 256, 412, 80);
        place (natural, 336, 412, 80);
        loop.setBounds (420, 452, 84, 28);
        smooth.setBounds (420, 486, 84, 28);

        info.setBounds (528, 420, 432, 160);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        g.fillAll (vin::frame);

        auto panelBox = [&] (Rectangle<int> r, const String& title)
        {
            const auto f = r.toFloat();
            g.setGradientFill (ColourGradient::vertical (vin::panelTop, f.getY(), vin::panel, f.getBottom()));
            g.fillRoundedRectangle (f, 5.f);
            g.setColour (vin::panelEdge);
            g.drawRoundedRectangle (f.reduced (0.5f), 5.f, 1.2f);
            g.setColour (Colours::white.withAlpha (0.55f));
            g.drawLine (f.getX() + 6.f, f.getY() + 1.8f, f.getRight() - 6.f, f.getY() + 1.8f, 1.f);
            if (title.isNotEmpty())
            {
                g.setColour (vin::inkSoft);
                g.setFont (vin::boldFont (13.f));
                g.drawText (title, r.withHeight (26).withTrimmedTop (6), Justification::centred);
            }
        };

        panelBox ({ 8, 8, 664, 160 },    "INSTRUMENT  /  PRESET");
        panelBox ({ 680, 8, 292, 160 },  {});
        panelBox ({ 8, 176, 664, 206 },  "AMPLITUDE ENVELOPE");
        panelBox ({ 680, 176, 292, 206 }, "OUTPUT");
        panelBox ({ 8, 390, 500, 202 },  "PLAYBACK");
        panelBox ({ 516, 390, 456, 202 }, "SAMPLE MAP");

        // arrow pads (instrument row and preset row)
        auto pads = [&] (int y, int h)
        {
            for (int x : { 452, 504 })
            {
                const auto pad = Rectangle<float> ((float) x, (float) y, 46.f, (float) h);
                g.setColour (vin::bezel);
                g.fillRoundedRectangle (pad, 6.f);
                g.setGradientFill (ColourGradient::vertical (vin::panelTop, pad.getY() + 2.f, vin::panelEdge, pad.getBottom() - 2.f));
                g.fillRoundedRectangle (pad.reduced (2.f), 4.5f);
            }
        };
        pads (34, 46);
        pads (92, 40);

        // status line with LED
        const Rectangle<float> led (28.f, 148.f, 12.f, 12.f);
        const bool loading = proc.isLoading();
        const bool lit = loading ? blink : (proc.getSelectedPatch() >= 0);
        if (lit) { g.setColour (vin::ledOn.withAlpha (0.28f)); g.fillEllipse (led.expanded (5.f)); }
        g.setColour (vin::bezel);
        g.fillEllipse (led.expanded (2.f));
        g.setColour (lit ? vin::ledOn : vin::ledOff);
        g.fillEllipse (led);

        g.setColour (vin::ink);
        g.setFont (vin::boldFont (12.5f));
        g.drawText (status, Rectangle<int> (52, 142, 600, 24), Justification::centredLeft, true);

        // logo
        g.setColour (vin::ink);
        g.setFont (vin::boldFont (28.f));
        g.drawFittedText ("Sample Player '87", Rectangle<int> (696, 58, 260, 40), Justification::centred, 1, 0.6f);
        g.setColour (vin::ink.withAlpha (0.55f));
        g.fillRect (700, 50, 252, 2);
        g.fillRect (700, 104, 252, 2);
        g.setColour (vin::inkSoft);
        g.setFont (vin::boldFont (11.f));
        g.drawText ("SAMPLE LIBRARY PLAYER", Rectangle<int> (696, 114, 260, 16), Justification::centred);

        // channel selector legend
        const char* names[4] = { "STEREO", "L (DRY)", "R (AMB)", "MONO" };
        const auto cc = channel.getBounds().toFloat().getCentre();
        const int cur = (int) std::round (channel.getValue());
        g.setFont (vin::boldFont (10.5f));
        for (int i = 0; i < 4; ++i)
        {
            const float a = kRotStart + (kRotEnd - kRotStart) * (float) i / 3.f;
            const Point<float> p (cc.x + 66.f * std::sin (a), cc.y - 66.f * std::cos (a));
            g.setColour (i == cur ? vin::orangeDark : vin::ink);
            g.drawText (names[i], Rectangle<float> (0.f, 0.f, 58.f, 14.f).withCentre (p).toNearestInt(), Justification::centred);
        }
        g.setColour (vin::ink);
        g.setFont (vin::boldFont (12.f));
        g.drawText ("CHANNELS", Rectangle<int> (36, 554, 120, 20), Justification::centred);
    }

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshFromProcessor(); }

    void timerCallback() override
    {
        const float l = juce::Decibels::gainToDecibels (proc.peakL.exchange (0.f), -100.f);
        const float r = juce::Decibels::gainToDecibels (proc.peakR.exchange (0.f), -100.f);
        heldL = juce::jmax (l, heldL - 3.f);
        heldR = juce::jmax (r, heldR - 3.f);
        meter.setLevels (heldL, heldR);

        float sum = 0.f;
        int k = 1;
        for (auto* id : { "attack", "decay", "sustain", "release", "knee" })
            sum += proc.apvts.getRawParameterValue (id)->load() * (float) k++;
        if (std::abs (sum - lastParamSum) > 1.0e-6f) { lastParamSum = sum; graph.repaint(); }

        if (proc.isLoading() && ++blinkCount >= 8) { blinkCount = 0; blink = ! blink; repaint (20, 140, 30, 28); }
    }

    void refreshFromProcessor()
    {
        const auto& cat = proc.getCatalog();
        const int sel = proc.getSelectedPatch();
        lcd.setText (sel >= 0 && sel < (int) cat.size() ? cat[(size_t) sel].name : juce::String ("-- NO INSTRUMENT --"));
        status = proc.getStatus();

        const auto pn = proc.getPresetName();
        presetLcd.setText ("PRESET:  " + (pn.isEmpty() ? juce::String ("INIT") : pn));

        if (sel != lastInfoPatch)
        {
            lastInfoPatch = sel;
            juce::String text;
            if (sel >= 0 && sel < (int) cat.size())
            {
                const auto& var = cat[(size_t) sel].variation;
                if (var.pitched)
                {
                    text << "Sampled notes (" << (int) var.samples.size() << "):\n";
                    for (auto& s : var.samples)
                        text << s.label << (s.layer == 1 ? "(mf)  " : s.layer == 2 ? "(ff)  " : "  ");
                    text << "\n\nNotes between samples are tuned from the nearest one.";
                }
                else
                {
                    text << "One sound per key:\n\n";
                    for (auto& s : var.samples)
                        text << midiNoteName (s.key) << "  =  " << s.label << "\n";
                }
            }
            info.setText (text, false);
        }
        repaint();
    }

    // ---- instruments ----
    void step (int delta)
    {
        const int n = (int) proc.getCatalog().size();
        if (n == 0) return;
        const int sel = proc.getSelectedPatch();
        proc.selectPatch (sel < 0 ? 0 : (sel + delta + n) % n);
    }

    void showMenu()
    {
        const auto& cat = proc.getCatalog();
        if (cat.empty()) return;
        const int sel = proc.getSelectedPatch();

        juce::PopupMenu menu;
        for (auto& fam : familyNames())
        {
            juce::PopupMenu sub;
            bool any = false;
            for (int i = 0; i < (int) cat.size(); ++i)
                if (cat[(size_t) i].family == fam)
                {
                    sub.addItem (i + 1, cat[(size_t) i].name, true, i == sel);
                    any = true;
                }
            if (any) menu.addSubMenu (fam, sub);
        }

        juce::Component::SafePointer<MainPanel> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&lcd).withMinimumWidth (lcd.getWidth()),
                            [safe] (int result)
                            {
                                if (safe != nullptr && result > 0) safe->proc.selectPatch (result - 1);
                            });
    }

    // ---- presets ----
    juce::String defaultPresetName() const
    {
        const auto& cat = proc.getCatalog();
        const int sel = proc.getSelectedPatch();
        const juce::String base = (sel >= 0 && sel < (int) cat.size()) ? cat[(size_t) sel].name : juce::String ("Preset");
        for (int n = 1; n < 1000; ++n)
        {
            const auto name = base + " " + juce::String (n);
            if (! SamplePlayerProcessor::presetFileFor (name).existsAsFile()) return name;
        }
        return base;
    }

    void saveClicked()
    {
        if (editingPreset) { commitSave(); return; }
        editingPreset = true;
        saveButton.setButtonText ("OK");
        presetEdit.setText (proc.getPresetName().isEmpty() ? defaultPresetName() : proc.getPresetName(), false);
        presetEdit.setVisible (true);
        presetEdit.toFront (true);
        presetEdit.grabKeyboardFocus();
        presetEdit.selectAll();
    }

    void commitSave()
    {
        auto name = presetEdit.getText().trim();
        if (name.isEmpty()) name = defaultPresetName();
        proc.savePreset (name);
        endEditing();
    }

    void cancelSave() { endEditing(); }

    void endEditing()
    {
        editingPreset = false;
        presetEdit.setVisible (false);
        saveButton.setButtonText ("SAVE");
    }

    void stepPreset (int delta)
    {
        auto files = proc.listPresets();
        if (files.isEmpty()) return;
        int idx = -1;
        for (int i = 0; i < files.size(); ++i)
            if (files[i].getFileNameWithoutExtension() == proc.getPresetName()) { idx = i; break; }
        const int n = files.size();
        idx = idx < 0 ? (delta > 0 ? 0 : n - 1) : (idx + delta + n) % n;
        proc.loadPreset (files[idx]);
    }

    void showPresetMenu()
    {
        auto files = proc.listPresets();
        const auto current = proc.getPresetName();
        const auto currentFile = SamplePlayerProcessor::presetFileFor (current);

        juce::PopupMenu menu;
        menu.addItem (1, "Init (default settings)");
        menu.addSeparator();
        if (files.isEmpty()) menu.addItem (9999, "(no saved presets yet - press SAVE)", false);
        for (int i = 0; i < files.size(); ++i)
            menu.addItem (100 + i, files[i].getFileNameWithoutExtension(), true,
                          files[i].getFileNameWithoutExtension() == current);
        menu.addSeparator();
        menu.addItem (2, "Show presets folder");
        menu.addItem (3, "Delete current preset", current.isNotEmpty() && currentFile.existsAsFile());

        juce::Component::SafePointer<MainPanel> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetLcd).withMinimumWidth (presetLcd.getWidth()),
                            [safe, files, currentFile] (int result)
                            {
                                if (safe == nullptr || result <= 0) return;
                                if (result == 1) safe->proc.resetToDefaults();
                                else if (result == 2)
                                {
                                    auto folder = SamplePlayerProcessor::getPresetFolder();
                                    folder.createDirectory();
                                    folder.revealToUser();
                                }
                                else if (result == 3)
                                {
                                    currentFile.moveToTrash();
                                    safe->proc.clearPresetName();
                                }
                                else if (result >= 100 && result - 100 < files.size())
                                    safe->proc.loadPreset (files[result - 100]);
                            });
    }

    SamplePlayerProcessor& proc;

    LcdDisplay lcd, presetLcd;
    juce::ArrowButton prev { "prev", 0.5f, vin::ink }, next { "next", 0.0f, vin::ink };
    juce::ArrowButton presetPrev { "pprev", 0.5f, vin::ink }, presetNext { "pnext", 0.0f, vin::ink };
    juce::TextButton folder { "SAMPLES" }, saveButton { "SAVE" };
    juce::TextEditor presetEdit;
    EnvelopeGraph graph;
    LevelMeter meter;
    Knob attack, decay, sustain, release, knee, gain, xfade, velocity, natural;
    juce::Slider channel;
    juce::ToggleButton loop { "LOOP" }, smooth { "SMOOTH" };
    juce::TextEditor info;
    std::unique_ptr<juce::FileChooser> chooser;

    std::unique_ptr<SA> aAttack, aDecay, aSustain, aRelease, aKnee, aGain, aXfade, aVelocity, aNatural, aChannel;
    std::unique_ptr<BA> aLoop, aSmooth;

    juce::String status;
    int lastInfoPatch = -2;
    float heldL = -100.f, heldR = -100.f, lastParamSum = -1.f;
    bool blink = false, editingPreset = false;
    int blinkCount = 0;
};

// ============================================================================
SamplePlayerEditor::SamplePlayerEditor (SamplePlayerProcessor& p)
    : AudioProcessorEditor (&p)
{
    panel = std::make_unique<MainPanel> (p);
    panel->setLookAndFeel (&lnf);
    addAndMakeVisible (*panel);

    setResizable (true, true);
    setResizeLimits (588, 360, 1470, 900);
    getConstrainer()->setFixedAspectRatio ((double) kW / (double) kH);
    setSize (kW, kH);
}

SamplePlayerEditor::~SamplePlayerEditor()
{
    panel->setLookAndFeel (nullptr);
}

void SamplePlayerEditor::resized()
{
    if (panel == nullptr) return;
    panel->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) kW));
    panel->setBounds (0, 0, kW, kH);
}
