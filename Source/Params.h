#pragma once
#include <JuceHeader.h>

namespace pw
{
enum P
{
    InMode, Drop, Ghost, GhostInt,
    Trim, Low, High, Fader, Master,
    Octa, Starve, Clock, Lock, Crush,
    Speed, Wow, Flutter, TapeSat, Hiss, Dbx, Age,
    ModMode, Rate, Depth, ModLevel,
    Stut, Slice, Sens,
    Room, Decay, Gate,
    Mix, Output,
    Bounce, Snag, Battery, Palimp, SideB, Loop, Weather,
    GrainOn, GSrc, Nerve, GMem, GVol, GRoom, Shimmer, Octaves, Soft, Track, Wear,
    GStut, GRev, GDrunk, GDive, GCrush, GRing,
    NumP
};

inline const char* pid (int i)
{
    static const char* ids[NumP] = {
        "inmode", "drop", "ghost", "ghostint",
        "trim", "low", "high", "fader", "master",
        "octa", "starve", "clock", "lock", "crush",
        "speed", "wow", "flutter", "tapesat", "hiss", "dbx", "age",
        "modmode", "rate", "depth", "modlevel",
        "stut", "slice", "sens",
        "room", "decay", "gate",
        "mix", "output",
        "bounce", "snag", "battery", "palimp", "sideb", "loop", "weather",
        "grain", "gsrc", "nerve", "gmem", "gvol", "groom", "shimmer", "octaves", "soft", "track", "wear",
        "gstut", "grev", "gdrunk", "gdive", "gcrush", "gring" };
    return ids[i];
}

inline const juce::StringArray& inModes()   { static juce::StringArray s { "Hi-Z DI", "424 MkI", "424 MkII" }; return s; }
inline const juce::StringArray& ghostInts() { static juce::StringArray s { "-2 oct", "-1 oct", "-5th", "unison", "+5th", "+1 oct", "+oct+5th" }; return s; }
inline const float ghostSemis[] = { -24.0f, -12.0f, -7.0f, 0.0f, 7.0f, 12.0f, 19.0f };
inline const juce::StringArray& speeds()    { static juce::StringArray s { "15/16 ips", "1 7/8 ips", "3 3/4 ips" }; return s; }
inline const juce::StringArray& modModes()  { static juce::StringArray s { "CE-2", "CE-1 Chorus", "CE-1 Vibrato" }; return s; }
inline const juce::StringArray& grainSrcs() { static juce::StringArray s { "the deck", "the strings" }; return s; }
inline const juce::StringArray& grainMems() { static juce::StringArray s { "30 s", "1 min", "3 min" }; return s; }
inline const double grainMemSecs[] = { 30.0, 60.0, 180.0 };

// Blue Room's own presets - values straight from the 220A live.js
struct GrainPreset { const char* name; std::vector<std::pair<int, float>> v; };
inline const std::vector<GrainPreset>& grainPresets()
{
    static const std::vector<GrainPreset> list = {
        { "Clean",      {} },
        { "Church",     { {GRoom,1.6f},{Shimmer,1.1f},{Octaves,0.45f},{Soft,2.6f} } },
        { "Bad radio",  { {GRoom,0.3f},{Shimmer,0.0f},{GCrush,0.62f},{GRing,0.28f},{GDrunk,0.12f} } },
        { "Tape eater", { {GDive,0.55f},{GStut,0.3f},{GRev,0.35f},{Soft,0.5f} } },
        { "Seasick",    { {GDrunk,0.45f},{GRev,0.5f},{Shimmer,0.8f},{Soft,2.2f},{GRoom,1.3f} } },
        { "Gun",        { {GStut,0.95f},{GCrush,0.3f},{GRoom,0.5f},{Soft,0.3f} } },
    };
    return list;
}
inline const int grainPresetParams[] = { GRoom, Shimmer, Octaves, Soft, GStut, GRev, GDrunk, GDive, GCrush, GRing };
} // namespace pw
