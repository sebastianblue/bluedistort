#include "BlueRoomPlugin.h"
using namespace ui;

BlueRoomEditor::BlueRoomEditor (BlueRoomProcessor& p) : AudioProcessorEditor (&p), proc (p), panel (p)
{
    setLookAndFeel (&look);
    panel.title = "Live";
    panel.subtitle = "Music 220A, made into a plugin. Play; it answers.";
    addAndMakeVisible (art);
    addAndMakeVisible (panel);
    addAndMakeVisible (vu);
    grain = juce::Image (juce::Image::ARGB, 300, 300, true);
    {
        juce::Graphics gg (grain);
        juce::Random r (42);
        for (int i = 0; i < 5000; ++i)
        {
            gg.setColour ((r.nextBool() ? juce::Colours::black : juce::Colours::white).withAlpha (r.nextFloat() * 0.05f));
            gg.fillRect ((float) r.nextInt (300), (float) r.nextInt (300), 1.0f + r.nextFloat(), 1.0f + r.nextFloat());
        }
    }
    lastSerial = proc.blue.intentSerial.load();
    lastEvent = proc.blue.eventW.load();
    setSize (620, 880);
    lastTime = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (30);
}

void BlueRoomEditor::paint (juce::Graphics& g)
{
    g.fillAll (Ink::paper());
    g.setTiledImageFill (grain, 0, 0, 1.0f);
    g.fillAll();
    g.setColour (Ink::ink());
    g.setFont (Ink::serif (46.0f, true));
    g.drawText ("Blue Room", 26, 14, 400, 52, juce::Justification::centredLeft);
    g.setFont (Ink::serif (15.0f, false, true));
    g.setColour (Ink::soft());
    g.drawText (juce::String (juce::CharPointer_UTF8 ("Sebastian Blue  \xc2\xb7  a live splicing partner")), 30, 62, 400, 20, juce::Justification::centredLeft);
}

void BlueRoomEditor::resized()
{
    vu.setBounds (getWidth() - 140, 16, 112, 66);
    art.setBounds (20, 96, getWidth() - 40, 240);
    panel.setBounds (20, 346, getWidth() - 40, 520);
}

juce::String BlueRoomEditor::describe()
{
    const int k = proc.blue.intentKind.load();
    const float ago = proc.blue.intentAgo.load(), sh = proc.blue.intentShift.load();
    auto when = [ago] { return ago < 0 ? juce::String ("just now") : ago < 60 ? juce::String (juce::roundToInt (ago)) + " seconds back" : juce::String (ago / 60.0f, 1) + " minutes back"; };
    const int s = juce::roundToInt (sh);
    const juce::String shift = s == 0 ? juce::String() : s == 12 ? ", an octave up" : s == -12 ? ", an octave down" : s == 7 ? ", up a fifth" : s == -5 ? ", down a fourth"
                             : ", nudged " + juce::String (s > 0 ? "up " : "down ") + juce::String (std::abs (s)) + (std::abs (s) == 1 ? " semitone" : " semitones");
    juce::Random r;
    switch (k)
    {
        case 1: return ago < 0 ? "Holding this under you." : "Holding this under you, stretched out of a note from " + when() + shift + ".";
        case 2: return juce::StringArray { "Lots of notes. Throwing some back at you.", "Scattering your attacks around the room.", "That got busy. Joining in, in pieces." }[r.nextInt (3)];
        case 3: return ago < 0 ? "Retracing your playing." : "Retracing your playing from " + when() + shift + ". I'll jump when the harmony pulls me somewhere else.";
        case 4: return "Echoing that phrase back to you, a beat late.";
        case 5: return "Answering with something from " + when() + shift + ". You probably forgot playing it.";
        case 6: return juce::StringArray { "Laying out.", "Laying out. Your turn." }[r.nextInt (2)];
        default: return "Listening. Play something.";
    }
}

void BlueRoomEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = (float) juce::jlimit (0.001, 0.1, (now - lastTime) * 0.001);
    lastTime = now;
    auto pv = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    InkArt::Drive d;
    d.level = proc.outLevel.load(); d.pre = d.level; d.drive = 0.3f;
    d.room = pv ("groom") / 1.6f; d.modLevel = pv ("shimmer") * 0.6f; d.modRate = 0.3f;
    d.age = juce::jmin (1.0f, pv ("wear") * 0.15f); d.wow = pv ("gdrunk"); d.stutter = pv ("gstut");
    d.crush = pv ("gcrush"); d.sideB = pv ("grev") * 0.5f;
    art.step (d, dt);
    const bool on = pv ("grain") > 0.5f;
    const int w = proc.blue.eventW.load (std::memory_order_acquire);
    if (w - lastEvent > 40) lastEvent = w - 40;
    for (; lastEvent < w; ++lastEvent)
    {
        const auto& e = proc.blue.events[(size_t) (lastEvent % (int) proc.blue.events.size())];
        if (on) art.addGrain (e.pan, e.wear, e.len, e.shift, e.kind, e.rev);
    }
    const int sr = proc.blue.intentSerial.load();
    if (sr != lastSerial) { lastSerial = sr; if (on) panel.pushLog (describe()); }
    panel.repaint (0, 380, panel.getWidth(), panel.getHeight() - 380);
    vu.setLevel (proc.outLevel.load());
}

juce::AudioProcessorEditor* BlueRoomProcessor::createEditor() { return new BlueRoomEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BlueRoomProcessor(); }
