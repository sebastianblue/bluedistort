// Offline render test: plays a synthetic plucked-guitar DI through every preset.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#define createPluginFilter createBlueRoomFilter
#include "../Source/BlueRoomPlugin.cpp"
#undef createPluginFilter
#include <cstdio>
#include <chrono>
#include <algorithm>

static void makeGuitar (juce::AudioBuffer<float>& b, double sr)
{
    // Karplus-Strong: single notes, then a strummed chord, peak ~ -9 dBFS like a DI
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

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc > 3 && juce::String (argv[2]) == "shot")
    {
        const double sr = 48000.0; const int block = 512;
        std::unique_ptr<PortaWarpProcessor> proc (dynamic_cast<PortaWarpProcessor*> (createPluginFilter()));
        proc->setPlayConfigDetails (2, 2, sr, block);
        proc->setCurrentProgram (juce::String (argv[3]).getIntValue());
        proc->prepareToPlay (sr, block);
        const bool blue = argc > 4 && juce::String (argv[4]) == "blue";
        juce::AudioBuffer<float> in (2, (int) sr * 12); makeGuitar (in, sr);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
        if (argc > 4) if (auto* pe = dynamic_cast<PortaWarpEditor*> (ed.get())) { if (blue) pe->showBlue (true); else pe->showWeather (true); }
        juce::MidiBuffer midi;
        for (int pos = 0; pos + block < (int) (sr * (blue ? 11.5 : 2.1)); pos += block)
        {
            juce::AudioBuffer<float> view (in.getArrayOfWritePointers(), 2, pos, block);
            proc->processBlock (view, midi);
            if ((pos / block) % 3 == 0) if (auto* pe = dynamic_cast<PortaWarpEditor*> (ed.get())) pe->tick();
        }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::File f (juce::String (argv[1]) + "/ui_" + juce::String (argv[3]) + (argc > 4 ? (blue ? "_b" : "_w") : "") + ".png"); f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("wrote %s\n", f.getFullPathName().toRawUTF8());
        return 0;
    }
    if (argc > 2 && juce::String (argv[2]) == "conv")
    {
        // SpreadConv must match juce::dsp::Convolution (Latency 512, Normalise::yes) sample for sample
        const double hsr = 24000.0; const int blk = 34, len = (int) (hsr * 8);
        juce::Random r (7);
        juce::AudioBuffer<float> ir (2, (int) (hsr * 3.7));
        for (int c = 0; c < 2; ++c) for (int i = 0; i < ir.getNumSamples(); ++i) ir.setSample (c, i, (r.nextFloat() * 2 - 1) * std::exp (-3.0f * (float) i / (float) hsr));
        juce::AudioBuffer<float> norm (ir);
        float mx = 0; for (int c = 0; c < 2; ++c) { float s = 0; for (int i = 0; i < norm.getNumSamples(); ++i) s += norm.getSample (c, i) * norm.getSample (c, i); mx = std::max (mx, s); }
        norm.applyGain (0.125f / std::sqrt (mx));
        juce::dsp::Convolution jc { juce::dsp::Convolution::Latency { 512 } };
        jc.prepare ({ hsr, (juce::uint32) blk, 2 });
        jc.loadImpulseResponse (juce::AudioBuffer<float> (ir), hsr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::yes);
        juce::Thread::sleep (1500);
        pw::SpreadConv sc; sc.prepare (norm);
        juce::AudioBuffer<float> a (2, len), b (2, len);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < len; ++i) a.setSample (c, i, (i / 2400) % 3 == 0 ? (r.nextFloat() * 2 - 1) * 0.5f : 0.0f);
        b.makeCopyOf (a);
        juce::Random sizes (11);
        for (int pos = 0; pos < len;)
        {
            const int n = std::min (len - pos, 1 + sizes.nextInt (blk));
            float* pa[2] = { a.getWritePointer (0, pos), a.getWritePointer (1, pos) };
            juce::dsp::AudioBlock<float> ab (pa, 2, (size_t) n);
            jc.process (juce::dsp::ProcessContextReplacing<float> (ab));
            sc.process (b.getWritePointer (0, pos), b.getWritePointer (1, pos), n);
            pos += n;
        }
        double e = 0, ref = 0; const int from = (int) (hsr * 2);
        for (int c = 0; c < 2; ++c) for (int i = from; i < len; ++i) { const double d = a.getSample (c, i) - b.getSample (c, i); e += d * d; ref += (double) a.getSample (c, i) * a.getSample (c, i); }
        std::printf ("juce latency %d  ref rms %.4f  diff %.1f dB below signal\n", jc.getLatency(), std::sqrt (ref / (2.0 * (len - from))), 10 * std::log10 (ref / std::max (e, 1e-30)));
        return 0;
    }
    if (argc > 2 && juce::String (argv[2]) == "rt")
    {
        // real-time budget: prepared like Logic (1024) but called with live-sized blocks
        const double sr = 48000.0; const int prep = 1024;
        const int block = argc > 3 ? juce::String (argv[3]).getIntValue() : 64;
        const int len = (int) (sr * 20.0);
        juce::AudioBuffer<float> in (2, len); makeGuitar (in, sr);
        for (int k = 1; k < 3; ++k) for (int c = 0; c < 2; ++c) in.addFrom (c, k * (int) (sr * 7.0), in, c, 0, len - k * (int) (sr * 7.0));
        const double budget = block / sr * 1e6;
        auto run = [&] (juce::AudioProcessor& proc, const char* name)
        {
            proc.setPlayConfigDetails (2, 2, sr, prep);
            proc.prepareToPlay (sr, prep);
            juce::Thread::sleep (400);
            juce::AudioBuffer<float> io (2, block); juce::MidiBuffer midi;
            std::vector<double> t; t.reserve ((size_t) (len / block));
            for (int pos = 0; pos + block <= len; pos += block)
            {
                for (int c = 0; c < 2; ++c) io.copyFrom (c, 0, in, c, pos, block);
                const auto a = std::chrono::steady_clock::now();
#ifdef BR_PROFILE
                BRProf::reset();
#endif
                proc.processBlock (io, midi);
                t.push_back (std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - a).count());
#ifdef BR_PROFILE
                static int shown = 0;
                if (t.back() > budget * 0.4 && shown < 25) { ++shown; auto& q = BRProf::t;
                    std::printf ("  spike %6.0fus @%5.2fs  analyse %5.0f (harmony %5.0f)  think %5.0f  grains %5.0f  conv %5.0f\n", t.back(), pos / sr, q[0], q[1], q[2], q[3], q[5]); }
#endif
            }
            double sum = 0; for (double x : t) sum += x;
            int over = 0, half = 0; for (double x : t) { over += x > budget; half += x > budget * 0.5; }
            auto s2 = t; std::sort (s2.begin(), s2.end());
            std::printf ("%-26s avg %5.1f%%  p99.9 %6.1f%%  worst %7.1f%%  >50%%: %4d  >100%%: %4d\n", name,
                         100 * sum / (double) t.size() / budget, 100 * s2[(size_t) (s2.size() * 0.999)] / budget, 100 * s2.back() / budget, half, over);
        };
        std::printf ("block %d (%.0f us budget)\n", block, budget);
        {
            std::unique_ptr<juce::AudioProcessor> proc (createPluginFilter());
            for (int p = 0; p < proc->getNumPrograms(); ++p)
            {
                proc->setCurrentProgram (p);
                run (*proc, ("PW " + proc->getProgramName (p)).toRawUTF8());
            }
        }
        {
            std::unique_ptr<juce::AudioProcessor> proc (createBlueRoomFilter());
            for (int p = 0; p < juce::jmax (1, proc->getNumPrograms()); ++p)
            {
                proc->setCurrentProgram (p);
                run (*proc, ("BR " + proc->getProgramName (p)).toRawUTF8());
            }
        }
        return 0;
    }
    if (argc > 3 && juce::String (argv[2]) == "ovr")
    {
        const double sr = 48000.0; const int block = 512, len = (int) (sr * 3.0);
        juce::AudioBuffer<float> in (2, len); makeGuitar (in, sr);
        std::unique_ptr<PortaWarpProcessor> proc (dynamic_cast<PortaWarpProcessor*> (createPluginFilter()));
        proc->setPlayConfigDetails (2, 2, sr, block);
        proc->setCurrentProgram (juce::String (argv[3]).getIntValue());
        for (int a = 4; a < argc; ++a)
        {
            auto kv = juce::StringArray::fromTokens (argv[a], "=", "");
            if (auto* prm = proc->apvts.getParameter (kv[0])) prm->setValueNotifyingHost (prm->convertTo0to1 (kv[1].getFloatValue()));
        }
        proc->prepareToPlay (sr, block);
        juce::MidiBuffer midi;
        float preMax = 0;
        for (int pos = 0; pos < len; pos += block) { juce::AudioBuffer<float> view (in.getArrayOfWritePointers(), 2, pos, std::min (block, len - pos)); proc->processBlock (view, midi); preMax = std::max (preMax, proc->preLevel.load()); }
        std::printf ("prePeak %.1f dB tape %.1f post %.1f  ", juce::Decibels::gainToDecibels (preMax), juce::Decibels::gainToDecibels (proc->dbgTape.load()), juce::Decibels::gainToDecibels (proc->dbgPost.load()));
        std::printf ("peak %.1f dB  rms %.1f dB\n", juce::Decibels::gainToDecibels (in.getMagnitude (0, len)), juce::Decibels::gainToDecibels (in.getRMSLevel (0, 0, len)));
        return 0;
    }
    if (argc > 2 && juce::String (argv[2]) == "shotbr")
    {
        const double sr = 48000.0; const int block = 512;
        std::unique_ptr<BlueRoomProcessor> proc (dynamic_cast<BlueRoomProcessor*> (createBlueRoomFilter()));
        proc->setPlayConfigDetails (2, 2, sr, block);
        proc->setCurrentProgram (1);
        proc->prepareToPlay (sr, block);
        juce::AudioBuffer<float> in (2, (int) sr * 12); makeGuitar (in, sr);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
        juce::MidiBuffer midi;
        for (int pos = 0; pos + block < (int) (sr * 11.5); pos += block)
        {
            juce::AudioBuffer<float> view (in.getArrayOfWritePointers(), 2, pos, block);
            proc->processBlock (view, midi);
            if ((pos / block) % 3 == 0) if (auto* be = dynamic_cast<BlueRoomEditor*> (ed.get())) be->tick();
        }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::File f (juce::String (argv[1]) + "/ui_blueroom.png"); f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("wrote %s\n", f.getFullPathName().toRawUTF8());
        return 0;
    }
    if (argc > 2 && juce::String (argv[2]) == "demo")
    {
        // every Porta Warp preset on the same phrase, 6.5 s each, into one file
        const double sr = 48000.0; const int block = 256, seg = (int) (sr * 6.5);
        juce::AudioBuffer<float> phrase (2, (int) (sr * 12.0)); makeGuitar (phrase, sr);
        std::unique_ptr<juce::AudioProcessor> proc (createPluginFilter());
        proc->setPlayConfigDetails (2, 2, sr, block);
        const int np = proc->getNumPrograms();
        juce::AudioBuffer<float> all (2, seg * (np + 1));
        all.clear();
        for (int c = 0; c < 2; ++c) all.copyFrom (c, 0, phrase, c, 0, seg); // dry first
        for (int p = 0; p < np; ++p)
        {
            proc->setCurrentProgram (p);
            proc->prepareToPlay (sr, block);
            juce::AudioBuffer<float> out (2, seg); out.clear();
            for (int c = 0; c < 2; ++c) out.copyFrom (c, 0, phrase, c, 0, seg);
            juce::MidiBuffer midi;
            for (int pos = 0; pos < seg; pos += block)
            {
                juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, std::min (block, seg - pos));
                proc->processBlock (view, midi);
            }
            const int fade = (int) (sr * 0.25);
            for (int c = 0; c < 2; ++c) { out.applyGainRamp (c, seg - fade, fade, 1.0f, 0.0f); out.applyGainRamp (c, 0, 64, 0.0f, 1.0f); }
            for (int c = 0; c < 2; ++c) all.copyFrom (c, seg * (p + 1), out, c, 0, seg);
            std::printf ("%d %s\n", p + 1, proc->getProgramName (p).toRawUTF8());
        }
        all.applyGain (juce::Decibels::decibelsToGain (6.0f)); // DI-level test phrase -> listening level
        juce::WavAudioFormat wav;
        juce::File f (juce::String (argv[1]) + "/Porta-Warp-Demo.wav"); f.deleteFile();
        if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0)))
            w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        std::printf ("peak %.1f dB\n", juce::Decibels::gainToDecibels (all.getMagnitude (0, all.getNumSamples())));
        return 0;
    }
    if (argc > 3 && juce::String (argv[2]) == "blue")
    {
        // 30 s of phrases with gaps, small Logic-style blocks; print what the Blue Room decides
        const double sr = 48000.0; const int block = 128, len = (int) (sr * 30.0);
        juce::AudioBuffer<float> in (2, len), one (2, (int) (sr * 12.0));
        makeGuitar (one, sr);
        in.clear();
        for (int k = 0; k < 3; ++k) { const int off = (int) (k * 10.0 * sr); const int L = std::min ((int) (sr * 8.0), len - off);
            for (int c = 0; c < 2; ++c) in.addFrom (c, off, one, c, 0, L); }
        auto* proc = dynamic_cast<PortaWarpProcessor*> (createPluginFilter());
        proc->setPlayConfigDetails (2, 2, sr, block);
        proc->setCurrentProgram (juce::String (argv[3]).getIntValue());
        for (int a = 4; a < argc; ++a)
        {
            auto kv = juce::StringArray::fromTokens (argv[a], "=", "");
            if (auto* prm = proc->apvts.getParameter (kv[0])) prm->setValueNotifyingHost (prm->convertTo0to1 (kv[1].getFloatValue()));
        }
        proc->prepareToPlay (sr, block);
        juce::MidiBuffer midi;
        const char* kinds[] = { "listen", "hold", "shatter", "retrace", "echo", "answer", "rest" };
        int lastSerial = 0, lastEv = 0;
        double busy = 0;
        for (int pos = 0; pos < len; pos += block)
        {
            const int n = std::min (block, len - pos);
            juce::AudioBuffer<float> view (in.getArrayOfWritePointers(), 2, pos, n);
            const auto t0 = std::chrono::high_resolution_clock::now();
            proc->processBlock (view, midi);
            busy += std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
            if (proc->blue.intentSerial.load() != lastSerial)
            {
                lastSerial = proc->blue.intentSerial.load();
                std::printf ("%6.2fs  %-8s ago %5.1fs shift %+3.0f  pool %d\n", pos / sr, kinds[proc->blue.intentKind.load()],
                             proc->blue.intentAgo.load(), proc->blue.intentShift.load(), proc->blue.poolSize.load());
            }
            if ((pos / block) % (int) (sr / block) == 0 && pos > 0)
            {
                const int ev = proc->blue.eventW.load();
                std::printf ("   [%2.0fs] grains/s %3d live %2d glevel %5.1fdB out %5.1fdB\n", pos / sr, ev - lastEv, proc->blue.liveGrains.load(),
                             juce::Decibels::gainToDecibels (proc->blue.level.load()), juce::Decibels::gainToDecibels (proc->outLevel.load()));
                lastEv = ev;
            }
        }
        std::printf ("cpu %.1f%%\n", 100.0 * busy / 30.0);
        juce::WavAudioFormat wav;
        juce::File f (juce::String (argv[1]) + "/blue_" + juce::String (argv[3]) + ".wav"); f.deleteFile();
        if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0)))
            w->writeFromAudioSampleBuffer (in, 0, len);
        delete proc;
        return 0;
    }
    if (argc > 2 && juce::String (argv[2]) == "mods")
    {
        const double sr = 48000.0; const int len = (int) (sr * 4.0);
        juce::AudioBuffer<float> in (2, len); makeGuitar (in, sr);
        const float* x = in.getReadPointer (0);
        auto check = [&] (const char* name, std::function<float (float)> fn)
        {
            int firstBad = -1; float mx = 0;
            for (int i = 0; i < len; ++i) { const float y = fn (x[i]); if (! std::isfinite (y) && firstBad < 0) firstBad = i; if (std::isfinite (y)) mx = std::max (mx, std::abs (y)); }
            std::printf ("%-10s firstBad=%d (%.4fs) max=%.3f\n", name, firstBad, firstBad / sr, mx);
        };
        pw::PickupLoad pl; pl.prepare (sr); pl.mode = 0; check ("pickup", [&] (float v) { return pl.process (v); });
        pw::Preamp424 pre; pre.prepare (sr); pre.trimDb = 0; pre.fader = 0.75f; pre.master = 0.7f; pre.updateEQ (true);
        check ("preamp", [&] (float v) { return pre.process (v); });
        pw::Tape424 tp; tp.prepare (sr); pw::Tape424::Settings ts; ts.sat = 0.1f; ts.wow = 0; ts.flutter = 0; ts.hiss = 0; ts.age = 0; ts.dbx = false;
        check ("tape", [&] (float v) { return tp.process (v, ts); });
        pw::Tape424 tp2; tp2.prepare (sr); pw::Tape424::Settings ts2; check ("tape-def", [&] (float v) { return tp2.process (v, ts2); });
        { pw::Hysteresis h; h.prepare (sr); h.cook (0.14, 0.5, 0.75); pw::Biquad pe; pe.highShelf (2200.0, 6.0, sr);
          check ("hyst+pe", [&] (float v) { return h.process (pe.process (v) * 0.84); }); }
        { pw::Hysteresis h; h.prepare (sr); h.cook (0.14, 0.5, 0.75);
          check ("hyst", [&] (float v) { return h.process (v * 0.84); }); }
        { pw::Biquad b; b.peak (110.0, 1.4, 2.2, sr); check ("bump", [&] (float v) { return b.process (v); }); }
        { pw::Biquad b; b.lowpass (16000.0 * 1.7, 0.55, sr); check ("gap2", [&] (float v) { return b.process (v); }); }
        { pw::Biquad b; b.lowpass (16000.0 * 1.1, 0.75, sr); check ("gap1", [&] (float v) { return b.process (v); }); }
        {
            pw::Preamp424 p2; p2.prepare (sr); p2.trimDb = 36; p2.fader = 0.95f; p2.master = 0.85f; p2.octa = 0.25f; p2.starve = 0.35f; p2.highDb = 3; p2.lowDb = -2; p2.updateEQ (true);
            check ("pre-fuzz", [&] (float v) { return p2.process (v); });
            pw::Preamp424 p3 = p2; p3.reset(); pw::Tape424 t3; t3.prepare (sr); pw::Tape424::Settings s3; s3.sat = 0.5f; s3.wow = 0.08f; s3.dbx = true; s3.age = 0.1f;
            check ("pre+tape", [&] (float v) { return t3.process (p3.process (v), s3); });
            for (float sat : { 0.1f, 0.35f, 0.5f, 0.9f })
            {
                pw::Preamp424 p5 = p2; p5.reset(); pw::Tape424 t5; t5.prepare (sr); pw::Tape424::Settings s5; s5.sat = sat; s5.wow = 0; s5.flutter = 0; s5.hiss = 0; s5.age = 0; s5.dbx = false;
                char nm[32]; std::snprintf (nm, 32, "hot sat%.2f", sat);
                check (nm, [&] (float v) { return t5.process (p5.process (v) * 1.5f, s5); });
            }
            pw::Preamp424 p4 = p2; p4.reset(); pw::Tape424 t4; t4.prepare (sr); pw::Tape424::Settings s4 = s3; s4.dbx = false;
            check ("pre+tapeND", [&] (float v) { return t4.process (p4.process (v), s4); });
        }
        pw::Crusher cr; cr.prepare (sr); check ("crusher", [&] (float v) { return cr.process (v, 0.4f, true, 0.4f); });
        pw::GatedPlate gp; gp.prepare (sr); check ("plate", [&] (float v) { float l, r; gp.process (v, v, 0.4f, 0.5f, l, r); return l; });
        pw::BBDChorus bb; bb.prepare (sr); check ("bbd", [&] (float v) { float l, r; bb.process (v, 0, 0.4f, 0.5f, 1.0f, l, r); return l; });
        return 0;
    }
    if (argc > 2 && juce::String (argv[2]) == "hyst")
    {
        for (float sat : { 0.1f, 0.45f, 0.9f })
        {
            pw::Hysteresis h; h.prepare (48000.0); h.cook (0.05 + 0.9 * sat, 0.5, 0.75);
            float mx = 0; int blow = 0;
            for (int i = 0; i < 48000; ++i)
            {
                const double x = 0.3 * std::sin (2 * M_PI * 220.0 * i / 48000.0) * (0.6 + 2.4 * sat);
                const float y = h.process (x);
                if (y == 0.0f && i > 10) ++blow;
                mx = std::max (mx, std::abs (y));
                if (i < 6 || (i % 8000) == 0) std::printf ("  i=%d x=%.4f y=%.5f M=%.5f\n", i, x, y, h.M);
            }
            std::printf ("sat %.2f: max %.3f zeros %d  Ms=%.3f a=%.4f c=%.3f\n", sat, mx, blow, h.Ms, h.a, h.c);
        }
        return 0;
    }
    const double sr = 48000.0; const int block = 512; const int len = (int) (sr * 12.0);
    const juce::String outDir = argc > 1 ? argv[1] : ".";
    juce::AudioBuffer<float> in (2, len);
    makeGuitar (in, sr);
    std::printf ("input peak %.1f dBFS\n", juce::Decibels::gainToDecibels (in.getMagnitude (0, len)));

    std::unique_ptr<juce::AudioProcessor> proc (createPluginFilter());
    proc->setPlayConfigDetails (2, 2, sr, block);
    juce::WavAudioFormat wav;
    std::printf ("%-18s %8s %8s %6s %7s %6s\n", "preset", "peak", "rms", "nan", "dc", "cpu%");
    for (int p = 0; p < proc->getNumPrograms(); ++p)
    {
        proc->setCurrentProgram (p);
        proc->prepareToPlay (sr, block);
        juce::AudioBuffer<float> out (2, len);
        out.makeCopyOf (in);
        juce::MidiBuffer midi;
        const auto t0 = std::chrono::high_resolution_clock::now();
        for (int pos = 0; pos < len; pos += block)
        {
            const int n = std::min (block, len - pos);
            juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, n);
            proc->processBlock (view, midi);
        }
        const double secs = std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
        int nans = 0; double dc = 0;
        for (int i = 0; i < len; ++i) { const float v = out.getSample (0, i); if (! std::isfinite (v)) ++nans; dc += v; }
        std::printf ("%-18s %7.1fdB %7.1fdB %6d %7.4f %5.1f\n", proc->getProgramName (p).toRawUTF8(),
                     juce::Decibels::gainToDecibels (out.getMagnitude (0, len)), juce::Decibels::gainToDecibels (out.getRMSLevel (0, 0, len)),
                     nans, dc / len, 100.0 * secs / 9.0);
        juce::File f (outDir + "/" + proc->getProgramName (p).replaceCharacter (' ', '_') + ".wav");
        f.deleteFile();
        if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0)))
            w->writeFromAudioSampleBuffer (out, 0, len);
    }
    proc->releaseResources();
    return 0;
}
