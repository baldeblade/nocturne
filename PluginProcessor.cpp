#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout NocturneAudioProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; };

    auto addF = [&] (const char* id, const char* name, float lo, float hi, float def, bool percent)
    {
        auto attrs = AudioParameterFloatAttributes();
        if (percent) attrs = attrs.withStringFromValueFunction (pct);
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                                                            NormalisableRange<float> (lo, hi), def, attrs));
    };
    auto addB = [&] (const char* id, const char* name, bool def)
    {
        p.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
    };

    // master
    addF ("mix",   "Mix",         0.0f,   1.0f, 0.5f, true);
    addF ("out",   "Output (dB)", -24.0f, 12.0f, 0.0f, false);
    addF ("width", "Width",       0.0f,   2.0f, 1.0f, true);
    addB ("link",  "Link", true);

    // fog
    addB ("fog_on",        "Fog On", true);
    addF ("fog_density",   "Fog",       0.0f, 1.0f, 0.5f, true);
    addF ("fog_sunrays",   "Sunrays",   0.0f, 1.0f, 0.4f, true);
    addF ("fog_stillness", "Stillness", 0.0f, 1.0f, 0.5f, true);

    // moon ice
    addB ("ice_on",        "Ice On", true);
    addF ("ice_thickness", "Thickness", 0.0f, 1.0f, 0.5f, true);
    addF ("ice_moon",      "Moon",      0.0f, 1.0f, 0.5f, true);
    addF ("ice_crack",     "Crack",     0.0f, 1.0f, 0.5f, true);

    // heavenly gate
    addB ("gate_on",     "Gate On", true);
    addF ("gate_open",   "Gate",   0.0f, 1.0f, 0.6f, true);
    addF ("gate_choir",  "Choir",  0.0f, 1.0f, 0.5f, true);
    addF ("gate_ascend", "Ascend", 0.0f, 1.0f, 0.5f, true);

    return { p.begin(), p.end() };
}

NocturneAudioProcessor::NocturneAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    raw.mix     = apvts.getRawParameterValue ("mix");
    raw.outDb   = apvts.getRawParameterValue ("out");
    raw.width   = apvts.getRawParameterValue ("width");
    raw.link    = apvts.getRawParameterValue ("link");
    raw.fogOn   = apvts.getRawParameterValue ("fog_on");
    raw.fogD    = apvts.getRawParameterValue ("fog_density");
    raw.sun     = apvts.getRawParameterValue ("fog_sunrays");
    raw.still   = apvts.getRawParameterValue ("fog_stillness");
    raw.iceOn   = apvts.getRawParameterValue ("ice_on");
    raw.thick   = apvts.getRawParameterValue ("ice_thickness");
    raw.moon    = apvts.getRawParameterValue ("ice_moon");
    raw.crack   = apvts.getRawParameterValue ("ice_crack");
    raw.gateOn  = apvts.getRawParameterValue ("gate_on");
    raw.gateAmt = apvts.getRawParameterValue ("gate_open");
    raw.choir   = apvts.getRawParameterValue ("gate_choir");
    raw.asc     = apvts.getRawParameterValue ("gate_ascend");
}

bool NocturneAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainInputChannelSet()  == juce::AudioChannelSet::stereo()
        && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

//==============================================================================
NocturneAudioProcessor::Targets NocturneAudioProcessor::readTargets() const
{
    Targets t;
    t.fogOn   = raw.fogOn->load()  > 0.5f;
    t.iceOn   = raw.iceOn->load()  > 0.5f;
    t.gateOn  = raw.gateOn->load() > 0.5f;
    t.link    = raw.link->load()   > 0.5f;
    t.mix     = raw.mix->load();
    t.outGain = juce::Decibels::decibelsToGain (raw.outDb->load());
    t.width   = raw.width->load();
    t.fogD    = raw.fogD->load();
    t.sun     = raw.sun->load();
    t.still   = raw.still->load();
    t.thick   = raw.thick->load();
    t.moon    = raw.moon->load();
    t.crack   = raw.crack->load();
    t.gateAmt = raw.gateAmt->load();
    t.choir   = raw.choir->load();
    t.asc     = raw.asc->load();
    return t;
}

void NocturneAudioProcessor::applyTargets (const Targets& t, bool snap)
{
    auto set = [snap] (juce::SmoothedValue<float>& s, float v)
    {
        if (snap) s.setCurrentAndTargetValue (v); else s.setTargetValue (v);
    };
    set (smMix, t.mix);       set (smOut, t.outGain);   set (smWidth, t.width);
    set (smFogEn, t.fogOn ? 1.0f : 0.0f);
    set (smIceEn, t.iceOn ? 1.0f : 0.0f);
    set (smGateEn, t.gateOn ? 1.0f : 0.0f);
    set (smFogD, t.fogD);     set (smSun, t.sun);       set (smStill, t.still);
    set (smThick, t.thick);   set (smMoon, t.moon);     set (smCrack, t.crack);
    set (smGateAmt, t.gateAmt); set (smChoir, t.choir); set (smAsc, t.asc);
}

void NocturneAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    const float fs = (float) sampleRate;

    ice.prepare (sampleRate);
    fog.prepare (sampleRate);
    gate.prepare (sampleRate);

    levelEnv.set (0.005f, 0.15f, fs);
    bassEnv.set  (0.005f, 0.15f, fs);
    highEnv.set  (0.002f, 0.08f, fs);
    levelEnv.v = bassEnv.v = highEnv.v = 0.0f;
    bassLp.setCutoff (160.0f, fs);  bassLp.reset();
    highHp.setCutoff (5000.0f, fs); highHp.reset();

    for (auto* s : { &smMix, &smOut, &smWidth, &smFogEn, &smFogD, &smSun, &smStill, &smIceEn, &smThick,
                     &smMoon, &smCrack, &smGateEn, &smGateAmt, &smChoir, &smAsc })
        s->reset (sampleRate, 0.03);

    applyTargets (readTargets(), true);
}

//==============================================================================
void NocturneAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || numSamples == 0)
        return;

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    const Targets t = readTargets();
    applyTargets (t, false);
    fog.setParams (t.fogD);

    formantPhase += (float) numSamples / (float) sr * 0.07f;
    if (formantPhase >= 1.0f) formantPhase -= 1.0f;
    gate.updateFormants (0.5f + 0.5f * std::sin (nct::kTwoPi * formantPhase));

    float levelV = 0.0f, bassV = 0.0f, highV = 0.0f;

    for (int n = 0; n < numSamples; ++n)
    {
        const float inL = L[n], inR = R[n];

        const float mix    = smMix.getNextValue();
        const float outG   = smOut.getNextValue();
        const float width  = smWidth.getNextValue();
        const float fogEn  = smFogEn.getNextValue();
        const float fogD   = smFogD.getNextValue();
        const float sun    = smSun.getNextValue();
        const float still  = smStill.getNextValue();
        const float iceEn  = smIceEn.getNextValue();
        const float thick  = smThick.getNextValue();
        const float moon   = smMoon.getNextValue();
        const float crack  = smCrack.getNextValue();
        const float gateEn = smGateEn.getNextValue();
        const float gateA  = smGateAmt.getNextValue();
        const float choir  = smChoir.getNextValue();
        const float asc    = smAsc.getNextValue();

        // analysis for the 3D scene and for module links
        const float mono = 0.5f * (inL + inR);
        levelV = levelEnv.process (juce::jmax (std::abs (inL), std::abs (inR)));
        bassV  = bassEnv.process (bassLp.lp (mono));
        highV  = highEnv.process (highHp.hp (mono));
        const float hiN = juce::jlimit (0.0f, 1.0f, highV * 6.0f);

        // links between modules
        const float duck      = (t.link && t.fogOn) ? 1.0f - 0.7f * fogD : 1.0f;            // fog hides cracks
        const float gateGlow  = gate.getEnvelope() * gateA;
        const float raysEff   = sun + ((t.link && t.gateOn) ? 0.5f * gateGlow : 0.0f);        // gate lights the fog
        const float gateBoost = 1.0f + ((t.link && t.iceOn) ? 0.4f * thick : 0.0f);           // ice rings the gate

        float xL = inL, xR = inR;

        // 1. MOON ICE
        float iL = 0.0f, iR = 0.0f;
        if (ice.process (xL, xR, thick, moon, crack, duck, iL, iR) && t.iceOn)
            crackCounter.fetch_add (1, std::memory_order_relaxed);
        xL += iL * iceEn;
        xR += iR * iceEn;

        // 2. FOG
        float fL = 0.0f, fR = 0.0f;
        fog.process (xL, xR, fogD, raysEff, still, hiN, fL, fR);
        xL = xL * (1.0f - 0.5f * fogD * fogEn) + fL * fogEn;
        xR = xR * (1.0f - 0.5f * fogD * fogEn) + fR * fogEn;

        // 3. HEAVENLY GATE
        float gL = 0.0f, gR = 0.0f;
        gate.process (xL, xR, gateA, choir, asc, gateBoost, gL, gR);
        xL += gL * gateEn;
        xR += gR * gateEn;

        // mix / width / output
        float oL = inL * (1.0f - mix) + xL * mix;
        float oR = inR * (1.0f - mix) + xR * mix;
        const float mid  = 0.5f * (oL + oR);
        const float side = 0.5f * (oL - oR) * width;
        oL = (mid + side) * outG;
        oR = (mid - side) * outG;

        if (! std::isfinite (oL)) oL = 0.0f;
        if (! std::isfinite (oR)) oR = 0.0f;
        L[n] = juce::jlimit (-8.0f, 8.0f, oL);
        R[n] = juce::jlimit (-8.0f, 8.0f, oR);
    }

    meterLevel.store (levelV);
    meterBass.store (bassV);
    meterHigh.store (highV);
    meterGate.store (gate.getEnvelope() * t.gateAmt);
}

//==============================================================================
void NocturneAudioProcessor::applyPreset (int index)
{
    auto set = [this] (const char* id, float v)
    {
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    };

    switch (index)
    {
        case 0: // Fog Only
            set ("fog_on", 1); set ("ice_on", 0); set ("gate_on", 0); set ("link", 1);
            set ("fog_density", 0.8f); set ("fog_sunrays", 0.5f); set ("fog_stillness", 0.6f);
            set ("mix", 0.55f);
            break;
        case 1: // Frozen Lake
            set ("fog_on", 1); set ("ice_on", 1); set ("gate_on", 0); set ("link", 1);
            set ("fog_density", 0.3f); set ("fog_sunrays", 0.3f); set ("fog_stillness", 0.8f);
            set ("ice_thickness", 0.6f); set ("ice_moon", 0.7f); set ("ice_crack", 0.65f);
            set ("mix", 0.5f);
            break;
        default: // Full Nocturne
            set ("fog_on", 1); set ("ice_on", 1); set ("gate_on", 1); set ("link", 1);
            set ("fog_density", 0.5f); set ("fog_sunrays", 0.4f); set ("fog_stillness", 0.5f);
            set ("ice_thickness", 0.5f); set ("ice_moon", 0.5f); set ("ice_crack", 0.5f);
            set ("gate_open", 0.6f); set ("gate_choir", 0.5f); set ("gate_ascend", 0.5f);
            set ("mix", 0.5f);
            break;
    }
}

//==============================================================================
void NocturneAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void NocturneAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* NocturneAudioProcessor::createEditor()
{
    return new NocturneEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NocturneAudioProcessor();
}
