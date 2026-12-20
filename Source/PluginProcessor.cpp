#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace pw;

namespace
{
struct Preset { const char* name; std::vector<std::pair<int, float>> v; };

const std::vector<Preset>& presets()
{
    static const std::vector<Preset> list = {
        { "Porta Jag",        { {InMode,1},{Drop,-2},{Trim,30},{Low,2},{High,-2},{Fader,0.8f},{Master,0.65f},{Speed,1},{Wow,0.25f},{Flutter,0.3f},
                                {TapeSat,0.45f},{Hiss,0.3f},{Dbx,1},{Age,0.2f},{ModMode,2},{Rate,0.3f},{Depth,0.55f},{ModLevel,0.9f},
                                {Room,0.3f},{Decay,0.35f},{Gate,0.6f},{Output,0} } },
        { "12-Bit Childhood", { {InMode,1},{Trim,26},{Clock,0.45f},{Lock,1},{Crush,0.35f},{ModMode,0},{ModLevel,0.6f},{Speed,0},{Wow,0.35f},
                                {Age,0.35f},{Hiss,0.4f},{Room,0.25f},{Gate,0.4f},{Output,0} } },
        { "Bakersfield Fuzz", { {InMode,0},{Trim,36},{Fader,0.95f},{Master,0.85f},{Octa,0.25f},{Starve,0.35f},{High,3},{Low,-2},{Speed,2},
                                {Wow,0.08f},{TapeSat,0.5f},{ModMode,0},{ModLevel,0.3f},{Room,0.2f},{Decay,0.3f},{Gate,0},{Output,-2} } },
        { "Bossa Chorus",     { {InMode,0},{Trim,8},{Fader,0.6f},{Master,0.6f},{Speed,2},{Wow,0.05f},{Flutter,0.05f},{TapeSat,0.2f},{Hiss,0.1f},
                                {ModMode,0},{Rate,0.45f},{Depth,0.6f},{ModLevel,1},{Room,0.25f},{Decay,0.5f},{Gate,0},{Output,0} } },
        { "Ghost Organ",      { {Ghost,0.6f},{GhostInt,1},{Trim,24},{Crush,0.15f},{ModMode,1},{ModLevel,0.7f},{Room,0.35f},{Decay,0.6f},{Gate,0},{Output,-2} } },
        { "Velcro Starve",    { {Trim,38},{Starve,0.8f},{Octa,0.1f},{Fader,0.9f},{Master,0.8f},{Dbx,1},{Age,0.4f},{Room,0.15f},{Output,-4} } },
        { "Stutter Tape",     { {Stut,0.7f},{Slice,0.35f},{Sens,0.6f},{Speed,1},{Wow,0.4f},{Age,0.5f},{ModMode,2},{ModLevel,0.5f},
                                {Room,0.3f},{Gate,0.5f},{Trim,24},{Output,6} } },
        { "Warped Baritone",  { {Drop,-5},{InMode,2},{Trim,34},{Low,4},{High,-4},{Speed,0},{Wow,0.5f},{Flutter,0.4f},{Age,0.4f},{Hiss,0.4f},
                                {ModMode,2},{ModLevel,1},{Rate,0.15f},{Depth,0.7f},{Room,0.4f},{Gate,0.7f},{Output,9} } },
        { "Clean DI",         { {InMode,0},{Trim,0},{Fader,0.75f},{Master,0.7f},{TapeSat,0.1f},{Wow,0},{Flutter,0},{Hiss,0},{Age,0},{Dbx,0},
                                {Room,0},{ModLevel,0},{Output,0} } },
    };
    return list;
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout PortaWarpProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> v;
    auto pct = [] (float x, int) { return String (roundToInt (x * 100.0f)) + "%"; };
    auto db  = [] (float x, int) { return String (x, 1) + " dB"; };
    auto flt = [&] (int i, const char* name, NormalisableRange<float> r, float def, std::function<String (float, int)> fmt)
    {
        v.push_back (std::make_unique<AudioParameterFloat> (ParameterID { pid (i), 1 }, name, r, def,
                        AudioParameterFloatAttributes().withStringFromValueFunction (fmt)));
    };
    auto choice = [&] (int i, const char* name, const StringArray& items, int def)
    { v.push_back (std::make_unique<AudioParameterChoice> (ParameterID { pid (i), 1 }, name, items, def)); };
    auto boolean = [&] (int i, const char* name, bool def)
    { v.push_back (std::make_unique<AudioParameterBool> (ParameterID { pid (i), 1 }, name, def)); };

    choice  (InMode,   "Input",        inModes(), 1);
    flt     (Drop,     "Drop",         { -12.0f, 0.0f, 1.0f }, 0.0f, [] (float x, int) { return x > -0.5f ? String ("off") : String (roundToInt (x)) + " st"; });
    flt     (Ghost,    "Ghost",        { 0.0f, 1.0f }, 0.0f, pct);
    choice  (GhostInt, "Ghost Interval", ghostInts(), 1);
    flt     (Trim,     "Trim",         { 0.0f, 40.0f, 0.1f }, 22.0f, db);
    flt     (Low,      "Low",          { -10.0f, 10.0f, 0.1f }, 0.0f, db);
    flt     (High,     "High",         { -10.0f, 10.0f, 0.1f }, 0.0f, db);
    flt     (Fader,    "Fader",        { 0.0f, 1.0f }, 0.75f, [] (float x, int) { return x < 0.001f ? String ("-inf") : String (Decibels::gainToDecibels (Preamp424::aTaper (x)), 1) + " dB"; });
    flt     (Master,   "Master",       { 0.0f, 1.0f }, 0.7f, [] (float x, int) { return x < 0.001f ? String ("-inf") : String (Decibels::gainToDecibels (Preamp424::aTaper (x)), 1) + " dB"; });
    flt     (Octa,     "Octa",         { 0.0f, 1.0f }, 0.0f, pct);
    flt     (Starve,   "Starve",       { 0.0f, 1.0f }, 0.0f, pct);
    flt     (Clock,    "Clock",        { 0.0f, 1.0f }, 0.0f, [] (float x, int) { return x < 0.001f ? String ("off") : String (48.0f * std::pow (2.0f, -x * 5.5f), 1) + "k"; });
    boolean (Lock,     "Clock Lock",   false);
    flt     (Crush,    "mu-Crush",     { 0.0f, 1.0f }, 0.0f, [] (float x, int) { return x < 0.001f ? String ("off") : String (12.0f - x * 9.0f, 1) + " bit"; });
    choice  (Speed,    "Tape Speed",   speeds(), 2);
    flt     (Wow,      "Wow",          { 0.0f, 1.0f }, 0.15f, [] (float x, int) { return String (0.06f + x * x * 3.0f, 2) + "%"; });
    flt     (Flutter,  "Flutter",      { 0.0f, 1.0f }, 0.15f, [] (float x, int) { return String (0.04f + x * x * 0.6f, 2) + "%"; });
    flt     (TapeSat,  "Tape Drive",   { 0.0f, 1.0f }, 0.35f, pct);
    flt     (Hiss,     "Hiss",         { 0.0f, 1.0f }, 0.2f, pct);
    boolean (Dbx,      "dbx",          true);
    flt     (Age,      "Age",          { 0.0f, 1.0f }, 0.1f, pct);
    choice  (ModMode,  "Mod Mode",     modModes(), 0);
    flt     (Rate,     "Mod Rate",     { 0.0f, 1.0f }, 0.35f, pct);
    flt     (Depth,    "Mod Depth",    { 0.0f, 1.0f }, 0.5f, pct);
    flt     (ModLevel, "Mod Level",    { 0.0f, 1.0f }, 0.0f, pct);
    flt     (Stut,     "Stutter",      { 0.0f, 1.0f }, 0.0f, pct);
    flt     (Slice,    "Slice",        { 0.0f, 1.0f }, 0.3f, [] (float x, int) { return String (roundToInt (12.0 + x * x * 900.0)) + " ms"; });
    flt     (Sens,     "Sensitivity",  { 0.0f, 1.0f }, 0.5f, pct);
    flt     (Room,     "Room",         { 0.0f, 1.0f }, 0.2f, pct);
    flt     (Decay,    "Decay",        { 0.0f, 1.0f }, 0.4f, pct);
    flt     (Gate,     "Gate",         { 0.0f, 1.0f }, 0.5f, [] (float x, int) { return x < 0.001f ? String ("off") : String (roundToInt (120 + x * 400)) + " ms"; });
    flt     (Mix,      "Mix",          { 0.0f, 1.0f }, 1.0f, pct);
    flt     (Output,   "Output",       { -24.0f, 12.0f, 0.1f }, 0.0f, db);

    return { v.begin(), v.end() };
}

PortaWarpProcessor::PortaWarpProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int i = 0; i < NumP; ++i)
        p[i] = apvts.getRawParameterValue (pid (i));
}

bool PortaWarpProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return in.size() <= out.size();
}

void PortaWarpProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    mono.setSize (1, samplesPerBlock);
    scratch.setSize (4, samplesPerBlock);
    oversampling.reset();
    oversampling.initProcessing ((size_t) samplesPerBlock);
    setLatencySamples ((int) std::round (oversampling.getLatencyInSamples()));

    pickup.prepare (sr);
    drop.prepare (sr);
    ghost.prepare (sr);
    pre.prepare (sr * 4.0);
    dc.prepare (sr); dc.reset();
    crusher.prepare (sr);
    tape.prepare (sr);
    bbd.prepare (sr);
    stutter.prepare (sr);
    plate.prepare (sr);

    for (auto* s : { &sTrim, &sFader, &sMaster, &sOut, &sRoom, &sMix, &sGhost }) s->reset (sr, 0.03);
    sTrim.setCurrentAndTargetValue (v (Trim));
    sFader.setCurrentAndTargetValue (v (Fader));
    sMaster.setCurrentAndTargetValue (v (Master));
    sOut.setCurrentAndTargetValue (v (Output));
    sRoom.setCurrentAndTargetValue (v (Room));
    sMix.setCurrentAndTargetValue (v (Mix));
    sGhost.setCurrentAndTargetValue (v (Ghost));
}

void PortaWarpProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    if (n == 0) return;
    if (mono.getNumSamples() < n) { mono.setSize (1, n, false, false, true); scratch.setSize (4, n, false, false, true); }

    float* m = mono.getWritePointer (0);
    float* dry = scratch.getWritePointer (0);
    for (int i = 0; i < n; ++i)
    {
        float s = 0.0f;
        for (int c = 0; c < numIn; ++c) s += buffer.getSample (c, i);
        m[i] = dry[i] = numIn > 0 ? s / (float) numIn : 0.0f;
    }

    // ---- block params
    pickup.mode = (int) v (InMode);
    const float dropSt = v (Drop);
    const float gSemis = ghostSemis[juce::jlimit (0, 6, (int) v (GhostInt))];
    sTrim.setTargetValue (v (Trim)); sFader.setTargetValue (v (Fader)); sMaster.setTargetValue (v (Master));
    sOut.setTargetValue (v (Output)); sRoom.setTargetValue (v (Room)); sMix.setTargetValue (v (Mix)); sGhost.setTargetValue (v (Ghost));
    pre.lowDb = v (Low); pre.highDb = v (High); pre.updateEQ();
    pre.octa = v (Octa); pre.starve = v (Starve);

    // ---- input: pickup loading, drop, ghost
    float* trimA = scratch.getWritePointer (1);
    float* faderA = scratch.getWritePointer (2);
    float* masterA = scratch.getWritePointer (3);
    const int nn = n;
    for (int i = 0; i < n; ++i)
    {
        float x = pickup.process (m[i]);
        x = drop.process (x, dropSt);
        x += ghost.process (x, sGhost.getNextValue(), gSemis);
        m[i] = x;
        { trimA[i] = sTrim.getNextValue(); faderA[i] = sFader.getNextValue(); masterA[i] = sMaster.getNextValue(); }
    }
    ghostHz.store (ghost.smoothF);

    // ---- 424 preamp at 4x
    {
        juce::dsp::AudioBlock<float> block (mono.getArrayOfWritePointers(), 1, (size_t) n);
        auto up = oversampling.processSamplesUp (block);
        float* u = up.getChannelPointer (0);
        const int un = (int) up.getNumSamples();
        const int osf = juce::jmax (1, un / n);
        for (int i = 0; i < un; ++i)
        {
            const int bi = juce::jmin (nn - 1, i / osf);
            if (i % osf == 0) { pre.trimDb = trimA[bi]; pre.fader = faderA[bi]; pre.master = masterA[bi]; }
            u[i] = pre.process (u[i]);
        }
        oversampling.processSamplesDown (block);
    }

    // ---- clock/crush, tape, BBD, stutter, plate
    Tape424::Settings ts;
    ts.speed = (int) v (Speed); ts.wow = v (Wow); ts.flutter = v (Flutter); ts.sat = v (TapeSat);
    ts.hiss = v (Hiss); ts.age = v (Age); ts.dbx = v (Dbx) > 0.5f;
    const float clock = v (Clock), crush = v (Crush);
    const bool lock = v (Lock) > 0.5f;
    const int modMode = (int) v (ModMode);
    const float rate = v (Rate), depth = v (Depth), modLevel = v (ModLevel);
    const float stut = v (Stut), slice = v (Slice), sens = v (Sens);
    const float decay = v (Decay), gateAmt = v (Gate);

    float* outL = buffer.getWritePointer (0);
    float* outR = numOut > 1 ? buffer.getWritePointer (1) : nullptr;
    float peakPre = 0.0f, peak = 0.0f, dbgT = 0.0f, dbgP = 0.0f;
    int sw = scopeWrite.load (std::memory_order_relaxed);

    for (int i = 0; i < n; ++i)
    {
        float x = dc.process (m[i]);
        peakPre = juce::jmax (peakPre, std::abs (x));
        x = crusher.process (x, clock, lock, crush);
        x = tape.process (x, ts);
        dbgT = juce::jmax (dbgT, std::abs (x));

        float l = x, r = x;
        if (modLevel > 0.001f) bbd.process (x, modMode, rate, depth, modLevel, l, r);
        stutter.process (l, r, stut, slice, sens);
        dbgP = juce::jmax (dbgP, std::abs (l));

        const float roomAmt = sRoom.getNextValue();
        float rl = 0.0f, rr = 0.0f;
        plate.process (0.5f * (l + r), dry[i], decay, gateAmt, rl, rr);
        const float rg = roomAmt * roomAmt * 1.4f;
        l += rl * rg; r += rr * rg;

        const float og = juce::Decibels::decibelsToGain (sOut.getNextValue());
        const float mx = sMix.getNextValue();
        l = dry[i] * (1.0f - mx) + l * og * mx;
        r = dry[i] * (1.0f - mx) + r * og * mx;
        if (! std::isfinite (l) || ! std::isfinite (r)) { l = r = 0.0f; }
        l = juce::jlimit (-4.0f, 4.0f, l); r = juce::jlimit (-4.0f, 4.0f, r);

        if (outR != nullptr) { outL[i] = l; outR[i] = r; }
        else outL[i] = 0.5f * (l + r);
        peak = juce::jmax (peak, std::abs (l), std::abs (r));

        scope[(size_t) sw] = 0.5f * (l + r);
        sw = (sw + 1) & (scopeSize - 1);
    }
    scopeWrite.store (sw, std::memory_order_relaxed);
    for (int c = 2; c < numOut; ++c) buffer.clear (c, 0, n);

    outLevel.store (juce::jmax (peak, outLevel.load() * 0.92f));
    dbgTape.store (juce::jmax (dbgT, dbgTape.load())); dbgPost.store (juce::jmax (dbgP, dbgPost.load()));
    preLevel.store (juce::jmax (peakPre, preLevel.load() * 0.92f));
}

// ---------------------------------------------------------------- programs / state
int PortaWarpProcessor::getNumPrograms() { return (int) presets().size(); }

const juce::String PortaWarpProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? presets()[(size_t) index].name : "";
}

void PortaWarpProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms())) return;
    currentProgram = index;
    // start from defaults, then apply the preset's overrides
    for (int i = 0; i < NumP; ++i)
        if (auto* prm = apvts.getParameter (pid (i)))
            prm->setValueNotifyingHost (prm->getDefaultValue());
    for (auto& [id, val] : presets()[(size_t) index].v)
        if (auto* prm = apvts.getParameter (pid (id)))
            prm->setValueNotifyingHost (prm->convertTo0to1 (val));
}

void PortaWarpProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void PortaWarpProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentProgram = tree.getProperty ("program", 0);
            apvts.replaceState (tree);
        }
}

juce::AudioProcessorEditor* PortaWarpProcessor::createEditor() { return new PortaWarpEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PortaWarpProcessor(); }
