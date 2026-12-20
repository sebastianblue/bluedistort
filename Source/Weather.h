#pragma once
// The Weather layer: the deck as an unreliable, haunted object.
//  Palimpsest : incomplete erase - your playing from ~7 s ago bleeds back, bass-heavy (erase heads struggle
//               with long wavelengths), on slightly different speed so it drifts against you.
//  Side B     : crosstalk from a cassette recorded the other way - your own phrases leak through reversed.
//  Send Loop  : the effect send patched back into the deck's input; the preamp clippers bound the feedback.
//  Bounce     : track bouncing = tape -> line amp -> tape again, each generation with its own flutter.
//  Weather    : a Lorenz attractor drifting wow / age / battery / snag / clock - a storm front that never repeats.
#include "DSP.h"
#include "Preamp424.h"

namespace pw
{
struct Memory
{
    std::vector<float> buf;
    int size = 0, write = 0;
    double sr = 44100.0;
    // palimpsest
    float palPh = 0.0f, palDrift = 0.0f;
    Biquad palLP, palHP, palShelf;
    // side B (reverse grains via a delay-line shifter at ratio -1)
    float revPh = 0.0f;
    Biquad bLP, bHP;
    float bWobPh = 0.0f;

    void prepare (double s)
    {
        sr = s;
        size = (int) (sr * 10.0);
        buf.assign ((size_t) size, 0.0f);
        palLP.lowpass (900.0, 0.6, sr);
        palHP.highpass (45.0, 0.7, sr);
        palShelf.lowShelf (180.0, 6.0, sr);
        bLP.lowpass (4200.0, 0.7, sr);
        bHP.highpass (180.0, 0.7, sr);
        reset();
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); write = 0; palPh = revPh = bWobPh = 0.0f; palDrift = 0.0f;
                   for (auto* b : { &palLP, &palHP, &palShelf, &bLP, &bHP }) b->reset(); }

    float read (float delaySamples) const
    {
        float pos = (float) write - delaySamples;
        while (pos < 0) pos += (float) size;
        const int i = (int) pos;
        const float f = pos - (float) i;
        const float a = buf[(size_t) (i % size)], b = buf[(size_t) ((i + 1) % size)];
        return a + (b - a) * f;
    }

    void push (float x) { buf[(size_t) write] = x; write = (write + 1) % size; }

    float palimpsest (float amt)
    {
        if (amt <= 0.001f) return 0.0f;
        // the old take sits ~7 s back and creeps (slightly different speed -> slow pitch offset)
        palPh += (float) (0.021 / sr); palPh -= std::floor (palPh);
        const float d = (float) sr * (7.0f + 0.9f * std::sin (twoPi * palPh));
        float y = read (d);
        y = palShelf.process (palLP.process (palHP.process (y)));
        return y * amt * amt * 0.75f;
    }

    float sideB (float amt)
    {
        if (amt <= 0.001f) return 0.0f;
        // ratio -1: the read delay grows 2 samples per sample -> audio plays backwards in grains of W/2
        const float W = (float) sr * 3.0f;
        revPh += 2.0f / W; revPh -= std::floor (revPh);
        float p2 = revPh + 0.5f; p2 -= std::floor (p2);
        const float g1 = 0.5f - 0.5f * std::cos (twoPi * revPh), g2 = 0.5f - 0.5f * std::cos (twoPi * p2);
        bWobPh += (float) (0.4 / sr); bWobPh -= std::floor (bWobPh);
        const float wob = 60.0f * std::sin (twoPi * bWobPh);
        float y = read (2.0f + revPh * W + wob) * g1 + read (2.0f + p2 * W + wob) * g2;
        y = bLP.process (bHP.process (y));
        return y * amt * amt * 0.4f;
    }
};

struct SendLoop
{
    DelayLine dl;
    Biquad hp, lp;
    double sr = 44100.0;
    float ph = 0.0f;
    void prepare (double s) { sr = s; dl.prepare ((int) (sr * 0.5)); hp.highpass (140.0, 0.7, sr); lp.lowpass (5200.0, 0.7, sr); reset(); }
    void reset() { dl.reset(); hp.reset(); lp.reset(); ph = 0.0f; }
    void push (float x) { dl.push (x); }
    // read with a slowly wandering patch-cable delay (~190-260 ms); never shorter than the host block
    float read (float amt, int minDelay)
    {
        if (amt <= 0.001f) return 0.0f;
        ph += (float) (0.07 / sr); ph -= std::floor (ph);
        const float d = juce::jmax ((float) minDelay + 2.0f, (float) sr * (0.225f + 0.035f * std::sin (twoPi * ph)));
        const float y = lp.process (hp.process (dl.read (d)));
        return std::tanh (y * amt * 3.6f) * 0.8f; // loop gain > 1 above ~0.45: it sustains itself
    }
};

// line amp used between bounce generations (a 424 bus stage: inverting, rail-clipped)
struct LineAmp
{
    ADAAClip c;
    LineAmp() { c.lo = -1.0f; c.hi = 1.0f; }
    float process (float x) { return c.process (x * 1.25f) * 0.85f; }
    void reset() { c.reset(); }
};

struct Lorenz
{
    double x = 0.1, y = 0.0, z = 20.0;
    void step (double dt)
    {
        constexpr double s = 10.0, r = 28.0, b = 8.0 / 3.0;
        for (int i = 0; i < 4; ++i)
        {
            const double h = dt * 0.25;
            const double dx = s * (y - x), dy = x * (r - z) - y, dz = x * y - b * z;
            x += h * dx; y += h * dy; z += h * dz;
        }
    }
    float nx() const { return (float) juce::jlimit (-1.0, 1.0, x / 20.0); }
    float ny() const { return (float) juce::jlimit (-1.0, 1.0, y / 27.0); }
    float nz() const { return (float) juce::jlimit (-1.0, 1.0, (z - 24.0) / 22.0); }
};
} // namespace pw
