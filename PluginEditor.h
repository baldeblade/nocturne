#pragma once

#include "PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_opengl/juce_opengl.h>

//==============================================================================
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId,
          const juce::String& text, juce::Colour accent)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
        slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colours::white.withAlpha (0.15f));
        slider.setColour (juce::Slider::thumbColourId, accent.brighter (0.5f));
        slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white.withAlpha (0.85f));
        slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);

        label.setText (text, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, accent.brighter (0.3f));
        label.setFont (juce::Font (juce::FontOptions (13.0f)));

        addAndMakeVisible (slider);
        addAndMakeVisible (label);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramId, slider);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds (r.removeFromTop (18));
        slider.setBounds (r);
    }

private:
    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
class NocturneEditor : public juce::AudioProcessorEditor,
                       private juce::OpenGLRenderer
{
public:
    explicit NocturneEditor (NocturneAudioProcessor&);
    ~NocturneEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;

    void updateState (float dt);
    void layoutColumn (juce::Rectangle<int> area, juce::Button* button, std::initializer_list<Knob*> knobs);

    using BtnAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    NocturneAudioProcessor& proc;
    juce::OpenGLContext glContext;

    juce::TextButton fogBtn { "FOG" }, iceBtn { "MOON ICE" }, gateBtn { "HEAVENLY GATE" }, linkBtn { "LINK" };
    juce::ComboBox presetBox;
    std::unique_ptr<BtnAtt> fogAtt, iceAtt, gateAtt, linkAtt;

    Knob kFogD, kSun, kStill, kThick, kMoon, kCrack, kOpen, kChoir, kAsc, kMix, kOut, kWidth;

    juce::Rectangle<int> panelBounds[4];
    juce::Colour accent[4];

    // GL side
    std::unique_ptr<juce::OpenGLShaderProgram> shader;
    unsigned int vao = 0;
    bool shaderOk = false;
    struct Locs { int res = -1, time = -1, en = -1, fogP = -1, iceP = -1, gateP = -1, aud = -1; } loc;
    juce::String shaderError;

    // raw parameter pointers (read on the GL thread)
    std::atomic<float> *pFogOn, *pIceOn, *pGateOn, *pLink, *pFogD, *pSun, *pStill,
                       *pThick, *pMoon, *pCrack, *pOpen, *pChoir, *pAsc;

    // smoothed visual state (GL thread only)
    float enFog = 0, enIce = 0, enGate = 0, enLink = 0;
    float level = 0, bass = 0, high = 0, gateVis = 0, flash = 0, flashSeed = 0.37f;
    int lastCrack = 0;
    double startTime = 0, lastFrame = 0;
    juce::Random rng;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NocturneEditor)
};
