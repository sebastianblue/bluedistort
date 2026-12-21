#include "BufferingPlugin.h"
#include "BufferingEditor.h"

namespace buf
{
const std::vector<Preset>& presets()
{
    // loss speed mode weight bw lowcut packets burst pmode freeze verb vsize mix out
    static const std::vector<Preset> p = {
        { "Clean Line",        "CLEAN.CFG",    { {"loss",0.12f}, {"speed",0.5f}, {"mode",0}, {"packets",0.0f} } },
        { "128 kbps",          "128K.CFG",     { {"loss",0.42f}, {"speed",0.5f} } },
        { "56k Modem",         "MODEM.CFG",    { {"loss",0.8f}, {"speed",0.5f}, {"bw",4200.0f}, {"packets",0.04f}, {"burst",0.2f}, {"pmode",2} } },
        { "Voicemail",         "VMAIL.CFG",    { {"loss",0.9f}, {"speed",0.75f}, {"bw",3400.0f}, {"lowcut",300.0f}, {"weight",-0.3f}, {"packets",0.07f}, {"burst",0.25f}, {"out",0.3f} } },
        { "Video Call Freeze", "VIDCALL.CFG",  { {"loss",0.62f}, {"speed",0.75f}, {"packets",0.28f}, {"burst",0.7f}, {"pmode",1}, {"bw",7000.0f} } },
        { "Bad Wi-Fi",         "WIFI.CFG",     { {"loss",0.5f}, {"packets",0.35f}, {"burst",0.45f}, {"pmode",0}, {"out",1.4f} } },
        { "Inverse Ghost",     "GHOST.CFG",    { {"loss",0.72f}, {"mode",1}, {"verb",0.3f}, {"vsize",0.7f}, {"out",2.0f} } },
        { "Jitter Water",      "JITTER.CFG",   { {"loss",0.55f}, {"mode",2}, {"speed",0.25f} } },
        { "Slow Smear",        "SMEAR.CFG",    { {"loss",0.78f}, {"speed",0.0f}, {"verb",0.45f}, {"vsize",0.85f}, {"out",0.8f} } },
        { "Dark Stream",       "DARK.CFG",     { {"loss",0.7f}, {"weight",-1.0f}, {"speed",0.25f} } },
        { "Ringtone 1999",     "RING99.CFG",   { {"loss",0.85f}, {"weight",1.0f}, {"lowcut",450.0f}, {"speed",1.0f}, {"out",3.0f} } },
        { "Room Upload",       "UPLOAD.CFG",   { {"loss",0.66f}, {"speed",0.25f}, {"verb",0.7f}, {"vsize",0.6f}, {"packets",0.1f}, {"pmode",2}, {"burst",0.5f}, {"out",0.8f} } },
        { "Half Here",         "HALF.CFG",     { {"loss",0.75f}, {"mode",2}, {"packets",0.15f}, {"pmode",2}, {"mix",0.5f}, {"out",1.0f} } },
    };
    return p;
}
}

static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v * 100.0f)) + "%"; });
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "loss", 1 }, "Loss", NormalisableRange<float> (0.0f, 1.0f), 0.42f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (buf::kbpsForLoss (v))) + " kbps"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "speed", 1 }, "Speed", NormalisableRange<float> (0.0f, 1.0f, 0.25f), 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (buf::Codec::hopFor (buf::Codec::indexForSpeed (v), 48000.0)) + " smp"; })));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode", StringArray { "Standard", "Inverse", "Jitter" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "weight", 1 }, "Weighting", NormalisableRange<float> (-1.0f, 1.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return std::abs (v) < 0.05f ? String ("Neutral") : (v < 0 ? "Dark " : "Bright ") + String (juce::roundToInt (std::abs (v) * 100.0f)); })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "bw", 1 }, "Bandwidth", NormalisableRange<float> (1000.0f, 20000.0f, 0.0f, 0.4f), 20000.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v / 1000.0f, 1) + " kHz"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "lowcut", 1 }, "Low cut", NormalisableRange<float> (20.0f, 2000.0f, 0.0f, 0.35f), 20.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v)) + " Hz"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "packets", 1 }, "Packet loss", NormalisableRange<float> (0.0f, 1.0f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "burst", 1 }, "Burst", NormalisableRange<float> (0.0f, 1.0f), 0.3f, pct));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "pmode", 1 }, "Lost packets", StringArray { "Drop", "Repeat", "Conceal" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "freeze", 1 }, "Freeze", false));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "verb", 1 }, "Room", NormalisableRange<float> (0.0f, 1.0f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "vsize", 1 }, "Room size", NormalisableRange<float> (0.0f, 1.0f), 0.5f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 1.0f), 1.0f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "out", 1 }, "Output", NormalisableRange<float> (-24.0f, 12.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    return l;
}

BufferingProcessor::BufferingProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "BUFFERING", makeLayout())
{
    state.state.setProperty ("program", 1, nullptr);
    program = 1;
}

bool BufferingProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet(), in = l.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

buf::Settings BufferingProcessor::readSettings() const
{
    buf::Settings s;
    auto v = [this] (const char* id) { return state.getRawParameterValue (id)->load(); };
    s.loss = v ("loss"); s.speed = v ("speed"); s.mode = (int) v ("mode"); s.weight = v ("weight");
    s.bandwidth = v ("bw"); s.lowcut = v ("lowcut"); s.packets = v ("packets"); s.burst = v ("burst");
    s.pmode = (int) v ("pmode"); s.freeze = v ("freeze") > 0.5f;
    return s;
}

void BufferingProcessor::prepareToPlay (double sr, int block)
{
    codec.prepare (sr);
    // start on the frame size the Speed control asks for so the first latency report is right
    const auto s = readSettings();
    {
        buf::Settings q = s; q.packets = 0.0f;
        for (int i = 0; i < 3 && codec.currentIndex() != buf::Codec::indexForSpeed (s.speed); ++i)
        {
            juce::AudioBuffer<float> w (2, juce::jmax (1, codec.latency())); w.clear();
            codec.process (w.getWritePointer (0), w.getWritePointer (1), w.getNumSamples(), q);
        }
        codec.lostPackets.store (0); codec.sentPackets.store (0);
    }
    room.prepare (sr);
    wet.setSize (2, juce::jmax (block, 16));
    dryLine.setSize (2, buf::Codec::hopFor (0, sr) * 2 + juce::jmax (block, 16) + 8);
    dryLine.clear(); dryW = 0;
    setLatencySamples (codec.latency());
    pendingLatency.store (codec.latency());
    mixS = state.getRawParameterValue ("mix")->load();
    gainS = juce::Decibels::decibelsToGain (state.getRawParameterValue ("out")->load());
}

void BufferingProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = getTotalNumOutputChannels();
    if (n == 0) return;
    if (inCh == 1 && outCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);
    if (wet.getNumSamples() < n) wet.setSize (2, n, false, false, true);   // only if the host lies about block size

    const auto s = readSettings();
    float* bl = buffer.getWritePointer (0);
    float* br = buffer.getWritePointer (outCh > 1 ? 1 : 0);
    float peakIn = 0.0f;
    for (int i = 0; i < n; ++i) peakIn = juce::jmax (peakIn, std::abs (bl[i]), std::abs (br[i]));

    float* wl = wet.getWritePointer (0);
    float* wr = wet.getWritePointer (1);
    std::copy (bl, bl + n, wl);
    std::copy (br, br + n, wr);
    room.process (wl, wr, n, state.getRawParameterValue ("verb")->load(), state.getRawParameterValue ("vsize")->load());
    codec.process (wl, wr, n, s);

    // dry path delayed by the codec latency so Mix lines up
    const int len = dryLine.getNumSamples();
    const int lat = codec.latency();
    float* dl = dryLine.getWritePointer (0);
    float* dr = dryLine.getWritePointer (1);
    const float mixT = state.getRawParameterValue ("mix")->load();
    const float gainT = juce::Decibels::decibelsToGain (state.getRawParameterValue ("out")->load());
    float peakOut = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        dl[dryW] = bl[i]; dr[dryW] = br[i];
        int rp = dryW - lat; if (rp < 0) rp += len;
        if (++dryW >= len) dryW = 0;
        mixS += 0.002f * (mixT - mixS);
        gainS += 0.002f * (gainT - gainS);
        const float yl = (dl[rp] * (1.0f - mixS) + wl[i] * mixS) * gainS;
        const float yr = (dr[rp] * (1.0f - mixS) + wr[i] * mixS) * gainS;
        bl[i] = yl; if (outCh > 1) br[i] = yr;
        peakOut = juce::jmax (peakOut, std::abs (yl), std::abs (yr));
    }
    inLevel.store (juce::jmax (peakIn, inLevel.load() * 0.9f));
    outLevel.store (juce::jmax (peakOut, outLevel.load() * 0.9f));

    if (lat != pendingLatency.load()) { pendingLatency.store (lat); triggerAsyncUpdate(); }
}

void BufferingProcessor::handleAsyncUpdate() { setLatencySamples (pendingLatency.load()); }

int BufferingProcessor::getNumPrograms() { return (int) buf::presets().size(); }
const juce::String BufferingProcessor::getProgramName (int i)
{
    return juce::isPositiveAndBelow (i, getNumPrograms()) ? juce::String (buf::presets()[(size_t) i].name) : juce::String();
}

void BufferingProcessor::setCurrentProgram (int i)
{
    if (! juce::isPositiveAndBelow (i, getNumPrograms())) return;
    program = i;
    state.state.setProperty ("program", i, nullptr);
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            r->setValueNotifyingHost (r->getDefaultValue());
    for (auto& [id, v] : buf::presets()[(size_t) i].values)
        if (auto* r = state.getParameter (id))
            r->setValueNotifyingHost (r->convertTo0to1 (v));
}

void BufferingProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    state.state.setProperty ("program", program, nullptr);
    if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void BufferingProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (state.state.getType()))
        {
            state.replaceState (juce::ValueTree::fromXml (*xml));
            program = (int) state.state.getProperty ("program", 1);
        }
}

juce::AudioProcessorEditor* BufferingProcessor::createEditor() { return new BufferingEditor (*this); }

#ifndef BUF_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BufferingProcessor(); }
#endif
