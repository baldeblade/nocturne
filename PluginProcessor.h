#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "Dsp.h"

class NocturneAudioProcessor : public juce::AudioProcessor
{
public:
    NocturneAudioProcessor();
    ~NocturneAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Nocturne"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    void applyPreset (int index);

    juce::AudioProcessorValueTreeState apvts;

    // meters for the 3D scene (written on the audio thread, read by the GL thread)
    std::atomic<float> meterLevel { 0.0f }, meterBass { 0.0f }, meterHigh { 0.0f }, meterGate { 0.0f };
    std::atomic<int>   crackCounter { 0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    struct Targets
    {
        bool fogOn, iceOn, gateOn, link;
        float mix, outGain, width, fogD, sun, still, thick, moon, crack, gateAmt, choir, asc;
    };
    Targets readTargets() const;
    void applyTargets (const Targets&, bool snap);

    struct Raw
    {
        std::atomic<float> *mix, *outDb, *width, *link,
                           *fogOn, *fogD, *sun, *still,
                           *iceOn, *thick, *moon, *crack,
                           *gateOn, *gateAmt, *choir, *asc;
    } raw {};

    double sr = 44100.0;
    float formantPhase = 0.0f;

    nct::IceModule  ice;
    nct::FogModule  fog;
    nct::GateModule gate;

    juce::SmoothedValue<float> smMix, smOut, smWidth, smFogEn, smFogD, smSun, smStill,
                               smIceEn, smThick, smMoon, smCrack, smGateEn, smGateAmt, smChoir, smAsc;

    nct::EnvFollower levelEnv, bassEnv, highEnv;
    nct::OnePole bassLp, highHp;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NocturneAudioProcessor)
};
