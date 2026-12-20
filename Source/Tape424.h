#pragma once
// Cassette path of a 424-style deck (Type II CrO2, 3 speeds):
//   dbx II encode (2:1, RMS detector, pre-emphasised)  -> record EQ (HF pre-emphasis)
//   -> Jiles-Atherton hysteresis (RK4)  -> wow / flutter / scrape-flutter transport
//   -> head losses (speed-dependent gap loss + head bump) -> hiss -> playback EQ -> dbx II decode (1:2)
// Spec anchors (424 MkI service manual): response 40 Hz-16 kHz (3 3/4), -12.5 kHz (1 7/8);
// W&F 0.05 % WRMS (high) / 0.07 % (norm); S/N 55-58 dB without dbx; repro LF time constant 3180 us.
// Because dbx expands 1:2, any tape level error (HF loss, wow AM, dropouts, hiss) comes back doubled: breathing.
#include "DSP.h"

namespace pw
{
struct Hysteresis
{
    // Jiles-Atherton, normalised parameterisation from ChowTape (Chowdhury, DAFx-19):
    //   Ms = 0.5 + 1.5(1-sat), a = Ms/(0.01 + 6 drive), c = sqrt(1-width) - 0.01 (width = 1-bias), k = 0.47875, alpha = 1.6e-3
    double Ms = 1.25, a = 0.5, alpha = 1.6e-3, k = 0.47875, c = 0.6;
    double M = 0.0, Hprev = 0.0, dHprev = 0.0, makeupG = 1.0;
    double T = 1.0 / 48000.0;

    void prepare (double sr) { T = 1.0 / sr; reset(); }
    void reset() { M = Hprev = dHprev = 0.0; }

    void cook (double drive, double sat, double bias)
    {
        const double width = 1.0 - bias;
        Ms = 0.5 + 1.5 * (1.0 - sat);
        a = Ms / (0.01 + 6.0 * drive);
        c = std::sqrt (juce::jmax (0.0, 1.0 - width)) - 0.01;
        makeupG = (1.0 + 0.6 * width) / (0.5 + 1.5 * (1.0 - sat));
    }

    static double L (double x)  { return std::abs (x) < 1.0e-3 ? x / 3.0 : 1.0 / std::tanh (x) - 1.0 / x; }
    static double Ld (double x) { if (std::abs (x) < 1.0e-3) return 1.0 / 3.0; const double ct = 1.0 / std::tanh (x); return 1.0 / (x * x) - ct * ct + 1.0; }

    double dMdt (double H, double dH, double m) const
    {
        const double Q = (H + alpha * m) / a;
        const double Man = Ms * L (Q);
        const double dMan = Ms / a * Ld (Q);
        const double delta = dH >= 0.0 ? 1.0 : -1.0;
        const double diff = Man - m;
        const double deltaM = (delta > 0.0) == (diff > 0.0) ? 1.0 : 0.0;
        double d1 = (1.0 - c) * delta * k - alpha * diff;
        if (std::abs (d1) < 1.0e-6) d1 = d1 < 0 ? -1.0e-6 : 1.0e-6;
        const double num = (1.0 - c) * deltaM * diff / d1 * dH + c * dMan * dH;
        double d2 = 1.0 - c * alpha * dMan;
        if (std::abs (d2) < 1.0e-6) d2 = 1.0e-6;
        return num / d2;
    }

    float process (double H)
    {
        // alpha-transform derivative (more stable near Nyquist than trapezoid)
        const double dH = (1.75 / T) * (H - Hprev) - 0.75 * dHprev;
        const double Hmid = 0.5 * (H + Hprev), dHmid = 0.5 * (dH + dHprev);
        const double k1 = T * dMdt (Hprev, dHprev, M);
        const double k2 = T * dMdt (Hmid, dHmid, M + 0.5 * k1);
        const double k3 = T * dMdt (Hmid, dHmid, M + 0.5 * k2);
        const double k4 = T * dMdt (H, dH, M + k3);
        double Mn = M + (k1 + 2.0 * k2 + 2.0 * k3 + k4) / 6.0;
        if (! std::isfinite (Mn) || std::abs (Mn) > 2.0 * Ms)
        {
            // seamless recovery: land on the anhysteretic curve at the current field, no derivative kick
            Mn = Ms * L (H / a); Hprev = H; dHprev = 0.0; M = Mn;
            return (float) (M * makeupG);
        }
        M = Mn; Hprev = H; dHprev = dH;
        return (float) (M * makeupG);
    }
};

struct DbxII
{
    // dbx 122/124 manual: 2:1 linear-in-dB, true RMS, no threshold; signal pre-emphasis starts at 400 Hz,
    // max +12 dB by 1600 Hz; detector band 27 Hz - 10 kHz with extra HF weighting (approx. +20 dB shelf @ 2.5 kHz).
    float msE = 1.0e-5f, msD = 1.0e-5f, coef = 0.0f, att = 0.0f;
    Biquad preE, deD, dEhp, dElp, dEsh, dDhp, dDlp, dDsh;

    static void shelf1 (Biquad& f, double fz, double fp, double sr, bool invert)
    {
        const double K1 = std::tan (juce::MathConstants<double>::pi * fz / sr), K2 = std::tan (juce::MathConstants<double>::pi * fp / sr);
        double b0 = 1 + 1 / K1, b1 = 1 - 1 / K1, a0 = 1 + 1 / K2, a1 = 1 - 1 / K2;
        if (invert) { std::swap (b0, a0); std::swap (b1, a1); }
        f.set (b0, b1, 0.0, a0, a1, 0.0);
    }

    void prepare (double sr)
    {
        coef = std::exp (-1.0f / (float) (0.030 * sr));
        att  = std::exp (-1.0f / (float) (0.004 * sr)); // faster rise, as program-dependent RMS detectors do
        shelf1 (preE, 400.0, 1600.0, sr, false);
        shelf1 (deD, 400.0, 1600.0, sr, true);
        for (auto* hp : { &dEhp, &dDhp }) hp->highpass (27.0, 0.707, sr);
        for (auto* lp : { &dElp, &dDlp }) lp->lowpass (10000.0, 0.707, sr);
        for (auto* sh : { &dEsh, &dDsh }) sh->highShelf (2500.0, 12.0, sr);
        reset();
    }
    void reset() { msE = msD = 1.0e-5f; for (auto* b : { &preE, &deD, &dEhp, &dElp, &dEsh, &dDhp, &dDlp, &dDsh }) b->reset(); }

    static constexpr float ref = 0.12f; // ~ -18 dBFS

    float encode (float x)
    {
        const float d = dEsh.process (dElp.process (dEhp.process (x)));
        { const float e = d * d, k = e > msE ? att : coef; msE = k * msE + (1.0f - k) * e; }
        const float r = std::sqrt (msE) + 0.003f; // ~ -50 dB floor: limits the encoder to ~ +16 dB of lift
        return preE.process (x) * std::pow (r / ref, -0.5f) * 0.5f;
    }
    float decode (float x)
    {
        const float y = deD.process (x);
        const float d = dDsh.process (dDlp.process (dDhp.process (y)));
        { const float e = d * d, k = e > msD ? att : coef; msD = k * msD + (1.0f - k) * e; }
        const float r = std::sqrt (msD) + 0.5f * std::sqrt (0.003f * ref); // matching floor on the tape side
        return juce::jlimit (-4.0f, 4.0f, y * (r / (ref * 0.5f)) * 2.0f);
    }
};

struct Tape424
{
    struct Settings { int speed = 2; float wow = 0.2f, flutter = 0.2f, sat = 0.4f, hiss = 0.1f, age = 0.0f, snag = 0.0f, battery = 0.0f; bool dbx = true; };

    void prepare (double s)
    {
        sr = s;
        hyst.prepare (sr);
        dbx.prepare (sr);
        dl.prepare ((int) (sr * 0.2));
        snagAtt = (float) (1.0 / (0.14 * sr)); snagRel = (float) (1.0 / (0.022 * sr));
        loadAtt = std::exp (-1.0f / (float) (0.25 * sr)); loadRel = std::exp (-1.0f / (float) (0.9 * sr));
        baseCoef = std::exp (-1.0f / (float) (0.6 * sr));
        crinkleLP.setCutoff (3200.0f, sr);
        print.prepare ((int) (sr * 3.6));
        dropAtk = 1.0f - std::exp (-1.0f / (0.008f * (float) sr));
        dropRel = 1.0f - std::exp (-1.0f / (0.04f * (float) sr));
        lfCut.highpass (40.0, 0.6, sr);
        modBP1.highpass (50.0, 0.707, sr);
        modBP2.lowpass (5000.0, 0.707, sr);
        hissHP.highpass (40.0, 0.5, sr);
        dcOut.prepare (sr);
        lastSpeed = -1;
        reset();
    }
    void reset()
    {
        hyst.reset(); dbx.reset(); dl.reset(); print.reset(); dcOut.reset();
        for (auto* b : { &recLPF1, &recLPF2, &recEQ, &playEQ, &gap1, &gap2, &bump, &dip, &lfCut, &modBP1, &modBP2, &hissHP, &hissEQ, &printBP }) b->reset();
        dropLP.reset(); ouLP.reset(); hissLP.reset(); crinkleLP.reset();
        load = snagD = snagTarget = 0.0f; snagHold = 0; base = 0.002f; humPh = 0.0f;
        capPh = rollPh = reelPh = 0.0f; ou = 0.0f; ouInt = 0.0f; dropD = 0.0f; dropT = 0.0f; dropCount = 0;
    }

    float process (float x, const Settings& s)
    {
        if (s.speed != lastSpeed) configure (s.speed);
        if (s.sat != lastSat || s.age != lastAge)
        {
            // drive -> JA 'a'; worn tape / mis-set deck = under-bias -> wider loop & crossover deadzone
            hyst.cook (0.05 + 0.9 * s.sat, 0.5, juce::jlimit (0.1, 1.0, 0.8 - 0.55 * (double) s.age));
            lastSat = s.sat; lastAge = s.age;
        }

        // ---- record
        if (s.dbx) x = dbx.encode (x);
        x = recEQ.process (x);                                   // record pre-emphasis -> HF saturates first
        x = recLPF2.process (recLPF1.process (x));               // record-path LPF module (U104): nothing near Nyquist reaches the head
        const double inScale = 0.6 + 2.4 * s.sat;
        float y = hyst.process ((double) x * inScale);
        // normalise the small-signal slope (Ms c / 3a) to unity, so drive only adds compression/colour
        y /= (float) (hyst.makeupG * hyst.Ms * hyst.c / (3.0 * hyst.a) * inScale);

        // ---- transport. Delay excursion for speed error p at f: D = p / (2 pi f)
        capPh  += (float) (capHz / sr);  capPh  -= std::floor (capPh);
        rollPh += (float) (rollHz / sr); rollPh -= std::floor (rollPh);
        reelPh += (float) (reelHz / sr); reelPh -= std::floor (reelPh);
        // Ornstein-Uhlenbeck speed noise, integrated (so the pitch spectrum is right)
        ou += (float) (std::sqrt (1.0 / sr) * (rng.nextFloat() * 2.0 - 1.0) * 6.0) - ou * (float) (1.5 / sr);
        const float ouS = ouLP.process (ou);

        const float wowP = (0.0006f + s.wow * s.wow * 0.03f);    // spec ~0.06 % ... 3 %
        const float flutP = (0.0004f + s.flutter * s.flutter * 0.006f);
        float D = 0.0f;
        D += wowP * 0.6f * std::sin (twoPi * rollPh) / (twoPi * (float) rollHz);
        D += wowP * 0.4f * std::sin (twoPi * reelPh) / (twoPi * (float) reelHz);
        ouInt = ouInt * (1.0f - (float) (0.3 / sr)) + ouS * wowP * 0.8f / (float) sr;
        D += ouInt;
        D += flutP * (std::sin (twoPi * capPh) + 0.35f * std::sin (2.0f * twoPi * capPh + 0.7f)) / (twoPi * (float) capHz);

        // ---- Battery: a sagging supply slows the capstan motor under load (hard playing pulls pitch flat,
        //      recovers as you let go); the slow drift reads as 'motor hunting'.
        const float a = std::abs (x);
        load = a > load ? a + loadAtt * (load - a) : a + loadRel * (load - a);
        D += s.battery * s.battery * 0.014f * juce::jmin (1.0f, load * 3.0f);

        // ---- Snag: the pinch roller slips - tape stalls (pitch dives), crinkles, then catches and lurches back
        if (s.snag > 0.001f)
        {
            if (snagHold > 0) { if (--snagHold == 0) snagTarget = 0.0f; }
            else if (snagTarget == 0.0f && rng.nextFloat() < s.snag * 0.7f / (float) sr)
            {
                snagTarget = (0.006f + rng.nextFloat() * 0.04f) * s.snag;
                snagHold = (int) (sr * (0.05 + rng.nextFloat() * 0.25));
            }
        }
        else { snagTarget = 0.0f; snagHold = 0; }
        snagD += (snagTarget - snagD) * (snagTarget > snagD ? snagAtt : snagRel); // slow stall, fast catch
        D += snagD;

        // adaptive transport latency: only as much delay as the current excursions need (was a fixed 30 ms)
        const float need = wowP * 0.6f / (twoPi * (float) rollHz) + wowP * 0.4f / (twoPi * (float) reelHz) + wowP * 0.012f
                         + flutP * 1.35f / (twoPi * (float) capHz) + s.battery * s.battery * 0.014f
                         + (s.snag > 0.001f ? 0.047f * s.snag : 0.0f);
        base = baseCoef * base + (1.0f - baseCoef) * (need * 1.25f + 0.0015f);
        dl.push (y);
        const float dTotal = juce::jlimit (0.0f, 0.19f, base + D);
        y = dl.read (juce::jmax (2.0f, (float) sr * dTotal));
        snagNow = snagD;

        // crinkled tape while it is stalling: odd power curve + HF loss + level dip
        if (snagD > 0.0005f)
        {
            const float k = juce::jmin (1.0f, snagD / 0.02f);
            const float p = 1.0f + 1.5f * k;
            const float cr = (y < 0 ? -1.0f : 1.0f) * std::pow (std::abs (y), p) * (1.0f + k);
            y = y * (1.0f - k) + crinkleLP.process (cr) * k * 0.8f;
        }

        // supply hum bleeding in as the battery dies (rectifier ripple at 120 Hz + harmonics)
        if (s.battery > 0.01f)
        {
            humPh += (float) (120.0 / sr); humPh -= std::floor (humPh);
            const float hum = std::sin (twoPi * humPh) + 0.4f * std::sin (2.0f * twoPi * humPh) + 0.2f * std::sin (3.0f * twoPi * humPh);
            y += hum * s.battery * s.battery * s.battery * 0.004f;
        }

        // modulation / asperity noise (also stands in for scrape flutter): y * (1 + m)
        const float m = modBP2.process (modBP1.process (rng.nextFloat() * 2.0f - 1.0f));
        y *= 1.0f + m * (0.01f + 0.05f * s.flutter + 0.04f * s.age);

        // ---- heads
        y = gap2.process (gap1.process (y));
        y = dip.process (bump.process (y));
        y = lfCut.process (y);

        // ---- dropouts = momentary spacing increase: LPF fc = 0.055 v / dd, worse at slow speed
        if (s.age > 0.0f)
        {
            if (--dropCount <= 0)
            {
                // real oxide dropouts are occasional and short: a few per minute on worn tape,
                // ~15-120 ms long, mostly shallow (a fraction of a micrometre of lift)
                const bool hit = rng.nextFloat() < 0.05f + s.age * 0.3f;
                const float depth = rng.nextFloat();
                dropT = hit ? (0.08f + depth * depth * 1.4f) * s.age * std::sqrt (s.age) * 1.6f : 0.0f;   // micrometres
                dropCount = (int) (sr * (hit ? 0.015 + rng.nextFloat() * 0.1 : 0.4 + rng.nextFloat() * (3.0 - 2.0 * s.age)));
            }
            // tape lifts off the head quickly-ish (8 ms) and settles back slowly (40 ms): no clicks
            const float tc = dropT > dropD ? dropAtk : dropRel;
            dropD += (dropT - dropD) * tc;
            const float fc = juce::jlimit (900.0f, 20000.0f, 0.055f * (float) speedMs * 1.0e6f / juce::jmax (0.05f, dropD));
            dropLP.setCutoff (fc, sr);
            const float dl_ = dropLP.process (y);
            y = dl_ * (1.0f - 0.05f * juce::jmin (dropD, 2.0f));

            // print-through: post-echo one wrap later, band-passed at lambda = 2 pi * layer
            print.push (y);
            y += printBP.process (print.read (printDelay)) * (0.002f + s.age * s.age * 0.05f);
        }

        // ---- hiss: white flux noise through the playback curve (flat to ~2.3 kHz, rising, then head loss)
        if (s.hiss > 0.0f)
        {
            float n = rng.nextFloat() * 2.0f - 1.0f;
            n = hissLP.process (hissEQ.process (hissHP.process (n)));
            y += n * s.hiss * hissLevel;
        }

        y = playEQ.process (y);
        if (s.dbx) y = dbx.decode (y);
        return dcOut.process (y);
    }

private:
    void configure (int speed)
    {
        lastSpeed = speed;
        // 0: 15/16 ips (2.4 cm/s), 1: 1 7/8 (4.76 cm/s), 2: 3 3/4 (9.5 cm/s)
        static const double v[]      = { 0.0238, 0.0476, 0.0953 };
        static const float hf[]      = { 6000.0f, 12500.0f, 16000.0f };
        static const float preEmp[]  = { 16.0f, 12.0f, 6.0f };      // record HF boost; ~6 dB less per doubling
        static const float bumpF[]   = { 32.0f, 60.0f, 110.0f };
        static const float hissL[]   = { 0.012f, 0.008f, 0.0056f };   // ~-55 dB unweighted re ref at 3 3/4, +3 dB per halving
        speedMs = v[speed];
        recEQ.highShelf (2200.0, preEmp[speed], sr);
        recLPF1.lowpass (juce::jmin (18000.0, 0.36 * sr), 0.54, sr);
        recLPF2.lowpass (juce::jmin (18000.0, 0.36 * sr), 1.31, sr);
        playEQ.highShelf (2200.0, -preEmp[speed], sr);
        gap1.lowpass (hf[speed] * 1.1, 0.75, sr);
        gap2.lowpass (hf[speed] * 1.7, 0.55, sr);
        bump.peak (bumpF[speed], 1.4, 2.2, sr);
        dip.peak (bumpF[speed] * 2.1, 1.6, -1.0, sr);
        hissLevel = hissL[speed];
        hissEQ.highShelf (2274.0, 9.0, sr);                         // 70 us corner (Type II)
        hissLP.setCutoff (hf[speed] * 0.9f, sr);
        capHz  = speedMs / (juce::MathConstants<double>::pi * 0.002); // capstan d ~ 2 mm -> 7.6 Hz @ 1 7/8
        rollHz = speedMs / (juce::MathConstants<double>::pi * 0.0115);// pinch roller ~ 11.5 mm
        reelHz = speedMs / (juce::MathConstants<double>::twoPi * 0.016); // mid-pack reel radius
        ouLP.setCutoff (10.0f, sr);
        // print-through: lambda = 2 pi * 12 um (C90) -> f = v / lambda; echo after one wrap T = 2 pi r / v
        const double fpt = speedMs / (juce::MathConstants<double>::twoPi * 12.0e-6);
        printBP.lowpass (fpt * 1.4, 0.9, sr);
        printDelay = (float) juce::jmin (sr * 3.5, sr * juce::MathConstants<double>::twoPi * 0.016 / speedMs);
    }

    double sr = 44100.0, speedMs = 0.0953;
    Hysteresis hyst;
    DbxII dbx;
    DelayLine dl, print;
    Biquad recLPF1, recLPF2, recEQ, playEQ, gap1, gap2, bump, dip, lfCut, modBP1, modBP2, hissHP, hissEQ, printBP;
    OnePoleLP dropLP, ouLP, hissLP;
    DCBlocker dcOut;
    juce::Random rng;
    int lastSpeed = -1, dropCount = 0;
    float lastSat = -1.0f, lastAge = -1.0f, hissLevel = 0.006f, printDelay = 48000.0f;
    double capHz = 15.0, rollHz = 2.6, reelHz = 0.95;
    float capPh = 0, rollPh = 0, reelPh = 0, ou = 0, ouInt = 0, dropD = 0, dropT = 0, dropAtk = 0.003f, dropRel = 0.0006f;
    float load = 0, loadAtt = 0, loadRel = 0, snagD = 0, snagTarget = 0, snagAtt = 0, snagRel = 0, base = 0.002f, baseCoef = 0.999f, humPh = 0;
    int snagHold = 0;
    OnePoleLP crinkleLP;
public:
    float snagNow = 0.0f;
};
} // namespace pw
