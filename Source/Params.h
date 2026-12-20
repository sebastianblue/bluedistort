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
        "mix", "output" };
    return ids[i];
}

inline const juce::StringArray& inModes()   { static juce::StringArray s { "Hi-Z DI", "424 MkI", "424 MkII" }; return s; }
inline const juce::StringArray& ghostInts() { static juce::StringArray s { "-2 oct", "-1 oct", "-5th", "unison", "+5th", "+1 oct", "+oct+5th" }; return s; }
inline const float ghostSemis[] = { -24.0f, -12.0f, -7.0f, 0.0f, 7.0f, 12.0f, 19.0f };
inline const juce::StringArray& speeds()    { static juce::StringArray s { "15/16 ips", "1 7/8 ips", "3 3/4 ips" }; return s; }
inline const juce::StringArray& modModes()  { static juce::StringArray s { "CE-2", "CE-1 Chorus", "CE-1 Vibrato" }; return s; }
} // namespace pw
