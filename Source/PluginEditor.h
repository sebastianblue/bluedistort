#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

namespace ui
{
// ---------------------------------------------------------------- palette / type
struct Ink
{
    static juce::Colour paper()  { return juce::Colour (0xfff4efe4); }
    static juce::Colour paper2() { return juce::Colour (0xffebe3d3); }
    static juce::Colour ink()    { return juce::Colour (0xff1b1814); }
    static juce::Colour soft()   { return juce::Colour (0xff6d655a); }
    static juce::Colour coral()  { return juce::Colour (0xffe8795a); }
    static juce::Colour teal()   { return juce::Colour (0xff2e8c7a); }
    static juce::Colour blue()   { return juce::Colour (0xff2440a8); }
    static juce::Colour mustard(){ return juce::Colour (0xffd9a43b); }
    static juce::Colour plum()   { return juce::Colour (0xff7b2d5b); }
    static juce::Colour leaf()   { return juce::Colour (0xff3f9b55); }
    static juce::Colour cream()  { return juce::Colour (0xfff2dcc2); }

    static juce::Font serif (float h, bool bold = false, bool italic = false)
    {
        int style = (bold ? juce::Font::bold : 0) | (italic ? juce::Font::italic : 0);
        return juce::Font (juce::FontOptions ("Baskerville", h, style));
    }
};

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Font getPopupMenuFont() override { return Ink::serif (16.0f); }
};

// ---------------------------------------------------------------- controls
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& label, juce::Colour accent);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::Slider slider;
private:
    juce::String label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

class Fader : public juce::Component
{
public:
    Fader (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& label);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::Slider slider;
private:
    juce::String label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// a small square / pill that cycles a choice or toggles a bool parameter
class Pill : public juce::Component, private juce::AudioProcessorParameter::Listener, private juce::AsyncUpdater
{
public:
    Pill (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& caption, juce::Colour accent,
          std::function<juce::String (int)> shortName = {});
    ~Pill() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    void parameterValueChanged (int, float) override { triggerAsyncUpdate(); }
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override { repaint(); }
    juce::RangedAudioParameter* param = nullptr;
    juce::String caption;
    juce::Colour accent;
    std::function<juce::String (int)> shortName;
};

// ---------------------------------------------------------------- generative art
class InkArt : public juce::Component
{
public:
    InkArt();
    void paint (juce::Graphics&) override;
    void resized() override;

    struct Drive
    {
        float level = 0, pre = 0, drive = 0.5f, starve = 0, octa = 0, clock = 0, crush = 0, wow = 0, flutter = 0,
              age = 0, hiss = 0, modRate = 0, modLevel = 0, stutter = 0, ghost = 0, ghostHz = 110, room = 0, drop = 0,
              battery = 0, snag = 0, palimp = 0, sideB = 0, loop = 0, bounce = 0, weather = 0, wx = 0, wy = 0, wz = 0;
    };
    void step (const Drive& d, float dt);
    void addGrain (float pan, float wear, float len, float shift, int kind, bool rev);

private:
    struct Splinter { float x, y, len, life, wear, shift; int kind; bool rev; };
    std::vector<Splinter> splinters;
    void render();
    juce::Image img, prev, ghosts[4];
    int ghostIdx = 0;
    float ghostTimer = 0, flicker = 0, humRoll = 0;
    juce::Path deckle;
    float t = 0, stutT = 0, stutHold = 0, ripple = 0, pal = 0;
    Drive d;
    juce::Random rng { 77 };
    int lowW = 232, lowH = 232;
};

class WeatherPanel : public juce::Component
{
public:
    explicit WeatherPanel (juce::AudioProcessorValueTreeState&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void setForecast (const juce::String& f) { if (f != forecast) { forecast = f; repaint(); } }
    bool getForecastEmpty() const { return forecast.isEmpty(); }
private:
    std::vector<std::unique_ptr<Knob>> knobs;
    juce::StringArray captions;
    juce::String forecast;
};

// an underlined serif word that does something when clicked
class InkButton : public juce::Component
{
public:
    InkButton (juce::String t, std::function<void()> f) : text (std::move (t)), onClick (std::move (f)) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
    juce::String text;
    std::function<void()> onClick;
    bool selected = false, loud = false;
};

class BlueRoomPanel : public juce::Component
{
public:
    explicit BlueRoomPanel (pw::BlueHost&);
    juce::String title { "Blue Room" }, subtitle { "it listens, keeps your playing, and splices it back to you" };
    void paint (juce::Graphics&) override;
    void resized() override;
    void pushLog (const juce::String& line);
    void refresh();
private:
    pw::BlueHost& proc;
    std::vector<std::unique_ptr<Knob>> knobs, damage;
    std::vector<std::unique_ptr<Pill>> pills;
    std::vector<std::unique_ptr<InkButton>> presets;
    std::unique_ptr<InkButton> putBack, panic;
    juce::StringArray log;
    juce::Rectangle<int> damageCap, presetCap, logArea;
};

class VUMeter : public juce::Component
{
public:
    explicit VUMeter (juce::String name) : title (std::move (name)) {}
    void setLevel (float linear);
    void paint (juce::Graphics&) override;
private:
    juce::String title;
    float needle = 0.0f, vel = 0.0f;
};

class Scope : public juce::Component
{
public:
    explicit Scope (PortaWarpProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    PortaWarpProcessor& proc;
};
} // namespace ui

class PortaWarpEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PortaWarpEditor (PortaWarpProcessor&);
    ~PortaWarpEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void tick() { timerCallback(); } // used by the offline UI snapshot test
    void showWeather (bool b) { weatherOpen = b; weatherPanel.setVisible (b); repaint(); }
    void showBlue (bool b) { blueOpen = b; bluePanel.setVisible (b); repaint(); }

private:
    void timerCallback() override;
    void stepPreset (int delta);
    ui::Knob& K (const char* id) { return *knobs.at (id); }

    PortaWarpProcessor& proc;
    ui::Look look;
    std::map<juce::String, std::unique_ptr<ui::Knob>> knobs;
    std::vector<std::unique_ptr<ui::Pill>> pills;
    std::map<juce::String, ui::Pill*> pillMap;
    ui::Fader fader, master;
    ui::InkArt art;
    ui::VUMeter vuPre { "PRE" }, vuOut { "OUT" };
    ui::Scope scope;
    ui::WeatherPanel weatherPanel;
    bool weatherOpen = false;
    juce::Rectangle<int> weatherLink, blueLink;
    ui::BlueRoomPanel bluePanel;
    bool blueOpen = false;
    int lastSerial = 0, lastEvent = 0;
    juce::String describeIntent();
    float forecastTimer = 0;
    juce::Image grain;
    juce::Rectangle<int> presetBar, leftArrow, rightArrow, bottomPanel;
    struct Heading { juce::String text; juce::Point<int> pos; float size; };
    std::vector<Heading> headings;
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> captions;
    std::vector<int> dividers;
    double lastTime = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PortaWarpEditor)
};
