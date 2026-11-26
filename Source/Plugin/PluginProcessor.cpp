#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
    // Curseur en dB -> gain linéaire (le minimum du potard coupe complètement le signal)
    inline float dbToGain (float db) { return db <= -59.9f ? 0.f : Decibels::decibelsToGain (db); }
}

AudioProcessorValueTreeState::ParameterLayout KuzkoPaneProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto fl = [] (const char* id, const char* name, float lo, float hi, float step, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                                                      NormalisableRange<float> (lo, hi, step), def);
    };

    // Spread / Delay Time : retards asymétriques gauche (10-25 ms) et droite (20-40 ms)
    p.push_back (fl ("delayL", "Delay L (ms)", 10.f, 25.f, 0.1f, 17.f));
    p.push_back (fl ("delayR", "Delay R (ms)", 20.f, 40.f, 0.1f, 29.f));
    // Detune / Modulation amount : amplitude de la dérive de hauteur (± cents)
    p.push_back (fl ("pitchL", "Pitch L (+/- cents)", 0.f, 10.f, 0.1f, 6.f));
    p.push_back (fl ("pitchR", "Pitch R (+/- cents)", 0.f, 10.f, 0.1f, 7.f));
    // Center / Dry Gain et Side / Width Gain
    p.push_back (fl ("dry", "Dry (dB)", -60.f, 6.f, 0.1f, 0.f));
    p.push_back (fl ("wet", "Wet (dB)", -60.f, 6.f, 0.1f, -3.5f));

    return { p.begin(), p.end() };
}

KuzkoPaneProcessor::KuzkoPaneProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pDelayL = apvts.getRawParameterValue ("delayL");
    pDelayR = apvts.getRawParameterValue ("delayR");
    pPitchL = apvts.getRawParameterValue ("pitchL");
    pPitchR = apvts.getRawParameterValue ("pitchR");
    pDry    = apvts.getRawParameterValue ("dry");
    pWet    = apvts.getRawParameterValue ("wet");

    for (auto& w : wave) w.store (0.f);
}

bool KuzkoPaneProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // piste stéréo uniquement
    return layouts.getMainInputChannelSet() == AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == AudioChannelSet::stereo();
}

// Appelé par la DAW au chargement et à chaque changement de fréquence d'échantillonnage :
// c'est le seul endroit où le moteur alloue de la mémoire.
void KuzkoPaneProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    chunkLen = jmax (1, roundToInt (sampleRate * 0.020));
    chunkCount = 0;
    chunkPeak = 0.f;
    meterL.store (0.f);
    meterR.store (0.f);
}

void KuzkoPaneProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;

    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n < 1) return;

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (1);

    // Historique d'entrée pour l'affichage (avant traitement)
    for (int i = 0; i < n; ++i)
    {
        chunkPeak = jmax (chunkPeak, jmax (std::abs (left[i]), std::abs (right[i])));
        if (++chunkCount >= chunkLen)
        {
            const int h = waveHead.load();
            wave[h].store (chunkPeak);
            waveHead.store ((h + 1) % kWavePoints);
            chunkCount = 0;
            chunkPeak = 0.f;
        }
    }

    kuzko::DoublerEngine::Params p;
    p.delayMsL    = pDelayL->load();
    p.delayMsR    = pDelayR->load();
    p.driftCentsL = pPitchL->load();
    p.driftCentsR = pPitchR->load();
    p.dryGain     = dbToGain (pDry->load());
    p.wetGain     = dbToGain (pWet->load());

    engine.process (left, right, n, p);

    // Vumètres de sortie : crête avec retombée progressive
    const auto magL = buffer.getMagnitude (0, 0, n);
    const auto magR = buffer.getMagnitude (1, 0, n);
    const float decay = 0.85f;
    meterL.store (jmax (magL, meterL.load() * decay));
    meterR.store (jmax (magR, meterR.load() * decay));
}

float KuzkoPaneProcessor::getWavePoint (int indexFromOldest) const
{
    return wave[(waveHead.load() + indexFromOldest) % kWavePoints].load();
}

AudioProcessorEditor* KuzkoPaneProcessor::createEditor()
{
    return new KuzkoPaneEditor (*this);
}

void KuzkoPaneProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void KuzkoPaneProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KuzkoPaneProcessor();
}
