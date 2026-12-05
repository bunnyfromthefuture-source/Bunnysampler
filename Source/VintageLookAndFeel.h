#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

// Palette taken from a late-80s hardware panel: cream plastic, olive LCD,
// silver knobs, orange buttons and LEDs.
namespace vin
{
    inline const juce::Colour frame      { 0xffa29e94 };
    inline const juce::Colour panelTop   { 0xffe6e3dc };
    inline const juce::Colour panel      { 0xffd8d5cd };
    inline const juce::Colour panelEdge  { 0xff8c887e };
    inline const juce::Colour ink        { 0xff2a2926 };
    inline const juce::Colour inkSoft    { 0xff6e6b63 };
    inline const juce::Colour lcdFill    { 0xffb4b196 };
    inline const juce::Colour lcdText    { 0xff25241f };
    inline const juce::Colour bezel      { 0xff1b1a18 };
    inline const juce::Colour display    { 0xff141413 };
    inline const juce::Colour displayText{ 0xffeceae4 };
    inline const juce::Colour orange     { 0xfff0a23c };
    inline const juce::Colour orangeDark { 0xffb9701c };
    inline const juce::Colour ledOn      { 0xffee5a24 };
    inline const juce::Colour ledOff     { 0xff3b1d17 };

    inline juce::Font boldFont (float h) { return juce::Font (juce::FontOptions (h, juce::Font::bold)); }
    inline juce::Font plainFont (float h) { return juce::Font (juce::FontOptions (h)); }
}

class VintageLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VintageLookAndFeel()
    {
        using namespace juce;
        setColour (PopupMenu::backgroundColourId, vin::panel);
        setColour (PopupMenu::textColourId, vin::ink);
        setColour (PopupMenu::highlightedBackgroundColourId, vin::orange);
        setColour (PopupMenu::highlightedTextColourId, vin::ink);
        setColour (PopupMenu::headerTextColourId, vin::inkSoft);
        setColour (Slider::textBoxTextColourId, vin::lcdText);
        setColour (Slider::textBoxBackgroundColourId, vin::lcdFill);
        setColour (Slider::textBoxOutlineColourId, vin::bezel);
        setColour (Slider::textBoxHighlightColourId, vin::orange);
        setColour (Label::textColourId, vin::ink);
        setColour (TextEditor::backgroundColourId, vin::display);
        setColour (TextEditor::textColourId, vin::displayText);
        setColour (TextEditor::outlineColourId, vin::bezel);
        setColour (TextEditor::focusedOutlineColourId, vin::bezel);
        setColour (TextEditor::highlightColourId, vin::orangeDark);
        setColour (ScrollBar::thumbColourId, vin::inkSoft);
    }

    juce::Font getPopupMenuFont() override { return vin::boldFont (15.f); }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (vin::boldFont (12.f));
        l->setJustificationType (juce::Justification::centred);
        return l;
    }

    // ---- silver knob with a knurled edge that turns with the value ----
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startA, float endA, juce::Slider& s) override
    {
        using namespace juce;
        const auto area = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.f);
        const float dia = jmin (area.getWidth(), area.getHeight());
        const auto c = area.getCentre();
        const float R = dia * 0.5f;
        const float kr = R * 0.70f;
        const float angle = startA + pos * (endA - startA);
        const bool stepped = (bool) s.getProperties().getWithDefault ("stepped", false);
        const auto pt = [&] (float a, float r) { return Point<float> (c.x + r * std::sin (a), c.y - r * std::cos (a)); };

        // scale printed on the panel
        g.setColour (vin::ink);
        if (stepped)
        {
            const int n = (int) std::round ((s.getMaximum() - s.getMinimum()) / s.getInterval()) + 1;
            for (int i = 0; i < n; ++i)
            {
                const auto p = pt (startA + (endA - startA) * (float) i / (float) (n - 1), R * 0.88f);
                g.fillEllipse (p.x - 3.f, p.y - 3.f, 6.f, 6.f);
            }
        }
        else
        {
            for (int i = 0; i < 11; ++i)
            {
                const float a = startA + (endA - startA) * (float) i / 10.f;
                g.drawLine (Line<float> (pt (a, R * 0.80f), pt (a, R * 0.97f)), 1.6f);
            }
        }

        // soft drop shadow
        {
            const float sr = kr * 1.2f;
            ColourGradient sh (Colours::black.withAlpha (0.55f), c.x + 2.f, c.y + 4.f,
                               Colours::transparentBlack, c.x + 2.f, c.y + 4.f + sr, true);
            sh.addColour (0.78, Colours::black.withAlpha (0.50f));
            g.setGradientFill (sh);
            g.fillEllipse (c.x + 2.f - sr, c.y + 4.f - sr, sr * 2.f, sr * 2.f);
        }

        // body (light comes from the top-left and stays put while the knob turns)
        const Rectangle<float> kb (c.x - kr, c.y - kr, kr * 2.f, kr * 2.f);
        g.setGradientFill (ColourGradient (Colour (0xfff4f4f1), kb.getX() + kr * 0.3f, kb.getY() + kr * 0.2f,
                                           Colour (0xff74746f), kb.getRight(), kb.getBottom(), false));
        g.fillEllipse (kb);

        // knurled ridges - these rotate with the knob
        const int N = 28;
        for (int i = 0; i < N; ++i)
        {
            const float a = angle + (float) i * MathConstants<float>::twoPi / (float) N;
            g.setColour (Colour (0xff2b2b29).withAlpha (0.50f));
            g.drawLine (Line<float> (pt (a, kr * 0.84f), pt (a, kr * 0.985f)), 1.5f);
            const float a2 = a + MathConstants<float>::pi / (float) N;
            g.setColour (Colours::white.withAlpha (0.35f));
            g.drawLine (Line<float> (pt (a2, kr * 0.84f), pt (a2, kr * 0.985f)), 1.0f);
        }
        g.setColour (Colour (0xff343432));
        g.drawEllipse (kb, 1.3f);

        // top cap
        const float cr = kr * 0.80f;
        const Rectangle<float> cap (c.x - cr, c.y - cr, cr * 2.f, cr * 2.f);
        g.setGradientFill (ColourGradient (Colour (0xfffbfbf9), cap.getX() + cr * 0.4f, cap.getY() + cr * 0.3f,
                                           Colour (0xffa4a4a0), cap.getRight(), cap.getBottom(), false));
        g.fillEllipse (cap);
        g.setColour (Colour (0xff4a4a47).withAlpha (0.75f));
        g.drawEllipse (cap, 1.0f);

        // dished centre
        const float dr = cr * 0.55f;
        g.setGradientFill (ColourGradient (Colour (0x30000000), c.x - dr * 0.5f, c.y - dr * 0.5f,
                                           Colour (0x30ffffff), c.x + dr, c.y + dr, false));
        g.fillEllipse (c.x - dr, c.y - dr, dr * 2.f, dr * 2.f);

        // pointer
        Path ptr;
        ptr.startNewSubPath (pt (angle, cr * 0.22f));
        ptr.lineTo (pt (angle, cr * 0.92f));
        g.setColour (Colour (0xff2e2d2a));
        g.strokePath (ptr, PathStrokeType (jmax (2.4f, kr * 0.10f), PathStrokeType::curved, PathStrokeType::rounded));

        // fixed specular highlight
        g.setColour (Colours::white.withAlpha (0.22f));
        g.fillEllipse (c.x - cr * 0.62f, c.y - cr * 0.78f, cr * 0.7f, cr * 0.38f);
    }

    // ---- LED switch ----
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool down) override
    {
        using namespace juce;
        const auto r = b.getLocalBounds().toFloat();
        const float d = 14.f;
        const Rectangle<float> led (r.getX() + 4.f, r.getCentreY() - d * 0.5f, d, d);
        const bool on = b.getToggleState();

        if (on)
        {
            g.setColour (vin::ledOn.withAlpha (0.28f));
            g.fillEllipse (led.expanded (6.f));
        }
        g.setColour (vin::bezel);
        g.fillEllipse (led.expanded (2.5f));
        if (on)
            g.setGradientFill (ColourGradient (Colour (0xffffc4a0), led.getCentreX() - 2.f, led.getCentreY() - 2.f,
                                               vin::ledOn, led.getRight(), led.getBottom(), true));
        else
            g.setColour (vin::ledOff);
        g.fillEllipse (led);

        g.setColour (vin::ink);
        g.setFont (vin::boldFont (13.f));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (led.getRight() + 10.f - r.getX()).toNearestInt(),
                    Justification::centredLeft);
        if (down) { g.setColour (Colours::black.withAlpha (0.08f)); g.fillRoundedRectangle (r, 4.f); }
    }

    // ---- orange push-button ----
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                               bool highlighted, bool down) override
    {
        using namespace juce;
        auto r = b.getLocalBounds().toFloat().reduced (1.f);
        g.setColour (vin::bezel);
        g.fillRoundedRectangle (r, 5.f);
        auto in = r.reduced (2.5f);
        auto top = vin::orange.brighter (highlighted ? 0.25f : 0.12f);
        auto bot = vin::orange.darker (down ? 0.35f : 0.12f);
        g.setGradientFill (ColourGradient::vertical (down ? bot : top, in.getY(), down ? top : bot, in.getBottom()));
        g.fillRoundedRectangle (in, 3.5f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down) override
    {
        g.setColour (vin::ink);
        g.setFont (vin::boldFont (13.f));
        g.drawText (b.getButtonText(), b.getLocalBounds().translated (0, down ? 1 : 0), juce::Justification::centred);
    }
};
