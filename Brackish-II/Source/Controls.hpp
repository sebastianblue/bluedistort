#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
namespace brackish {
using std::clamp;
enum {Trim,Channel,Bass,Treble,Punch,Chew,
      Bow,Bloom,Shadow,Interval,Root,Alias,
      Drift,Codec,Time,Shift,Regen,Echo,
      Space,Decay,Burn,Gate,Mix,Out,N};
using Patch=std::array<float,N>;
struct Scene {const char* name; Patch v;};
inline constexpr Scene bank[]={
//  trim ch  bass hi  hit fold | bow ms sine st key clock | drift codec ms st fb echo | room s burn gate mix dB
{"Hot Input", {20,  2, 1,-2, 0, 0,   0, 63, 0,-12,40, 0,   0,  0,132, 0,12, 0,   0,1.6, 0, 0,100,-7}},
{"Bow Wire",  {14,  1, 2,-4, 0, 4,  68, 80,24,-12,40, 0,  31,  0,122, 0,14,11,  36,2.7,38,19, 96,0}},
{"Cut Room",  {17,  4,-3, 1, 0, 0,  16, 42, 0,  0,40, 0,  12,  0, 86, 0,15, 8,  81,3.9,87,79, 97,-6}},
{"Blue Light",{ 6, -1,-2, 6, 0, 0,   7, 25, 0,  0,45, 0,  54,  0, 88, 0,14,10,  27,1.4, 4, 0, 84,4}},
{"Split Lip", { 6,  0, 0, 3,95, 0,   0, 35, 0,  0,45, 0,  14,  0, 95, 0,15, 0,  17,1.1, 8, 0, 93,-5}},
{"Heat Haze", {10, -3, 1, 2, 0, 5,  29,110, 0,  0,45, 0,  74,-14,246, 0,26,23,  34,2.6,12, 0, 88,5}},
{"Bullfrog",  {17,  1, 3,-4, 0,75,   6, 36,62,-12,42,18,   9,  0, 37,-5,29,28,  12,1.1,32,30, 91,-7}},
{"Key Melt",  {14,  2,-2,-3,15,37,  19, 44,32,  7,45,80,  20,  0, 73, 7,48,39,  19,1.9,20, 0, 90,-2}},
{"Payphone",  {15,  1,-6, 5, 0, 8,   0, 42, 0,  0,40, 0,  12,100,147, 0,31,25,  13,1.7,27, 0,100,-3}},
{"Downstairs",{13,  0, 3,-5, 0,12,  33,145,80,-12,38, 0,  28,-32,268,-12,64,64,  32,3.1,42, 0, 92,1}},
{"Glass Rain",{ 9,  0,-4, 5, 0, 7,  54,160,27, 12,47, 0,  47,  0,345, 7,69,67,  46,4.2,12, 0, 93,2}},
{"Dead Air",  {23, -3, 0,-3,45,91,  20, 81,55, -5,36,63,  67,-80,180,-2,57,42,  65,2.9,70,65,96,-4}},
};
inline constexpr int count=sizeof(bank)/sizeof(Scene);
inline constexpr const char* names[N]={"Trim","Channel","Bass","Treble","Punch","Chew","Bow","Bloom","Shadow","Interval","Root","Alias","Drift","Codec","Time","Shift","Regen","Echo","Space","Decay","Burn","Gate","Mix","Output"};
inline constexpr const char* tips[N]={
    "Push the first stage. 0–40 dB of gain before the EQ.",
    "Drive the second stage independently of the input trim.",
    "100 Hz low shelf between the two gain stages.",
    "10 kHz high shelf between the two gain stages.",
    "Dig in to crossfade into a second, torn-speaker fuzz voice.",
    "Fold the pick attack. High settings starve and break up the tail.",
    "Layer a five-band harmonic voice under the guitar.",
    "Set how long the bowed voice takes to rise after a pick.",
    "Feed a pitch-following sine into the preamp. Play single notes.",
    "Transpose Shadow in semitones. Try −12 for a sub or +7 for a fifth.",
    "Tune the Alias sample clock. Start on your song’s tonic.",
    "Resample on a tuned clock. Turn up for metallic sidebands.",
    "Stereo double with slow wander and flutter. High settings go seasick.",
    "Left for A-law, right for µ-law. Center turns off the 8 kHz line.",
    "Short times color the attack. Longer times give distinct repeats.",
    "Transpose each echo again as it circulates. Zero gives a plain delay.",
    "Send filtered echoes across the stereo field and back into the delay.",
    "Blend in the pitched echo. Try 25 ms and +12 for a glassy double.",
    "Send to a stereo room with eight recirculating delay lines.",
    "Nominal low-frequency reverb decay time in seconds.",
    "Distort just the reverb return, leaving the direct pick intact.",
    "Cut the room off when you mute. Higher values close sooner.",
    "Blend with the latency-aligned direct signal. Zero is dry.",
    "Final trim in dB. Match levels before judging the tone."
};
inline constexpr Patch minimum={0,-18,-10,-10,0,0,0,5,0,-24,28,0,0,-100,12,-12,0,0,0,.25,0,0,0,-24};
inline constexpr Patch maximum={40,12,10,10,100,100,100,400,100,24,64,100,100,100,600,12,90,100,100,6,100,100,100,6};
inline float low(int i){return minimum[i];}
inline float high(int i){return maximum[i];}
inline bool discrete(int i){return i==Interval||i==Root||i==Shift;}
inline float valid(int i,float v){return clamp(discrete(i)?std::round(v):v,low(i),high(i));}
constexpr float tau=6.28318530718f;
inline float sat(float x){x=clamp(x,-3.f,3.f);return x*(27+x*x)/(27+9*x*x);}
inline float pole(float hz,float fs){return -std::expm1(-tau*hz/fs);}
inline float db(float v){return std::exp2(v*.16609640474f);}
inline float follow(float& z,float x,float k){return z+=k*(x-z);}
inline float wrap(float v){return v-std::floor(v);}
inline float lerp(float a,float b,float f){return a+(b-a)*f;}
struct Delay {
    std::vector<float> b;int w=0;
    void size(int n){b.assign(n,0);w=0;}
    void clear(){std::fill(b.begin(),b.end(),0);w=0;}
    void push(float x){b[w]=x;if(++w==int(b.size()))w=0;}
    float at(int d)const{int i=w-d;return b[i<0?i+int(b.size()):i];}
    float read(float d) const{
        int k=int(d);float t=d-k;
        float a=at(k-1),p=at(k),q=at(k+1),b2=at(k+2);
        return p+.5f*t*(q-a+t*(2*a-5*p+4*q-b2+t*(3*(p-q)+b2-a)));
    }
};
}
