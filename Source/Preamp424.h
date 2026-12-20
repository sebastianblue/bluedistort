#pragma once
// Tascam 424 MkI channel strip, modelled from the service-manual schematic:
//   IN PCB:  1k series, 100k || 1500pF to ground (50k total with bias R) -> loads the pickup
//   U101A uPC4570  non-inverting, gain 0..40 dB set by 10k RD trim in feedback, single 10V rail (+-~3.6V swing)
//   C104 10uF coupling (~4 Hz HPF)  -> asymmetric-clip DC drifts the operating point ("elastic")
//   U102B NJM4565  Baxandall: LOW shelf 100 Hz +-10 dB, HIGH shelf 10 kHz +-10 dB, flat ~ -1.7 dB, inverting
//   10k A-taper fader -> C111 10uF / 47k (~0.34 Hz) -> U102A inverting x2.34 (+7.4 dB) second clip point
//   bus / master 10k A -> U106B inverting +8.1 dB, third clip point
// No diodes: every clip is op-amp rail clipping, done here with 1st-order ADAA hard clippers at 4x.
#include "DSP.h"

namespace pw
{
// asymmetric hard clip with first-order antiderivative anti-aliasing
struct ADAAClip
{
    double x1 = 0.0, F1 = 0.0;
    float lo = -1.0f, hi = 1.0f;

    double F (double x) const
    {
        if (x > hi) return hi * x - 0.5 * hi * hi;
        if (x < lo) return lo * x - 0.5 * lo * lo;
        return 0.5 * x * x;
    }
    float f (double x) const { return (float) juce::jlimit ((double) lo, (double) hi, x); }

    float process (float xin)
    {
        const double x = xin;
        const double Fx = F (x);
        const double d = x - x1;
        float y;
        if (std::abs (d) < 1.0e-6) y = f (0.5 * (x + x1));
        else y = (float) ((Fx - F1) / d);
        x1 = x; F1 = Fx;
        return y;
    }
    void reset() { x1 = 0.0; F1 = 0.0; }
};

// first-order shelving (bilinear), close to Baxandall slopes
struct Shelf1
{
    float b0 = 1, b1 = 0, a1 = 0, z = 0;
    void set (bool high, double fc, double gainDb, double sr)
    {
        const double G = std::pow (10.0, gainDb / 20.0);
        const double K = std::tan (juce::MathConstants<double>::pi * fc / sr);
        const double sG = std::sqrt (G);
        double B0, B1, A0, A1;
        if (! high) { // H(s) = (s + wc*sG) / (s + wc/sG)
            B0 = 1 + K * sG; B1 = -1 + K * sG; A0 = 1 + K / sG; A1 = -1 + K / sG;
        } else {      // H(s) = (sG*s + wc) / (s/sG + wc)
            B0 = sG + K; B1 = -sG + K; A0 = 1 / sG + K; A1 = -1 / sG + K;
        }
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); a1 = (float) (A1 / A0);
    }
    float process (float x) { const float y = b0 * x + z; z = b1 * x - a1 * y; return y; }
    void reset() { z = 0; }
};

struct HP1d // double-precision 1-pole HPF (sub-Hz corners at 192 kHz)
{
    double a = 0.0, x1 = 0.0, y1 = 0.0;
    void set (double fc, double sr) { a = std::exp (-juce::MathConstants<double>::twoPi * fc / sr); }
    float process (float x) { const double y = a * (y1 + x - x1); x1 = x; y1 = y; return (float) y; }
    void reset() { x1 = y1 = 0.0; }
};

struct Preamp424
{
    // ---- controls (set per block)
    float trimDb = 20.0f;     // 0..40 dB
    float lowDb = 0.0f, highDb = 0.0f;
    float fader = 0.8f;       // 0..1 (A taper)
    float master = 0.7f;      // 0..1 (A taper)
    float octa = 0.0f;        // rectifier blend before stage 2
    float starve = 0.0f;      // bias-starve / sag / blocking
    float battery = 0.0f;     // dying adapter: regulator drops out -> rails shrink + 120 Hz ripple
    float inputVolts = 0.6f;  // volts per digital full scale at the DI

    void prepare (double osRate)
    {
        osr = osRate;
        couple1.set (4.0, osr);
        couple2.set (0.34, osr);
        couple3.set (3.0, osr);
        opLP.setCutoff (60000.0f, osr);
        blockAtt = std::exp (-1.0f / (float) (0.0008 * osr));
        blockRel = std::exp (-1.0f / (float) (0.09 * osr));
        sagRel   = std::exp (-1.0f / (float) (0.12 * osr));
        envRel   = std::exp (-1.0f / (float) (0.03 * osr));
        reset();
        updateEQ (true);
    }
    void reset()
    {
        c1.reset(); c2.reset(); c3.reset(); couple1.reset(); couple2.reset(); couple3.reset();
        low.reset(); high.reset(); opLP.reset();
        vBlock = sag = env = 0.0f;
    }

    void updateEQ (bool force = false)
    {
        if (force || lowDb != lastLow)  { low.set (false, 100.0, lowDb, osr);    lastLow = lowDb; }
        if (force || highDb != lastHigh){ high.set (true, 10000.0, highDb, osr); lastHigh = highDb; }
    }

    static float aTaper (float k) // audio taper pot -> gain (0..1), ~ -40 dB at 10%
    {
        if (k <= 0.0005f) return 0.0f;
        return std::pow (10.0f, (k - 1.0f) * 2.4f) * juce::jmin (1.0f, k * 10.0f);
    }

    float process (float x)
    {
        // supply sag + starve: rails shrink with sustained level
        float rail = 3.6f * (1.0f - 0.55f * starve * juce::jmin (1.0f, sag));
        if (battery > 0.001f)
        {
            ripPh += 120.0 / osr; ripPh -= std::floor (ripPh);
            const float rip = (float) std::abs (std::sin (juce::MathConstants<double>::pi * ripPh)); // full-wave rectified
            rail *= (1.0f - 0.62f * battery * (0.55f + 0.45f * juce::jmin (1.0f, sag))) * (1.0f - 0.22f * battery * (1.0f - rip));
            rail = juce::jmax (0.12f, rail);
        }
        const float asym = 1.0f + 0.12f + 0.25f * starve; // positive swing larger than negative
        c1.hi = rail * asym * 0.95f; c1.lo = -rail * 0.95f;
        c2.hi = rail;                c2.lo = -rail * asym;   // stage 2 is inverting -> skew flips
        c3.hi = rail * asym;         c3.lo = -rail;

        float v = x * inputVolts;

        // ---- stage 1 (non-inverting, 0..40 dB)
        const float g1 = std::pow (10.0f, trimDb / 20.0f);
        v = c1.process (v * g1);
        v = opLP.process (v);
        v = couple1.process (v);

        // ---- Baxandall EQ, inverting, -1.7 dB flat
        v = -0.82f * high.process (low.process (v));

        // ---- fader
        v *= aTaper (fader);
        v = couple2.process (v);

        // ---- strangeness before stage 2
        const float a = std::abs (v);
        env = a > env ? a : a + envRel * (env - a);
        sag = juce::jmax (env / 3.6f, sag * sagRel);

        if (octa > 0.0f) // full-wave rectifier (Octavia-ish), keeps some fundamental leakage
            v = v * (1.0f - octa) + (a - 0.6f * env) * octa * 1.4f;

        if (starve > 0.0f)
        {
            // blocking distortion: positive excursions charge a coupling cap, biasing the stage toward cutoff
            const float charge = juce::jmax (0.0f, v - 0.4f);
            vBlock = charge > vBlock ? charge + blockAtt * (vBlock - charge) : charge + blockRel * (vBlock - charge);
            v -= starve * vBlock * 0.9f;
            // starved dead zone: small signals fall through -> sputter on decays
            const float th = starve * starve * 0.35f;
            v = v > th ? v - th : (v < -th ? v + th : 0.0f);
        }

        // ---- stage 2 (inverting x2.34)
        v = c2.process (-2.34f * v);
        v = couple3.process (v);

        // ---- master stage (inverting +8.1 dB)
        v = c3.process (-2.54f * v * aTaper (master));

        // auto-gain (as on Mk.pre-style preamp plugins): a clean 424 sits ~30 dB under clip, so lift quiet
        // settings strongly and pull back only gently once the stages are clipping
        const float T = inputVolts * g1 * aTaper (fader) * aTaper (master) * 4.87f / 3.6f;
        const float comp = T <= 2.0f ? 1.0f / juce::jmax (T, 1.0e-3f) : 0.5f * std::pow (T * 0.5f, -0.12f); // clean = unity, clipped ~ -6 dBFS
        return v / 3.6f * juce::jmin (comp, 40.0f);
    }

private:
    double osr = 192000.0;
    ADAAClip c1, c2, c3;
    HP1d couple1, couple2, couple3;
    Shelf1 low, high;
    OnePoleLP opLP;
    float lastLow = -99.0f, lastHigh = -99.0f;
    float vBlock = 0.0f, sag = 0.0f, env = 0.0f;
    double ripPh = 0.0;
    float blockAtt = 0.0f, blockRel = 0.0f, sagRel = 0.0f, envRel = 0.0f;
};

// ---------------------------------------------------------------- pickup loading
// Re-voices a DI (recorded into ~1M) as if the pickup were loaded by the deck input:
//  MkI : 50k || ~2nF -> resonance ~2.2 kHz, Q ~1.4 (dark, mid-forward)
//  MkII/III : 5.6k padded -> ~750 Hz first-order roll-off, ~-8 dB
struct PickupLoad
{
    int mode = 1; // 0 = Hi-Z (bypass), 1 = MkI, 2 = MkII
    Biquad diCut, res;
    OnePoleLP lp1, lp2;
    double sr = 44100.0;

    void prepare (double s)
    {
        sr = s;
        diCut.peak (4500.0, 1.6, -5.0, sr);  // remove the DI's 4-5 kHz pickup peak
        res.lowpass (2200.0, 1.4, sr);        // new resonance under 50k || 2nF
        lp1.setCutoff (780.0f, sr);
        lp2.setCutoff (5200.0f, sr);
        reset();
    }
    void reset() { diCut.reset(); res.reset(); lp1.reset(); lp2.reset(); }

    float process (float x)
    {
        switch (mode)
        {
            case 1: return res.process (diCut.process (x));
            case 2: { // series-RL into 5.6k: one-pole ~780 Hz with a little top left from cable C
                const float l = lp1.process (diCut.process (x));
                return 0.42f * (0.85f * l + 0.15f * lp2.process (x));
            }
            default: return x;
        }
    }
};
} // namespace pw
