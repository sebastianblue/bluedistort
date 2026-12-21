#pragma once
#include <JuceHeader.h>
#include "Codec.h"

namespace buf
{
struct Preset { const char* name; const char* file; std::vector<std::pair<const char*, float>> values; };
const std::vector<Preset>& presets();
}

class BufferingProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    BufferingProcessor();
    ~BufferingProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Buffering"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return program; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState state;
    buf::Codec codec;
    std::atomic<float> inLevel { 0.0f }, outLevel { 0.0f };
    int program = 0;

private:
    void handleAsyncUpdate() override;
    buf::Settings readSettings() const;

    buf::Room room;
    juce::AudioBuffer<float> wet, dryLine;
    int dryW = 0;
    std::atomic<int> pendingLatency { 0 };
    float mixS = 1.0f, gainS = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BufferingProcessor)
};
