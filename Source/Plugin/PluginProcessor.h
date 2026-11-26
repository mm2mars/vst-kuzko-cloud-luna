#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include "DSP/DoublerEngine.h"

// Couche "wrapper VST3" : paramètres, état, communication avec la DAW.
// Tout le traitement audio est dans kuzko::DoublerEngine (Source/DSP).
class KuzkoPaneProcessor : public juce::AudioProcessor
{
public:
    KuzkoPaneProcessor();
    ~KuzkoPaneProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Kuzko Pane"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }   // les doubles s'éteignent après ~50 ms

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;

    // Lus par l'interface (affichage seulement)
    std::atomic<float> meterL { 0.f }, meterR { 0.f };
    static constexpr int kWavePoints = 120;
    float getWavePoint (int indexFromOldest) const;

private:
    kuzko::DoublerEngine engine;

    std::atomic<float>* pDelayL = nullptr;
    std::atomic<float>* pDelayR = nullptr;
    std::atomic<float>* pPitchL = nullptr;
    std::atomic<float>* pPitchR = nullptr;
    std::atomic<float>* pDry = nullptr;
    std::atomic<float>* pWet = nullptr;

    std::atomic<float> wave[kWavePoints];
    std::atomic<int> waveHead { 0 };
    int chunkLen = 960, chunkCount = 0;
    float chunkPeak = 0.f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KuzkoPaneProcessor)
};
