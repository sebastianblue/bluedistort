#include "BufferingEditor.h"

namespace w95
{
juce::Font font (float h, bool bold)
{
    return juce::Font (juce::FontOptions ("Tahoma", h, bold ? juce::Font::bold : juce::Font::plain));
}

static void px (juce::Graphics& g, int x, int y, int w, int h, juce::Colour c) { g.setColour (c); g.fillRect (x, y, w, h); }

void raised (juce::Graphics& g, juce::Rectangle<int> r, bool deep)
{
    const int x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    px (g, x, y, w, h, face);
    px (g, x, y, w - 1, 1, deep ? hilite : light);      px (g, x, y, 1, h - 1, deep ? hilite : light);
    px (g, x, y + h - 1, w, 1, dark);                   px (g, x + w - 1, y, 1, h, dark);
    px (g, x + 1, y + 1, w - 3, 1, deep ? light : face); px (g, x + 1, y + 1, 1, h - 3, deep ? light : face);
    px (g, x + 1, y + h - 2, w - 2, 1, shadow);          px (g, x + w - 2, y + 1, 1, h - 2, shadow);
}

void sunken (juce::Graphics& g, juce::Rectangle<int> r, bool deep)
{
    const int x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    px (g, x, y, w - 1, 1, shadow);           px (g, x, y, 1, h - 1, shadow);
    px (g, x, y + h - 1, w, 1, light);        px (g, x + w - 1, y, 1, h, light);
    if (! deep) return;
    px (g, x + 1, y + 1, w - 3, 1, dark);     px (g, x + 1, y + 1, 1, h - 3, dark);
    px (g, x + 1, y + h - 2, w - 2, 1, hilite); px (g, x + w - 2, y + 1, 1, h - 2, hilite);
}

void etched (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
{
    const auto top = r.getY() + 6;
    auto box = r.withTop (top);
    g.setColour (shadow); g.drawRect (box.withTrimmedRight (1).withTrimmedBottom (1));
    g.setColour (light);  g.drawRect (box.translated (1, 1).withTrimmedRight (1).withTrimmedBottom (1));
    if (title.isNotEmpty())
    {
        g.setFont (font());
        const int tw = juce::GlyphArrangement::getStringWidthInt (font(), title) + 6;
        px (g, r.getX() + 8, r.getY(), tw, 13, face);
        g.setColour (text);
        g.drawText (title, r.getX() + 11, r.getY(), tw, 13, juce::Justification::centredLeft, false);
    }
}

// ---------------------------------------------------------------- look and feel
Look::Look()
{
    setColour (juce::PopupMenu::backgroundColourId, face);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, navy);
    setColour (juce::PopupMenu::highlightedTextColourId, light);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, text);
    setColour (juce::ToggleButton::textColourId, text);
    setColour (juce::Label::textColourId, text);
}

void Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                             juce::Slider::SliderStyle, juce::Slider& s)
{
    const int gy = y + 7;
    sunken (g, { x + 2, gy, w - 4, 4 }, true);
    // ticks
    g.setColour (dark);
    for (int i = 0; i <= 10; ++i)
    {
        const int tx = x + 7 + (int) std::lround ((w - 14) * i / 10.0);
        g.fillRect (tx, y + h - 4, 1, (i % 5 == 0) ? 4 : 2);
    }
    // thumb: 11 wide, flat top, pointed bottom
    const int tx = juce::jlimit (x, x + w - 11, (int) std::lround (pos) - 5), ty = y + 1;
    juce::Path p;
    p.startNewSubPath ((float) tx, (float) ty);
    p.lineTo ((float) tx + 11.0f, (float) ty);
    p.lineTo ((float) tx + 11.0f, (float) ty + 13.0f);
    p.lineTo ((float) tx + 5.5f, (float) ty + 18.5f);
    p.lineTo ((float) tx, (float) ty + 13.0f);
    p.closeSubPath();
    g.setColour (face); g.fillPath (p);
    px (g, tx, ty, 10, 1, light);       px (g, tx, ty, 1, 14, light);
    px (g, tx + 1, ty + 1, 8, 1, hilite); px (g, tx + 1, ty + 1, 1, 13, hilite);
    px (g, tx + 10, ty, 1, 14, dark);   px (g, tx + 9, ty + 1, 1, 13, shadow);
    for (int i = 0; i < 5; ++i)
    {
        px (g, tx + i, ty + 14 + i, 1, 1, light);
        px (g, tx + 10 - i, ty + 14 + i, 1, 1, dark);
        px (g, tx + 9 - i, ty + 14 + i, 1, 1, shadow);
    }
    if (s.hasKeyboardFocus (false))
    {
        g.setColour (dark);
        for (int i = x; i < x + w; i += 2) { g.fillRect (i, y, 1, 1); g.fillRect (i, y + h - 1, 1, 1); }
    }
}

void Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool down)
{
    juce::ignoreUnused (over);
    const bool radio = b.getRadioGroupId() != 0;
    const int cy = b.getHeight() / 2;
    if (radio)
    {
        const float x = 1.0f, y = (float) cy - 6.0f;
        g.setColour (shadow); g.drawEllipse (x, y, 12.0f, 12.0f, 1.0f);
        g.setColour (light);
        juce::Path arc; arc.addCentredArc (x + 6.0f, y + 6.0f, 5.5f, 5.5f, 0.0f, juce::MathConstants<float>::pi * 0.25f, juce::MathConstants<float>::pi * 1.25f, true);
        g.strokePath (arc, juce::PathStrokeType (1.0f));
        g.setColour (down ? face : light); g.fillEllipse (x + 2.0f, y + 2.0f, 8.0f, 8.0f);
        g.setColour (dark);
        juce::Path arc2; arc2.addCentredArc (x + 6.0f, y + 6.0f, 4.5f, 4.5f, 0.0f, juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.25f, true);
        g.strokePath (arc2, juce::PathStrokeType (1.0f));
        if (b.getToggleState()) g.fillEllipse (x + 4.0f, y + 4.0f, 4.0f, 4.0f);
    }
    else
    {
        const juce::Rectangle<int> box (1, cy - 6, 13, 13);
        px (g, box.getX(), box.getY(), 13, 13, down ? face : light);
        sunken (g, box, true);
        if (b.getToggleState())
        {
            g.setColour (dark);
            const int bx = box.getX() + 3, by = box.getY() + 5;
            for (int i = 0; i < 3; ++i) g.fillRect (bx + i, by + i, 1, 3);
            for (int i = 0; i < 4; ++i) g.fillRect (bx + 3 + i, by + 1 - i, 1, 3);
        }
    }
    g.setColour (b.isEnabled() ? text : shadow);
    g.setFont (font());
    g.drawText (b.getButtonText(), 19, 0, b.getWidth() - 19, b.getHeight(), juce::Justification::centredLeft, false);
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool, bool down)
{
    auto r = b.getLocalBounds();
    if (down || b.getToggleState())
    {
        px (g, 0, 0, r.getWidth(), r.getHeight(), face);
        g.setColour (dark); g.drawRect (r);
        g.setColour (shadow); g.drawRect (r.reduced (1).withTrimmedRight (1).withTrimmedBottom (1));
    }
    else raised (g, r, true);
}

void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    g.setFont (font());
    g.setColour (text);
    g.drawText (b.getButtonText(), b.getLocalBounds().translated (down ? 1 : 0, down ? 1 : 0), juce::Justification::centred, false);
}

void Look::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    raised (g, { 0, 0, w, h }, true);
}

void Look::getIdealPopupMenuItemSize (const juce::String& t, bool sep, int, int& w, int& h)
{
    if (sep) { w = 50; h = 8; return; }
    w = juce::GlyphArrangement::getStringWidthInt (font(), t) + 52;
    h = 20;
}

void Look::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool sep, bool active, bool hl, bool ticked, bool sub,
                              const juce::String& t, const juce::String& shortcut, const juce::Drawable*, const juce::Colour*)
{
    if (sep)
    {
        const int y = area.getCentreY();
        px (g, area.getX() + 2, y - 1, area.getWidth() - 4, 1, shadow);
        px (g, area.getX() + 2, y, area.getWidth() - 4, 1, light);
        return;
    }
    if (hl && active) px (g, area.getX(), area.getY(), area.getWidth(), area.getHeight(), navy);
    const auto c = ! active ? shadow : (hl ? light : text);
    g.setColour (c);
    g.setFont (font());
    if (ticked) g.fillEllipse ((float) area.getX() + 8.0f, (float) area.getCentreY() - 3.0f, 6.0f, 6.0f);
    g.drawText (t, area.withTrimmedLeft (24).withTrimmedRight (20), juce::Justification::centredLeft, false);
    if (shortcut.isNotEmpty()) g.drawText (shortcut, area.withTrimmedRight (10), juce::Justification::centredRight, false);
    if (sub)
    {
        juce::Path tri; const float x = (float) area.getRight() - 12.0f, y = (float) area.getCentreY();
        tri.addTriangle (x, y - 4.0f, x, y + 4.0f, x + 4.0f, y);
        g.fillPath (tri);
    }
}

// ---------------------------------------------------------------- trackbar
Trackbar::Trackbar (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& l)
    : label (l), param (s.getParameter (id)), att (s, id, slider)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    slider.setMouseDragSensitivity (300);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
}

void Trackbar::resized()
{
    auto r = getLocalBounds();
    slider.setBounds (r.withTrimmedLeft (78).withTrimmedRight (72));
}

void Trackbar::paint (juce::Graphics& g)
{
    g.setFont (font());
    g.setColour (text);
    g.drawText (label + ":", 0, 0, 76, 18, juce::Justification::centredLeft, false);
    g.drawText (param->getCurrentValueAsText(), getWidth() - 68, 0, 68, 18, juce::Justification::centredLeft, false);
}

// ---------------------------------------------------------------- radio row
RadioRow::RadioRow (juce::AudioProcessorValueTreeState& s, const juce::String& id, int groupId) : param (s.getParameter (id))
{
    const auto names = param->getAllValueStrings();
    for (int i = 0; i < names.size(); ++i)
    {
        auto* b = buttons.add (new juce::ToggleButton (names[i]));
        b->setRadioGroupId (groupId, juce::dontSendNotification);
        b->setClickingTogglesState (true);
        b->onClick = [this, i]
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 ((float) i));
            param->endChangeGesture();
        };
        addAndMakeVisible (b);
    }
    param->addListener (this);
    handleAsyncUpdate();
}

RadioRow::~RadioRow() { param->removeListener (this); }

void RadioRow::resized()
{
    int x = 0;
    for (auto* b : buttons)
    {
        const int w = juce::GlyphArrangement::getStringWidthInt (font(), b->getButtonText()) + 30;
        b->setBounds (x, 0, w, getHeight());
        x += w + 4;
    }
}

void RadioRow::handleAsyncUpdate()
{
    const int idx = (int) std::lround (param->convertFrom0to1 (param->getValue()));
    for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState (i == idx, juce::dontSendNotification);
}

// ---------------------------------------------------------------- spectrum (a 1995 media-player analyser)
void Spectrum::tick()
{
    for (int i = 0; i < buf::kSpec; ++i)
    {
        auto toDb = [] (float e) { return juce::jlimit (0.0f, 1.0f, (10.0f * std::log10 (e + 1e-12f) + 84.0f) / 72.0f); };
        const float k = toDb (proc.codec.specKept[i].load (std::memory_order_relaxed));
        const float l = toDb (proc.codec.specLost[i].load (std::memory_order_relaxed));
        kept[i] = k > kept[i] ? k : kept[i] * 0.86f + k * 0.14f;
        lost[i] = l > lost[i] ? l : lost[i] * 0.86f + l * 0.14f;
        peak[i] = kept[i] > peak[i] ? kept[i] : peak[i] - 0.008f;
    }
    repaint();
}

void Spectrum::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    px (g, 0, 0, r.getWidth(), r.getHeight(), dark);
    sunken (g, r, true);
    const auto plot = r.reduced (6).withTrimmedBottom (12);
    const int segH = 3, gap = 1, rows = plot.getHeight() / (segH + gap);
    const float colW = (float) plot.getWidth() / buf::kSpec;
    for (int i = 0; i < buf::kSpec; ++i)
    {
        const int x = plot.getX() + (int) (i * colW), w = juce::jmax (2, (int) colW - 2);
        const int nk = (int) std::lround (kept[i] * rows), nl = (int) std::lround (juce::jmax (kept[i], lost[i]) * rows);
        for (int s = 0; s < rows; ++s)
        {
            const int y = plot.getBottom() - (s + 1) * (segH + gap);
            juce::Colour c;
            if (s < nk) c = s > rows * 0.8f ? juce::Colour (0xffffff00) : lcdGreen;
            else if (s < nl) c = juce::Colour (0xff600000);
            else c = juce::Colour (0xff002000);
            px (g, x, y, w, segH, c);
        }
        const int py = plot.getBottom() - (int) std::lround (peak[i] * rows) * (segH + gap) - 1;
        if (peak[i] > 0.02f) px (g, x, py, w, 1, light);
    }
    // cutoff marker
    const float fc = proc.codec.cutoff.load();
    const float pos = std::log (fc / 40.0f) / std::log (500.0f);
    if (pos < 0.995f)
    {
        const int cx = plot.getX() + (int) (pos * plot.getWidth());
        g.setColour (juce::Colour (0xffffff00));
        for (int y = plot.getY(); y < plot.getBottom(); y += 4) g.fillRect (cx, y, 1, 2);
        g.setFont (font (11.0f));
        g.drawText ("cutoff " + juce::String (fc / 1000.0f, 1) + "k", cx - 70, plot.getY(), 66, 12, juce::Justification::centredRight, false);
    }
    g.setColour (lcdDim);
    g.setFont (font (10.5f));
    const char* labels[] = { "40", "100", "250", "1k", "2.5k", "6k", "16k" };
    const float freqs[] = { 40, 100, 250, 1000, 2500, 6000, 16000 };
    for (int i = 0; i < 7; ++i)
    {
        const int x = plot.getX() + (int) (std::log (freqs[i] / 40.0f) / std::log (500.0f) * plot.getWidth());
        g.drawText (labels[i], x - 15, plot.getBottom() + 1, 30, 11, juce::Justification::centred, false);
    }
}
} // namespace w95

// ================================================================ editor
using namespace w95;

static const char* kReadme =
    "BUFFERING  v1.0   (c) 2026 Sebastian Blue\r\n"
    "==========================================\r\n\r\n"
    "Your sound goes through a real transform codec,\r\n"
    "then over a bad network.\r\n\r\n"
    "LOSS        bit rate, 320 kbps down to 6 kbps\r\n"
    "SPEED       frame size. Slow smears, fast garbles\r\n"
    "WEIGHTING   dark lets the highs go first\r\n"
    "MODE        Standard  = what the codec keeps\r\n"
    "            Inverse   = only what it threw away\r\n"
    "            Jitter    = a clock that drifts\r\n\r\n"
    "PACKET LOSS how often packets go missing\r\n"
    "BURST       how long the bad patches last\r\n"
    "LOST        Drop, Repeat (stutter) or Conceal\r\n"
    "FREEZE      holds the spectrum as a drone\r\n"
    "ROOM        a small room that goes in BEFORE\r\n"
    "            the codec, so its tail breaks up too\r\n\r\n"
    "Double-click the desktop icons. Go has presets.";

BufferingEditor::BufferingEditor (BufferingProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      loss (p.state, "loss", "Loss"), speed (p.state, "speed", "Speed"), weight (p.state, "weight", "Weighting"),
      bw (p.state, "bw", "Bandwidth"), lowcut (p.state, "lowcut", "Low cut"),
      packets (p.state, "packets", "Packet loss"), burst (p.state, "burst", "Burst"),
      verb (p.state, "verb", "Room"), vsize (p.state, "vsize", "Size"),
      mix (p.state, "mix", "Mix"), out (p.state, "out", "Output"),
      mode (p.state, "mode", 101), pmode (p.state, "pmode", 102),
      freezeAtt (p.state, "freeze", freeze), spectrum (p)
{
    setLookAndFeel (&look);
    for (auto* c : std::initializer_list<juce::Component*> { &loss, &speed, &weight, &bw, &lowcut, &packets, &burst, &verb, &vsize,
                                                             &mix, &out, &mode, &pmode, &freeze, &spectrum })
        addAndMakeVisible (c);
    addChildComponent (okButton);
    for (auto* b : { &backButton, &nextButton, &presetsButton }) addAndMakeVisible (b);
    backButton.onClick = [this] { loadPreset ((proc.getCurrentProgram() + proc.getNumPrograms() - 1) % proc.getNumPrograms()); };
    nextButton.onClick = [this] { loadPreset ((proc.getCurrentProgram() + 1) % proc.getNumPrograms()); };
    presetsButton.onClick = [this] { showPresetMenu ({ presetsButton.getX(), presetsButton.getBottom() }, false); };
    okButton.onClick = [this] { showReadme (false); };
    setSize (820, 600);
    startTimerHz (30);
    timerCallback();
}

BufferingEditor::~BufferingEditor() { setLookAndFeel (nullptr); }

juce::String BufferingEditor::title() const
{
    return "Buffering - " + proc.getProgramName (proc.getCurrentProgram());
}

void BufferingEditor::resized()
{
    window   = { 96, 10, 712, 556 };
    titleBar = { window.getX() + 3, window.getY() + 3, window.getWidth() - 6, 18 };
    menuBar  = { titleBar.getX(), titleBar.getBottom() + 1, titleBar.getWidth(), 19 };
    menuFile = { menuBar.getX() + 2, menuBar.getY() + 1, 34, 17 };
    menuHelp = { menuFile.getRight() + 2, menuBar.getY() + 1, 38, 17 };
    closeBox = { titleBar.getRight() - 18, titleBar.getY() + 2, 16, 14 };
    const int L = window.getX() + 8, R = window.getX() + 368, cw = 352, rw = window.getRight() - 8 - R;
    codecBox = { L, 54, cw, 198 };
    specBox  = { R, 54, rw, 198 };
    netBox   = { L, 258, cw, 140 };
    connBox  = { R, 258, rw, 140 };
    roomBox  = { L, 404, cw, 86 };
    outBox   = { R, 404, rw, 86 };
    statusBar = { window.getX() + 3, window.getBottom() - 24, window.getWidth() - 6, 21 };
    taskbar  = { 0, 572, getWidth(), 28 };
    goButton = { 2, taskbar.getY() + 4, 54, 22 };
    taskButton = { 62, taskbar.getY() + 4, 160, 22 };
    tray     = { getWidth() - 92, taskbar.getY() + 4, 90, 22 };
    iconPresets = { 14, 18, 70, 64 };
    iconBin     = { 14, 98, 70, 64 };
    iconReadme  = { 14, 178, 70, 64 };
    readmeBox   = { 190, 70, 440, 420 };

    auto rows = [] (juce::Rectangle<int> box, std::initializer_list<juce::Component*> cs, int top = 22, int step = 27)
    {
        int y = box.getY() + top;
        for (auto* c : cs) { c->setBounds (box.getX() + 10, y, box.getWidth() - 20, 22); y += step; }
        return y;
    };
    int y = rows (codecBox, { &loss, &speed, &weight, &bw, &lowcut });
    mode.setBounds (codecBox.getX() + 88, y, 250, 20);
    y = rows (netBox, { &packets, &burst });
    pmode.setBounds (netBox.getX() + 88, y, 250, 20);
    freeze.setBounds (netBox.getX() + 88, y + 26, 120, 20);
    rows (roomBox, { &verb, &vsize });
    rows (outBox, { &mix, &out });
    spectrum.setBounds (specBox.reduced (10).withTrimmedTop (12));
    presetsButton.setBounds (outBox.getRight() - 90, 500, 90, 23);
    nextButton.setBounds (presetsButton.getX() - 86, 500, 80, 23);
    backButton.setBounds (nextButton.getX() - 80, 500, 80, 23);
    okButton.setBounds (readmeBox.getCentreX() - 38, readmeBox.getBottom() - 34, 75, 23);
}

static void drawSignalIcon (juce::Graphics& g, int x, int y, bool lost)
{
    // four bars, like a connection meter
    for (int i = 0; i < 4; ++i)
    {
        const int h = 3 + i * 3;
        px (g, x + i * 4, y + 13 - h, 3, h, lost && i >= 2 ? shadow : (lost ? lostRed : lcdGreen));
        g.setColour (dark); g.drawRect (x + i * 4 - 0, y + 13 - h, 3, h, 1);
    }
}

void BufferingEditor::paint (juce::Graphics& g)
{
    // ---- desktop
    g.fillAll (teal);

    auto icon = [&] (juce::Rectangle<int> r, int which, const juce::String& name)
    {
        const int ix = r.getCentreX() - 16, iy = r.getY() + 2;
        const bool sel = selectedIcon == which;
        if (which == 0)       // folder
        {
            juce::Path f;
            f.startNewSubPath ((float) ix + 1, (float) iy + 8); f.lineTo ((float) ix + 11, (float) iy + 8); f.lineTo ((float) ix + 14, (float) iy + 5);
            f.lineTo ((float) ix + 30, (float) iy + 5); f.lineTo ((float) ix + 30, (float) iy + 28); f.lineTo ((float) ix + 1, (float) iy + 28); f.closeSubPath();
            g.setColour (juce::Colour (0xffffff80)); g.fillPath (f);
            g.setColour (juce::Colour (0xffc0c000)); g.fillRect (ix + 2, iy + 12, 28, 16);
            g.setColour (dark); g.strokePath (f, juce::PathStrokeType (1.0f));
            g.drawRect (ix + 1, iy + 11, 30, 18);
        }
        else if (which == 1)  // bin of lost packets: fills as packets go missing
        {
            const float fill = juce::jmin (1.0f, (float) lostShown / 400.0f);
            juce::Path b;
            b.startNewSubPath ((float) ix + 6, (float) iy + 6); b.lineTo ((float) ix + 26, (float) iy + 6);
            b.lineTo ((float) ix + 23, (float) iy + 30); b.lineTo ((float) ix + 9, (float) iy + 30); b.closeSubPath();
            g.setColour (light); g.fillPath (b);
            juce::Random rr (11);
            const int paper = (int) (fill * 26);
            for (int i = 0; i < paper; ++i)
            {
                const int py = iy + 28 - (int) (rr.nextFloat() * 22.0f * fill) - 2, pxx = ix + 9 + rr.nextInt (13);
                px (g, pxx, py, 3, 2, rr.nextBool() ? navy : lostRed);
            }
            g.setColour (dark); g.strokePath (b, juce::PathStrokeType (1.0f));
            for (int i = 0; i < 4; ++i) g.drawLine ((float) ix + 11 + i * 3.4f, (float) iy + 9, (float) ix + 12 + i * 2.6f, (float) iy + 28, 1.0f);
            px (g, ix + 4, iy + 4, 24, 2, shadow);
        }
        else                  // text file
        {
            px (g, ix + 6, iy + 2, 20, 28, light);
            g.setColour (dark); g.drawRect (ix + 6, iy + 2, 20, 28);
            for (int i = 0; i < 7; ++i) px (g, ix + 9, iy + 7 + i * 3, 13 - (i % 3) * 3, 1, navy);
        }
        g.setFont (font());
        const int tw = juce::GlyphArrangement::getStringWidthInt (font(), name) + 4;
        const juce::Rectangle<int> lab (r.getCentreX() - tw / 2, iy + 34, tw, 14);
        if (sel) px (g, lab.getX(), lab.getY(), lab.getWidth(), lab.getHeight(), navy);
        g.setColour (light);
        g.drawText (name, lab, juce::Justification::centred, false);
    };
    icon (iconPresets, 0, "Presets");
    icon (iconBin, 1, "Lost Packets");
    icon (iconReadme, 2, "Readme.txt");

    // ---- the window
    raised (g, window, true);
    {
        px (g, titleBar.getX(), titleBar.getY(), titleBar.getWidth(), titleBar.getHeight(), navy);
        drawSignalIcon (g, titleBar.getX() + 3, titleBar.getY() + 2, proc.codec.badRun.load() > 0);
        g.setColour (light); g.setFont (font (12.0f, true));
        g.drawText (title(), titleBar.getX() + 24, titleBar.getY(), titleBar.getWidth() - 90, titleBar.getHeight(), juce::Justification::centredLeft, true);
        const juce::Rectangle<int> cap[3] = { closeBox.translated (-36, 0), closeBox.translated (-20, 0), closeBox };
        for (int i = 0; i < 3; ++i)
        {
            raised (g, cap[i], true);
            g.setColour (dark);
            const int cx = cap[i].getX() + 4, cy = cap[i].getY() + 3;
            if (i == 0) g.fillRect (cx, cy + 6, 6, 2);
            else if (i == 1) { g.drawRect (cx, cy, 9, 8); g.fillRect (cx, cy, 9, 2); }
            else for (int k = 0; k < 7; ++k) { g.fillRect (cx + k, cy + k, 2, 1); g.fillRect (cx + 6 - k, cy + k, 2, 1); }
        }
    }
    g.setFont (font()); g.setColour (text);
    auto menuItem = [&] (juce::Rectangle<int> r, const juce::String& t)
    {
        g.drawText (t, r, juce::Justification::centred, false);
        const int tw = juce::GlyphArrangement::getStringWidthInt (font(), t);
        const int ux = r.getCentreX() - tw / 2;
        px (g, ux, r.getBottom() - 3, juce::GlyphArrangement::getStringWidthInt (font(), t.substring (0, 1)), 1, text);
    };
    menuItem (menuFile, "File");
    menuItem (menuHelp, "Help");

    etched (g, codecBox, "Codec");
    etched (g, specBox, "Spectrum");
    etched (g, netBox, "Network");
    etched (g, connBox, "Connection");
    etched (g, roomBox, "Room (before the codec)");
    etched (g, outBox, "Output");
    g.setFont (font()); g.setColour (text);
    g.drawText ("Mode:", mode.getX() - 78, mode.getY(), 70, 20, juce::Justification::centredLeft, false);
    g.drawText ("Lost:", pmode.getX() - 78, pmode.getY(), 70, 20, juce::Justification::centredLeft, false);
    {
        const int pi = proc.getCurrentProgram();
        const auto& ps = buf::presets();
        if (juce::isPositiveAndBelow (pi, (int) ps.size()))
            g.drawText ("Preset " + juce::String (pi + 1) + " of " + juce::String ((int) ps.size()) + ":  " + ps[(size_t) pi].file
                            + "  (" + ps[(size_t) pi].name + ")", codecBox.getX() + 4, 500, 400, 23, juce::Justification::centredLeft, false);
    }

    // ---- connection box
    {
        const auto pb = juce::Rectangle<int> (connBox.getX() + 12, connBox.getY() + 26, connBox.getWidth() - 24, 20);
        px (g, pb.getX(), pb.getY(), pb.getWidth(), pb.getHeight(), face);
        sunken (g, pb, false);
        const int segW = 8, segs = (pb.getWidth() - 4) / (segW + 2);
        const int on = (int) std::lround (quality * segs);
        for (int i = 0; i < on; ++i) px (g, pb.getX() + 3 + i * (segW + 2), pb.getY() + 3, segW, pb.getHeight() - 6, navy);
        const int sent = proc.codec.sentPackets.load(), lostN = proc.codec.lostPackets.load();
        g.setColour (text); g.setFont (font());
        const juce::String state = proc.codec.badRun.load() > 0 ? "Waiting for packets..." : (quality > 0.97f ? "Connected" : "Buffering...");
        g.drawText (state + "  " + juce::String (juce::roundToInt (quality * 100.0f)) + "%", pb.getX(), pb.getBottom() + 4, pb.getWidth(), 16, juce::Justification::centredLeft, false);
        g.drawText ("Lost " + juce::String (lostN) + " of " + juce::String (sent), pb.getX(), pb.getBottom() + 4, pb.getWidth(), 16, juce::Justification::centredRight, false);

        const auto hb = juce::Rectangle<int> (pb.getX(), pb.getBottom() + 26, pb.getWidth(), 18);
        px (g, hb.getX(), hb.getY(), hb.getWidth(), hb.getHeight(), dark);
        sunken (g, hb, true);
        const int wpos = proc.codec.histW.load();
        const float cell = (float) (hb.getWidth() - 4) / buf::kHist;
        for (int i = 0; i < buf::kHist; ++i)
        {
            const int idx = wpos - buf::kHist + i;
            if (idx < 0) continue;
            const auto v = proc.codec.hist[idx % buf::kHist].load();
            if (v == 0) continue;
            px (g, hb.getX() + 2 + (int) (i * cell), hb.getY() + 3, juce::jmax (1, (int) cell - 1), hb.getHeight() - 6, v == 2 ? lostRed : lcdGreen);
        }
        g.setFont (font (11.0f));
        const int ly = hb.getBottom() + 5;
        px (g, hb.getX(), ly + 3, 8, 8, lcdGreen); g.setColour (dark); g.drawRect (hb.getX(), ly + 3, 8, 8);
        g.drawText ("received", hb.getX() + 12, ly, 60, 14, juce::Justification::centredLeft, false);
        px (g, hb.getX() + 76, ly + 3, 8, 8, lostRed); g.setColour (dark); g.drawRect (hb.getX() + 76, ly + 3, 8, 8);
        g.drawText ("lost (last 64 packets)", hb.getX() + 88, ly, 160, 14, juce::Justification::centredLeft, false);
    }

    // ---- status bar
    {
        const int N = proc.codec.frameN.load();
        const double sr = juce::jmax (1.0, proc.getSampleRate());
        const juce::String f[4] = {
            juce::String (juce::roundToInt (kbpsShown)) + " kbps",
            "Frame " + juce::String (N) + "  (" + juce::String (1000.0 * N / sr, 1) + " ms)",
            "Latency " + juce::String (juce::roundToInt (2000.0 * N / sr)) + " ms",
            "In " + juce::String (juce::roundToInt (juce::Decibels::gainToDecibels (proc.inLevel.load(), -60.0f))) + " dB   Out " +
                juce::String (juce::roundToInt (juce::Decibels::gainToDecibels (proc.outLevel.load(), -60.0f))) + " dB" };
        const int widths[4] = { 90, 170, 120, statusBar.getWidth() - 384 };
        int x = statusBar.getX();
        g.setFont (font());
        for (int i = 0; i < 4; ++i)
        {
            const juce::Rectangle<int> c (x, statusBar.getY() + 2, widths[i] - 2, statusBar.getHeight() - 3);
            sunken (g, c, false);
            g.setColour (text);
            g.drawText (f[i], c.reduced (4, 0), juce::Justification::centredLeft, true);
            x += widths[i];
        }
    }

    // ---- taskbar
    px (g, taskbar.getX(), taskbar.getY(), taskbar.getWidth(), taskbar.getHeight(), face);
    px (g, taskbar.getX(), taskbar.getY() + 1, taskbar.getWidth(), 1, light);
    raised (g, goButton, true);
    drawSignalIcon (g, goButton.getX() + 5, goButton.getY() + 4, false);
    g.setColour (text); g.setFont (font (12.0f, true));
    g.drawText ("Go", goButton.withTrimmedLeft (24), juce::Justification::centredLeft, false);
    // pressed task button for this window
    px (g, taskButton.getX(), taskButton.getY(), taskButton.getWidth(), taskButton.getHeight(), light);
    for (int yy = taskButton.getY(); yy < taskButton.getBottom(); ++yy)
        for (int xx = taskButton.getX() + (yy & 1); xx < taskButton.getRight(); xx += 2) px (g, xx, yy, 1, 1, face);
    sunken (g, taskButton, true);
    g.setFont (font (12.0f, true)); g.setColour (text);
    g.drawText ("Buffering", taskButton.withTrimmedLeft (26), juce::Justification::centredLeft, false);
    drawSignalIcon (g, taskButton.getX() + 6, taskButton.getY() + 4, false);
    sunken (g, tray, false);
    drawSignalIcon (g, tray.getX() + 6, tray.getY() + 4, proc.codec.badRun.load() > 0);
    g.setFont (font()); g.setColour (text);
    g.drawText (clock, tray.withTrimmedLeft (24).withTrimmedRight (6), juce::Justification::centredRight, false);
}

void BufferingEditor::paintOverChildren (juce::Graphics& g)
{
    // "Connection interrupted" box while a long burst of packets is missing
    if (dialog && ! readme)
    {
        const juce::Rectangle<int> d (specBox.getCentreX() - 130, specBox.getY() + 46, 260, 110);
        px (g, d.getX() + 4, d.getY() + 4, d.getWidth(), d.getHeight(), juce::Colour (0x60000000));
        raised (g, d, true);
        const juce::Rectangle<int> tb (d.getX() + 3, d.getY() + 3, d.getWidth() - 6, 18);
        px (g, tb.getX(), tb.getY(), tb.getWidth(), tb.getHeight(), navy);
        g.setColour (light); g.setFont (font (12.0f, true));
        g.drawText ("Network", tb.withTrimmedLeft (5), juce::Justification::centredLeft, false);
        juce::Path tri; const float tx = (float) d.getX() + 18.0f, ty = (float) d.getY() + 34.0f;
        tri.addTriangle (tx + 16.0f, ty, tx + 32.0f, ty + 28.0f, tx, ty + 28.0f);
        g.setColour (juce::Colour (0xffffff00)); g.fillPath (tri);
        g.setColour (dark); g.strokePath (tri, juce::PathStrokeType (1.0f));
        g.fillRect ((int) tx + 15, (int) ty + 9, 3, 11); g.fillRect ((int) tx + 15, (int) ty + 22, 3, 3);
        g.setFont (font());
        g.drawText ("Connection interrupted.", d.getX() + 64, d.getY() + 34, 180, 16, juce::Justification::centredLeft, false);
        g.drawText ("Retrying (" + juce::String (proc.codec.badRun.load()) + ")...", d.getX() + 64, d.getY() + 50, 180, 16, juce::Justification::centredLeft, false);
        const juce::Rectangle<int> ok (d.getCentreX() - 37, d.getBottom() - 32, 75, 23);
        raised (g, ok, true); g.setColour (dark); g.drawRect (ok.expanded (1));
        g.setColour (text); g.drawText ("Cancel", ok, juce::Justification::centred, false);
    }
    if (readme)
    {
        const auto r = readmeBox;
        raised (g, r, true);
        const juce::Rectangle<int> tb (r.getX() + 3, r.getY() + 3, r.getWidth() - 6, 18);
        px (g, tb.getX(), tb.getY(), tb.getWidth(), tb.getHeight(), navy);
        g.setColour (light); g.setFont (font (12.0f, true));
        g.drawText ("README.TXT", tb.withTrimmedLeft (5), juce::Justification::centredLeft, false);
        const juce::Rectangle<int> body (r.getX() + 6, tb.getBottom() + 4, r.getWidth() - 12, r.getHeight() - 70);
        px (g, body.getX(), body.getY(), body.getWidth(), body.getHeight(), light);
        sunken (g, body, true);
        g.setColour (text);
        g.setFont (juce::Font (juce::FontOptions ("Courier New", 12.5f, juce::Font::plain)));
        int y = body.getY() + 6;
        for (auto& line : juce::StringArray::fromLines (kReadme))
        {
            g.drawText (line, body.getX() + 8, y, body.getWidth() - 16, 15, juce::Justification::centredLeft, false);
            y += 15;
        }
    }
}

void BufferingEditor::timerCallback()
{
    spectrum.tick();
    const float q = proc.codec.quality.load();
    quality += 0.25f * (q - quality);
    kbpsShown += 0.15f * (proc.codec.kbps.load() - kbpsShown);
    lostShown = proc.codec.lostPackets.load();
    const int run = proc.codec.badRun.load();
    if (run >= 6) dialog = true;
    else if (run == 0 && ++frame % 30 == 0) dialog = false;
    const auto t = juce::Time::getCurrentTime();
    int hr = t.getHours() % 12; if (hr == 0) hr = 12;
    clock = juce::String (hr) + ":" + juce::String (t.getMinutes()).paddedLeft ('0', 2) + (t.getHours() < 12 ? " AM" : " PM");
    repaint (titleBar); repaint (connBox); repaint (statusBar); repaint (tray); repaint (iconBin);
    repaint (specBox);
}

void BufferingEditor::loadPreset (int i)
{
    proc.setCurrentProgram (i);
    proc.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withProgramChanged (true));
    repaint();
}

void BufferingEditor::showPresetMenu (juce::Point<int> where, bool start)
{
    juce::PopupMenu m;
    m.setLookAndFeel (&look);
    const auto& ps = buf::presets();
    for (int i = 0; i < (int) ps.size(); ++i)
        m.addItem (i + 1, juce::String (ps[(size_t) i].file).paddedRight (' ', 12) + "  " + ps[(size_t) i].name, true, i == proc.getCurrentProgram());
    m.addSeparator();
    m.addItem (900, "Readme.txt");
    if (start) { m.addSeparator(); m.addItem (901, "Empty Lost Packets"); }
    auto opts = juce::PopupMenu::Options().withTargetComponent (this)
                    .withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> (where.x, where.y, 1, 1)));
    juce::Component::SafePointer<BufferingEditor> safe (this);
    m.showMenuAsync (opts, [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r == 900) safe->showReadme (true);
        else if (r == 901) { safe->proc.codec.lostPackets.store (0); safe->proc.codec.sentPackets.store (0); }
        else safe->loadPreset (r - 1);
    });
}

void BufferingEditor::showReadme (bool show)
{
    readme = show;
    okButton.setVisible (show);
    if (show) okButton.toFront (false);
    repaint();
}

void BufferingEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    if (readme) { if (! readmeBox.contains (p)) showReadme (false); return; }
    selectedIcon = iconPresets.contains (p) ? 0 : iconBin.contains (p) ? 1 : iconReadme.contains (p) ? 2 : -1;
    if (goButton.contains (p)) showPresetMenu ({ goButton.getX(), taskbar.getY() }, true);
    else if (menuFile.contains (p)) showPresetMenu ({ menuFile.getX(), menuBar.getBottom() }, false);
    else if (menuHelp.contains (p)) showReadme (true);
    else if (closeBox.contains (p)) dialog = true;
    repaint();
}

void BufferingEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    if (iconPresets.contains (p)) showPresetMenu (p, false);
    else if (iconReadme.contains (p)) showReadme (true);
    else if (iconBin.contains (p)) { proc.codec.lostPackets.store (0); proc.codec.sentPackets.store (0); }
}
