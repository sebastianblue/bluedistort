#pragma once
#include <JuceHeader.h>
#include "BufferingPlugin.h"

namespace w95
{
// the 1995 desktop palette
const juce::Colour face   { 0xffc0c0c0 }, shadow { 0xff808080 }, dark { 0xff000000 }, light { 0xffffffff },
                   hilite { 0xffdfdfdf }, navy { 0xff000080 }, teal { 0xff008080 }, text { 0xff000000 },
                   lcdGreen { 0xff00ff00 }, lcdDim { 0xff006000 }, lostRed { 0xffff0000 }, info { 0xffffffe1 };

juce::Font font (float h = 12.0f, bool bold = false);
void raised (juce::Graphics&, juce::Rectangle<int>, bool deep = true);
void sunken (juce::Graphics&, juce::Rectangle<int>, bool deep = true);
void etched (juce::Graphics&, juce::Rectangle<int>, const juce::String& title);

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font(); }
    void drawPopupMenuBackground (juce::Graphics&, int, int) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool, bool, bool, bool, bool,
                            const juce::String&, const juce::String&, const juce::Drawable*, const juce::Colour*) override;
    juce::Font getPopupMenuFont() override { return font(); }
    void getIdealPopupMenuItemSize (const juce::String&, bool, int, int&, int&) override;
    int getPopupMenuBorderSize() override { return 3; }
    juce::Font getLabelFont (juce::Label&) override { return font(); }
};

// a labelled trackbar: "Loss:  [-----|-----]  64 kbps"
class Trackbar : public juce::Component
{
public:
    Trackbar (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& label);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
private:
    juce::String label;
    juce::RangedAudioParameter* param;
    juce::AudioProcessorValueTreeState::SliderAttachment att;
};

// radio buttons bound to a choice parameter
class RadioRow : public juce::Component, private juce::AudioProcessorParameter::Listener, private juce::AsyncUpdater
{
public:
    RadioRow (juce::AudioProcessorValueTreeState&, const juce::String& id, int groupId);
    ~RadioRow() override;
    void resized() override;
private:
    void parameterValueChanged (int, float) override { triggerAsyncUpdate(); }
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override;
    juce::RangedAudioParameter* param;
    juce::OwnedArray<juce::ToggleButton> buttons;
};

class Spectrum : public juce::Component
{
public:
    explicit Spectrum (BufferingProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void tick();
private:
    BufferingProcessor& proc;
    float kept[buf::kSpec] {}, lost[buf::kSpec] {}, peak[buf::kSpec] {};
};
} // namespace w95

class BufferingEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BufferingEditor (BufferingProcessor&);
    ~BufferingEditor() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void tick() { timerCallback(); }

private:
    void timerCallback() override;
    void showPresetMenu (juce::Point<int> where, bool start);
    void showReadme (bool show);
    void loadPreset (int i);
    juce::String title() const;

    BufferingProcessor& proc;
    w95::Look look;
    w95::Trackbar loss, speed, weight, bw, lowcut, packets, burst, verb, vsize, mix, out;
    w95::RadioRow mode, pmode;
    juce::ToggleButton freeze { "Freeze" };
    juce::AudioProcessorValueTreeState::ButtonAttachment freezeAtt;
    w95::Spectrum spectrum;
    juce::TextButton okButton { "OK" }, backButton { "< Back" }, nextButton { "Next >" }, presetsButton { "Presets..." };

    juce::Rectangle<int> window, titleBar, menuBar, codecBox, netBox, roomBox, outBox, specBox, connBox, statusBar,
                         taskbar, goButton, taskButton, tray, iconPresets, iconBin, iconReadme, menuFile, menuHelp, readmeBox, closeBox;
    int selectedIcon = -1;
    bool readme = false, dialog = false;
    float quality = 1.0f, kbpsShown = 0.0f;
    int lostShown = 0, frame = 0;
    juce::String clock;
};
