#include "PluginEditor.h"
#include <cmath>

using namespace juce;

namespace
{
    // Espace de dessin : 1888 x 1088 (tout est mis à l'échelle à partir de là)
    constexpr float kW = 1888.f, kH = 1088.f;
    constexpr float kMidX = kW * 0.5f, kWaveY = 497.f;

    const Colour kCyan   (0xff3fd8ff);
    const Colour kBlue   (0xff2a8cff);
    const Colour kViolet (0xffa56bff);
    const Colour kText   (0xffd9e6f5);
    const Colour kMuted  (0xff8aa4c4);
}

// ---------------------------------------------------------------------------
KuzkoPaneLnF::KuzkoPaneLnF()
{
    setColour (TooltipWindow::backgroundColourId, Colour (0xff0e1626));
    setColour (TooltipWindow::textColourId, kText);
    setColour (TooltipWindow::outlineColourId, kCyan);
}

void KuzkoPaneLnF::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                     float startAngle, float endAngle, Slider&)
{
    const auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.f);
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float arcR = r - 5.f;

    Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.f, startAngle, endAngle, true);
    g.setColour (Colour (0xff1a2740));
    g.strokePath (track, PathStrokeType (7.f, PathStrokeType::curved, PathStrokeType::rounded));

    const float angle = startAngle + pos * (endAngle - startAngle);
    if (pos > 0.002f)
    {
        Path val;
        val.addCentredArc (c.x, c.y, arcR, arcR, 0.f, startAngle, angle, true);
        g.setColour (kCyan.withAlpha (0.28f));
        g.strokePath (val, PathStrokeType (14.f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (kCyan);
        g.strokePath (val, PathStrokeType (7.f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // bouton métallique
    const float kr = r * 0.66f;
    g.setGradientFill (ColourGradient (Colour (0xfff2f6fb), c.x - kr * 0.4f, c.y - kr * 0.6f,
                                       Colour (0xff4d5868), c.x + kr * 0.5f, c.y + kr * 0.8f, true));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.f, kr * 2.f);
    g.setColour (Colour (0xff10151f));
    g.drawEllipse (c.x - kr, c.y - kr, kr * 2.f, kr * 2.f, 2.f);

    const float s = std::sin (angle), co = -std::cos (angle);
    g.setColour (Colour (0xff10151f));
    g.drawLine (c.x + s * kr * 0.25f, c.y + co * kr * 0.25f, c.x + s * kr * 0.9f, c.y + co * kr * 0.9f, 4.f);
}

// ---------------------------------------------------------------------------
Font KuzkoPaneEditor::F (float size, bool bold)
{
    return Font (FontOptions (size).withStyle (bold ? "Bold" : "Regular"));
}

void KuzkoPaneEditor::setupKnob (int i, const char* id, const String& label, Point<float> centre,
                                 float labelY, float valueY, const String& tip,
                                 std::function<String (double)> fmt)
{
    auto& k = knobs[i];
    k.label = label;
    k.centre = centre;
    k.labelY = labelY;
    k.valueY = valueY;
    k.fmt = std::move (fmt);

    k.slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    k.slider.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
    k.slider.setTooltip (tip);
    k.slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (k.slider);
    k.att = std::make_unique<SliderAtt> (proc.apvts, id, k.slider);
}

KuzkoPaneEditor::KuzkoPaneEditor (KuzkoPaneProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    auto ms = [] (double v) { return String (roundToInt (v)) + "ms"; };
    auto ct = [] (double v) { return String::fromUTF8 ("\xc2\xb1") + String (roundToInt (v)) + "ct"; };
    auto db = [] (double v) { return v <= -59.9 ? String ("-inf dB") : String (v, 1) + " dB"; };

    setupKnob (0, "delayL", "DELAY L", { 404.f, 900.f }, 815.f, 978.f,
               "Delay L : retard de la double gauche (10 à 25 ms). Plus c'est long, plus la double est large.", ms);
    setupKnob (1, "pitchL", "PITCH L", { 578.f, 900.f }, 815.f, 978.f,
               "Pitch L : amplitude de la dérive de hauteur de la double gauche (jusqu'à ±10 cents). Donne l'effet de deux prises distinctes.", ct);
    setupKnob (2, "dry", "DRY", { 851.f, 928.f }, 848.f, 1004.f,
               "Dry : niveau de la voix d'origine au centre (Center / Dry Gain).", db);
    setupKnob (3, "wet", "WET", { 1036.f, 928.f }, 848.f, 1004.f,
               "Wet : niveau des doubles à 100 % gauche et 100 % droite (Side / Width Gain).", db);
    setupKnob (4, "delayR", "DELAY R", { 1311.f, 900.f }, 815.f, 978.f,
               "Delay R : retard de la double droite (20 à 40 ms). Volontairement différent de la gauche pour éviter le filtre en peigne.", ms);
    setupKnob (5, "pitchR", "PITCH R", { 1480.f, 900.f }, 815.f, 978.f,
               "Pitch R : amplitude de la dérive de hauteur de la double droite (jusqu'à ±10 cents).", ct);

    // étoiles (positions fixes, calculées une seule fois)
    Random rnd (20261126);
    for (int i = 0; i < 170; ++i)
        stars.push_back ({ rnd.nextFloat() * kW, rnd.nextFloat() * kH * 0.9f,
                           0.6f + rnd.nextFloat() * 1.6f, 0.25f + rnd.nextFloat() * 0.65f });

    setSize (944, 544);
    setResizable (true, true);
    setResizeLimits (708, 408, 1888, 1088);
    getConstrainer()->setFixedAspectRatio ((double) kW / (double) kH);

    startTimerHz (30);
}

KuzkoPaneEditor::~KuzkoPaneEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void KuzkoPaneEditor::resized()
{
    const float sc = (float) getWidth() / kW;
    for (auto& k : knobs)
    {
        const float r = 66.f;
        k.slider.setBounds (Rectangle<int> (roundToInt ((k.centre.x - r) * sc), roundToInt ((k.centre.y - r) * sc),
                                            roundToInt (2.f * r * sc), roundToInt (2.f * r * sc)));
    }
}

void KuzkoPaneEditor::timerCallback()
{
    // vumètres : la crête monte vite et retombe doucement
    const float l = proc.meterL.load(), r = proc.meterR.load();
    vuL = jmax (l, vuL * 0.8f);
    vuR = jmax (r, vuR * 0.8f);

    const float sc = (float) getWidth() / kW;
    repaint (Rectangle<float> (260.f * sc, 150.f * sc, 1370.f * sc, 700.f * sc).toNearestInt());
}

// ---------------------------------------------------------------------------
void KuzkoPaneEditor::drawBackground (Graphics& g)
{
    g.setGradientFill (ColourGradient (Colour (0xff0b1226), 0.f, 0.f, Colour (0xff03060d), 0.f, kH, false));
    g.fillRect (0.f, 0.f, kW, kH);

    // nébuleuses
    g.setGradientFill (ColourGradient (Colour (0x44a56bff), 1450.f, 330.f, Colour (0x00a56bff), 1450.f, 760.f, true));
    g.fillEllipse (1000.f, 60.f, 900.f, 700.f);
    g.setGradientFill (ColourGradient (Colour (0x332a8cff), 500.f, 620.f, Colour (0x002a8cff), 500.f, 950.f, true));
    g.fillEllipse (150.f, 300.f, 800.f, 700.f);

    for (const auto& s : stars)
    {
        g.setColour (Colours::white.withAlpha (s.a));
        g.fillEllipse (s.x - s.r, s.y - s.r, s.r * 2.f, s.r * 2.f);
    }
}

void KuzkoPaneEditor::drawPlanets (Graphics& g)
{
    auto planet = [&] (float cx, float cy, float r, Colour light, Colour dark, Colour glow, float lightX)
    {
        g.setGradientFill (ColourGradient (glow.withAlpha (0.5f), cx, cy, glow.withAlpha (0.f), cx, cy, true));
        g.fillEllipse (cx - r * 1.45f, cy - r * 1.45f, r * 2.9f, r * 2.9f);

        g.setGradientFill (ColourGradient (light, cx + lightX, cy - r * 0.2f, dark, cx - lightX * 0.7f, cy + r * 0.9f, true));
        g.fillEllipse (cx - r, cy - r, r * 2.f, r * 2.f);

        g.setColour (glow.withAlpha (0.55f));
        g.drawEllipse (cx - r, cy - r, r * 2.f, r * 2.f, 3.f);
    };

    planet (10.f, 500.f, 290.f, Colour (0xff7fdcff), Colour (0xff0a1f46), kCyan, 110.f);
    planet (kW - 10.f, 500.f, 290.f, Colour (0xffe9a070), Colour (0xff2c1410), Colour (0xffff7ac8), -110.f);

    g.setColour (kText);
    g.setFont (F (28.f));
    g.drawText ("PLANET L", Rectangle<float> (46.f, 760.f, 220.f, 36.f), Justification::centredLeft, false);
    g.drawText ("PLANET R", Rectangle<float> (kW - 266.f, 760.f, 220.f, 36.f), Justification::centredRight, false);
}

void KuzkoPaneEditor::drawWaveform (Graphics& g)
{
    // Niveau d'entrée récent : la plus récente au centre (près du micro), les plus anciennes vers les planètes
    const int N = KuzkoPaneProcessor::kWavePoints;
    const float reach = 640.f, maxH = 250.f;

    g.setColour (kCyan.withAlpha (0.85f));
    g.fillRect (kMidX - reach - 40.f, kWaveY - 1.5f, (reach + 40.f) * 2.f, 3.f);

    for (int i = 0; i < N; ++i)
    {
        const float age = (float) (N - 1 - i) / (float) (N - 1);          // 0 = récent, 1 = ancien
        const float v = std::sqrt (jlimit (0.f, 1.f, proc.getWavePoint (i) * 1.8f));
        const float hgt = 3.f + v * maxH * (1.f - 0.45f * age);
        const float dx = 90.f + age * reach;
        const Colour c = kCyan.interpolatedWith (kViolet, age).withAlpha (0.9f - 0.35f * age);

        for (int side = -1; side <= 1; side += 2)
        {
            const float x = kMidX + (float) side * dx;
            g.setColour (c.withAlpha (0.18f));
            g.fillRoundedRectangle (x - 4.f, kWaveY - hgt, 8.f, hgt * 2.f, 4.f);
            g.setColour (c);
            g.fillRoundedRectangle (x - 1.5f, kWaveY - hgt, 3.f, hgt * 2.f, 1.5f);
        }
    }
}

void KuzkoPaneEditor::drawMicrophone (Graphics& g)
{
    // Micro stylisé (dessin générique)
    const float cx = kMidX;

    // lueur
    g.setGradientFill (ColourGradient (kViolet.withAlpha (0.35f), cx, 520.f, kViolet.withAlpha (0.f), cx, 520.f, true));
    g.fillEllipse (cx - 230.f, 300.f, 460.f, 460.f);

    // pied
    g.setGradientFill (ColourGradient (Colour (0xffe9eef6), cx - 110.f, 790.f, Colour (0xff4a5468), cx + 110.f, 840.f, false));
    g.fillEllipse (cx - 120.f, 790.f, 240.f, 60.f);
    g.setColour (Colour (0xffbfc8d6));
    g.fillRoundedRectangle (cx - 14.f, 700.f, 28.f, 110.f, 8.f);

    // étrier en U
    Path u;
    u.addCentredArc (cx, 560.f, 112.f, 130.f, 0.f, MathConstants<float>::pi * 0.5f, MathConstants<float>::pi * 1.5f, true);
    u.applyTransform (AffineTransform::rotation (MathConstants<float>::pi, cx, 560.f));
    g.setColour (Colour (0xffaab4c4));
    g.strokePath (u, PathStrokeType (12.f, PathStrokeType::curved, PathStrokeType::rounded));

    // capsule
    const Rectangle<float> cap (cx - 78.f, 320.f, 156.f, 270.f);
    g.setGradientFill (ColourGradient (Colour (0xfff4f8ff), cap.getX(), cap.getY(), Colour (0xff6a7690), cap.getRight(), cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 78.f);
    g.setColour (Colour (0xff8794ad));
    g.drawRoundedRectangle (cap, 78.f, 3.f);

    // grille de petits points
    g.setColour (Colour (0x66ffffff));
    for (float yy = cap.getY() + 40.f; yy < cap.getBottom() - 30.f; yy += 22.f)
        for (float xx = cap.getX() + 30.f; xx < cap.getRight() - 20.f; xx += 24.f)
            g.fillEllipse (xx, yy, 7.f, 7.f);

    // petit diamant
    Path d;
    d.startNewSubPath (cx, 392.f);
    d.lineTo (cx + 46.f, 436.f);
    d.lineTo (cx, 500.f);
    d.lineTo (cx - 46.f, 436.f);
    d.closeSubPath();
    g.setGradientFill (ColourGradient (Colour (0xffeaffff), cx - 40.f, 400.f, Colour (0xff6fb6ff), cx + 40.f, 500.f, false));
    g.fillPath (d);
    g.setColour (Colours::white.withAlpha (0.9f));
    g.strokePath (d, PathStrokeType (2.f));
}

void KuzkoPaneEditor::drawMeter (Graphics& g)
{
    const float x0 = 790.f, w = 308.f;
    g.setColour (Colour (0xff0b1424));
    g.fillRoundedRectangle (x0 - 70.f, 168.f, w + 140.f, 78.f, 18.f);
    g.setColour (Colour (0xff22314a));
    g.drawRoundedRectangle (x0 - 70.f, 168.f, w + 140.f, 78.f, 18.f, 2.f);

    auto bar = [&] (float y, float level, const String& name)
    {
        g.setColour (Colour (0xff17233a));
        g.fillRoundedRectangle (x0, y, w, 12.f, 5.f);
        const float dB = Decibels::gainToDecibels (level, -60.f);
        const float f = jlimit (0.f, 1.f, (dB + 48.f) / 48.f);
        if (f > 0.f)
        {
            g.setGradientFill (ColourGradient (kBlue, x0, y, dB > -6.f ? Colour (0xffff5a5a) : kCyan, x0 + w, y, false));
            g.fillRoundedRectangle (x0, y, w * f, 12.f, 5.f);
        }
        g.setColour (kMuted);
        g.setFont (F (22.f));
        g.drawText (name, Rectangle<float> (x0 - 56.f, y - 8.f, 44.f, 28.f), Justification::centredRight, false);
    };

    bar (184.f, vuL, "L");
    bar (214.f, vuR, "R");
}

void KuzkoPaneEditor::drawControls (Graphics& g)
{
    // panneau de commandes
    Path panel;
    panel.addRoundedRectangle (300.f, 770.f, 1288.f, 290.f, 70.f);
    g.setGradientFill (ColourGradient (Colour (0xf0141f35), 0.f, 770.f, Colour (0xf00a111f), 0.f, 1060.f, false));
    g.fillPath (panel);
    g.setColour (kCyan.withAlpha (0.5f));
    g.strokePath (panel, PathStrokeType (2.5f));

    for (const auto& k : knobs)
    {
        g.setColour (kText);
        g.setFont (F (30.f));
        g.drawText (k.label, Rectangle<float> (k.centre.x - 90.f, k.labelY - 20.f, 180.f, 40.f), Justification::centred, false);

        g.setColour (kText);
        g.setFont (F (32.f));
        g.drawText (k.fmt ((double) k.slider.getValue()),
                    Rectangle<float> (k.centre.x - 90.f, k.valueY - 20.f, 180.f, 40.f), Justification::centred, false);
    }
}

void KuzkoPaneEditor::paint (Graphics& g)
{
    const float sc = (float) getWidth() / kW;
    g.addTransform (AffineTransform::scale (sc));
    g.reduceClipRegion (Rectangle<int> (0, 0, (int) kW, (int) kH));

    drawBackground (g);
    drawPlanets (g);
    drawWaveform (g);
    drawMicrophone (g);

    // titre
    const Rectangle<float> titleBox (kMidX - 360.f, 40.f, 720.f, 110.f);
    g.setColour (kBlue.withAlpha (0.12f));
    for (int i = 4; i >= 1; --i)
    {
        g.setFont (F (92.f, true));
        g.drawText ("KUZKO PANE", titleBox.expanded ((float) i * 2.f, 0.f), Justification::centred, false);
    }
    g.setColour (Colours::white);
    g.setFont (F (92.f, true));
    g.drawText ("KUZKO PANE", titleBox, Justification::centred, false);

    drawMeter (g);
    drawControls (g);
}
