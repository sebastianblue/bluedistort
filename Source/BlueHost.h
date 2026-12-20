#pragma once
// Shared glue for anything that hosts a Blue Room engine (Porta Warp, and the standalone Blue Room plugin).
#include <JuceHeader.h>
#include "Params.h"
#include "BlueRoom.h"

namespace pw
{
struct BlueHost
{
    virtual ~BlueHost() = default;
    virtual juce::AudioProcessorValueTreeState& hostState() = 0;
    virtual BlueRoom& engine() = 0;
    virtual juce::String hostName() const = 0;
    std::atomic<bool> panicRequest { false };

    void applyGrainPreset (int index)
    {
        auto& s = hostState();
        if (! juce::isPositiveAndBelow (index, (int) grainPresets().size())) return;
        for (int id : grainPresetParams)
            if (auto* prm = s.getParameter (pid (id)))
            {
                float val = prm->convertFrom0to1 (prm->getDefaultValue());
                for (auto& [pidx, pv] : grainPresets()[(size_t) index].v) if (pidx == id) val = pv;
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 (val));
                prm->endChangeGesture();
            }
        s.state.setProperty ("grainPreset", index, nullptr);
    }

    void putItBack()
    {
        for (int id : { GStut, GRev, GDrunk, GDive, GCrush, GRing })
            if (auto* prm = hostState().getParameter (pid (id)))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->getDefaultValue());
                prm->endChangeGesture();
            }
    }

    void grainPanic()
    {
        applyGrainPreset (0);
        if (auto* prm = hostState().getParameter (pid (GVol))) prm->setValueNotifyingHost (prm->getDefaultValue());
        panicRequest.store (true);
    }

    // the Blue Room parameters, shared by both plugins (same IDs, same ranges)
    static void addGrainParams (std::vector<std::unique_ptr<juce::RangedAudioParameter>>& v, bool withSource, bool onByDefault)
    {
        using namespace juce;
        auto pct = [] (float x, int) { return String (roundToInt (x * 100.0f)) + "%"; };
        auto times = [] (float x, int) { return String (x, 2) + "x"; };
        auto flt = [&] (int i, const char* name, NormalisableRange<float> r, float def, std::function<String (float, int)> fmt)
        { v.push_back (std::make_unique<AudioParameterFloat> (ParameterID { pid (i), 1 }, name, r, def, AudioParameterFloatAttributes().withStringFromValueFunction (fmt))); };
        v.push_back (std::make_unique<AudioParameterBool> (ParameterID { pid (GrainOn), 1 }, "Blue Room", onByDefault));
        if (withSource) v.push_back (std::make_unique<AudioParameterChoice> (ParameterID { pid (GSrc), 1 }, "Blue Room Listens To", grainSrcs(), 0));
        flt (Nerve,   "Nerve",        { 0.0f, 1.0f }, 0.65f, pct);
        v.push_back (std::make_unique<AudioParameterChoice> (ParameterID { pid (GMem), 1 }, "Memory", grainMems(), 1));
        flt (GVol,    "Grain Volume", { 0.0f, 1.2f }, 0.8f, pct);
        flt (GRoom,   "Grain Room",   { 0.0f, 1.6f }, 1.0f, pct);
        flt (Shimmer, "Shimmer",      { 0.0f, 1.2f }, 0.5f, pct);
        flt (Octaves, "Octaves",      { 0.0f, 1.0f }, 0.22f, pct);
        flt (Soft,    "Softness",     { 0.2f, 3.0f }, 1.0f, times);
        flt (Track,   "Track",        { 0.0f, 1.0f }, 0.8f, pct);
        flt (Wear,    "Wear",         { 0.0f, 3.0f }, 1.0f, times);
        flt (GStut,   "Grain Stutter",{ 0.0f, 1.0f }, 0.0f, pct);
        flt (GRev,    "Backwards",    { 0.0f, 1.0f }, 0.0f, pct);
        flt (GDrunk,  "Drunk",        { 0.0f, 1.0f }, 0.0f, pct);
        flt (GDive,   "Dive",         { 0.0f, 1.0f }, 0.0f, pct);
        flt (GCrush,  "Grain Crush",  { 0.0f, 1.0f }, 0.0f, pct);
        flt (GRing,   "Ring",         { 0.0f, 1.0f }, 0.0f, pct);
    }

    BlueRoom::Settings grainSettings()
    {
        auto& s = hostState();
        auto v = [&s] (int i) { auto* p = s.getRawParameterValue (pid (i)); return p ? p->load() : 0.0f; };
        BlueRoom::Settings bs;
        bs.nerve = v (Nerve); bs.volume = v (GVol); bs.space = v (GRoom); bs.shimmer = v (Shimmer); bs.octaves = v (Octaves);
        bs.soft = v (Soft); bs.wearRate = v (Wear); bs.stutter = v (GStut); bs.reverse = v (GRev); bs.drunk = v (GDrunk);
        bs.dive = v (GDive); bs.crush = v (GCrush); bs.ring = v (GRing);
        bs.memory = grainMemSecs[juce::jlimit (0, 2, (int) v (GMem))];
        return bs;
    }
};
} // namespace pw
