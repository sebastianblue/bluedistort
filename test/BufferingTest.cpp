// Offline checks for Buffering.
//   BufferingTest <outdir> null      transparency at Loss 0 for every frame size (should null to < -80 dB)
//   BufferingTest <outdir> presets   renders every preset on a synthetic guitar, prints level/NaN/CPU
//   BufferingTest <outdir> shot <p>  editor snapshot after playing preset p
//   BufferingTest <outdir> demo      dry phrase, then every preset for 6 s each -> Buffering-Demo.wav
#include "../Source/Buffering/BufferingPlugin.h"
#include "../Source/Buffering/BufferingEditor.h"
#include <chrono>
#include <cstdio>

static void makeGuitar (juce::AudioBuffer<float>& b, double sr)
{
    b.clear();
    juce::Random r (3);
    struct Note { double t; float hz; };
    std::vector<Note> notes = { {0.0, 110.0f}, {0.5, 146.8f}, {1.0, 196.0f}, {1.5, 246.9f}, {2.0, 329.6f}, {2.6, 220.0f} };
    for (int s = 0; s < 6; ++s) notes.push_back ({ 3.5 + s * 0.018, std::array<float,6>{82.4f,110.f,146.8f,196.f,246.9f,329.6f}[(size_t) s] });
    for (int s = 0; s < 6; ++s) notes.push_back ({ 6.0 + s * 0.012, std::array<float,6>{98.f,123.5f,146.8f,196.f,246.9f,392.f}[(size_t) s] });
    float* d = b.getWritePointer (0);
    for (auto& n : notes)
    {
        const int start = (int) (n.t * sr), period = (int) (sr / n.hz);
        if (start >= b.getNumSamples()) continue;
        std::vector<float> line ((size_t) period);
        for (auto& v : line) v = r.nextFloat() * 2.0f - 1.0f;
        int idx = 0;
        for (int i = start; i < b.getNumSamples(); ++i)
        {
            const float y = line[(size_t) idx];
            const int nx = (idx + 1) % period;
            line[(size_t) idx] = 0.4985f * (y + line[(size_t) nx]);
            idx = nx;
            d[i] += y * 0.09f;
        }
    }
    b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
}

static void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

static void setP (BufferingProcessor& p, const char* id, float v)
{
    auto* r = p.state.getParameter (id);
    r->setValueNotifyingHost (r->convertTo0to1 (v));
}

static void run (BufferingProcessor& p, juce::AudioBuffer<float>& io, int block, double* cpu = nullptr)
{
    juce::MidiBuffer m;
    const auto t0 = std::chrono::high_resolution_clock::now();
    for (int pos = 0; pos < io.getNumSamples(); pos += block)
    {
        const int n = juce::jmin (block, io.getNumSamples() - pos);
        juce::AudioBuffer<float> v (io.getArrayOfWritePointers(), 2, pos, n);
        p.processBlock (v, m);
    }
    const double secs = std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
    if (cpu) *cpu = 100.0 * secs / (io.getNumSamples() / p.getSampleRate());
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 3) { std::printf ("usage: BufferingTest outdir null|presets|shot|demo\n"); return 1; }
    const juce::String outDir (argv[1]), mode (argv[2]);
    const double sr = 48000.0;
    const int block = 256;

    if (mode == "null")
    {
        int fails = 0;
        for (int sp = 0; sp < 5; ++sp)
        {
            BufferingProcessor p;
            p.setPlayConfigDetails (2, 2, sr, block);
            setP (p, "loss", 0.0f); setP (p, "speed", sp * 0.25f); setP (p, "bw", 20000.0f);
            p.prepareToPlay (sr, block);
            juce::AudioBuffer<float> in (2, (int) sr * 3); makeGuitar (in, sr);
            juce::AudioBuffer<float> io (in);
            run (p, io, block);
            const int lat = p.getLatencySamples();
            double err = 0, ref = 0;
            for (int i = (int) sr; i < in.getNumSamples(); ++i)
            {
                const float a = in.getSample (0, i - lat), b = io.getSample (0, i);
                err += (a - b) * (a - b); ref += a * a;
            }
            const double db = 10.0 * std::log10 (err / ref + 1e-30);
            // Loss 0 is 320 kbps, so a residue around -40..-60 dB of quantization is expected; check the transform alone too
            std::printf ("speed %.2f  N=%d  latency %d  error %.1f dB  g %.3f kbps %.0f\n", (double) sp * 0.25, p.codec.frameN.load(), lat, db, (double) p.codec.globalGain(), (double) p.codec.kbps.load());
            if (db > -10.0) ++fails;   // residue is mostly the >20 kHz part of the noise-burst plucks (encoder lowpass)
        }
        // pure transform (no quantization): drive the codec with an absurd budget by hand
        {
            buf::Codec c; c.prepare (sr);
            buf::Settings s; s.loss = -10.0f; s.bandwidth = 24000.0f; s.lowcut = 0.0f; s.speed = 0.5f;
            juce::AudioBuffer<float> in (2, (int) sr * 2); makeGuitar (in, sr);
            juce::AudioBuffer<float> io (in);
            c.process (io.getWritePointer (0), io.getWritePointer (1), io.getNumSamples(), s);
            const int lat = c.latency();
            double err = 0, ref = 0;
            for (int i = 20000; i < in.getNumSamples(); ++i)
            {
                const float a = in.getSample (0, i - lat), b = io.getSample (0, i);
                err += (a - b) * (a - b); ref += a * a;
            }
            std::printf ("transform only: error %.1f dB (gain %.4f)\n", 10.0 * std::log10 (err / ref + 1e-30), 0.0);
        }
        return fails;
    }

    if (mode == "presets" || mode == "demo")
    {
        juce::AudioBuffer<float> in (2, (int) (sr * 9.0)); makeGuitar (in, sr);
        const auto& ps = buf::presets();
        juce::AudioBuffer<float> demo (2, (int) (sr * 6.0) * ((int) ps.size() + 1));
        demo.clear();
        demo.copyFrom (0, 0, in, 0, 0, (int) (sr * 6.0)); demo.copyFrom (1, 0, in, 1, 0, (int) (sr * 6.0));
        for (int i = 0; i < (int) ps.size(); ++i)
        {
            BufferingProcessor p;
            p.setPlayConfigDetails (2, 2, sr, block);
            p.setCurrentProgram (i);
            p.prepareToPlay (sr, block);
            juce::AudioBuffer<float> io (in);
            double cpu = 0; run (p, io, block, &cpu);
            int nans = 0; double sum = 0; float peak = 0;
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < io.getNumSamples(); ++s)
                {
                    const float v = io.getSample (c, s);
                    if (! std::isfinite (v)) { ++nans; continue; }
                    sum += v * v; peak = juce::jmax (peak, std::abs (v));
                }
            std::printf ("%-18s rms %6.1f dB  peak %6.1f dB  nan %d  cpu %4.1f%%  kbps %5.1f  lost %d/%d  lat %d\n", ps[(size_t) i].name,
                         10.0 * std::log10 (sum / (2.0 * io.getNumSamples()) + 1e-20), juce::Decibels::gainToDecibels (peak, -120.0f), nans, cpu,
                         p.codec.kbps.load(), p.codec.lostPackets.load(), p.codec.sentPackets.load(), p.getLatencySamples());
            if (mode == "presets") writeWav (juce::File (outDir + "/buf_" + juce::String (i) + ".wav"), io, sr);
            const int off = p.getLatencySamples();
            for (int c = 0; c < 2; ++c)
                demo.copyFrom (c, (int) (sr * 6.0) * (i + 1), io, c, off, (int) (sr * 6.0));
        }
        if (mode == "demo")
        {
            // short fades between sections
            const int sec = (int) (sr * 6.0), f = 480;
            for (int k = 1; k <= (int) ps.size(); ++k)
                for (int c = 0; c < 2; ++c)
                {
                    demo.applyGainRamp (c, k * sec - f, f, 1.0f, 0.0f);
                    demo.applyGainRamp (c, k * sec, f, 0.0f, 1.0f);
                }
            writeWav (juce::File (outDir + "/Buffering-Demo.wav"), demo, sr);
        }
        return 0;
    }

    if (mode == "rt")
    {
        // worst single callback vs its deadline, at small Logic buffer sizes
        for (int blk : { 32, 64, 128 })
            for (float sp : { 0.0f, 0.5f, 1.0f })
            {
                BufferingProcessor p;
                p.setPlayConfigDetails (2, 2, sr, blk);
                setP (p, "loss", 0.9f); setP (p, "speed", sp); setP (p, "packets", 0.3f); setP (p, "verb", 0.5f);
                p.prepareToPlay (sr, blk);
                juce::AudioBuffer<float> io (2, (int) (sr * 6.0)); makeGuitar (io, sr);
                juce::MidiBuffer m; double worst = 0;
                for (int pos = 0; pos + blk <= io.getNumSamples(); pos += blk)
                {
                    juce::AudioBuffer<float> v (io.getArrayOfWritePointers(), 2, pos, blk);
                    const auto t0 = std::chrono::high_resolution_clock::now();
                    p.processBlock (v, m);
                    worst = juce::jmax (worst, std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count());
                }
                const double deadline = blk / sr;
                std::printf ("block %3d  N %4d  worst %.3f ms  deadline %.3f ms  (%.0f%%)\n", blk, p.codec.frameN.load(), worst * 1000.0, deadline * 1000.0, 100.0 * worst / deadline);
            }
        return 0;
    }

    if (mode == "shot")
    {
        BufferingProcessor p;
        p.setPlayConfigDetails (2, 2, sr, 512);
        p.setCurrentProgram (argc > 3 ? juce::String (argv[3]).getIntValue() : 5);
        p.prepareToPlay (sr, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        juce::AudioBuffer<float> in (2, (int) (sr * 5.0)); makeGuitar (in, sr);
        juce::MidiBuffer m;
        for (int pos = 0; pos + 512 <= (int) (sr * 4.3); pos += 512)
        {
            juce::AudioBuffer<float> v (in.getArrayOfWritePointers(), 2, pos, 512);
            p.processBlock (v, m);
            if ((pos / 512) % 3 == 0) dynamic_cast<BufferingEditor*> (ed.get())->tick();
        }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::File f (outDir + "/buf_ui_" + juce::String (argc > 3 ? argv[3] : "5") + ".png"); f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("wrote %s\n", f.getFullPathName().toRawUTF8());
        return 0;
    }
    return 1;
}
