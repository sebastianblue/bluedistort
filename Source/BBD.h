#pragma once
// BBD chorus / vibrato after the Boss CE-2 (MN3007, 1024 stages) and CE-1 (MN3002, 512 stages).
//  CE-2 : pre-emphasis 0 dB <410 Hz rising to +15 dB >2.34 kHz, 48 Hz HPF, 3rd-order AA LPF (~6.6/6.9 kHz),
//         triangle LFO 0.3-3.5 Hz, ~9.5 ms centre, +-2.5 ms at max depth, equal 50/50 dry+wet, no compander.
//  CE-1 : triangle chorus 0.42-3.08 Hz / sine vibrato 3.08-11.1 Hz, 1.28-4.27 ms, ~5 kHz 4th-order wet LPF,
//         stereo = dry+wet / dry-wet.
//  BBD nonlinearity per Raffel & Smith (DAFx-10): f(x) = x - a x^2 - b x^3 (even term = warmth), ~-60 dB noise,
//  clock-rate sample & hold (delay = N / (2 f_clk)) so slow clocks alias like the real chip.
#include "DSP.h"

namespace pw
{
struct BBDChorus
{
    enum Mode { CE2 = 0, CE1Chorus = 1, CE1Vibrato = 2 };

    void prepare (double s)
    {
        sr = s;
        dl[0].prepare ((int) (sr * 0.03));
        dl[1].prepare ((int) (sr * 0.03));
        // emphasis: first-order shelf with zero at 410 Hz, pole at 2.34 kHz (+15 dB HF)
        setEmphasis();
        for (int c = 0; c < 2; ++c)
        {
            hpIn[c].highpass (48.0, 0.707, sr);
            hpOut[c].highpass (15.0, 0.707, sr);
        }
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            dl[c].reset(); aa1[c].reset(); aa2[c].reset(); rc1[c].reset(); rc2[c].reset(); rc3[c].reset();
            pre[c].reset(); de[c].reset(); hpIn[c].reset(); hpOut[c].reset();
            hold[c] = 0.0f; clkPhase[c] = 0.0f;
        }
        phase = 0.0f; lastMode = -1;
    }

    // level: 0 = bypass, 1 = full effect
    void process (float in, int mode, float rate01, float depth, float level, float& outL, float& outR)
    {
        if (mode != lastMode) configure (mode);

        float rate;
        if (mode == CE2)            rate = 0.3f  + rate01 * rate01 * 3.2f;
        else if (mode == CE1Chorus) rate = 0.42f + rate01 * rate01 * 2.66f;
        else                        rate = 3.08f + rate01 * rate01 * 8.0f;

        phase += rate / (float) sr;
        if (phase >= 1.0f) phase -= 1.0f;

        const float ms = (float) sr * 0.001f;
        float wet[2];
        const float x = hpIn[0].process (in);
        const float e = pre[0].process (x); // shared emphasis on the mono input

        for (int c = 0; c < 2; ++c)
        {
            float p = phase + (c == 1 && mode == CE2 ? 0.5f : 0.0f); // CE-2 stereo: inverted LFO on R
            if (p >= 1.0f) p -= 1.0f;
            float lfo;
            if (mode == CE1Vibrato) lfo = std::sin (twoPi * p);
            else { lfo = 1.0f - 4.0f * std::abs (p - 0.5f); lfo = lfo + 0.12f * lfo * (1.0f - std::abs (lfo)); } // slightly swollen triangle

            float delayMs;
            if (mode == CE2) delayMs = 9.5f + lfo * depth * 2.5f;
            else             delayMs = 2.77f + lfo * depth * 1.5f;

            // BBD clock: N stages, delay = N/(2 f_clk)
            const float fclk = (float) stages / (2.0f * delayMs * 0.001f);

            // anti-alias LPF before the bucket brigade
            float a = aa2[c].process (aa1[c].process (e));
            a = bbdShape (a);
            dl[c].push (a);
            float y = dl[c].read (juce::jmax (2.0f, delayMs * ms));

            // clock sample & hold (audible only when the clock drops toward audio rate)
            clkPhase[c] += fclk / (float) sr;
            if (clkPhase[c] >= 1.0f) { clkPhase[c] -= std::floor (clkPhase[c]); hold[c] = y; }
            y = fclk < 0.5f * (float) sr ? hold[c] : y; // images only fold into audio below sr/2

            y += (rng.nextFloat() - 0.5f) * 0.0015f; // BBD noise floor ~ -60 dB
            y = rc3[c].process (rc2[c].process (rc1[c].process (y)));
            y = de[c].process (y);
            wet[c] = hpOut[c].process (y);
        }

        if (mode == CE1Vibrato)
        {
            outL = in * (1.0f - level) + wet[0] * level;
            outR = in * (1.0f - level) + wet[0] * level;
        }
        else if (mode == CE1Chorus) // dry+wet / dry-wet
        {
            outL = in + wet[0] * level * 0.9f;
            outR = in - wet[0] * level * 0.9f;
            outL *= 1.0f / (1.0f + 0.45f * level); outR *= 1.0f / (1.0f + 0.45f * level);
        }
        else // CE-2: equal 47k summing, stereo with opposing LFO
        {
            outL = (in + wet[0] * level) / (1.0f + 0.5f * level);
            outR = (in + wet[1] * level) / (1.0f + 0.5f * level);
        }
    }

private:
    static float bbdShape (float x)
    {
        constexpr float a = 0.055f, b = 0.055f;
        x = juce::jlimit (-1.0f, 1.0f, x * 0.7f);
        return (x - a * x * x - b * x * x * x + a) / 0.7f - a / 0.7f;
    }

    void setEmphasis()
    {
        // H(s) = (1 + s/w1)/(1 + s/w2) * (w? ) : emphasise HF; de-emphasis is the inverse
        auto design = [this] (Biquad& f, double fz, double fp, bool invert)
        {
            const double K1 = std::tan (juce::MathConstants<double>::pi * fz / sr);
            const double K2 = std::tan (juce::MathConstants<double>::pi * fp / sr);
            // first order: (1 + s/wz) / (1 + s/wp) via bilinear
            double b0 = 1 + 1 / K1, b1 = 1 - 1 / K1, a0 = 1 + 1 / K2, a1 = 1 - 1 / K2;
            if (invert) { std::swap (b0, a0); std::swap (b1, a1); }
            f.set (b0, b1, 0.0, a0, a1, 0.0);
        };
        for (int c = 0; c < 2; ++c)
        {
            design (pre[c], 410.0, 2340.0, false);
            design (de[c], 410.0, 2340.0, true);
        }
    }

    void configure (int mode)
    {
        lastMode = mode;
        stages = mode == CE2 ? 1024 : 512;
        const double aaF = mode == CE2 ? 6900.0 : 5000.0;
        for (int c = 0; c < 2; ++c)
        {
            aa1[c].lowpass (aaF, 0.9, sr);
            aa2[c].lowpass (aaF * 0.96, 0.6, sr);
            rc1[c].lowpass (aaF, 0.9, sr);
            rc2[c].lowpass (aaF * 0.96, 0.6, sr);
            rc3[c].lowpass (mode == CE2 ? 12000.0 : 7000.0, 0.5, sr);
        }
    }

    double sr = 44100.0;
    DelayLine dl[2];
    Biquad aa1[2], aa2[2], rc1[2], rc2[2], rc3[2], pre[2], de[2], hpIn[2], hpOut[2];
    float hold[2] {}, clkPhase[2] {};
    float phase = 0.0f;
    int stages = 1024, lastMode = -1;
    juce::Random rng;
};
} // namespace pw
