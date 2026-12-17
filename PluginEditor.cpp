#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
const juce::Colour kFogCol  { 0xff9fc3d6 };
const juce::Colour kIceCol  { 0xff7fe3ff };
const juce::Colour kGateCol { 0xffffd98a };
const juce::Colour kMasterCol { 0xffc9b8ff };

void styleToggle (juce::TextButton& b, juce::Colour c)
{
    b.setClickingTogglesState (true);
    b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff0b1220).withAlpha (0.8f));
    b.setColour (juce::TextButton::buttonOnColourId, c.withAlpha (0.85f));
    b.setColour (juce::TextButton::textColourOffId, juce::Colours::white.withAlpha (0.7f));
    b.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff05080f));
}
}

//==============================================================================
NocturneEditor::NocturneEditor (NocturneAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      kFogD  (p.apvts, "fog_density",   "FOG",       kFogCol),
      kSun   (p.apvts, "fog_sunrays",   "SUNRAYS",   kFogCol),
      kStill (p.apvts, "fog_stillness", "STILLNESS", kFogCol),
      kThick (p.apvts, "ice_thickness", "THICKNESS", kIceCol),
      kMoon  (p.apvts, "ice_moon",      "MOON",      kIceCol),
      kCrack (p.apvts, "ice_crack",     "CRACK",     kIceCol),
      kOpen  (p.apvts, "gate_open",     "GATE",      kGateCol),
      kChoir (p.apvts, "gate_choir",    "CHOIR",     kGateCol),
      kAsc   (p.apvts, "gate_ascend",   "ASCEND",    kGateCol),
      kMix   (p.apvts, "mix",           "MIX",       kMasterCol),
      kOut   (p.apvts, "out",           "OUTPUT",    kMasterCol),
      kWidth (p.apvts, "width",         "WIDTH",     kMasterCol)
{
    accent[0] = kFogCol; accent[1] = kIceCol; accent[2] = kGateCol; accent[3] = kMasterCol;

    auto raw = [&p] (const char* id) { return p.apvts.getRawParameterValue (id); };
    pFogOn = raw ("fog_on");   pIceOn = raw ("ice_on");   pGateOn = raw ("gate_on");  pLink = raw ("link");
    pFogD  = raw ("fog_density"); pSun = raw ("fog_sunrays"); pStill = raw ("fog_stillness");
    pThick = raw ("ice_thickness"); pMoon = raw ("ice_moon"); pCrack = raw ("ice_crack");
    pOpen  = raw ("gate_open"); pChoir = raw ("gate_choir"); pAsc = raw ("gate_ascend");

    styleToggle (fogBtn, kFogCol);
    styleToggle (iceBtn, kIceCol);
    styleToggle (gateBtn, kGateCol);
    styleToggle (linkBtn, kMasterCol);
    fogAtt  = std::make_unique<BtnAtt> (p.apvts, "fog_on",  fogBtn);
    iceAtt  = std::make_unique<BtnAtt> (p.apvts, "ice_on",  iceBtn);
    gateAtt = std::make_unique<BtnAtt> (p.apvts, "gate_on", gateBtn);
    linkAtt = std::make_unique<BtnAtt> (p.apvts, "link",    linkBtn);

    presetBox.addItem ("Fog Only", 1);
    presetBox.addItem ("Frozen Lake", 2);
    presetBox.addItem ("Full Nocturne", 3);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0) proc.applyPreset (id - 1);
    };

    for (auto* c : std::initializer_list<juce::Component*> { &fogBtn, &iceBtn, &gateBtn, &linkBtn, &presetBox,
                                                              &kFogD, &kSun, &kStill, &kThick, &kMoon, &kCrack,
                                                              &kOpen, &kChoir, &kAsc, &kMix, &kOut, &kWidth })
        addAndMakeVisible (c);

    setResizable (true, true);
    setResizeLimits (860, 520, 1800, 1100);
    setSize (1000, 600);

    startTime = lastFrame = juce::Time::getMillisecondCounterHiRes() * 0.001;

    glContext.setRenderer (this);
    glContext.setOpenGLVersionRequired (juce::OpenGLContext::openGL3_2);
    glContext.setContinuousRepainting (true);
    glContext.attachTo (*this);
}

NocturneEditor::~NocturneEditor()
{
    glContext.detach();
}

//==============================================================================
void NocturneEditor::paint (juce::Graphics& g)
{
    if (shaderError.isNotEmpty())
    {
        g.fillAll (juce::Colour (0xff0a0f1a));
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawFittedText ("3D scene unavailable:\n" + shaderError,
                          getLocalBounds().reduced (20).withHeight (260), juce::Justification::topLeft, 14);
    }

    for (int i = 0; i < 4; ++i)
    {
        auto r = panelBounds[i].toFloat();
        g.setColour (juce::Colour (0xff060a12).withAlpha (0.58f));
        g.fillRoundedRectangle (r, 14.0f);
        g.setColour (accent[i].withAlpha (0.35f));
        g.drawRoundedRectangle (r.reduced (0.5f), 14.0f, 1.0f);
    }

    g.setColour (juce::Colours::white.withAlpha (0.92f));
    g.setFont (juce::Font (juce::FontOptions (26.0f, juce::Font::bold)));
    g.drawText ("NOCTURNE", 20, 8, 300, 34, juce::Justification::centredLeft);
    g.setColour (juce::Colours::white.withAlpha (0.45f));
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawText ("fog  /  moon ice  /  heavenly gate", 22, 36, 300, 16, juce::Justification::centredLeft);

    if (! panelBounds[3].isEmpty())
    {
        g.setColour (kMasterCol.withAlpha (0.9f));
        g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
        g.drawText ("MASTER", panelBounds[3].reduced (10, 8).removeFromTop (28), juce::Justification::centred);
    }
}

void NocturneEditor::layoutColumn (juce::Rectangle<int> area, juce::Button* button, std::initializer_list<Knob*> knobs)
{
    auto inner = area.reduced (10, 8);
    auto head = inner.removeFromTop (28);
    if (button != nullptr) button->setBounds (head);
    inner.removeFromTop (6);
    const int kw = inner.getWidth() / (int) knobs.size();
    for (auto* k : knobs)
        k->setBounds (inner.removeFromLeft (kw));
}

void NocturneEditor::resized()
{
    auto b = getLocalBounds();
    auto top = b.removeFromTop (52).reduced (16, 10);
    linkBtn.setBounds (top.removeFromRight (80));
    top.removeFromRight (8);
    presetBox.setBounds (top.removeFromRight (170));

    const int panelH = juce::jlimit (170, 250, b.getHeight() * 2 / 5);
    auto bottom = b.removeFromBottom (panelH).reduced (10, 10);
    auto globalArea = bottom.removeFromRight (juce::jmin (230, bottom.getWidth() / 4));
    const int colW = bottom.getWidth() / 3;

    for (int i = 0; i < 3; ++i)
        panelBounds[i] = bottom.removeFromLeft (colW).reduced (5, 0);
    panelBounds[3] = globalArea.reduced (5, 0);

    layoutColumn (panelBounds[0], &fogBtn,  { &kFogD, &kSun, &kStill });
    layoutColumn (panelBounds[1], &iceBtn,  { &kThick, &kMoon, &kCrack });
    layoutColumn (panelBounds[2], &gateBtn, { &kOpen, &kChoir, &kAsc });
    layoutColumn (panelBounds[3], nullptr,  { &kMix, &kOut, &kWidth });
}

//==============================================================================
void NocturneEditor::newOpenGLContextCreated()
{
    using namespace juce::gl;

    const auto vs = juce::String::fromUTF8 (BinaryData::fullscreen_vert, BinaryData::fullscreen_vertSize);
    const auto fs = juce::String::fromUTF8 (BinaryData::scene_frag, BinaryData::scene_fragSize);

    auto prog = std::make_unique<juce::OpenGLShaderProgram> (glContext);
    if (prog->addVertexShader (juce::OpenGLHelpers::translateVertexShaderToV3 (vs))
        && prog->addFragmentShader (juce::OpenGLHelpers::translateFragmentShaderToV3 (fs))
        && prog->link())
    {
        const auto id = prog->getProgramID();
        loc.res   = glGetUniformLocation (id, "uRes");
        loc.time  = glGetUniformLocation (id, "uTime");
        loc.en    = glGetUniformLocation (id, "uEn");
        loc.fogP  = glGetUniformLocation (id, "uFogP");
        loc.iceP  = glGetUniformLocation (id, "uIceP");
        loc.gateP = glGetUniformLocation (id, "uGateP");
        loc.aud   = glGetUniformLocation (id, "uAud");
        shader = std::move (prog);

        GLuint v = 0;
        glGenVertexArrays (1, &v);
        vao = v;
        shaderOk = true;
    }
    else
    {
        const juce::String msg = prog->getLastError();
        juce::Component::SafePointer<NocturneEditor> safe (this);
        juce::MessageManager::callAsync ([safe, msg]
        {
            if (safe != nullptr) { safe->shaderError = msg; safe->repaint(); }
        });
    }
}

void NocturneEditor::openGLContextClosing()
{
    using namespace juce::gl;
    shaderOk = false;
    shader.reset();
    if (vao != 0)
    {
        GLuint v = vao;
        glDeleteVertexArrays (1, &v);
        vao = 0;
    }
}

void NocturneEditor::updateState (float dt)
{
    auto approach = [dt] (float& v, float target, float rate)
    {
        v += (target - v) * juce::jmin (1.0f, dt * rate);
    };

    approach (enFog,  pFogOn->load()  > 0.5f ? 1.0f : 0.0f, 4.0f);
    approach (enIce,  pIceOn->load()  > 0.5f ? 1.0f : 0.0f, 4.0f);
    approach (enGate, pGateOn->load() > 0.5f ? 1.0f : 0.0f, 4.0f);
    approach (enLink, pLink->load()   > 0.5f ? 1.0f : 0.0f, 4.0f);

    approach (level,   juce::jlimit (0.0f, 1.0f, proc.meterLevel.load() * 2.0f), 12.0f);
    approach (bass,    juce::jlimit (0.0f, 1.0f, proc.meterBass.load()  * 3.0f), 10.0f);
    approach (high,    juce::jlimit (0.0f, 1.0f, proc.meterHigh.load()  * 6.0f), 14.0f);
    approach (gateVis, juce::jlimit (0.0f, 1.0f, proc.meterGate.load()), 8.0f);

    const int cc = proc.crackCounter.load();
    if (cc != lastCrack)
    {
        lastCrack = cc;
        flash = 1.0f;
        flashSeed = rng.nextFloat() * 10.0f + 0.1f;
    }
    flash = juce::jmax (0.0f, flash - dt * 1.4f);
}

void NocturneEditor::renderOpenGL()
{
    using namespace juce::gl;

    juce::OpenGLHelpers::clear (juce::Colours::black);
    if (! shaderOk || shader == nullptr)
        return;

    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const float dt = (float) juce::jlimit (0.0, 0.1, now - lastFrame);
    lastFrame = now;
    updateState (dt);

    const float scale = (float) glContext.getRenderingScale();
    const int w = juce::roundToInt (scale * (float) getWidth());
    const int h = juce::roundToInt (scale * (float) getHeight());
    glViewport (0, 0, w, h);

    GLint prevVao = 0;
    glGetIntegerv (GL_VERTEX_ARRAY_BINDING, &prevVao);
    glBindVertexArray ((GLuint) vao);

    shader->use();
    glUniform2f (loc.res, (float) w, (float) h);
    glUniform1f (loc.time, (float) (now - startTime));
    glUniform4f (loc.en,    enFog, enIce, enGate, enLink);
    glUniform4f (loc.fogP,  pFogD->load(), pSun->load(), pStill->load(), 0.0f);
    glUniform4f (loc.iceP,  pThick->load(), pMoon->load(), pCrack->load(), flashSeed);
    glUniform4f (loc.gateP, gateVis, pChoir->load(), pAsc->load(), 0.0f);
    glUniform4f (loc.aud,   level, bass, high, flash);

    glDrawArrays (GL_TRIANGLES, 0, 3);

    glBindVertexArray ((GLuint) prevVao);
}
