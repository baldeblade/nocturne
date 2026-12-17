#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>
#include <cmath>

namespace nct
{
constexpr float kPi    = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

//==============================================================================
struct OnePole
{
    float a = 0.1f, z = 0.0f;
    void setCutoff (float fc, float sr) { const float w = kTwoPi * fc / sr; a = w / (1.0f + w); }
    float lp (float x) { z += a * (x - z); return z; }
    float hp (float x) { return x - lp (x); }
    void reset() { z = 0.0f; }
};

struct EnvFollower
{
    float v = 0.0f, up = 0.01f, down = 0.001f;
    void set (float attackSec, float releaseSec, float sr)
    {
        up   = 1.0f - std::exp (-1.0f / (attackSec * sr));
        down = 1.0f - std::exp (-1.0f / (releaseSec * sr));
    }
    float process (float x)
    {
        x = std::abs (x);
        v += (x > v ? up : down) * (x - v);
        return v;
    }
};

struct Biquad
{
    float b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void setBandpass (float f, float q, float sr)
    {
        f = juce::jlimit (20.0f, sr * 0.45f, f);
        const float w = kTwoPi * f / sr, s = std::sin (w), c = std::cos (w), alpha = s / (2.0f * q);
        const float a0 = 1.0f + alpha;
        b0 = alpha / a0; b1 = 0.0f; b2 = -alpha / a0;
        a1 = -2.0f * c / a0; a2 = (1.0f - alpha) / a0;
    }
    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0.0f; }
};

struct DelayLine
{
    std::vector<float> buf;
    int w = 0;

    void prepare (int size) { buf.assign ((size_t) juce::jmax (size, 8), 0.0f); w = 0; }
    void push (float x)
    {
        buf[(size_t) w] = x;
        if (++w >= (int) buf.size()) w = 0;
    }
    // d = samples behind the newest sample (0 = newest)
    float read (float d) const
    {
        const int n = (int) buf.size();
        d = juce::jlimit (0.0f, (float) (n - 2), d);
        float pos = (float) (w - 1) - d;
        if (pos < 0.0f) pos += (float) n;
        const int i0 = juce::jmin ((int) pos, n - 1);
        const float fr = pos - (float) i0;
        const int i1 = (i0 + 1 >= n) ? 0 : i0 + 1;
        return buf[(size_t) i0] + fr * (buf[(size_t) i1] - buf[(size_t) i0]);
    }
};

// Two crossfaded read heads moving at 2x speed = one octave up
struct OctaveShifter
{
    DelayLine dl;
    float phase = 0.0f, win = 1024.0f;

    void prepare (double sr)
    {
        win = (float) (0.045 * sr);
        dl.prepare ((int) win * 2 + 16);
        phase = 0.0f;
    }
    float process (float x)
    {
        dl.push (x);
        phase += 1.0f / win;
        if (phase >= 1.0f) phase -= 1.0f;
        float p2 = phase + 0.5f;
        if (p2 >= 1.0f) p2 -= 1.0f;
        const float w1 = std::sin (kPi * phase), w2 = std::sin (kPi * p2);
        return dl.read ((1.0f - phase) * win) * (w1 * w1) + dl.read ((1.0f - p2) * win) * (w2 * w2);
    }
};

struct Comb
{
    DelayLine dl;
    float lpz = 0.0f;
    void prepare (int size) { dl.prepare (size); lpz = 0.0f; }
    float process (float x, float delaySamples, float fb, float damp)
    {
        const float delayed = dl.read (delaySamples - 1.0f);
        lpz += damp * (delayed - lpz);
        const float y = x + fb * lpz;
        dl.push (y);
        return y;
    }
};

//==============================================================================
// MOON ICE: ringing comb resonators + crystal clicks triggered by transients
class IceModule
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        const int len = (int) (sr / 150.0f) + 16;
        for (auto& ch : comb) for (auto& c : ch) c.prepare (len);
        for (auto& h : dcHp)  { h.setCutoff (90.0f, sr);   h.reset(); }
        for (auto& h : airHp) { h.setCutoff (5000.0f, sr); h.reset(); }
        fastC = 1.0f - std::exp (-1.0f / (0.001f * sr));
        slowC = 1.0f - std::exp (-1.0f / (0.08f * sr));
        fastEnv = slowEnv = 0.0f;
        cooldown = 0.0f;
        f0 = 1000.0f;
        for (auto& v : voices) v = Voice{};
    }

    // returns true when a crack was triggered
    bool process (float inL, float inR, float thick, float moon, float crack, float duck,
                  float& wetL, float& wetR)
    {
        const float target = 2200.0f * std::pow (0.18f, thick);
        f0 += (target - f0) * 0.0008f;
        const float fb   = 0.80f + 0.16f * thick;
        const float damp = 0.25f + 0.70f * moon;
        const float norm = (1.0f - fb) * 0.9f;

        const float in[2] = { inL, inR };
        float out[2];
        for (int c = 0; c < 2; ++c)
        {
            const float det = (c == 0) ? 1.0f : 1.004f;
            float sum = 0.0f;
            for (int i = 0; i < kN; ++i)
            {
                const float d = sr / (f0 * kRatios[i] * det);
                sum += comb[c][i].process (in[c], d, fb, damp);
            }
            sum *= norm;
            sum = dcHp[c].hp (sum);
            const float air = airHp[c].hp (sum);
            out[c] = (sum + moon * 0.9f * air) * 1.5f;
        }

        // transient detector
        const float m = std::abs (0.5f * (inL + inR));
        fastEnv += fastC * (m - fastEnv);
        slowEnv += slowC * (m - slowEnv);
        cooldown -= 1.0f;
        bool triggered = false;
        if (crack > 0.02f && cooldown <= 0.0f)
        {
            const float thr = 0.30f - 0.26f * crack;
            if (fastEnv > thr && fastEnv > slowEnv * 1.8f)
            {
                trigger (fastEnv, thick, crack);
                cooldown = 0.045f * sr;
                triggered = true;
            }
        }

        float clickL = 0.0f, clickR = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const float s = std::sin (kTwoPi * v.phase) + 0.5f * std::sin (kTwoPi * v.phase2);
            const float n = (rng.nextFloat() * 2.0f - 1.0f) * v.nEnv;
            const float o = (s * v.env + n) * duck;
            clickL += o * v.gl;
            clickR += o * v.gr;
            v.phase  += v.inc;  if (v.phase  >= 1.0f) v.phase  -= 1.0f;
            v.phase2 += v.inc2; if (v.phase2 >= 1.0f) v.phase2 -= 1.0f;
            v.env  *= v.dec;
            v.nEnv *= v.nDec;
            if (v.env < 1.0e-4f) v.active = false;
        }

        wetL = out[0] + clickL;
        wetR = out[1] + clickR;
        return triggered;
    }

private:
    static constexpr int kN = 5;
    static constexpr float kRatios[kN] = { 1.0f, 1.498f, 2.0f, 2.997f, 4.01f };

    struct Voice
    {
        bool active = false;
        float phase = 0, phase2 = 0, inc = 0, inc2 = 0, env = 0, dec = 0.999f, nEnv = 0, nDec = 0.99f, gl = 0.7f, gr = 0.7f;
    };

    void trigger (float strength, float thick, float crack)
    {
        Voice* slot = nullptr;
        for (auto& v : voices) if (! v.active) { slot = &v; break; }
        if (slot == nullptr) { slot = &voices[(size_t) nextSteal]; nextSteal = (nextSteal + 1) % (int) voices.size(); }

        const float f = 2400.0f + rng.nextFloat() * 6500.0f;
        slot->active = true;
        slot->phase = slot->phase2 = 0.0f;
        slot->inc  = f / sr;
        slot->inc2 = juce::jmin (f * 2.76f / sr, 0.45f);
        slot->env  = (0.10f + 0.30f * crack) * juce::jlimit (0.3f, 1.0f, strength * 2.0f);
        slot->dec  = std::exp (-1.0f / ((0.12f + 0.25f * thick) * sr));
        slot->nEnv = slot->env * 0.8f;
        slot->nDec = std::exp (-1.0f / (0.004f * sr));
        const float pan = rng.nextFloat();
        slot->gl = std::cos (pan * kPi * 0.5f);
        slot->gr = std::sin (pan * kPi * 0.5f);
    }

    float sr = 44100.0f, f0 = 1000.0f, fastEnv = 0, slowEnv = 0, fastC = 0.1f, slowC = 0.001f, cooldown = 0;
    int nextSteal = 0;
    Comb comb[2][kN];
    OnePole dcHp[2], airHp[2];
    std::array<Voice, 8> voices {};
    juce::Random rng;
};

//==============================================================================
// FOG: soft blurred reverb, lowpass, slow "breathing", sunrays = bright flashes on highs
class FogModule
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        reverb.setSampleRate (sampleRate);
        setParams (0.5f);
        reverb.reset();
        for (auto& f : lp) f.reset();
        for (auto& f : hp) { f.setCutoff (5000.0f, sr); f.reset(); }
        lfoPhase = 0.0f;
    }

    void setParams (float density)
    {
        juce::Reverb::Parameters p;
        p.roomSize   = 0.55f + 0.40f * density;
        p.damping    = 0.55f;
        p.wetLevel   = 0.30f;
        p.dryLevel   = 0.0f;
        p.width      = 1.0f;
        p.freezeMode = 0.0f;
        reverb.setParameters (p);
    }

    void process (float inL, float inR, float density, float sunrays, float stillness, float hiEnv,
                  float& wetL, float& wetR)
    {
        lfoPhase += 0.13f / sr;
        if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;
        const float lfo   = std::sin (kTwoPi * lfoPhase);
        const float depth = (1.0f - stillness) * 0.6f;

        float l = inL, r = inR;
        reverb.processStereo (&l, &r, 1);

        const float cutoff = (9000.0f - 6500.0f * density) * (1.0f + 0.35f * depth * lfo);
        lp[0].setCutoff (cutoff, sr);
        lp[1].setCutoff (cutoff, sr);

        const float rays = juce::jmin (1.5f, sunrays * (0.3f + 2.0f * hiEnv));
        const float bl = lp[0].lp (l) + rays * 0.8f * hp[0].hp (l);
        const float br = lp[1].lp (r) + rays * 0.8f * hp[1].hp (r);

        const float g = (0.35f + 0.9f * density) * (1.0f + 0.3f * depth * lfo);
        wetL = bl * g;
        wetR = br * g;
    }

private:
    float sr = 44100.0f, lfoPhase = 0.0f;
    juce::Reverb reverb;
    OnePole lp[2], hp[2];
};

//==============================================================================
// HEAVENLY GATE: opens on loud passages; shimmer reverb + vowel-like choir
class GateModule
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        reverb.setSampleRate (sampleRate);
        juce::Reverb::Parameters p;
        p.roomSize = 0.92f; p.damping = 0.35f; p.wetLevel = 0.33f;
        p.dryLevel = 0.0f;  p.width = 1.0f;    p.freezeMode = 0.0f;
        reverb.setParameters (p);
        reverb.reset();

        for (auto& s : shifter) s.prepare (sampleRate);
        for (int v = 0; v < 3; ++v)
        {
            chorus[v].prepare ((int) (0.06f * sr) + 8);
            lfoPhase[v] = 0.33f * (float) v;
        }
        for (auto& c : bp) for (auto& f : c) f.reset();
        for (auto& h : hp) h.reset();
        lvl.set (0.01f, 0.4f, sr);
        riseC = 1.0f - std::exp (-1.0f / (1.5f * sr));
        fallC = 1.0f - std::exp (-1.0f / (3.0f * sr));
        env = 0.0f;
        prev[0] = prev[1] = 0.0f;
        updateFormants (0.0f);
    }

    void updateFormants (float morph)
    {
        const float f1 = 800.0f - 300.0f * morph;
        const float f2 = 1150.0f - 250.0f * morph;
        const float f3 = 2900.0f - 100.0f * morph;
        for (auto& c : bp)
        {
            c[0].setBandpass (f1, 7.0f, sr);
            c[1].setBandpass (f2, 7.0f, sr);
            c[2].setBandpass (f3, 7.0f, sr);
        }
    }

    float getEnvelope() const { return env; }

    void process (float inL, float inR, float amount, float choir, float ascend, float boost,
                  float& wetL, float& wetR)
    {
        // opening follows input loudness: slow rise, slow fall
        const float lv = lvl.process (juce::jmax (std::abs (inL), std::abs (inR)));
        const float target = juce::jlimit (0.0f, 1.0f, lv * 6.0f);
        env += (target > env ? riseC : fallC) * (target - env);

        // shimmer: octave-up copy of input and of the recirculating tail
        const float in[2] = { inL, inR };
        float rv[2];
        for (int c = 0; c < 2; ++c)
        {
            const float s = std::tanh (shifter[c].process (in[c] + 0.5f * ascend * prev[c]));
            rv[c] = in[c] + ascend * 0.8f * s;
        }
        reverb.processStereo (&rv[0], &rv[1], 1);
        prev[0] = rv[0];
        prev[1] = rv[1];

        // brighter with Ascend
        const float hpCut = 120.0f + 2800.0f * ascend * ascend;
        for (int c = 0; c < 2; ++c)
        {
            hp[c].setCutoff (hpCut, sr);
            rv[c] = hp[c].hp (rv[c]);
        }

        // choir: three slowly detuned voices through vowel formants
        const float mono = 0.5f * (rv[0] + rv[1]);
        static constexpr float rates[3]  = { 0.31f, 0.47f, 0.61f };
        static constexpr float bases[3]  = { 0.014f, 0.021f, 0.028f };
        static constexpr float depths[3] = { 0.004f, 0.005f, 0.006f };
        float y[3];
        for (int v = 0; v < 3; ++v)
        {
            chorus[v].push (mono);
            lfoPhase[v] += rates[v] / sr;
            if (lfoPhase[v] >= 1.0f) lfoPhase[v] -= 1.0f;
            const float d = (bases[v] + depths[v] * std::sin (kTwoPi * lfoPhase[v])) * sr;
            y[v] = chorus[v].read (d);
        }
        const float cc[2] = { y[0] + 0.7f * y[1], y[2] + 0.7f * y[1] };
        float vox[2];
        for (int c = 0; c < 2; ++c)
            vox[c] = (bp[c][0].process (cc[c]) + 0.7f * bp[c][1].process (cc[c]) + 0.35f * bp[c][2].process (cc[c])) * 3.5f;

        const float k = amount * env * boost * 1.2f;
        wetL = (rv[0] * (1.0f - 0.5f * choir) + vox[0] * choir) * k;
        wetR = (rv[1] * (1.0f - 0.5f * choir) + vox[1] * choir) * k;
    }

private:
    float sr = 44100.0f, env = 0.0f, riseC = 0.0001f, fallC = 0.0001f;
    float prev[2] = { 0, 0 };
    float lfoPhase[3] = { 0, 0, 0 };
    juce::Reverb reverb;
    OctaveShifter shifter[2];
    DelayLine chorus[3];
    Biquad bp[2][3];
    OnePole hp[2];
    EnvFollower lvl;
};
} // namespace nct
