#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <vector>

namespace pw
{
constexpr float twoPi = juce::MathConstants<float>::twoPi;

// ---------------------------------------------------------------- utilities
struct DelayLine
{
    std::vector<float> buf;
    int write = 0;

    void prepare (int maxSamples)
    {
        int size = 1;
        while (size < maxSamples + 4) size <<= 1;
        buf.assign ((size_t) size, 0.0f);
        write = 0;
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); write = 0; }

    void push (float x)
    {
        buf[(size_t) write] = x;
        write = (write + 1) & (int) (buf.size() - 1);
    }

    // fractional read, delay in samples (>= 1), cubic (Hermite) interpolation
    float read (float delay) const
    {
        const int mask = (int) buf.size() - 1;
        const float pos = (float) write - delay;
        const int i = (int) std::floor (pos);
        const float f = pos - (float) i;
        const float xm1 = buf[(size_t) ((i - 1) & mask)];
        const float x0  = buf[(size_t) (i & mask)];
        const float x1  = buf[(size_t) ((i + 1) & mask)];
        const float x2  = buf[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
};

struct OnePoleLP
{
    float a = 0.0f, z = 0.0f;
    void setCutoff (float hz, double sr) { a = std::exp (-twoPi * juce::jmin (hz, (float) (0.49 * sr)) / (float) sr); }
    float process (float x) { z = x + a * (z - x); return z; }
    void reset() { z = 0.0f; }
};

struct DCBlocker
{
    float x1 = 0.0f, y1 = 0.0f, r = 0.995f;
    void prepare (double sr) { r = 1.0f - (twoPi * 10.0f / (float) sr); }
    float process (float x) { const float y = x - x1 + r * y1; x1 = x; y1 = y; return y; }
    void reset() { x1 = y1 = 0.0f; }
};

// RBJ biquad (transposed direct form II)
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0.0f; }

    void set (double b0_, double b1_, double b2_, double a0, double a1_, double a2_)
    {
        b0 = (float) (b0_ / a0); b1 = (float) (b1_ / a0); b2 = (float) (b2_ / a0);
        a1 = (float) (a1_ / a0); a2 = (float) (a2_ / a0);
    }
    void lowpass (double f, double q, double sr)
    {
        f = juce::jlimit (5.0, 0.45 * sr, f);
        const double w = juce::MathConstants<double>::twoPi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highpass (double f, double q, double sr)
    {
        f = juce::jlimit (5.0, 0.45 * sr, f);
        const double w = juce::MathConstants<double>::twoPi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void peak (double f, double q, double gainDb, double sr)
    {
        f = juce::jlimit (5.0, 0.45 * sr, f);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = juce::MathConstants<double>::twoPi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowShelf (double f, double gainDb, double sr)
    {
        f = juce::jlimit (5.0, 0.45 * sr, f);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = juce::MathConstants<double>::twoPi * f / sr, c = std::cos (w), s = std::sin (w);
        const double al = s / 2 * std::sqrt (2.0), sA = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + sA), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sA),
             (A + 1) + (A - 1) * c + sA, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sA);
    }
    void highShelf (double f, double gainDb, double sr)
    {
        f = juce::jlimit (5.0, 0.45 * sr, f);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = juce::MathConstants<double>::twoPi * f / sr, c = std::cos (w), s = std::sin (w);
        const double al = s / 2 * std::sqrt (2.0), sA = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + sA), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sA),
             (A + 1) - (A - 1) * c + sA, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sA);
    }
};

// ---------------------------------------------------------------- pitch drop
// Two-tap crossfading delay-line shifter. Grainy on purpose (like a cheap drop pedal).
struct PitchDrop
{
    DelayLine dl;
    float phase = 0.0f, window = 2400.0f;

    void prepare (double sr)
    {
        window = (float) (sr * 0.045);
        dl.prepare ((int) window + 8);
        phase = 0.0f;
    }
    void reset() { dl.reset(); phase = 0.0f; }

    float process (float x, float ratio)
    {
        dl.push (x);
        phase += (1.0f - ratio) / window;
        phase -= std::floor (phase);
        float p2 = phase + 0.5f;
        p2 -= std::floor (p2);
        const float g1 = std::sin (juce::MathConstants<float>::pi * phase);
        const float g2 = std::sin (juce::MathConstants<float>::pi * p2);
        return dl.read (1.0f + phase * window) * g1 + dl.read (1.0f + p2 * window) * g2;
    }
};

// ---------------------------------------------------------------- shapers
// 424-style op-amp input stage: soft, slightly asymmetric
inline float porta1 (float x)
{
    constexpr float o = 0.18f;
    return std::tanh (x + o) - std::tanh (o);
}

// second stage ("fader" pushed into the mix bus): firmer knee
inline float porta2 (float x)
{
    return x / std::pow (1.0f + std::pow (std::abs (x), 2.5f), 1.0f / 2.5f);
}

// Bias shaper: 0 = smooth even-order (offset tanh), 1 = gnarly odd-order (hard clip + fold)
inline float biasShaper (float x, float bias)
{
    constexpr float o = 0.45f;
    const float even = (std::tanh (x + o) - std::tanh (o)) * 1.25f;
    const float hard = juce::jlimit (-1.0f, 1.0f, 1.6f * x);
    const float fold = std::sin (juce::jlimit (-2.2f, 2.2f, 1.4f * x));
    const float odd = 0.65f * hard + 0.35f * fold;
    return even * (1.0f - bias) + odd * bias;
}

// ---------------------------------------------------------------- tape
struct Tape
{
    DelayLine dl;
    double sr = 44100.0;
    float wowPhase = 0.0f, flutPhase = 0.0f, drift = 0.0f, driftTarget = 0.0f;
    int driftCounter = 0;
    juce::Random rng;
    Biquad toneLP, headBump;
    OnePoleLP hissLP;
    float lastTone = -1.0f;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        dl.prepare ((int) (sr * 0.03));
        headBump.lowShelf (95.0, 2.5, sr);
        hissLP.setCutoff (7000.0f, sr);
        reset();
    }
    void reset()
    {
        dl.reset(); toneLP.reset(); headBump.reset(); hissLP.reset();
        wowPhase = flutPhase = drift = driftTarget = 0.0f;
        lastTone = -1.0f;
    }

    float process (float x, float wow, float flutter, float tone, float hiss)
    {
        if (tone != lastTone)
        {
            toneLP.lowpass (2500.0 * std::pow (7.0, (double) tone), 0.6, sr);
            lastTone = tone;
        }

        // slow random drift adds to the wow so it isn't a pure sine
        if (--driftCounter <= 0)
        {
            driftTarget = rng.nextFloat() * 2.0f - 1.0f;
            driftCounter = (int) (sr * (0.3 + rng.nextFloat() * 0.7));
        }
        drift += (driftTarget - drift) * (float) (3.0 / sr);

        wowPhase += (float) (0.55 / sr);   if (wowPhase >= 1.0f) wowPhase -= 1.0f;
        flutPhase += (float) (6.3 / sr);   if (flutPhase >= 1.0f) flutPhase -= 1.0f;

        const float ms = (float) sr * 0.001f;
        const float wowMod = (0.7f * std::sin (twoPi * wowPhase) + 0.5f * drift) * wow * 3.2f * ms;
        const float flutMod = std::sin (twoPi * flutPhase) * flutter * 0.28f * ms;
        const float delay = 9.0f * ms + wowMod + flutMod;

        dl.push (x);
        float y = dl.read (juce::jmax (2.0f, delay));

        y = headBump.process (y);
        y = std::tanh (y * 1.1f) / 1.1f;            // gentle tape compression
        y = toneLP.process (y);

        if (hiss > 0.0f)
            y += hissLP.process (rng.nextFloat() * 2.0f - 1.0f) * hiss * hiss * 0.03f;

        return y;
    }
};

// ---------------------------------------------------------------- BBD chorus / vibrato
struct Chorus
{
    DelayLine dlL, dlR;
    double sr = 44100.0;
    float phase = 0.0f;
    OnePoleLP darkL, darkR;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        dlL.prepare ((int) (sr * 0.03));
        dlR.prepare ((int) (sr * 0.03));
        darkL.setCutoff (5500.0f, sr);
        darkR.setCutoff (5500.0f, sr);
        reset();
    }
    void reset() { dlL.reset(); dlR.reset(); darkL.reset(); darkR.reset(); phase = 0.0f; }

    static float tri (float p) { return 1.0f - 4.0f * std::abs (p - 0.5f); } // -1..1

    // mix: 0 = dry, 0.5 = chorus (dry+wet), 1 = vibrato (wet only)
    void process (float in, float rate, float depth, float mix, float& outL, float& outR)
    {
        phase += rate / (float) sr;
        if (phase >= 1.0f) phase -= 1.0f;
        float p2 = phase + 0.5f; if (p2 >= 1.0f) p2 -= 1.0f;

        const float ms = (float) sr * 0.001f;
        const float base = 6.5f * ms, range = depth * 4.5f * ms;

        dlL.push (in);
        dlR.push (in);
        const float wL = darkL.process (dlL.read (base + tri (phase) * range));
        const float wR = darkR.process (dlR.read (base + tri (p2) * range));

        const float dry = juce::jmin (1.0f, 2.0f * (1.0f - mix));
        const float wet = juce::jmin (1.0f, 2.0f * mix);
        const float norm = 1.0f / juce::jmax (1.0f, 0.75f * (dry + wet));
        outL = (in * dry + wL * wet) * norm;
        outR = (in * dry + wR * wet) * norm;
    }
};

// ---------------------------------------------------------------- envelope gate
struct EnvGate
{
    float env = 0.0f, gain = 0.0f, att = 0.0f, rel = 0.0f, gAtt = 0.0f, gRel = 0.0f;

    void prepare (double sr)
    {
        att = std::exp (-1.0f / (float) (0.001 * sr));
        rel = std::exp (-1.0f / (float) (0.060 * sr));
        gAtt = std::exp (-1.0f / (float) (0.002 * sr));
        gRel = std::exp (-1.0f / (float) (0.035 * sr));
        env = gain = 0.0f;
    }
    // returns 0..1; amount 0 = always open
    float process (float key, float amount)
    {
        const float a = std::abs (key);
        env = a > env ? a + att * (env - a) : a + rel * (env - a);
        if (amount <= 0.0001f) return 1.0f;
        const float threshDb = -55.0f + amount * 40.0f;
        const float target = juce::Decibels::gainToDecibels (env, -120.0f) > threshDb ? 1.0f : 0.0f;
        const float c = target > gain ? gAtt : gRel;
        gain = target + c * (gain - target);
        return gain;
    }
};
} // namespace pw
