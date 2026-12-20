#pragma once

#include <JuceHeader.h>
#include "Params.h"
#include "DSP.h"
#include "Preamp424.h"
#include "Tape424.h"
#include "BBD.h"
#include "Weird.h"
#include "Weather.h"
#include "BlueHost.h"

class PortaWarpProcessor : public juce::AudioProcessor, public pw::BlueHost
{
public:
    PortaWarpProcessor();
    ~PortaWarpProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> outLevel { 0.0f }, preLevel { 0.0f }, ghostHz { 0.0f }, dbgTape { 0.0f }, dbgPost { 0.0f }, wx { 0.0f }, wy { 0.0f }, wz { 0.0f }, snagLevel { 0.0f };
    static constexpr int scopeSize = 2048;
    std::array<float, scopeSize> scope {};
    std::atomic<int> scopeWrite { 0 };

    // Blue Room (granular partner) - UI hooks
    pw::BlueRoom blue;
    juce::AudioProcessorValueTreeState& hostState() override { return apvts; }
    pw::BlueRoom& engine() override { return blue; }
    juce::String hostName() const override { return "Porta Warp"; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float v (int i) const { return p[i]->load(); }

    int currentProgram = 0;
    double sr = 44100.0;

    juce::dsp::Oversampling<float> oversampling { 1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true };
    juce::AudioBuffer<float> mono, scratch, gL;

    pw::PickupLoad pickup;
    pw::DropShifter drop;
    pw::GhostTracker ghost;
    pw::Preamp424 pre;
    pw::DCBlocker dc;
    pw::Crusher crusher;
    pw::Tape424 tape;
    pw::BBDChorus bbd;
    pw::Stutter stutter;
    pw::GatedPlate plate;
    pw::Memory mem;
    pw::SendLoop sendLoop;
    pw::LineAmp lineAmp[4];
    pw::Tape424 bounceTape[4];
    pw::Lorenz lorenz;

    juce::SmoothedValue<float> sTrim, sFader, sMaster, sOut, sRoom, sMix, sGhost;

    std::atomic<float>* p[pw::NumP] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PortaWarpProcessor)
};
