#pragma once
// Blue Room as its own plugin: the 220A splicing partner on any track.
#include <JuceHeader.h>
#include "BlueHost.h"
#include "PluginEditor.h"

class BlueRoomProcessor : public juce::AudioProcessor, public pw::BlueHost
{
public:
    BlueRoomProcessor()
        : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          apvts (*this, nullptr, "PARAMS", layout()) {}

    static juce::AudioProcessorValueTreeState::ParameterLayout layout()
    {
        std::vector<std::unique_ptr<juce::RangedAudioParameter>> v;
        addGrainParams (v, false, true);
        return { v.begin(), v.end() };
    }

    juce::AudioProcessorValueTreeState& hostState() override { return apvts; }
    pw::BlueRoom& engine() override { return blue; }
    juce::String hostName() const override { return "Blue Room"; }

    void prepareToPlay (double sr, int block) override { blue.prepare (sr, block); wet.setSize (2, block); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
        return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
            && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo()) && in.size() <= out.size();
    }

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), nin = getTotalNumInputChannels(), nout = getTotalNumOutputChannels();
        if (n == 0) return;
        if (wet.getNumSamples() < n) wet.setSize (2, n, false, false, true);
        if (panicRequest.exchange (false)) blue.panic();
        const bool on = apvts.getRawParameterValue ("grain")->load() > 0.5f;
        if (! on) { for (int c = nin; c < nout; ++c) b.copyFrom (c, 0, b, 0, 0, n); return; }
        const float track = apvts.getRawParameterValue ("track")->load();
        float* wl = wet.getWritePointer (0); float* wr = wet.getWritePointer (1);
        const float* inL = b.getReadPointer (0); const float* inR = b.getReadPointer (nin > 1 ? 1 : 0);
        float pk = 0;
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.5f * (inL[i] + inR[i]);
            blue.listen (x);
            wl[i] = inL[i] * track; wr[i] = inR[i] * track;
        }
        blue.render (wl, wr, n, grainSettings());
        for (int i = 0; i < n; ++i)
        {
            float l = juce::jlimit (-4.0f, 4.0f, wl[i]), r = juce::jlimit (-4.0f, 4.0f, wr[i]);
            if (nout > 1) { b.setSample (0, i, l); b.setSample (1, i, r); } else b.setSample (0, i, 0.5f * (l + r));
            pk = juce::jmax (pk, std::abs (l), std::abs (r));
        }
        outLevel.store (juce::jmax (pk, outLevel.load() * 0.92f));
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return (int) pw::grainPresets().size(); }
    int getCurrentProgram() override { return apvts.state.getProperty ("grainPreset", 0); }
    void setCurrentProgram (int i) override { applyGrainPreset (i); }
    const juce::String getProgramName (int i) override { return juce::isPositiveAndBelow (i, getNumPrograms()) ? pw::grainPresets()[(size_t) i].name : ""; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& d) override { if (auto x = apvts.copyState().createXml()) copyXmlToBinary (*x, d); }
    void setStateInformation (const void* data, int size) override
    {
        if (auto x = getXmlFromBinary (data, size)) if (x->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*x));
    }

    juce::AudioProcessorValueTreeState apvts;
    pw::BlueRoom blue;
    std::atomic<float> outLevel { 0.0f };
private:
    juce::AudioBuffer<float> wet;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BlueRoomProcessor)
};

class BlueRoomEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BlueRoomEditor (BlueRoomProcessor&);
    ~BlueRoomEditor() override { setLookAndFeel (nullptr); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick() { timerCallback(); }
private:
    void timerCallback() override;
    juce::String describe();
    BlueRoomProcessor& proc;
    ui::Look look;
    ui::InkArt art;
    ui::BlueRoomPanel panel;
    ui::VUMeter vu { "OUT" };
    juce::Image grain;
    int lastSerial = 0, lastEvent = 0;
    double lastTime = 0;
};
