#pragma once
// Blue Room - a port of Sebastian Blue's Music 220A final project "Blue Room, Live"
// (ccrma.stanford.edu/~seb/220a/fp/live.html) into the plugin.
//
// The original is a live splicing partner: it listens, cuts your playing into note-sized
// grains at spectral-flux onsets, sorts them by pitch class, and an improvising "mind"
// decides how to play them back (hold a note as a cloud, shatter attacks into splinters,
// retrace your playing, echo a phrase, answer with something old, or lay out).
// Every reuse wears a grain: duller, wobblier, hissier, with dropouts.
// Grains fade with raised-cosine curves, scatter in stereo, and feed a noise-impulse room,
// an octave-up shimmer room and an occasional octave-down ghost.
// Constants below are taken from the original live.js wherever it defines them.

#include <JuceHeader.h>
#include <array>
#include <vector>
#include <atomic>
#include "DSP.h"

#ifdef BR_PROFILE
#include <chrono>
struct BRProf { static inline double t[6] {}; static void reset() { for (auto& x : t) x = 0; } };
struct BRScope { int k; std::chrono::steady_clock::time_point a = std::chrono::steady_clock::now();
                 ~BRScope() { BRProf::t[k] += std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - a).count(); } };
#define BR_CAT2(a, b) a##b
#define BR_CAT(a, b) BR_CAT2(a, b)
#define BR_T(k) BRScope BR_CAT(brs_, __LINE__) { k }
#else
#define BR_T(k)
#endif

namespace pw
{
// ======================================================================= the ear
struct BRUnit
{
    int id = 0;
    int64_t start = 0, end = 0;
    float dur = 0, peak = -120, loud = 0, bright = 0, attack = 0;
    float chroma[12] {};
    int phrase = 0;
    float wear = 0;
    int used = 0;
    double lastUsed = -1e9;
};

class BlueEar
{
public:
    static constexpr int maxUnits = 1024;

    void prepare (double sampleRate, double maxSeconds)
    {
        sr = sampleRate;
        cap = (int64_t) std::min (sr * maxSeconds, 20.0e6);
        ring.assign ((size_t) cap, 0.0f);
        hop = 512 * juce::jmax (1, (int) std::round (sr / 48000.0));
        memLen = cap;
        for (int i = 0; i < 1024; ++i) ws[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / 1023.0f);
        wl.resize (8192);
        for (int i = 0; i < 8192; ++i) wl[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / 8191.0f);
        bufS.assign (2048, 0.0f);
        bufL.assign (16384, 0.0f);
        binPc.assign (4097, -1);
        binW.assign (4097, 0.0f);
        for (int i = 1; i < 4097; ++i)
        {
            const double h = i * sr / 8192.0, r = 69.0 + 12.0 * std::log2 (h / 440.0);
            const int nn = (int) std::round (r);
            const double a = std::abs (r - nn);
            if (h >= 60 && h <= 2100)
            {
                binPc[(size_t) i] = ((nn % 12) + 12) % 12;
                binW[(size_t) i] = (float) (std::pow (std::cos (juce::MathConstants<double>::pi * a), 2.0) * (h < 1000 ? 1.0 : 0.6));
            }
        }
        reset();
    }

    void reset()
    {
        std::fill (ring.begin(), ring.end(), 0.0f);
        written = 0; since = 0; frames = 0;
        prevLog.fill (0.0f); fluxHist.fill (0.0f); fluxN = 0; fluxW = 0;
        noise = -70; rmsDb = -120; gate = -58; ref = -120; flux = 0; centroid = 0;
        sounding = false; lastSound = 0; lastOnset = -(int64_t) 1e9; prevAbove = false;
        open = false; nUnits = 0; unitW = 0; nextId = 1; phraseId = 0; phraseEnded = true;
        endedPhrase = 0; endedAt = 0; std::fill (chroma, chroma + 12, 0.0f);
        onsetTimes.fill (-1e9); onsetW = 0;
    }

    void setMemorySeconds (double s) { memLen = std::min (cap, (int64_t) (s * sr)); }

    void push (float x)
    {
        ring[(size_t) (written % cap)] = x;
        ++written;
        if (++since >= hop) { since = 0; analyse(); }
    }

    // Hermite read at a fractional absolute sample index
    float read (double idx) const
    {
        const int64_t i1 = (int64_t) std::floor (idx);
        const float f = (float) (idx - (double) i1);
        auto at = [this] (int64_t k) { return (k < 0 || k >= written || k < written - cap) ? 0.0f : ring[(size_t) (k % cap)]; };
        const float y0 = at (i1 - 1), y1 = at (i1), y2 = at (i1 + 1), y3 = at (i1 + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    bool alive (const BRUnit& u) const { return u.start > written - memLen + (int64_t) (sr * 0.25); }
    double time() const { return (double) written / sr; }

    int numUnits() const { return nUnits; }
    BRUnit& unit (int k) { return units[(size_t) ((unitW - nUnits + k + maxUnits) % maxUnits)]; } // 0 = oldest

    int countOnsetsSince (double t) const
    {
        int c = 0;
        for (double o : onsetTimes) if (o >= t) ++c;
        return c;
    }

    double sr = 44100.0;
    int64_t written = 0, cap = 1, memLen = 1;
    float noise = -70, rmsDb = -120, gate = -58, ref = -120, flux = 0, centroid = 0, sens = 1.15f;
    bool sounding = false;
    int64_t lastSound = 0, lastOnset = 0;
    float chroma[12] {};
    int phraseId = 0, endedPhrase = 0;
    double endedAt = 0;
    bool phraseEnded = true;

private:
    void analyse()
    {
        BR_T (0);
        const int64_t e = written;
        if (e < 8192) return;
        ++frames;
        double s = 0;
        for (int u = 0; u < 1024; ++u)
        {
            const float m = ring[(size_t) ((e - 1024 + u) % cap)];
            s += (double) m * m;
            bufS[(size_t) u] = m * ws[(size_t) u];
        }
        std::fill (bufS.begin() + 1024, bufS.end(), 0.0f);
        const float i = 10.0f * (float) std::log10 (s / 1024.0 + 1e-12);
        fftS.performFrequencyOnlyForwardTransform (bufS.data());
        float h = 0, r = 0, nsum = 0;
        for (int u = 1; u <= 512; ++u)
        {
            const float m = bufS[(size_t) u];
            const float w = std::log1p (m * 4.0f), y = w - prevLog[(size_t) u];
            if (y > 0) h += y;
            prevLog[(size_t) u] = w;
            r += (float) u * m; nsum += m;
        }
        h /= 512.0f;
        flux = h; rmsDb = i;
        centroid = nsum > 0 ? (r / nsum) * (float) sr / 1024.0f : 0.0f;
        noise = i < noise ? noise + (i - noise) * 0.3f : noise + (i - noise) * 2.0e-4f;
        ref = std::max (i, (ref < -119 ? i : ref) - 0.004f);
        noise = std::max (noise, -90.0f);
        gate = juce::jlimit (-60.0f, std::max (-60.0f, std::min (-36.0f, ref - 32.0f)), noise + 9.0f);
        sounding = i > gate;
        if (sounding) lastSound = e;
        if (frames % 4 == 0) harmony();

        fluxHist[(size_t) fluxW] = h; fluxW = (fluxW + 1) % 43; fluxN = std::min (43, fluxN + 1);
        float o = 0; for (int k = 0; k < fluxN; ++k) o += fluxHist[(size_t) k]; o /= (float) fluxN;
        float l = 0; for (int k = 0; k < fluxN; ++k) l += (fluxHist[(size_t) k] - o) * (fluxHist[(size_t) k] - o);
        l = std::sqrt (l / (float) fluxN);
        const float threshold = o + sens * l + 0.008f;
        const bool c = h > threshold && sounding;
        if (c && ! prevAbove && e - lastOnset > (int64_t) (sr * 0.07)) onset (e, h / threshold);
        prevAbove = c;

        if (open)
        {
            cur.peak = std::max (cur.peak, i);
            centSum += centroid; ++centN;
            if (e - cur.start > (int64_t) (sr * 2.5) || e - lastSound > (int64_t) (sr * 0.15)) close (e);
        }
        if (! phraseEnded && (e - lastSound > (int64_t) (sr * 0.45) || e - lastOnset > (int64_t) (sr * 0.62)))
        {
            phraseEnded = true; endedPhrase = phraseId; endedAt = time();
        }
        if (frames % 94 == 0)
            while (nUnits > 0 && ! alive (unit (0))) --nUnits;
    }

    void harmony()
    {
        BR_T (1);
        for (int n = 0; n < 8192; ++n) bufL[(size_t) n] = ring[(size_t) ((written - 8192 + n) % cap)] * wl[(size_t) n];
        std::fill (bufL.begin() + 8192, bufL.end(), 0.0f);
        fftL.performFrequencyOnlyForwardTransform (bufL.data());
        float ch[12] {};
        for (int n = 2; n < 4095; ++n)
        {
            const float a = bufL[(size_t) n];
            if (a <= bufL[(size_t) n - 1] || a < bufL[(size_t) n + 1]) continue;
            if (binPc[(size_t) n] >= 0) ch[binPc[(size_t) n]] += a * binW[(size_t) n];
        }
        normalise (ch);
        std::copy (ch, ch + 12, chroma);
        if (open && sounding) for (int n = 0; n < 12; ++n) cur.chroma[n] += chroma[n];
    }

    void onset (int64_t e, float strength)
    {
        if (! phraseEnded && e - phraseStart > (int64_t) (sr * 5.5))
        {
            if (open) close (e - 256);
            phraseEnded = true; endedPhrase = phraseId; endedAt = time();
        }
        if (phraseEnded || e - lastOnset > (int64_t) (sr * 1.3)) { ++phraseId; phraseEnded = false; phraseStart = e; }
        lastOnset = e;
        onsetTimes[(size_t) onsetW] = (double) e / sr; onsetW = (onsetW + 1) % (int) onsetTimes.size();
        if (open) close (e - 256);
        open = true;
        cur = BRUnit();
        cur.start = std::max<int64_t> (0, e - 256);
        cur.attack = strength;
        cur.phrase = phraseId;
        centSum = 0; centN = 0;
    }

    void close (int64_t e)
    {
        if (! open) return;
        open = false;
        const float s = (float) ((double) (e - cur.start) / sr);
        float tot = 0; for (float c : cur.chroma) tot += c;
        if (s < 0.05f || cur.peak < gate || tot <= 0) return;
        BRUnit u = cur;
        u.id = nextId++;
        u.end = e; u.dur = s;
        normalise (u.chroma);
        const float rc = centN > 0 ? centSum / (float) centN : 0.0f;
        u.loud = juce::jlimit (0.0f, 1.0f, (u.peak - ref + 30.0f) / 30.0f);
        u.attack = juce::jlimit (0.0f, 1.0f, cur.attack / 3.0f);
        u.bright = juce::jlimit (0.0f, 1.0f, std::log2 (std::max (rc, 100.0f) / 200.0f) / 5.0f);
        units[(size_t) unitW] = u;
        unitW = (unitW + 1) % maxUnits;
        nUnits = std::min (maxUnits, nUnits + 1);
    }

    static void normalise (float* v)
    {
        float s = 0; for (int i = 0; i < 12; ++i) s += v[i] * v[i];
        s = std::sqrt (s);
        if (s > 0) for (int i = 0; i < 12; ++i) v[i] /= s;
    }

    std::vector<float> ring;
    int hop = 512, since = 0, frames = 0;
    juce::dsp::FFT fftS { 10 }, fftL { 13 };
    std::array<float, 1024> ws {};
    std::vector<float> wl, bufS, bufL, binW;
    std::vector<int> binPc;
    std::array<float, 513> prevLog {};
    std::array<float, 43> fluxHist {};
    int fluxN = 0, fluxW = 0;
    bool prevAbove = false, open = false;
    BRUnit cur;
    float centSum = 0; int centN = 0;
    int64_t phraseStart = 0;
    std::array<BRUnit, maxUnits> units;
    int nUnits = 0, unitW = 0, nextId = 1;
    std::array<double, 64> onsetTimes {};
    int onsetW = 0;
};

// convolution reverb run at half rate (the original's rooms are dark noise impulses, so
// nothing above ~10 kHz is lost) - a quarter of the cost of a full-rate convolution
// Small fixed-capacity list for the audio thread (never allocates).
template <typename T, int N>
struct FixedVec
{
    std::array<T, N> a {}; int n = 0;
    void push_back (const T& v) { if (n < N) a[(size_t) n++] = v; }
    int size() const { return n; }
    bool empty() const { return n == 0; }
    T* begin() { return a.data(); } T* end() { return a.data() + n; }
    const T* begin() const { return a.data(); } const T* end() const { return a.data() + n; }
    T& operator[] (int i) { return a[(size_t) i]; } const T& operator[] (int i) const { return a[(size_t) i]; }
    T& front() { return a[0]; } T& back() { return a[(size_t) n - 1]; }
    const T* front_ptr() const { return a.data(); }
};

// Uniformly partitioned stereo convolution (512-sample partitions, 512 samples latency)
// whose frequency-domain work is spread evenly across every sample it is fed.
// juce::dsp::Convolution does all of a partition's work in the one callback that completes it,
// which is harmless at a 1024-sample playback buffer but blows a 64-sample live buffer's deadline.
struct SpreadConv
{
    static constexpr int B = 512, N = 1024, K = N / 2 + 1;
    juce::dsp::FFT fft { 10 };
    int P = 1, pos = 0, done = 1, newest = 0;
    float scale = 1.0f;
    std::vector<float> hRe[2], hIm[2], xRe[2], xIm[2], aRe[2], aIm[2], in[2], prev[2], out[2], work;

    void prepare (const juce::AudioBuffer<float>& ir)
    {
        const int L = ir.getNumSamples();
        P = juce::jmax (1, (L + B - 1) / B);
        work.assign (2 * N, 0.0f);
        work[0] = 1.0f;
        fft.performRealOnlyForwardTransform (work.data(), true);
        mirror();
        fft.performRealOnlyInverseTransform (work.data());
        scale = std::abs (work[0]) > 1e-9f ? 1.0f / work[0] : 1.0f;
        for (int c = 0; c < 2; ++c)
        {
            const int sc = juce::jmin (c, ir.getNumChannels() - 1);
            hRe[c].assign ((size_t) (P * K), 0.0f); hIm[c] = hRe[c];
            xRe[c] = hRe[c]; xIm[c] = hRe[c];
            aRe[c].assign ((size_t) K, 0.0f); aIm[c] = aRe[c];
            in[c].assign ((size_t) B, 0.0f); prev[c] = in[c]; out[c] = in[c];
            for (int p = 0; p < P; ++p)
            {
                std::fill (work.begin(), work.end(), 0.0f);
                for (int t = 0; t < B && p * B + t < L; ++t) work[(size_t) t] = ir.getSample (sc, p * B + t);
                fft.performRealOnlyForwardTransform (work.data(), true);
                for (int k = 0; k < K; ++k) { hRe[c][(size_t) (p * K + k)] = work[(size_t) (2 * k)]; hIm[c][(size_t) (p * K + k)] = work[(size_t) (2 * k + 1)]; }
            }
        }
        pos = 0; done = 1; newest = 0;
    }

    void process (float* l, float* r, int m)
    {
        float* io[2] = { l, r };
        int i = 0;
        while (i < m)
        {
            const int c = juce::jmin (m - i, B - pos);
            for (int ch = 0; ch < 2; ++ch)
                for (int t = 0; t < c; ++t)
                {
                    const float x = io[ch][i + t];
                    io[ch][i + t] = out[ch][(size_t) (pos + t)];
                    in[ch][(size_t) (pos + t)] = x;
                }
            pos += c; i += c;
            accumulate (1 + (int) ((int64_t) (P - 1) * pos / B));
            if (pos == B) boundary();
        }
    }

private:
    void mirror()
    {
        for (int k = K; k < N; ++k) { work[(size_t) (2 * k)] = work[(size_t) (2 * (N - k))]; work[(size_t) (2 * k + 1)] = -work[(size_t) (2 * (N - k) + 1)]; }
    }

    // add partitions [done, upTo) of the next output block: X_{j+1-k} * H_k
    void accumulate (int upTo)
    {
        upTo = juce::jmin (upTo, P);
        for (; done < upTo; ++done)
        {
            const int slot = (newest + 1 - done + P) % P;
            for (int ch = 0; ch < 2; ++ch)
            {
                const float* hr = hRe[ch].data() + done * K; const float* hi = hIm[ch].data() + done * K;
                const float* xr = xRe[ch].data() + slot * K; const float* xi = xIm[ch].data() + slot * K;
                float* ar = aRe[ch].data(); float* ai = aIm[ch].data();
                for (int k = 0; k < K; ++k)
                {
                    ar[k] += xr[k] * hr[k] - xi[k] * hi[k];
                    ai[k] += xr[k] * hi[k] + xi[k] * hr[k];
                }
            }
        }
    }

    void boundary()
    {
        accumulate (P);
        newest = (newest + 1) % P;
        for (int ch = 0; ch < 2; ++ch)
        {
            std::copy (prev[ch].begin(), prev[ch].end(), work.begin());
            std::copy (in[ch].begin(), in[ch].end(), work.begin() + B);
            std::fill (work.begin() + N, work.end(), 0.0f);
            fft.performRealOnlyForwardTransform (work.data(), true);
            float* xr = xRe[ch].data() + newest * K; float* xi = xIm[ch].data() + newest * K;
            const float* hr = hRe[ch].data(); const float* hi = hIm[ch].data();
            for (int k = 0; k < K; ++k)
            {
                xr[k] = work[(size_t) (2 * k)]; xi[k] = work[(size_t) (2 * k + 1)];
                work[(size_t) (2 * k)]     = aRe[ch][(size_t) k] + xr[k] * hr[k] - xi[k] * hi[k];
                work[(size_t) (2 * k + 1)] = aIm[ch][(size_t) k] + xr[k] * hi[k] + xi[k] * hr[k];
            }
            mirror();
            fft.performRealOnlyInverseTransform (work.data());
            for (int t = 0; t < B; ++t) out[ch][(size_t) t] = work[(size_t) (B + t)] * scale;
            prev[ch].swap (in[ch]);
            std::fill (aRe[ch].begin(), aRe[ch].end(), 0.0f); std::fill (aIm[ch].begin(), aIm[ch].end(), 0.0f);
        }
        pos = 0; done = 1;
    }
};

struct HalfRateConv
{
    SpreadConv conv; // 512 half-rate samples latency (~21 ms pre-delay), same as before
    Biquad aa[2][2], ai[2][2];
    std::vector<float> d[2];
    int phase = 0;

    void prepare (double sr, int blockSize, juce::AudioBuffer<float>&& ir)
    {
        const int half = blockSize / 2 + 2;
        d[0].assign ((size_t) half, 0.0f); d[1].assign ((size_t) half, 0.0f);
        // decimate the impulse too (it is noise; plain picking every other sample keeps its envelope)
        juce::AudioBuffer<float> h (2, ir.getNumSamples() / 2);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < h.getNumSamples(); ++i) h.setSample (c, i, ir.getSample (c, 2 * i));
        // same normalisation juce::dsp::Convolution applied (Normalise::yes)
        float mx = 0.0f;
        for (int c = 0; c < 2; ++c) { float s = 0.0f; for (int i = 0; i < h.getNumSamples(); ++i) s += h.getSample (c, i) * h.getSample (c, i); mx = juce::jmax (mx, s); }
        if (mx >= 1e-8f) h.applyGain (0.125f / std::sqrt (mx));
        conv.prepare (h);
        for (int c = 0; c < 2; ++c)
        {
            aa[c][0].lowpass (0.2 * sr, 0.5412, sr); aa[c][1].lowpass (0.2 * sr, 1.3066, sr);
            ai[c][0] = aa[c][0]; ai[c][1] = aa[c][1];
            for (auto* b : { &aa[c][0], &aa[c][1], &ai[c][0], &ai[c][1] }) b->reset();
        }
        phase = 0;
    }

    void process (float* l, float* r, int n)
    {
        float* io[2] = { l, r };
        int m = 0, ph = phase;
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                const float y = aa[c][1].process (aa[c][0].process (io[c][i]));
                if (ph == 0 && m < (int) d[c].size()) d[c][(size_t) m] = y;
            }
            if (ph == 0) ++m;
            ph ^= 1;
        }
        m = juce::jmin (m, (int) d[0].size());
        if (m > 0) conv.process (d[0].data(), d[1].data(), m);
        int j = 0; ph = phase;
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                const float x = ph == 0 && j < m ? d[c][(size_t) j] * 2.0f : 0.0f;
                io[c][i] = ai[c][1].process (ai[c][0].process (x));
            }
            if (ph == 0) ++j;
            ph ^= 1;
        }
        phase = ph;
    }
};

// ======================================================================= the voice + mind
class BlueRoom
{
public:
    enum Kind { Listen, Hold, Shatter, Retrace, Echo, Answer, Rest };

    struct Settings
    {
        float nerve = 0.65f, volume = 0.8f, space = 1.0f, shimmer = 0.5f, octaves = 0.22f, soft = 1.0f, wearRate = 1.0f;
        float stutter = 0, reverse = 0, drunk = 0, dive = 0, crush = 0, ring = 0;
        double memory = 60.0;
    };

    // ---- for the UI (lock-free, visuals only)
    struct Event { float pan = 0, wear = 0, len = 0, shift = 0; int kind = 0; bool rev = false; };
    std::array<Event, 128> events {};
    std::atomic<int> eventW { 0 };
    std::atomic<int> intentKind { 0 }, intentSerial { 0 }, poolSize { 0 }, liveGrains { 0 };
    std::atomic<float> intentAgo { 0 }, intentShift { 0 }, level { 0 };

    void prepare (double sampleRate, int blockSize)
    {
        sr = sampleRate;
        ear.prepare (sr, 180.0);
        busL.assign ((size_t) blockSize, 0.0f); busR = busL; shL = busL; shR = busL; wetL = busL; wetR = busL;
        toneCoef = 1.0f - std::exp (-1.0f / (0.35f * (float) sr)); wetCoef = 1.0f - std::exp (-1.0f / (0.5f * (float) sr));
        room.prepare (sr, blockSize, impulse (4.6, 0.5, 11));
        shimRoom.prepare (sr, blockSize, impulse (7.5, 0.75, 23));
        shimHi.highpass (700.0, 0.707, sr); shimHi2 = shimHi;
        for (auto& g : grains) g.active = false;
        intent = {}; hasIntent = false;
        toneF = 2600; toneTarget = 2600; wet = 0.3f; wetTarget = 0.3f;
        limEnv = 0; masterG = 0.8f; panicT = -1;
        smChroma.fill (0.0f);
        energy = energySlow = 0; history.fill (-1);
        lastRest = 0;
        updateTone();
    }

    void panic()
    {
        for (auto& g : grains) g.active = false;
        hasIntent = false;
        panicT = 0;
    }

    // listen to one sample of the source
    void listen (float x) { ear.push (x); }

    // render a block of grains (stereo, added into outL/outR)
    void render (float* outL, float* outR, int n, const Settings& s)
    {
        if ((int) busL.size() < n)
        {
            const int cap = (int) busL.size();
            for (int o = 0; cap > 0 && o < n; o += cap) render (outL + o, outR + o, juce::jmin (cap, n - o), s);
            return;
        }
        st = s;
        ear.setMemorySeconds (s.memory);
        std::fill (busL.begin(), busL.begin() + n, 0.0f); std::fill (busR.begin(), busR.begin() + n, 0.0f);
        std::fill (shL.begin(), shL.begin() + n, 0.0f); std::fill (shR.begin(), shR.begin() + n, 0.0f);

        const double now = ear.time();
        think (now, (double) n / sr);

        // ---- grains
        int live = 0;
        { BR_T (3);
        for (auto& g : grains)
            if (g.active) { ++live; runGrain (g, n); } }
        liveGrains.store (live);

        // ---- bus: crush -> ring -> tone -> dry + room; shimmer -> HP -> long room
        const float crush = s.crush, ringAmt = s.ring;
        const float q = std::pow (2.0f, 16.0f - crush * 14.0f), hk = 1.0f + crush * 6.0f, th = std::tanh (hk);
        const float ringInc = (float) (ringF / sr);
        for (int i = 0; i < n; ++i)
        {
            float l = busL[(size_t) i], r = busR[(size_t) i];
            if (crush > 0.001f)
            {
                l = std::round (std::tanh (juce::jlimit (-1.0f, 1.0f, l) * hk) / th * q) / q;
                r = std::round (std::tanh (juce::jlimit (-1.0f, 1.0f, r) * hk) / th * q) / q;
            }
            if (ringAmt > 0.001f)
            {
                ringPh += ringInc; if (ringPh >= 1.0f) ringPh -= 1.0f;
                const float o = std::sin (juce::MathConstants<float>::twoPi * ringPh) * ringAmt * 1.4f;
                l = l * (1.0f - ringAmt) + l * o;
                r = r * (1.0f - ringAmt) + r * o;
            }
            toneF += (toneTarget - toneF) * toneCoef;
            wet += (wetTarget - wet) * wetCoef;
            if ((i & 31) == 0) updateTone();
            busL[(size_t) i] = toneL.process (l);
            busR[(size_t) i] = toneR.process (r);
            shL[(size_t) i] = shimHi.process (shL[(size_t) i]);
            shR[(size_t) i] = shimHi2.process (shR[(size_t) i]);
        }
        // room send (copies so the dry stays)
        std::copy (busL.begin(), busL.begin() + n, wetL.begin());
        std::copy (busR.begin(), busR.begin() + n, wetR.begin());
        { BR_T (5);
        room.process (wetL.data(), wetR.data(), n);
        shimRoom.process (shL.data(), shR.data(), n); }

        // ---- master + limiter (threshold -10 dB, 12:1, 3 ms / 200 ms)
        const float aA = 1.0f - std::exp (-1.0f / (0.003f * (float) sr)), aR = 1.0f - std::exp (-1.0f / (0.2f * (float) sr));
        float pk = 0;
        for (int i = 0; i < n; ++i)
        {
            float target = s.volume;
            if (panicT >= 0)
            {
                const double pt = panicT / sr;
                target = pt < 0.03 ? s.volume * (float) (1.0 - pt / 0.03) : pt < 2.5 ? 0.0f : pt < 3.0 ? s.volume * (float) ((pt - 2.5) / 0.5) : s.volume;
                if (++panicT > (int64_t) (3.0 * sr)) panicT = -1;
            }
            masterG += (target - masterG) * 0.002f;
            const float mg = masterG * makeup;
            float l = (busL[(size_t) i] * (1.0f - wet * 0.5f) + wetL[(size_t) i] * wet * roomGain + shL[(size_t) i] * shimGain) * mg;
            float r = (busR[(size_t) i] * (1.0f - wet * 0.5f) + wetR[(size_t) i] * wet * roomGain + shR[(size_t) i] * shimGain) * mg;
            const float lev = std::max (std::abs (l), std::abs (r));
            const float db = juce::Decibels::gainToDecibels (lev, -120.0f);
            const float over = std::max (0.0f, db + 10.0f);
            const float red = over * (1.0f - 1.0f / 12.0f);
            limEnv += (red - limEnv) * (red > limEnv ? aA : aR);
            const float gr = juce::Decibels::decibelsToGain (-limEnv);
            l *= gr; r *= gr;
            if (! std::isfinite (l) || ! std::isfinite (r)) { l = r = 0; }
            outL[i] += l; outR[i] += r;
            pk = std::max (pk, std::abs (l));
        }
        level.store (std::max (pk, level.load() * 0.9f));
        poolSize.store (usableCount);
    }

    BlueEar ear;

private:
    // ------------------------------------------------------------ grains
    struct Grain
    {
        bool active = false;
        int64_t uStart = 0; int uLen = 0;
        bool reverse = false;
        double pos = 0, rate = 1;
        int delay = 0, n = 0, len = 0, att = 0, rel = 0;
        float gain = 0, gl = 0, gr = 0;
        bool shim = false;
        // wear
        bool worn = false; Biquad lp; float det0 = 0, det1 = 0, hiss = 0, hissLp = 0;
        int dropAt = -1, dropDown = 0, dropHold = 0, dropUp = 0; float dropLevel = 1;
        // dive
        bool dive = false; float diveFrom = 0.2f;
        float ringHz = 0;
        juce::Random rng;
    };

    void runGrain (Grain& g, int nBlock)
    {
        for (int i = 0; i < nBlock; ++i)
        {
            if (g.delay > 0) { --g.delay; continue; }
            if (g.n == 0 && g.ringHz > 0) ringF = g.ringHz;
            if (g.n >= g.len) { g.active = false; return; }
            const float t = (float) g.n / (float) g.len;
            double rate = g.rate;
            if (g.worn) rate *= std::pow (2.0, (g.det0 + (g.det1 - g.det0) * t) / 1200.0);
            if (g.dive && t > g.diveFrom) rate *= std::pow (0.08, (t - g.diveFrom) / (1.0 - g.diveFrom));
            if (g.pos >= g.uLen - 2 || g.pos < 0) { g.active = false; return; }
            const double fwd = g.reverse ? (double) (g.uLen - 1) - g.pos : g.pos;
            float x = ear.read ((double) g.uStart + fwd);
            g.pos += rate;

            // envelope: raised-cosine in, hold, raised-cosine out
            float env = 1.0f;
            if (g.n < g.att) env = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) g.n / (float) std::max (1, g.att));
            const int relStart = g.len - g.rel;
            if (g.n >= relStart) env *= 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (g.n - relStart) / (float) std::max (1, g.rel));
            if (g.dropAt >= 0)
            {
                const int k = g.n - g.dropAt;
                if (k >= 0)
                {
                    float d = 1.0f;
                    if (k < g.dropDown) d = 1.0f + (g.dropLevel - 1.0f) * (float) k / (float) g.dropDown;
                    else if (k < g.dropDown + g.dropHold) d = g.dropLevel;
                    else if (k < g.dropDown + g.dropHold + g.dropUp) d = g.dropLevel + (1.0f - g.dropLevel) * (float) (k - g.dropDown - g.dropHold) / (float) g.dropUp;
                    env *= d;
                }
            }
            if (g.worn)
            {
                x = g.lp.process (x);
                if (g.hiss > 0)
                {
                    const float rr = g.rng.nextFloat() * 2.0f - 1.0f;
                    g.hissLp += (rr - g.hissLp) * 0.35f;
                    x += ((rr - g.hissLp) * 0.5f + (g.rng.nextFloat() < 4.0e-4f ? (g.rng.nextFloat() - 0.5f) * 3.0f : 0.0f)) * g.hiss / std::max (1.0e-4f, g.gain);
                }
            }
            const float y = x * env * g.gain;
            if (g.shim) { shL[(size_t) i] += y * g.gl; shR[(size_t) i] += y * g.gr; }
            else        { busL[(size_t) i] += y * g.gl; busR[(size_t) i] += y * g.gr; }
            ++g.n;
        }
    }

    Grain* freeGrain()
    {
        for (auto& g : grains) if (! g.active) return &g;
        return nullptr;
    }

    static void panGains (float pan, float& l, float& r)
    {
        // equal-power, like a StereoPannerNode on a mono source
        const float p = (juce::jlimit (-1.0f, 1.0f, pan) + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
        l = std::cos (p); r = std::sin (p);
    }

    struct GrainOpts
    {
        double when = 0, offset = 0, len = 0.3, rate = 1;
        float gain = 1, pan = 0, attack = 0.006f, release = 0.05f, shift = 0;
        bool reverse = false, echo = false;
        int kind = Listen;
    };

    // a ghost copy (shimmer octave-up / octave-down) - no wear, raw buffer
    void ghost (const BRUnit& u, bool reverse, double when, double offset, double len, double rate, float lvl, float pan, bool toShim, float slow)
    {
        const double g = ((double) u.dur - offset) / rate;
        const double uu = std::min (len, g);
        if (uu < 0.04 || lvl <= 0.001f) return;
        auto* gr = freeGrain();
        if (! gr) return;
        *gr = Grain();
        gr->active = true;
        gr->uStart = u.start; gr->uLen = (int) (u.end - u.start);
        gr->reverse = reverse;
        gr->pos = offset * sr; gr->rate = rate;
        gr->delay = std::max (0, (int) std::round ((when - ear.time()) * sr));
        gr->len = (int) (uu * sr);
        gr->att = std::max (1, (int) (uu * slow * sr));
        gr->rel = std::max (1, (int) (uu * (1.0 - slow) * 0.9 * sr));
        gr->gain = lvl;
        panGains (pan, gr->gl, gr->gr);
        gr->shim = toShim;
    }

    // the grain() of the original, with the damage row applied
    bool grain (BRUnit& u, GrainOpts o)
    {
        if (! ear.alive (u)) return false;
        if (! o.echo)
        {
            if (rnd() < st.reverse) o.reverse = ! o.reverse;
            if (st.drunk > 0) o.rate *= std::pow (2.0, (rnd() * 2.0 - 1.0) * st.drunk);
            if (st.ring > 0) pendingRing = 60.0f + (float) (rnd() * rnd()) * 1400.0f * (0.3f + st.ring);
            if (rnd() < st.stutter * 0.8f && o.len > 0.06)
            {
                const int d = 3 + (int) std::floor (rnd() * (3.0 + st.stutter * 9.0));
                const double b = std::min (o.len, 0.03 + rnd() * 0.09);
                bool any = false;
                for (int a = 0; a < d; ++a)
                {
                    GrainOpts e = o;
                    e.when = o.when + a * b; e.len = b * (1.0 - (double) a / d * 0.5);
                    e.attack = 0.004f; e.release = (float) b * 0.4f; e.echo = true;
                    any = grain (u, e) || any;
                }
                wearOut (u, o);
                return any;
            }
        }
        const double k = (double) u.dur - o.offset;
        double len = std::min (o.len, k / o.rate);
        if (len < 0.02) return false;
        double att = std::min (std::max ((double) o.attack, std::min (0.025 * st.soft, len * 0.4)), len * 0.5);
        double rel = std::min (std::max ((double) o.release, std::min (0.11 * st.soft, len * 0.55)), len - att - 0.003);
        const float T = juce::jlimit (0.3f, 4.0f, std::pow (10.0f, (-20.0f - u.peak) / 20.0f));
        const float x = o.gain * T;
        const float L = u.wear;

        auto* g = freeGrain();
        if (! g) return false;
        *g = Grain();
        g->rng.setSeed ((juce::int64) (rnd() * 1.0e9));
        g->active = true;
        g->uStart = u.start; g->uLen = (int) (u.end - u.start);
        g->reverse = o.reverse;
        g->pos = o.offset * sr; g->rate = o.rate;
        g->delay = std::max (0, (int) std::round ((o.when - ear.time()) * sr));
        g->len = (int) (len * sr);
        g->att = std::max (1, (int) (att * sr));
        g->rel = std::max (1, (int) (rel * sr));
        g->gain = x;
        panGains (o.pan, g->gl, g->gr);
        g->ringHz = pendingRing; pendingRing = 0;
        if (L > 0.04f)
        {
            g->worn = true;
            g->lp.lowpass (17000.0 * std::pow (1.0 - L, 2.4) + 1100.0, 0.7 + L * 1.6, sr);
            const float b = ((float) rnd() - 0.5f) * L * 36.0f;
            g->det0 = b; g->det1 = -b * 0.6f;
            if (L > 0.15f) g->hiss = x * L * L * 0.12f;
        }
        const double p = len - att - rel;
        if (L > 0.3f && p > 0.13 && rnd() < L * 0.5f)
        {
            g->dropAt = (int) ((att + rnd() * (p - 0.08)) * sr);
            g->dropLevel = 1.0f - L * 0.5f;
            g->dropDown = (int) (0.015 * sr);
            g->dropHold = (int) ((0.01 + rnd() * 0.04) * sr);
            g->dropUp = (int) (0.09 * sr);
        }
        if (rnd() < st.dive) { g->dive = true; g->diveFrom = 0.2f; }

        if (st.shimmer > 0 && len > 0.05 && L < 0.8f)
            ghost (u, o.reverse, o.when, o.offset, len, o.rate * 2.0, x * st.shimmer * (o.kind == Shatter ? 0.5f : 1.0f), -o.pan * 0.8f, true, 0.4f);
        if (st.octaves > 0 && len > 0.15 && o.kind != Shatter && rnd() < st.octaves)
            ghost (u, o.reverse, o.when, o.offset, len, o.rate * 0.5, x * 0.45f, o.pan * 0.5f, false, 0.3f);

        if (! o.echo) wearOut (u, o);
        const int w = eventW.load (std::memory_order_relaxed);
        events[(size_t) (w % (int) events.size())] = { o.pan, L, (float) len, o.shift, o.kind, o.reverse };
        eventW.store (w + 1, std::memory_order_release);
        return true;
    }

    void wearOut (BRUnit& u, const GrainOpts& o)
    {
        const float inc = o.kind == Hold ? 0.006f : o.kind == Shatter ? 0.02f : o.len > 0.25 ? 0.08f : 0.03f;
        u.wear = std::min (1.0f, u.wear + inc * st.wearRate);
        u.used++; u.lastUsed = ear.time();
    }

    // ------------------------------------------------------------ the mind
    struct Item { int unitId; double at; GrainOpts o; };
    struct Intent
    {
        int kind = Listen;
        double started = 0, until = 0, next = 0, reanchor = 0;
        int anchorId = -1; float anchorShift = 0, pan = 0;
        int curId = -1; float shift = 0;
        FixedVec<Item, 12> items; int itemIdx = 0; double t0 = 0;
    };

    BRUnit* byId (int id)
    {
        for (int k = ear.numUnits() - 1; k >= 0; --k)
            if (ear.unit (k).id == id) return &ear.unit (k);
        return nullptr;
    }

    float fit (const BRUnit& u, int shift) const
    {
        float d = 0;
        for (int i = 0; i < 12; ++i) d += u.chroma[i] * smChroma[(size_t) (((i + shift) % 12 + 12) % 12)];
        return d;
    }

    struct Pick { BRUnit* u = nullptr; int shift = 0; float score = -1e9f; };
    Pick pick (std::initializer_list<int> shifts, float loud, float bright, float attackW, float durTarget, float wh, float wa, double minAge = 0.35)
    {
        Pick best;
        const double now = ear.time();
        for (int k = 0; k < ear.numUnits(); ++k)
        {
            auto& u = ear.unit (k);
            if (! ear.alive (u) || u.dur < 0.05f) continue;
            if (now - (double) u.end / sr < minAge) continue;
            const float base = -std::abs (u.loud - loud) * 0.3f - std::abs (u.bright - bright) * 0.2f + u.attack * attackW * 0.2f * wa
                               - std::abs (std::log2 (std::max (0.05f, u.dur) / durTarget)) * 0.12f
                               - u.wear * 0.6f - (float) std::exp (-(now - u.lastUsed) / 8.0) * 0.3f + (float) rnd() * 0.12f;
            int si = 0;
            for (int s : shifts)
            {
                const float sc = base + fit (u, s) * wh - std::abs ((float) s) * 0.004f - (si++ > 0 ? 0.02f : 0.0f);
                if (sc > best.score) { best.score = sc; best.u = &u; best.shift = s; }
            }
        }
        return best;
    }

    void commit (Intent it, double now, double unitTime, float shift)
    {
        it.started = now;
        if (it.next < now) it.next = now + 0.03;
        intent = std::move (it);
        hasIntent = true;
        for (size_t i = history.size() - 1; i > 0; --i) history[i] = history[i - 1];
        history[0] = intent.kind;
        if (intent.kind == Rest) lastRest = now;
        static const float tones[7][2] = { { 2600, 0.45f }, { 1900, 0.72f }, { 4200, 0.62f }, { 4600, 0.44f }, { 3200, 0.62f }, { 4200, 0.48f }, { 2600, 0.58f } };
        toneTarget = tones[intent.kind][0];
        wetTarget = juce::jlimit (0.0f, 0.92f, tones[intent.kind][1] * st.space * 1.1f + 0.12f);
        intentKind.store (intent.kind);
        intentAgo.store (unitTime >= 0 ? (float) (now - unitTime) : -1.0f);
        intentShift.store (shift);
        intentSerial.fetch_add (1);
    }

    FixedVec<Item, 12> itemsFor (const FixedVec<BRUnit*, 12>& us, int shift, float gain, bool rev, double spacing)
    {
        FixedVec<Item, 12> out;
        if (us.empty()) return out;
        const double a = std::pow (2.0, shift / 12.0);
        const auto o0 = us[0]->start; const auto l = us[us.size() - 1]->end;
        for (int k = 0; k < us.size(); ++k)
        {
            auto* g = us[k];
            Item it;
            it.unitId = g->id;
            it.at = spacing > 0 ? (double) k * spacing : rev ? (double) (l - g->end) / sr / a : (double) (g->start - o0) / sr / a;
            it.o.len = std::min ((double) g->dur / a, 1.8) + 0.28;
            it.o.rate = a; it.o.gain = gain; it.o.reverse = rev; it.o.shift = (float) shift;
            it.o.pan = -0.25f + 0.5f * (us.size() > 1 ? (float) k / (float) (us.size() - 1) : 0.5f);
            it.o.attack = rev ? 0.08f : 0.03f; it.o.release = 0.32f;
            out.push_back (it);
        }
        if (rev) std::reverse (out.begin(), out.end());
        return out;
    }

    void think (double now, double blockDur)
    {
        BR_T (2);
        // listen: smoothed chroma, energy, density
        if (ear.sounding) for (int i = 0; i < 12; ++i) smChroma[(size_t) i] += (ear.chroma[i] - smChroma[(size_t) i]) * 0.02f;
        const float e = juce::jlimit (0.0f, 1.0f, (ear.rmsDb - ear.ref + 30.0f) / 30.0f) * (ear.sounding ? 1.0f : 0.0f);
        energy += (e - energy) * (float) std::min (1.0, blockDur / 0.4);
        energySlow += (e - energySlow) * (float) std::min (1.0, blockDur / 3.0);
        const float density = (float) ear.countOnsetsSince (now - 3.0) / 3.0f;
        const bool playing = (double) (ear.written - ear.lastOnset) / sr < 1.2;
        usableCount = 0;
        for (int k = 0; k < ear.numUnits(); ++k) if (ear.alive (ear.unit (k))) ++usableCount;

        const double horizon = now + blockDur;
        bool expired = ! hasIntent || now >= intent.until;
        if (hasIntent && ! intent.items.empty() && intent.itemIdx >= intent.items.size() && now > intent.until) expired = true;
        if (hasIntent && intent.kind == Listen && usableCount > 0) expired = true;
        if (expired) decide (now, playing, density);
        if (! hasIntent) return;

        auto& t = intent;
        const float h = st.nerve;
        if (t.kind == Hold)
        {
            if (t.anchorId < 0 || now > t.reanchor || byId (t.anchorId) == nullptr)
            {
                auto p = pick ({ 0, 12, -12, 7, -5 }, energy, 0.4f, 0.0f, 0.9f, 1.4f, 0.0f);
                if (! p.u) { t.until = now; return; }
                t.anchorId = p.u->id; t.anchorShift = (float) p.shift;
                t.reanchor = now + 2.0 + rnd() * 1.8;
                if (t.next < now) t.next = now + 0.02;
                announce (Hold, now, (double) p.u->start / sr, (float) p.shift);
            }
            while (t.next < horizon)
            {
                auto* u = byId (t.anchorId);
                if (! u) break;
                const double nn = 0.28 + rnd() * 0.35, a = std::pow (2.0, t.anchorShift / 12.0) * (1.0 + (rnd() - 0.5) * 0.008);
                const double o = std::min (0.1, u->dur * 0.25), l = std::max (0.0, u->dur - o - nn * a);
                GrainOpts g; g.when = t.next; g.offset = o + rnd() * l; g.len = nn; g.rate = a;
                g.gain = 0.2f * (1.0f + 0.4f * energySlow); g.pan = (float) (rnd() - 0.5) * 1.3f;
                g.attack = (float) nn * 0.45f; g.release = (float) nn * 0.5f; g.kind = Hold; g.shift = t.anchorShift;
                grain (*u, g);
                t.next += 0.07 + rnd() * 0.07;
            }
        }
        else if (t.kind == Retrace)
        {
            while (t.next < horizon)
            {
                BRUnit* cur = t.curId >= 0 ? byId (t.curId) : nullptr;
                BRUnit* nx = nullptr;
                bool splice = false;
                if (cur)
                    for (int k = 0; k < ear.numUnits() - 1; ++k)
                        if (ear.unit (k).id == cur->id) { nx = &ear.unit (k + 1); break; }
                if (nx && (double) (ear.written - nx->end) / sr < 0.4) nx = nullptr; // don't run into the present
                if (! nx || fit (*nx, (int) t.shift) < 0.45f * (0.6f + h) - 0.05f || rnd() < 0.06)
                {
                    auto p = pick ({ 0, 2, -2, 1, -1, 5, -5 }, energy, 0.5f, 0.3f, 0.5f, 1.2f, 0.5f, 1.0);
                    if (! p.u) { t.until = now; break; }
                    nx = p.u; t.shift = (float) p.shift; splice = true;
                    announce (Retrace, now, (double) nx->start / sr, t.shift);
                }
                const double a = std::pow (2.0, t.shift / 12.0);
                const double gap = cur && ! splice ? juce::jlimit (0.0, 0.5, (double) (nx->start - cur->end) / sr) : 0.0;
                const double c = std::max (t.next, now);
                GrainOpts g; g.when = c; g.len = std::min ((double) nx->dur / a, 2.0) + 0.2; g.rate = a; g.gain = 0.62f;
                g.pan = t.pan; g.attack = splice ? 0.02f : 0.035f; g.release = 0.22f; g.kind = Retrace; g.shift = t.shift;
                grain (*nx, g);
                t.curId = nx->id;
                t.next = c + std::max (0.05, nx->dur / a + gap / a - 0.02);
            }
        }
        else if (t.kind == Shatter)
        {
            while (t.next < horizon)
            {
                auto p = pick ({ 12, 0, 12, 7, 19 }, energy, 0.65f, 0.95f, 0.18f, 1.3f, 1.2f);
                if (! p.u) break;
                const double r = 0.09 + rnd() * 0.16;
                GrainOpts g; g.when = t.next; g.len = r; g.rate = std::pow (2.0, p.shift / 12.0); g.gain = 0.3f;
                g.pan = (float) (rnd() * 2 - 1) * 0.95f; g.attack = 0.014f; g.release = (float) r * 0.6f;
                g.kind = Shatter; g.shift = (float) p.shift; g.reverse = rnd() < 0.15;
                grain (*p.u, g);
                t.next += std::max (0.08, 0.34 - density * 0.018 - energy * 0.09) * (0.55 + rnd() * 0.9);
            }
        }
        else if (! t.items.empty())
        {
            while (t.itemIdx < t.items.size() && t.t0 + t.items[t.itemIdx].at < horizon)
            {
                auto it = t.items[t.itemIdx++];
                if (auto* u = byId (it.unitId))
                {
                    it.o.when = std::max (now, t.t0 + it.at); it.o.kind = t.kind;
                    grain (*u, it.o);
                }
            }
        }
    }

    void announce (int kind, double now, double unitTime, float shift)
    {
        intentKind.store (kind);
        intentAgo.store ((float) (now - unitTime));
        intentShift.store (shift);
        intentSerial.fetch_add (1);
    }

    void decide (double now, bool playing, float density)
    {
        if (usableCount == 0)
        {
            Intent it; it.kind = Listen; it.until = now + 0.5;
            if (! hasIntent || intent.kind != Listen) commit (it, now, -1, 0); else intent.until = it.until;
            return;
        }
        const float h = st.nerve;
        const bool phraseFresh = ear.phraseEnded && now - ear.endedAt < 1.5 && ear.endedPhrase != lastEchoed;
        float sc[7] {};
        sc[Hold]    = playing ? 0.5f : 0.22f;
        sc[Shatter] = playing ? 0.15f + energy * 0.6f + std::min (0.3f, density * 0.05f) : 0.0f;
        sc[Retrace] = usableCount >= 12 ? 0.42f : 0.0f;
        sc[Echo]    = phraseFresh ? 0.75f : 0.0f;
        sc[Answer]  = usableCount >= 8 ? (playing ? 0.28f : 0.55f) : 0.0f;
        sc[Rest]    = 0.1f + (1.0f - h) * 0.45f + (energy > 0.75f && density > 4 ? 0.3f : 0.0f) + (now - lastRest > 25 ? 0.12f : 0.0f);
        const int last = hasIntent ? intent.kind : -1;
        for (int o = Hold; o <= Rest; ++o)
        {
            if (o != Rest) sc[o] *= 0.6f + 0.7f * h;
            if (o == last) sc[o] -= o == Shatter ? 0.45f : 0.3f;
            int c = 0; for (int k : history) if (k == o) ++c;
            sc[o] -= 0.08f * (float) c;
            sc[o] += (float) rnd() * 0.07f;
        }
        int order[6] = { Hold, Shatter, Retrace, Echo, Answer, Rest };
        std::sort (order, order + 6, [&] (int a, int b) { return sc[a] > sc[b]; });
        for (int o : order)
        {
            if (sc[o] <= 0.0f && o != Rest) continue;
            Intent it; it.kind = o;
            if (o == Hold)    { it.until = now + 3.5 + rnd() * 4; commit (it, now, -1, 0); return; }
            if (o == Shatter) { it.until = now + 2 + rnd() * 3; commit (it, now, -1, 0); return; }
            if (o == Retrace) { it.until = now + 6 + rnd() * 7; it.pan = (float) (rnd() - 0.5) * 0.6f; commit (it, now, -1, 0); return; }
            if (o == Rest)    { it.until = now + 1.5 + rnd() * 3.5; commit (it, now, -1, 0); return; }
            if (o == Echo || o == Answer)
            {
                int ph = -1;
                if (o == Echo) ph = ear.endedPhrase;
                else
                {
                    // an older phrase, at least 8 s back, that fits the harmony
                    float best = -1e9f;
                    for (int k = 0; k < ear.numUnits(); ++k)
                    {
                        auto& u = ear.unit (k);
                        if (! ear.alive (u) || now - (double) u.end / sr < 8.0) continue;
                        const float s = fit (u, 0) + (float) rnd() * 0.3f - u.wear * 0.4f;
                        if (s > best) { best = s; ph = u.phrase; }
                    }
                }
                FixedVec<BRUnit*, 12> us;
                for (int k = 0; k < ear.numUnits() && us.size() < 12; ++k)
                    if (ear.unit (k).phrase == ph && ear.alive (ear.unit (k))) us.push_back (&ear.unit (k));
                if (us.empty()) continue;
                int shift = 0;
                if (o == Answer)
                {
                    float bs = -1e9f;
                    for (int s : { 0, 5, 7, -5, 12, -12 })
                    {
                        float f = 0; for (auto* u : us) f += fit (*u, s);
                        f -= std::abs ((float) s) * 0.01f;
                        if (f > bs) { bs = f; shift = s; }
                    }
                }
                double spacing = 0;
                if (o == Echo && us.size() > 1)
                {
                    FixedVec<double, 12> iois;
                    for (int k = 1; k < us.size(); ++k) iois.push_back ((double) (us[k]->start - us[k - 1]->start) / sr);
                    std::nth_element (iois.begin(), iois.begin() + iois.size() / 2, iois.end());
                    spacing = juce::jlimit (0.12, 0.7, iois[iois.size() / 2] * 1.2);
                }
                const bool rev = o == Answer && rnd() < 0.2;
                it.items = itemsFor (us, shift, o == Echo ? 0.5f : 0.55f, rev, spacing);
                it.t0 = now + 0.08 + (o == Echo ? spacing : 0.0);
                double end = 0; for (auto& i : it.items) end = std::max (end, i.at + i.o.len);
                it.until = it.t0 + end + 0.25;
                if (o == Echo) lastEchoed = ph;
                commit (it, now, (double) us.front()->start / sr, (float) shift);
                return;
            }
        }
    }

    void updateTone()
    {
        toneL.lowpass (toneF, 0.5, sr); toneR.lowpass (toneF, 0.5, sr);
        // copy coefficients only would be nicer; Biquad keeps state across redesigns
    }

    juce::AudioBuffer<float> impulse (double secs, double colour, int seed)
    {
        const int len = (int) std::round (sr * secs);
        juce::AudioBuffer<float> b (2, len);
        juce::Random r (seed);
        for (int c = 0; c < 2; ++c)
        {
            auto* d = b.getWritePointer (c);
            double a = 0;
            for (int o = 0; o < len; ++o)
            {
                a += (r.nextDouble() * 2 - 1 - a) * (colour - 0.4 * o / len);
                d[o] = (float) (a * std::pow (1.0 - (double) o / len, 2.6) * (o < sr * 0.012 ? o / (sr * 0.012) : 1.0));
            }
        }
        return b;
    }

    double rnd() { return rng.nextDouble(); }

    double sr = 44100.0;
    Settings st;
    std::array<Grain, 96> grains;
    std::vector<float> busL, busR, shL, shR, wetL = std::vector<float> (8192), wetR = std::vector<float> (8192);
    HalfRateConv room, shimRoom;
    Biquad toneL, toneR, shimHi, shimHi2;
    float toneF = 2600, toneTarget = 2600, wet = 0.3f, wetTarget = 0.3f;
    float toneCoef = 0.00006f, wetCoef = 0.00005f;
    float roomGain = 0.5f, shimGain = 0.35f, makeup = 2.5f;
    float ringF = 220, ringPh = 0, pendingRing = 0;
    float limEnv = 0, masterG = 0.8f;
    int64_t panicT = -1;
    Intent intent; bool hasIntent = false;
    std::array<float, 12> smChroma {};
    float energy = 0, energySlow = 0;
    std::array<int, 8> history {};
    double lastRest = 0;
    int lastEchoed = -1, usableCount = 0;
    juce::Random rng { 220 };
};
} // namespace pw
