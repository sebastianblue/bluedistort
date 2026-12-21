// Buffering: a perceptual-codec degrader.
//
// The signal goes through a real transform codec loop, the way MP3/AAC/Opus-style
// encoders work, and then through a simulated network:
//
//   sine-windowed MDCT (50% overlap, TDAC)
//   -> Bark-band energies, spreading function -> masking threshold per band
//   -> bit-rate loop: one global step size is raised until the frame fits its bit
//      budget (the "inner loop" of an MP3 encoder), carried over frame to frame
//   -> uniform quantizer with a dead zone (holes = the swirly "birdies")
//   -> bandwidth limit that follows the bit rate, like low-rate encoders
//   -> mode: Standard (what's kept), Inverse (only what was thrown away),
//      Jitter (coefficients leak into their neighbours, like a drifting clock)
//   -> Gilbert-Elliott packet channel (bursty loss) with three concealment styles
//   -> IMDCT and overlap-add.
#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include <complex>
#include <vector>

namespace buf
{

constexpr int kSizes = 5;       // hop sizes 2048 .. 128 at 48 kHz (scaled with sample rate)
constexpr int kSpec  = 48;      // display bands
constexpr int kHist  = 64;      // packet history cells

struct Settings
{
    float loss = 0.5f, speed = 0.5f, weight = 0.0f, bandwidth = 20000.0f, lowcut = 20.0f;
    float packets = 0.0f, burst = 0.3f;
    int mode = 0;               // 0 standard, 1 inverse, 2 jitter
    int pmode = 0;              // 0 drop, 1 repeat, 2 conceal
    bool freeze = false;
};

inline float kbpsForLoss (float loss)
{
    // 0 -> 320 kbps (transparent), 0.5 -> ~70 kbps, 1 -> 6 kbps
    const float l = juce::jlimit (0.0f, 1.0f, loss);
    return 6.0f + 314.0f * std::pow (1.0f - l, 2.2f);
}

inline float autoCutoff (float kbps)
{
    // the lowpass encoders pick for a given rate: 128k ~16k, 64k ~11k, 32k ~7.8k, 8k ~4.3k
    return 1500.0f + 14500.0f * std::pow (juce::jmin (1.0f, kbps / 128.0f), 0.6f)
         + (kbps > 128.0f ? 4000.0f * juce::jmin (1.0f, (kbps - 128.0f) / 128.0f) : 0.0f);
}

struct Rng
{
    uint32_t s = 0x9e3779b9u;
    inline uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    inline float uni() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }
    inline float bip() { return uni() * 2.0f - 1.0f; }
};

// ---------------------------------------------------------------- MDCT via one 2N complex FFT
struct Mdct
{
    using C = std::complex<float>;
    int N = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<C> pre, post, ipre, ipost, a, b;
    std::vector<float> win;

    void init (int n)
    {
        N = n;
        const int M = 2 * N;
        fft = std::make_unique<juce::dsp::FFT> ((int) std::lround (std::log2 ((double) M)));
        win.resize ((size_t) M); pre.resize ((size_t) M); ipost.resize ((size_t) M);
        post.resize ((size_t) N); ipre.resize ((size_t) M);
        a.resize ((size_t) M); b.resize ((size_t) M);
        const double pi = juce::MathConstants<double>::pi, n0 = 0.5 + N / 2.0;
        for (int i = 0; i < M; ++i)
        {
            win[(size_t) i]   = (float) std::sin (pi * (i + 0.5) / M);
            pre[(size_t) i]   = (C) std::polar (1.0, -pi * i / M);
            ipost[(size_t) i] = (C) std::polar (1.0, pi * (i + n0) / M);
        }
        for (int k = 0; k < N; ++k)
        {
            post[(size_t) k] = (C) std::polar (1.0, -pi * n0 * (k + 0.5) / N);
            ipre[(size_t) k] = (C) std::polar (1.0, pi * n0 * k / N);
        }
    }

    // x: 2N samples (unwindowed) -> X: N coefficients
    void forward (const float* x, float* X)
    {
        const int M = 2 * N;
        for (int i = 0; i < M; ++i) a[(size_t) i] = x[i] * win[(size_t) i] * pre[(size_t) i];
        fft->perform (a.data(), b.data(), false);
        for (int k = 0; k < N; ++k) X[k] = (b[(size_t) k] * post[(size_t) k]).real();
    }

    // X: N coefficients -> y: 2N windowed samples, ready to overlap-add
    void inverse (const float* X, float* y)
    {
        const int M = 2 * N;
        for (int k = 0; k < N; ++k) a[(size_t) k] = X[k] * ipre[(size_t) k];
        for (int k = N; k < M; ++k) a[(size_t) k] = 0.0f;
        fft->perform (a.data(), b.data(), true);      // JUCE scales the inverse by 1/M
        // y = (2/N) * sum  ->  (2M/N) * Re(...) = 4 * Re(...)   (sine window, TDAC)
        for (int i = 0; i < M; ++i) y[i] = 4.0f * (b[(size_t) i] * ipost[(size_t) i]).real() * win[(size_t) i];
    }
};

// ---------------------------------------------------------------- one frame size, its bands and masking
struct Layout
{
    Mdct mdct;
    int N = 0;
    std::vector<int> lo, hi;            // bin range per band
    std::vector<float> z;               // band centre in Bark
    std::vector<float> spread;          // nb x nb linear spreading
    std::vector<int> specLo, specHi;    // bins per display band
    int nb = 0;

    static float bark (double f) { return (float) (13.0 * std::atan (0.00076 * f) + 3.5 * std::atan ((f / 7500.0) * (f / 7500.0))); }

    void init (int n, double sr)
    {
        N = n; mdct.init (n);
        lo.clear(); hi.clear(); z.clear();
        int cur = -1;
        for (int k = 0; k < N; ++k)
        {
            const double f = (k + 0.5) * sr / (2.0 * N);
            const int b = (int) bark (f);
            if (b != cur) { lo.push_back (k); hi.push_back (k + 1); z.push_back (bark (f)); cur = b; }
            else hi.back() = k + 1;
        }
        nb = (int) lo.size();
        for (int b = 0; b < nb; ++b)
            z[(size_t) b] = bark ((0.5 * (lo[(size_t) b] + hi[(size_t) b])) * sr / (2.0 * N));
        spread.assign ((size_t) (nb * nb), 0.0f);
        for (int b = 0; b < nb; ++b)
            for (int j = 0; j < nb; ++j)
            {
                const float dz = z[(size_t) b] - z[(size_t) j];       // >0: b above the masker j
                const float dB = dz >= 0.0f ? -15.0f * dz : 27.0f * dz;
                spread[(size_t) (b * nb + j)] = std::pow (10.0f, dB / 10.0f);
            }
        specLo.resize (kSpec); specHi.resize (kSpec);
        for (int i = 0; i < kSpec; ++i)
        {
            const double f0 = 40.0 * std::pow (500.0, (double) i / kSpec), f1 = 40.0 * std::pow (500.0, (double) (i + 1) / kSpec);
            int k0 = (int) (f0 / (sr / (2.0 * N))), k1 = (int) (f1 / (sr / (2.0 * N)));
            k0 = juce::jlimit (0, N - 1, k0); k1 = juce::jlimit (k0 + 1, N, k1);
            specLo[(size_t) i] = k0; specHi[(size_t) i] = k1;
        }
    }
};

// ---------------------------------------------------------------- the codec + channel
class Codec
{
public:
    // meters for the UI (written once per frame)
    std::atomic<float> kbps { 0.0f }, cutoff { 20000.0f }, quality { 1.0f };
    std::atomic<int> lostPackets { 0 }, sentPackets { 0 }, frameN { 512 }, badRun { 0 };
    std::atomic<float> specKept[kSpec], specLost[kSpec];
    std::atomic<uint8_t> hist[kHist];
    std::atomic<int> histW { 0 };

    Codec()
    {
        for (auto& v : specKept) v.store (0.0f);
        for (auto& v : specLost) v.store (0.0f);
        for (auto& v : hist) v.store (0);
    }

    static int hopFor (int idx, double sr)
    {
        int base = 2048 >> idx;
        if (sr > 70000.0) base *= 2; else if (sr < 35000.0) base /= 2;
        return juce::jmax (64, base);
    }
    static int indexForSpeed (float speed) { return juce::jlimit (0, kSizes - 1, (int) std::lround (speed * (kSizes - 1))); }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int i = 0; i < kSizes; ++i) layouts[i].init (hopFor (i, sr), sr);
        const int maxN = hopFor (0, sr);
        for (auto* v : { &inL, &inR, &frL, &frR, &tailL, &tailR, &outL, &outR }) v->assign ((size_t) (2 * maxN), 0.0f);
        for (auto* v : { &XL, &XR, &QL, &QR, &YL, &YR, &goodL, &goodR, &frozenL, &frozenR, &theta })
            v->assign ((size_t) maxN, 0.0f);
        E.assign (64, 0.0f); T.assign (64, 0.0f); step.assign (64, 0.0f);
        cur = -1;
        switchTo (2);
    }

    int latency() const { return 2 * N; }
    int currentIndex() const { return cur; }
    float globalGain() const { return g; }

    void process (float* L, float* R, int n, const Settings& s)
    {
        const int want = indexForSpeed (s.speed);
        for (int i = 0; i < n; ++i)
        {
            inL[(size_t) (N + h)] = L[i];
            inR[(size_t) (N + h)] = R[i];
            L[i] = outL[(size_t) h];
            R[i] = outR[(size_t) h];
            if (++h == N)
            {
                frame (s);
                std::copy (inL.begin() + N, inL.begin() + 2 * N, inL.begin());
                std::copy (inR.begin() + N, inR.begin() + 2 * N, inR.begin());
                h = 0;
                if (want != cur) switchTo (want);
            }
        }
    }

private:
    double sr = 48000.0;
    Layout layouts[kSizes];
    int cur = -1, N = 512, h = 0;
    std::vector<float> inL, inR, frL, frR, tailL, tailR, outL, outR;
    std::vector<float> XL, XR, QL, QR, YL, YR, goodL, goodR, frozenL, frozenR, theta;
    std::vector<float> E, T, step;
    float g = 1.0f;
    Rng rng;
    // channel
    bool bad = false, wasFrozen = false;
    int frameInPacket = 0, run = 0, framesSinceGood = 0;
    float qualityAcc = 1.0f;

    void switchTo (int idx)
    {
        cur = idx; N = layouts[idx].N; h = 0;
        for (auto* v : { &inL, &inR, &tailL, &tailR, &outL, &outR }) std::fill (v->begin(), v->end(), 0.0f);
        for (auto* v : { &goodL, &goodR, &theta }) std::fill (v->begin(), v->end(), 0.0f);
        frameN.store (N);
        wasFrozen = false;
    }

    float countBits (const Layout& Lo, int kLo, int kHi, float gain)
    {
        float bits = 0.0f;
        for (int b = 0; b < Lo.nb; ++b)
        {
            const int a = juce::jmax (Lo.lo[(size_t) b], kLo), e = juce::jmin (Lo.hi[(size_t) b], kHi);
            if (a >= e) continue;
            const float inv = 1.0f / (step[(size_t) b] * gain);
            float bb = 0.0f; bool any = false;
            for (int k = a; k < e; ++k)
            {
                const float ql = std::abs (std::round (XL[(size_t) k] * inv));
                const float qr = std::abs (std::round (XR[(size_t) k] * inv));
                bb += ql > 0.0f ? 0.7f + 1.1f * std::log2 (ql + 1.0f) : 0.1f;   // ~entropy-coded
                bb += qr > 0.0f ? 0.7f + 1.1f * std::log2 (qr + 1.0f) : 0.1f;
                any = any || ql > 0.0f || qr > 0.0f;
            }
            bits += bb + (any ? 6.0f : 1.0f);           // scale factor per band
        }
        return bits + 8.0f;                             // frame header / side info
    }

    void frame (const Settings& s)
    {
        Layout& Lo = layouts[cur];
        const float norm = 2.0f / (float) N, denorm = 1.0f / norm;
        Lo.mdct.forward (inL.data(), XL.data());
        Lo.mdct.forward (inR.data(), XR.data());
        for (int k = 0; k < N; ++k) { XL[(size_t) k] *= norm; XR[(size_t) k] *= norm; }

        // ---- psychoacoustics: band energy -> spread -> masking threshold
        const int nb = Lo.nb;
        for (int b = 0; b < nb; ++b)
        {
            float e = 0.0f;
            for (int k = Lo.lo[(size_t) b]; k < Lo.hi[(size_t) b]; ++k) e += XL[(size_t) k] * XL[(size_t) k] + XR[(size_t) k] * XR[(size_t) k];
            E[(size_t) b] = e / (2.0f * (float) (Lo.hi[(size_t) b] - Lo.lo[(size_t) b]));
        }
        const float floorDb = -112.0f + 46.0f * juce::jmax (0.0f, s.loss);          // threshold in quiet rises with loss
        const float floorLin = std::pow (10.0f, floorDb / 10.0f);
        for (int b = 0; b < nb; ++b)
        {
            float sp = 0.0f;
            const float* row = &Lo.spread[(size_t) (b * nb)];
            for (int j = 0; j < nb; ++j) sp += E[(size_t) j] * row[j];
            // weighting: dark (-1) lets the highs go first, bright (+1) the lows
            const float lz = juce::jlimit (0.0f, 1.0f, s.loss);
            const float smr = 13.0f + 14.0f * (1.0f - lz) * (1.0f - lz) + s.weight * (Lo.z[(size_t) b] - 12.0f) * 1.1f;
            T[(size_t) b] = juce::jmax (floorLin, sp * std::pow (10.0f, -smr / 10.0f));
            step[(size_t) b] = std::sqrt (12.0f * T[(size_t) b]);   // quantization noise = threshold
        }

        // ---- bandwidth: the encoder's lowpass follows the rate; plus the user's limits
        const float targetK = kbpsForLoss (s.loss);
        const float fc = juce::jmin (s.bandwidth, autoCutoff (targetK), (float) (sr * 0.5));
        const float binHz = (float) (sr / (2.0 * N));
        const int kHi = juce::jlimit (1, N, (int) (fc / binHz));
        const int kLo = juce::jlimit (0, kHi - 1, (int) (s.lowcut / binHz));
        cutoff.store (fc);

        // ---- rate loop: one global gain on all step sizes until the frame fits
        // a real stream never gets less than its side info plus a little content
        const float budget = juce::jmax (targetK * 1000.0f * (float) N / (float) sr, 24.0f + (float) nb * 1.0f + 0.3f * (float) N);
        g = juce::jlimit (0.02f, 4000.0f, g);
        float bits = countBits (Lo, kLo, kHi, g);
        for (int it = 0; it < 14 && bits > budget && g < 4000.0f; ++it) { g *= 1.26f; bits = countBits (Lo, kLo, kHi, g); }
        for (int it = 0; it < 4 && bits < 0.7f * budget && g > 0.02f; ++it)
        {
            const float b2 = countBits (Lo, kLo, kHi, g * 0.85f);
            if (b2 > budget) break;
            g *= 0.85f; bits = b2;
        }

        // ---- quantize
        std::fill (QL.begin(), QL.begin() + N, 0.0f);
        std::fill (QR.begin(), QR.begin() + N, 0.0f);
        for (int b = 0; b < nb; ++b)
        {
            const int a = juce::jmax (Lo.lo[(size_t) b], kLo), e = juce::jmin (Lo.hi[(size_t) b], kHi);
            if (a >= e) continue;
            const float st = step[(size_t) b] * g, inv = 1.0f / st;
            for (int k = a; k < e; ++k)
            {
                QL[(size_t) k] = st * std::round (XL[(size_t) k] * inv);
                QR[(size_t) k] = st * std::round (XR[(size_t) k] * inv);
            }
        }

        if (s.loss < 0.0f)   // test hook: transform only, no quantization
        {
            std::copy (XL.begin(), XL.begin() + N, QL.begin());
            std::copy (XR.begin(), XR.begin() + N, QR.begin());
        }

        // ---- spectrum meter (kept vs thrown away), before the channel
        for (int i = 0; i < kSpec; ++i)
        {
            float kept = 0.0f, lost = 0.0f;
            for (int k = Lo.specLo[(size_t) i]; k < Lo.specHi[(size_t) i]; ++k)
            {
                kept += QL[(size_t) k] * QL[(size_t) k] + QR[(size_t) k] * QR[(size_t) k];
                const float dl = XL[(size_t) k] - QL[(size_t) k], dr = XR[(size_t) k] - QR[(size_t) k];
                lost += dl * dl + dr * dr;
            }
            const float nn = 1.0f / (float) juce::jmax (1, Lo.specHi[(size_t) i] - Lo.specLo[(size_t) i]);
            specKept[i].store (kept * nn, std::memory_order_relaxed);
            specLost[i].store (lost * nn, std::memory_order_relaxed);
        }

        // ---- mode
        if (s.mode == 1)
        {
            for (int k = 0; k < N; ++k) { YL[(size_t) k] = XL[(size_t) k] - QL[(size_t) k]; YR[(size_t) k] = XR[(size_t) k] - QR[(size_t) k]; }
        }
        else if (s.mode == 2)
        {
            // a drifting clock: each coefficient rotates into its neighbour by a slowly wandering angle
            const float amt = 0.15f + 0.85f * s.loss;
            for (int k = 0; k < N; ++k)
            {
                float& th = theta[(size_t) k];
                th = th * 0.96f + rng.bip() * 0.32f * amt;
                th = juce::jlimit (-1.4f, 1.4f, th);
            }
            for (int k = 0; k < N; ++k)
            {
                const float c = std::cos (theta[(size_t) k]), sn = std::sin (theta[(size_t) k]);
                const int k2 = k + 1 < N ? k + 1 : k - 1;
                YL[(size_t) k] = c * QL[(size_t) k] + sn * QL[(size_t) k2];
                YR[(size_t) k] = c * QR[(size_t) k] - sn * QR[(size_t) k2];
            }
        }
        else
        {
            std::copy (QL.begin(), QL.begin() + N, YL.begin());
            std::copy (QR.begin(), QR.begin() + N, YR.begin());
        }

        // ---- network: Gilbert-Elliott two-state channel, decided per ~20 ms packet
        const int framesPerPacket = juce::jmax (1, (int) std::lround (0.02 * sr / N));
        if (frameInPacket == 0)
        {
            const float P = juce::jlimit (0.0f, 0.9f, s.packets * 0.9f);
            const float meanBad = 1.0f + s.burst * 14.0f, r = 1.0f / meanBad;
            const float p = P <= 0.0f ? 0.0f : juce::jmin (1.0f, P * r / juce::jmax (0.05f, 1.0f - P));
            if (bad) { if (rng.uni() < r) bad = false; }
            else     { if (rng.uni() < p) bad = true; }
            run = bad ? run + 1 : 0;
            badRun.store (run);
            sentPackets.fetch_add (1);
            if (bad) lostPackets.fetch_add (1);
            const int w = histW.load();
            hist[w % kHist].store (bad ? 2 : 1);
            histW.store (w + 1);
            qualityAcc = qualityAcc * 0.92f + (bad ? 0.0f : 0.08f);
            quality.store (qualityAcc);
        }
        frameInPacket = (frameInPacket + 1) % framesPerPacket;

        if (bad)
        {
            ++framesSinceGood;
            if (s.pmode == 1)            // repeat: the same frame again -> buzz at the frame rate
            {
                std::copy (goodL.begin(), goodL.begin() + N, YL.begin());
                std::copy (goodR.begin(), goodR.begin() + N, YR.begin());
            }
            else if (s.pmode == 2)       // conceal: fade the last frame out with scrambled signs
            {
                const float d = std::pow (0.82f, (float) framesSinceGood);
                for (int k = 0; k < N; ++k)
                {
                    YL[(size_t) k] = goodL[(size_t) k] * d * (rng.next() & 1 ? 1.0f : -1.0f);
                    YR[(size_t) k] = goodR[(size_t) k] * d * (rng.next() & 1 ? 1.0f : -1.0f);
                }
            }
            else
            {
                std::fill (YL.begin(), YL.begin() + N, 0.0f);
                std::fill (YR.begin(), YR.begin() + N, 0.0f);
            }
        }
        else
        {
            framesSinceGood = 0;
            std::copy (YL.begin(), YL.begin() + N, goodL.begin());
            std::copy (YR.begin(), YR.begin() + N, goodR.begin());
        }

        // ---- freeze: hold the spectrum, re-roll the signs every frame so it drones instead of buzzing
        if (s.freeze)
        {
            if (! wasFrozen)
            {
                std::copy (YL.begin(), YL.begin() + N, frozenL.begin());
                std::copy (YR.begin(), YR.begin() + N, frozenR.begin());
                wasFrozen = true;
            }
            for (int k = 0; k < N; ++k)
            {
                YL[(size_t) k] = frozenL[(size_t) k] * (rng.next() & 1 ? 0.75f : -0.75f);
                YR[(size_t) k] = frozenR[(size_t) k] * (rng.next() & 1 ? 0.75f : -0.75f);
            }
        }
        else wasFrozen = false;

        kbps.store (bad ? 0.0f : juce::jmin (bits, budget) * (float) sr / (float) N / 1000.0f);

        // ---- decode
        for (int k = 0; k < N; ++k) { YL[(size_t) k] *= denorm; YR[(size_t) k] *= denorm; }
        Lo.mdct.inverse (YL.data(), frL.data());
        Lo.mdct.inverse (YR.data(), frR.data());
        for (int i = 0; i < N; ++i)
        {
            outL[(size_t) i] = tailL[(size_t) i] + frL[(size_t) i];
            outR[(size_t) i] = tailR[(size_t) i] + frR[(size_t) i];
            tailL[(size_t) i] = frL[(size_t) (N + i)];
            tailR[(size_t) i] = frR[(size_t) (N + i)];
        }
    }
};

// ---------------------------------------------------------------- a small FDN room that feeds the codec
class Room
{
public:
    void prepare (double sr)
    {
        fs = sr;
        for (int i = 0; i < 4; ++i) { buf[i].assign ((size_t) (sr * 0.2) + 8, 0.0f); pos[i] = 0; lp[i] = 0.0f; }
        sizeS = 0.5f;
    }
    // adds the room to L/R in place: x += amount * room(x)
    void process (float* L, float* R, int n, float amount, float size)
    {
        if (amount <= 0.0001f && ! active) return;
        active = amount > 0.0001f;
        static constexpr float base[4] = { 1123.0f, 1361.0f, 1597.0f, 1879.0f };
        const float fb = 0.62f + 0.355f * size;
        const float damp = 0.35f + 0.4f * (1.0f - size);
        for (int i = 0; i < n; ++i)
        {
            sizeS += 0.0005f * (size - sizeS);
            const float scale = (0.35f + 0.85f * sizeS) * (float) (fs / 48000.0);
            float d[4];
            for (int j = 0; j < 4; ++j)
            {
                const int len = (int) buf[j].size();
                const float dl = juce::jlimit (8.0f, (float) (len - 2), base[j] * scale);
                float rp = (float) pos[j] - dl; if (rp < 0.0f) rp += (float) len;
                const int i0 = (int) rp; const float fr = rp - (float) i0;
                const int i1 = (i0 + 1) % len;
                d[j] = buf[j][(size_t) i0] + fr * (buf[j][(size_t) i1] - buf[j][(size_t) i0]);
            }
            const float sum = 0.5f * (d[0] + d[1] + d[2] + d[3]);
            const float in = 0.5f * (L[i] + R[i]);
            for (int j = 0; j < 4; ++j)
            {
                const float y = d[j] - sum;
                lp[j] += (1.0f - damp) * (y - lp[j]);
                buf[j][(size_t) pos[j]] = in * 0.35f + fb * lp[j];
                if (++pos[j] >= (int) buf[j].size()) pos[j] = 0;
            }
            L[i] = L[i] * (1.0f - 0.25f * amount) + amount * (d[0] + d[2]) * 0.7f;
            R[i] = R[i] * (1.0f - 0.25f * amount) + amount * (d[1] + d[3]) * 0.7f;
        }
    }
private:
    double fs = 48000.0;
    std::vector<float> buf[4];
    int pos[4] {};
    float lp[4] {}, sizeS = 0.5f;
    bool active = false;
};

} // namespace buf
