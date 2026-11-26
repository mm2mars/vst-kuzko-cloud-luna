#pragma once

#include "PluginProcessor.h"
#include <functional>
#include <memory>

class KuzkoPaneLnF : public juce::LookAndFeel_V4
{
public:
    KuzkoPaneLnF();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPosProportional,
                           float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;
};

// Interface dessinée entièrement en code (pas d'image externe) d'après la maquette :
// espace étoilé, planètes gauche / droite, forme d'onde, micro, six potards et vumètre L/R.
class KuzkoPaneEditor : public juce::AudioProcessorEditor,
                        private juce::Timer
{
public:
    explicit KuzkoPaneEditor (KuzkoPaneProcessor&);
    ~KuzkoPaneEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;

    struct Knob
    {
        juce::Slider slider;
        std::unique_ptr<SliderAtt> att;
        juce::String label;
        juce::Point<float> centre;
        float labelY = 0.f, valueY = 0.f;
        std::function<juce::String (double)> fmt;
    };

    void timerCallback() override;
    void setupKnob (int i, const char* id, const juce::String& label, juce::Point<float> centre,
                    float labelY, float valueY, const juce::String& tip,
                    std::function<juce::String (double)> fmt);

    void drawBackground (juce::Graphics&);
    void drawPlanets (juce::Graphics&);
    void drawWaveform (juce::Graphics&);
    void drawMicrophone (juce::Graphics&);
    void drawMeter (juce::Graphics&);
    void drawControls (juce::Graphics&);
    static juce::Font F (float size, bool bold = false);

    KuzkoPaneProcessor& proc;
    KuzkoPaneLnF lnf;
    Knob knobs[6];
    juce::TooltipWindow tooltipWindow { this, 600 };

    struct Star { float x, y, r, a; };
    std::vector<Star> stars;
    float vuL = 0.f, vuR = 0.f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KuzkoPaneEditor)
};
