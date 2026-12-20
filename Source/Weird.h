#pragma once
// The strange stuff: drop-tune pitch, pitch-tracking ghost sine, note-lockable clock / mu-law crusher,
// envelope stutter micro-looper, and a lo-fi gated plate.
#include "DSP.h"

namespace pw
{
// ---------------------------------------------------------------- Drop
// Rotating-head shifter. Window grows with the shift amount (more latency + smear at big drops, like the pedal),
// splice points deliberately unsynchronised for warble on chords; wet band-limited to ~11 kHz (Drop's spec).
struct DropShifter
{
    DelayLine dl;
    Biquad lp1, lp2;
    float phase = 0.0f;
    double sr = 44100.0;

    void prepare (double s)
    {
        sr = s;
        dl.prepare ((int) (sr * 0.12));
        lp1.lowpass (11000.0, 0.54, sr);
        lp2.lowpass (11000.0, 1.31, sr);
        reset();
    }
    void reset() { dl.reset(); lp1.reset(); lp2.reset(); phase = 0.0f; }

    float process (float x, float semis)
    {
        dl.push (x);
        if (semis > -0.01f) return x;
        const float ratio = std::pow (2.0f, semis / 12.0f);
        const float window = (float) sr * (0.022f + 0.0045f * -semis);
        phase += (1.0f - ratio) / window;
        phase -= std::floor (phase);
        float p2 = phase + 0.5f; p2 -= std::floor (p2);
        // raised-cosine taps, sum to 1
        const float g1 = 0.5f - 0.5f * std::cos (twoPi * phase);
        const float g2 = 0.5f - 0.5f * std::cos (twoPi * p2);
        const float y = dl.read (2.0f + phase * window) * g1 + dl.read (2.0f + p2 * window) * g2;
        return lp2.process (lp1.process (y));
    }
};

// ---------------------------------------------------------------- Ghost
// Tracks the played pitch (zero crossings of a low-passed copy) and adds a sine at an interval of it,
// *before* the preamp so it intermodulates in the clippers. Amplitude follows the playing envelope.
struct GhostTracker
{
    double sr = 44100.0;
    Biquad lp, hp;
    float last = 0.0f, period = 0.0f, freq = 110.0f, smoothF = 110.0f, oscPh = 0.0f, env = 0.0f, envRel = 0.0f;
    int sinceCross = 0;
    bool armed = true;

    void prepare (double s)
    {
        sr = s;
        lp.lowpass (900.0, 0.707, sr);
        hp.highpass (60.0, 0.707, sr);
        envRel = std::exp (-1.0f / (float) (0.12 * sr));
        reset();
    }
    void reset() { lp.reset(); hp.reset(); last = 0; sinceCross = 0; oscPh = 0; env = 0; smoothF = freq = 110.0f; }

    // interval: semitones relative to the played note; returns the sine to add
    float process (float x, float amount, float interval)
    {
        const float f = lp.process (hp.process (x));
        const float a = std::abs (x);
        env = a > env ? a : a + envRel * (env - a);

        ++sinceCross;
        // hysteresis zero-crossing detector
        const float h = 0.08f * env + 1.0e-4f;
        if (armed && last <= -h && f > -h && f >= 0.0f)
        {
            if (sinceCross > (int) (sr / 1400.0) && sinceCross < (int) (sr / 50.0))
                freq = (float) sr / (float) sinceCross;
            sinceCross = 0;
            armed = false;
        }
        if (f < -h) armed = true;
        last = f;

        smoothF += (freq - smoothF) * 0.0025f; // glide - the ghost lags & slurs like a tracking synth
        const float target = smoothF * std::pow (2.0f, interval / 12.0f);
        oscPh += target / (float) sr;
        oscPh -= std::floor (oscPh);
        if (amount <= 0.0f) return 0.0f;
        return std::sin (twoPi * oscPh) * env * amount * 1.2f;
    }
};

// ---------------------------------------------------------------- Clock / mu-law
// Global sample-and-hold "clock" (no anti-aliasing: the aliasing is the point, like a pedal clock turned down).
// Lock snaps the clock to the nearest equal-tempered note so the aliasing is harmonically tied to the key.
struct Crusher
{
    double sr = 44100.0;
    float ph = 0.0f, held = 0.0f;
    OnePoleLP smooth;

    void prepare (double s) { sr = s; smooth.setCutoff (16000.0f, sr); reset(); }
    void reset() { ph = 0.0f; held = 0.0f; smooth.reset(); }

    static float muLaw (float x, float bits)
    {
        constexpr float mu = 255.0f;
        const float s = x < 0 ? -1.0f : 1.0f;
        float c = s * std::log1p (mu * std::min (1.0f, std::abs (x))) / std::log1p (mu);
        const float q = std::pow (2.0f, bits - 1.0f);
        c = std::floor (c * q) / q + 0.5f / q; // truncating quantiser (mid-tread offset)
        const float ac = std::abs (c);
        return (c < 0 ? -1.0f : 1.0f) * (std::pow (1.0f + mu, ac) - 1.0f) / mu;
    }

    float process (float x, float clock01, bool lock, float crush01)
    {
        if (clock01 > 0.001f)
        {
            float f = 48000.0f * std::pow (2.0f, -clock01 * 5.5f); // 48k .. ~1.06k
            if (lock)
            {
                const float n = std::round (12.0f * std::log2 (f / 440.0f));
                f = 440.0f * std::pow (2.0f, n / 12.0f);
            }
            ph += f / (float) sr;
            if (ph >= 1.0f) { ph -= std::floor (ph); held = x; }
            x = held;
        }
        if (crush01 > 0.001f)
        {
            const float bits = 12.0f - crush01 * 9.0f; // 12 .. 3 bits through a G.711 compander
            const float y = muLaw (x, bits);
            x = x * (1.0f - juce::jmin (1.0f, crush01 * 3.0f)) + y * juce::jmin (1.0f, crush01 * 3.0f);
        }
        return x;
    }
};

// ---------------------------------------------------------------- Env stutter micro-looper
// Always recording. When the playing envelope crosses the threshold, the current slice is captured and
// repeated for as long as you keep playing hard; dropping below lets the live signal through again.
struct Stutter
{
    std::vector<float> buf[2];
    int write = 0, size = 0;
    int sliceStart = 0, sliceLen = 4800, readPos = 0;
    bool looping = false;
    float env = 0.0f, envRel = 0.0f, xfade = 0.0f;
    double sr = 44100.0;

    void prepare (double s)
    {
        sr = s;
        size = (int) (sr * 2.5);
        buf[0].assign ((size_t) size, 0.0f);
        buf[1].assign ((size_t) size, 0.0f);
        envRel = std::exp (-1.0f / (float) (0.08 * sr));
        reset();
    }
    void reset() { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); write = 0; looping = false; env = 0; xfade = 0; }

    void process (float& l, float& r, float mix, float slice01, float sens01)
    {
        buf[0][(size_t) write] = l;
        buf[1][(size_t) write] = r;
        const float a = 0.5f * (std::abs (l) + std::abs (r));
        env = a > env ? a : a + envRel * (env - a);

        if (mix > 0.001f)
        {
            const float thresh = juce::Decibels::decibelsToGain (-12.0f - sens01 * 42.0f);
            if (! looping && env > thresh)
            {
                looping = true;
                sliceLen = juce::jlimit (64, size - 2, (int) (sr * (0.012 + slice01 * slice01 * 0.9)));
                sliceStart = (write - sliceLen + size) % size;
                readPos = 0;
            }
            else if (looping && env < thresh * 0.5f)
                looping = false;
        }
        else looping = false;

        xfade += ((looping ? 1.0f : 0.0f) - xfade) * 0.004f;

        if (xfade > 0.0005f)
        {
            const int idx = (sliceStart + readPos) % size;
            // short fades at slice edges to avoid clicks
            const int edge = juce::jmin (96, sliceLen / 4);
            float g = 1.0f;
            if (readPos < edge) g = (float) readPos / (float) edge;
            else if (readPos > sliceLen - edge) g = (float) (sliceLen - readPos) / (float) edge;
            const float sl = buf[0][(size_t) idx] * g, sr_ = buf[1][(size_t) idx] * g;
            if (++readPos >= sliceLen) readPos = 0;
            const float m = xfade * mix;
            l = l * (1.0f - m) + sl * m;
            r = r * (1.0f - m) + sr_ * m;
        }
        write = (write + 1) % size;
    }
};

// ---------------------------------------------------------------- Lo-fi gated plate
// Dattorro plate (J. AES 1997), lengths scaled from its 29761 Hz design rate, tank truncated to 16 bits
// (Quadraverb / RMX16 grain, ~18 kHz band-limit). Gated reverb the Townhouse way: compress the room hard,
// then gate it keyed from the dry signal with a hold and a fast release.
struct GatedPlate
{
    struct AP
    {
        DelayLine d; float g = 0.5f; int len = 100;
        void prepare (int n, float gain) { len = n; g = gain; d.prepare (n + 40); }
        float process (float x, float mod = 0.0f)
        {
            const float del = d.read ((float) len + mod);
            const float v = x + g * del;     // Dattorro sign convention: x - g*del is also common
            d.push (v);
            return del - g * v;
        }
        void reset() { d.reset(); }
    };

    double sr = 44100.0;
    float scale = 1.0f;
    OnePoleLP bw, damp1, damp2, outLP, outLP2;
    AP in1, in2, in3, in4, tankAP1, tankAP2, tankAP3, tankAP4;
    DelayLine pre, d1, d2, d3, d4;
    int l1 = 4453, l2 = 3720, l3 = 4217, l4 = 3163;
    float fb1 = 0.0f, fb2 = 0.0f, lfo = 0.0f;
    // gate / comp
    float compEnv = 0.0f, keyEnv = 0.0f, holdCount = 0.0f, gateG = 0.0f;
    float cAtt = 0, cRel = 0, kRel = 0, gAtt = 0, gRel = 0;

    static float q16 (float x) { return std::floor (x * 32768.0f) / 32768.0f; } // truncation, not rounding

    int S (int n) const { return juce::jmax (1, (int) std::round (n * scale)); }

    void prepare (double s)
    {
        sr = s;
        scale = (float) (sr / 29761.0);
        bw.setCutoff (9000.0f, sr);
        outLP.setCutoff (16000.0f, sr); outLP2.setCutoff (16000.0f, sr);
        in1.prepare (S (142), 0.75f); in2.prepare (S (107), 0.75f);
        in3.prepare (S (379), 0.625f); in4.prepare (S (277), 0.625f);
        tankAP1.prepare (S (672), -0.70f); tankAP2.prepare (S (1800), 0.50f);
        tankAP3.prepare (S (908), -0.70f); tankAP4.prepare (S (2656), 0.50f);
        l1 = S (4453); l2 = S (3720); l3 = S (4217); l4 = S (3163);
        d1.prepare (l1 + 8); d2.prepare (l2 + 8); d3.prepare (l3 + 8); d4.prepare (l4 + 8);
        pre.prepare ((int) (sr * 0.05));
        cAtt = std::exp (-1.0f / (float) (0.001 * sr));
        cRel = std::exp (-1.0f / (float) (0.07 * sr));
        kRel = std::exp (-1.0f / (float) (0.02 * sr));
        gAtt = std::exp (-1.0f / (float) (0.0015 * sr));
        gRel = std::exp (-1.0f / (float) (0.012 * sr));
        reset();
    }
    void reset()
    {
        for (auto* a : { &in1, &in2, &in3, &in4, &tankAP1, &tankAP2, &tankAP3, &tankAP4 }) a->reset();
        for (auto* d : { &pre, &d1, &d2, &d3, &d4 }) d->reset();
        bw.reset(); damp1.reset(); damp2.reset(); outLP.reset(); outLP2.reset();
        fb1 = fb2 = lfo = compEnv = keyEnv = holdCount = gateG = 0.0f;
    }

    // decay01: size/decay, gate01: 0 = no gate, otherwise hold 120..520 ms. key = dry input.
    void process (float x, float key, float decay01, float gate01, float& outL, float& outR)
    {
        const float decay = 0.25f + decay01 * 0.6f;
        const float dampF = 2500.0f + (1.0f - decay01) * 6000.0f;
        damp1.setCutoff (dampF, sr); damp2.setCutoff (dampF, sr);

        lfo += 0.9f / (float) sr; if (lfo >= 1.0f) lfo -= 1.0f;
        const float exc = 16.0f * scale * std::sin (twoPi * lfo);

        pre.push (x);
        float v = bw.process (pre.read (S (300)));
        v = in4.process (in3.process (in2.process (in1.process (v))));

        // tank half A
        float a = tankAP1.process (v + fb2 * decay, exc);
        d1.push (q16 (a));
        float a2 = damp1.process (d1.read ((float) l1)) * decay;
        a2 = tankAP2.process (a2);
        d2.push (q16 (a2));
        // tank half B
        float b = tankAP3.process (v + fb1 * decay, -exc);
        d3.push (q16 (b));
        float b2 = damp2.process (d3.read ((float) l3)) * decay;
        b2 = tankAP4.process (b2);
        d4.push (q16 (b2));

        fb1 = d2.read ((float) l2);
        fb2 = d4.read ((float) l4);

        // output taps (Dattorro table, scaled)
        float L = d3.read ((float) S (266)) + d3.read ((float) S (2974)) - tankAP4.d.read ((float) S (1913))
                + d4.read ((float) S (1996)) - d1.read ((float) S (1990)) - tankAP2.d.read ((float) S (187)) - d2.read ((float) S (1066));
        float R = d1.read ((float) S (353)) + d1.read ((float) S (3627)) - tankAP2.d.read ((float) S (1228))
                + d2.read ((float) S (2673)) - d3.read ((float) S (2111)) - tankAP4.d.read ((float) S (335)) - d4.read ((float) S (121));
        L *= 0.6f; R *= 0.6f;

        if (gate01 > 0.001f)
        {
            // heavy compression of the room (>10:1)
            const float lvl = 0.5f * (std::abs (L) + std::abs (R));
            compEnv = lvl > compEnv ? lvl + cAtt * (compEnv - lvl) : lvl + cRel * (compEnv - lvl);
            const float thr = 0.02f;
            const float cg = compEnv > thr ? std::pow (thr / compEnv, 0.9f) * 2.5f : 2.5f;
            L *= cg; R *= cg;

            // gate keyed from dry, hold then a fast chop
            const float k = std::abs (key);
            keyEnv = k > keyEnv ? k : k + kRel * (keyEnv - k);
            if (keyEnv > 0.03f) holdCount = (float) sr * (0.12f + gate01 * 0.4f);
            else holdCount = juce::jmax (0.0f, holdCount - 1.0f);
            const float target = holdCount > 0.0f ? 1.0f : 0.0f;
            gateG = target + (target > gateG ? gAtt : gRel) * (gateG - target);
            L *= gateG; R *= gateG;
        }
        outL = outLP.process (L);
        outR = outLP2.process (R);
    }
};
} // namespace pw
