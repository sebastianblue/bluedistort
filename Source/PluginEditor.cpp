#include "PluginEditor.h"

using namespace ui;

// ======================================================================= noise helpers
namespace
{
inline float hash2 (int x, int y)
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float) ((h ^ (h >> 16)) & 0xffffff) / 16777215.0f;
}
inline float vnoise (float x, float y)
{
    const int xi = (int) std::floor (x), yi = (int) std::floor (y);
    float fx = x - (float) xi, fy = y - (float) yi;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    const float a = hash2 (xi, yi), b = hash2 (xi + 1, yi), c = hash2 (xi, yi + 1), d = hash2 (xi + 1, yi + 1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
inline float fbm (float x, float y, int oct)
{
    float s = 0.0f, amp = 0.5f;
    for (int i = 0; i < oct; ++i)
    {
        s += amp * vnoise (x, y);
        const float nx = 1.6f * x - 1.2f * y, ny = 1.2f * x + 1.6f * y; // rotate + scale
        x = nx + 3.1f; y = ny + 1.7f;
        amp *= 0.5f;
    }
    return s;
}
} // namespace

// ======================================================================= Look
Look::Look()
{
    setColour (juce::PopupMenu::backgroundColourId, Ink::paper());
    setColour (juce::PopupMenu::textColourId, Ink::ink());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Ink::ink());
    setColour (juce::PopupMenu::highlightedTextColourId, Ink::paper());
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
    const auto b = juce::Rectangle<int> (x, y, w, h).toFloat();
    const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 3.0f;
    const auto c = b.getCentre();
    const float ang = start + pos * (end - start);

    // watercolour wash of the value: several translucent strokes, slightly offset
    for (int i = 0; i < 3; ++i)
    {
        juce::Path arc;
        const float rr = r - 1.5f + (float) i * 1.2f;
        arc.addCentredArc (c.x + (float) i * 0.4f, c.y - (float) i * 0.3f, rr, rr, 0.0f, start, ang, true);
        g.setColour (accent.withAlpha (0.22f));
        g.strokePath (arc, juce::PathStrokeType (5.5f - (float) i, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // hand-inked circle (two passes with a hair of wobble)
    for (int pass = 0; pass < 2; ++pass)
    {
        juce::Path circle;
        const int segs = 64;
        for (int i = 0; i <= segs; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / (float) segs;
            const float wob = 0.45f * std::sin (a * 3.0f + (float) pass * 2.1f + (float) (x + y) * 0.1f);
            const float px = c.x + (r + wob) * std::sin (a), py = c.y - (r + wob) * std::cos (a);
            if (i == 0) circle.startNewSubPath (px, py); else circle.lineTo (px, py);
        }
        g.setColour (Ink::ink().withAlpha (pass == 0 ? 0.9f : 0.35f));
        g.strokePath (circle, juce::PathStrokeType (pass == 0 ? 1.4f : 0.8f));
    }

    // tick at the rim
    const float ix = c.x + (r - 8.0f) * std::sin (ang), iy = c.y - (r - 8.0f) * std::cos (ang);
    const float ox = c.x + (r - 1.0f) * std::sin (ang), oy = c.y - (r - 1.0f) * std::cos (ang);
    g.setColour (Ink::ink());
    g.drawLine (ix, iy, ox, oy, 1.8f);

    // value text inside
    auto txt = s.getTextFromValue (s.getValue());
    const float fs = juce::jlimit (10.0f, 14.5f, r * 0.42f);
    g.setFont (Ink::serif (txt.length() > 7 ? fs * 0.82f : fs));
    g.setColour (Ink::ink());
    auto tb = juce::Rectangle<float> (c.x - r + 5, c.y - r * 0.55f, (r - 5) * 2, r * 1.1f);
    if (txt.endsWith (" dB") || txt.endsWith (" ms") || txt.endsWith (" st") || txt.endsWith (" bit"))
    {
        const auto unit = txt.fromLastOccurrenceOf (" ", false, false);
        const auto num = txt.upToLastOccurrenceOf (" ", false, false);
        g.drawText (num, tb.withTrimmedBottom (tb.getHeight() * 0.45f), juce::Justification::centredBottom);
        g.setFont (Ink::serif (fs * 0.85f));
        g.drawText (unit, tb.withTrimmedTop (tb.getHeight() * 0.55f), juce::Justification::centredTop);
    }
    else g.drawText (txt, tb, juce::Justification::centred);
}

void Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s)
{
    const auto accent = s.findColour (juce::Slider::trackColourId);
    const float cx = (float) x + (float) w * 0.5f;
    const float top = (float) y + 10.0f, bot = (float) (y + h) - 10.0f;

    // scale ticks like a 424 fader legend: 10 .. 0
    g.setFont (Ink::serif (10.5f));
    for (int i = 0; i <= 10; ++i)
    {
        const float ty = bot - (bot - top) * (float) i / 10.0f;
        const bool major = (i % 2) == 0;
        g.setColour (Ink::ink().withAlpha (major ? 0.8f : 0.4f));
        g.drawLine (cx - (major ? 17.0f : 13.0f), ty, cx - 9.0f, ty, 1.0f);
        g.drawLine (cx + 9.0f, ty, cx + (major ? 17.0f : 13.0f), ty, 1.0f);
        if (major) g.drawText (juce::String (i), juce::Rectangle<float> (cx - 38.0f, ty - 7.0f, 18.0f, 14.0f), juce::Justification::centredRight);
    }

    // wash below the cap
    g.setColour (accent.withAlpha (0.25f));
    g.fillRoundedRectangle (cx - 4.5f, pos, 9.0f, bot - pos, 4.0f);

    // slot
    g.setColour (Ink::ink());
    g.fillRoundedRectangle (cx - 2.0f, top - 4.0f, 4.0f, bot - top + 8.0f, 2.0f);

    // cap: cream block with a dark index line, soft shadow
    juce::Rectangle<float> cap (cx - 15.0f, pos - 13.0f, 30.0f, 26.0f);
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.fillRoundedRectangle (cap.translated (1.5f, 2.5f), 4.0f);
    juce::ColourGradient grad (Ink::cream().brighter (0.15f), cap.getX(), cap.getY(), Ink::cream().darker (0.12f), cap.getX(), cap.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (cap, 4.0f);
    g.setColour (Ink::ink());
    g.drawRoundedRectangle (cap, 4.0f, 1.3f);
    for (int i = -1; i <= 1; ++i)
    {
        g.setColour (Ink::ink().withAlpha (i == 0 ? 0.95f : 0.25f));
        g.drawLine (cap.getX() + 4.0f, cap.getCentreY() + (float) i * 5.0f, cap.getRight() - 4.0f, cap.getCentreY() + (float) i * 5.0f, i == 0 ? 2.0f : 1.0f);
    }
}

// ======================================================================= Knob
Knob::Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& lbl, juce::Colour accent)
    : label (lbl)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::degreesToRadians (215.0f), juce::degreesToRadians (505.0f), true);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    slider.setMouseDragSensitivity (220);
    slider.setVelocityBasedMode (false);
    addAndMakeVisible (slider);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
    if (auto* prm = s.getParameter (id))
        slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
}

void Knob::paint (juce::Graphics& g)
{
    g.setColour (Ink::ink());
    g.setFont (Ink::serif (16.0f));
    g.drawText (label, getLocalBounds().removeFromTop (20), juce::Justification::centred);
}

void Knob::resized()
{
    auto b = getLocalBounds();
    b.removeFromTop (20);
    const int d = juce::jmin (b.getWidth(), b.getHeight());
    slider.setBounds (b.withSizeKeepingCentre (d, d));
}

// ======================================================================= Fader
Fader::Fader (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& lbl) : label (lbl)
{
    slider.setSliderStyle (juce::Slider::LinearVertical);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setColour (juce::Slider::trackColourId, Ink::coral());
    addAndMakeVisible (slider);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
    if (auto* prm = s.getParameter (id))
        slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    slider.onValueChange = [this] { repaint(); };
}

void Fader::paint (juce::Graphics& g)
{
    g.setColour (Ink::ink());
    g.setFont (Ink::serif (16.0f));
    g.drawText (label, getLocalBounds().removeFromTop (20), juce::Justification::centred);
    g.setFont (Ink::serif (13.0f));
    g.drawText (slider.getTextFromValue (slider.getValue()), getLocalBounds().removeFromBottom (18), juce::Justification::centred);
}

void Fader::resized()
{
    auto b = getLocalBounds();
    b.removeFromTop (22);
    b.removeFromBottom (20);
    slider.setBounds (b);
}

// ======================================================================= Pill
Pill::Pill (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& cap, juce::Colour acc,
            std::function<juce::String (int)> sn)
    : caption (cap), accent (acc), shortName (std::move (sn))
{
    param = s.getParameter (id);
    if (param) param->addListener (this);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

Pill::~Pill() { if (param) param->removeListener (this); }

void Pill::paint (juce::Graphics& g)
{
    auto b = getLocalBounds();
    g.setColour (Ink::ink());
    g.setFont (Ink::serif (11.0f).withExtraKerningFactor (0.12f));
    g.drawText (caption.toUpperCase(), b.removeFromTop (16), juce::Justification::centred);

    auto box = b.reduced (1).toFloat();
    const int idx = param ? (int) std::round (param->convertFrom0to1 (param->getValue())) : 0;
    const bool isBool = dynamic_cast<juce::AudioParameterBool*> (param) != nullptr;
    const bool lit = isBool ? idx != 0 : true;

    if (lit)
    {
        g.setColour (accent.withAlpha (isBool ? 0.85f : 0.75f));
        g.fillRect (box);
    }
    g.setColour (Ink::ink());
    g.drawRect (box, 1.3f);

    juce::String text = shortName ? shortName (idx) : (isBool ? (idx ? "ON" : "OFF") : param->getCurrentValueAsText());
    g.setFont (Ink::serif (15.0f));
    g.setColour (lit && accent.getPerceivedBrightness() < 0.45f ? Ink::paper() : Ink::ink());
    g.drawText (text, box, juce::Justification::centred);
}

void Pill::mouseDown (const juce::MouseEvent& e)
{
    if (! param) return;
    const int steps = juce::jmax (2, param->getNumSteps());
    int idx = (int) std::round (param->convertFrom0to1 (param->getValue()));

    if (e.mods.isPopupMenu() && steps > 2)
    {
        juce::PopupMenu menu;
        for (int i = 0; i < steps; ++i) menu.addItem (i + 1, param->getText (param->convertTo0to1 ((float) i), 64), true, i == idx);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
        {
            if (r <= 0) return;
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 ((float) (r - 1)));
            param->endChangeGesture();
        });
        return;
    }
    idx = (idx + (e.mods.isShiftDown() ? steps - 1 : 1)) % steps;
    param->beginChangeGesture();
    param->setValueNotifyingHost (param->convertTo0to1 ((float) idx));
    param->endChangeGesture();
}

// ======================================================================= InkArt
InkArt::InkArt() { setInterceptsMouseClicks (false, false); }

void InkArt::resized()
{
    // deckled print edge
    auto b = getLocalBounds().toFloat().reduced (6.0f);
    deckle.clear();
    juce::Random r (1234);
    auto edge = [&] (juce::Point<float> a, juce::Point<float> z, bool first)
    {
        const int n = (int) (a.getDistanceFrom (z) / 5.0f);
        for (int i = 0; i < n; ++i)
        {
            const float t0 = (float) i / (float) n;
            auto p = a + (z - a) * t0;
            const auto nrm = juce::Point<float> (-(z - a).y, (z - a).x) / a.getDistanceFrom (z);
            p += nrm * (r.nextFloat() * 3.2f - 1.0f);
            if (first && i == 0) deckle.startNewSubPath (p); else deckle.lineTo (p);
        }
    };
    edge (b.getTopLeft(), b.getTopRight(), true);
    edge (b.getTopRight(), b.getBottomRight(), false);
    edge (b.getBottomRight(), b.getBottomLeft(), false);
    edge (b.getBottomLeft(), b.getTopLeft(), false);
    deckle.closeSubPath();
    img = juce::Image (juce::Image::ARGB, lowW, lowH, true);
    render();
}

void InkArt::step (const Drive& nd, float dt)
{
    d = nd;
    const float energy = juce::jlimit (0.0f, 1.5f, d.level * 1.6f);
    t += dt * (0.05f + energy * 0.35f + d.wow * 0.2f);
    pal += dt * (0.02f + d.modLevel * d.modRate * 0.25f);
    ripple += dt * (1.0f + d.ghostHz * 0.01f);

    // stutter freezes time into a repeating slice while you play hard
    if (d.stutter > 0.02f && energy > 0.2f)
    {
        if (stutHold <= 0.0f) { stutT = t; stutHold = 0.12f + 0.3f * rng.nextFloat(); }
        stutHold -= dt;
        if (stutHold <= 0.0f) stutHold = -1.0f;
    }
    else stutHold = 0.0f;

    render();
    repaint();
}

void InkArt::render()
{
    if (! img.isValid()) return;
    static const juce::Colour palette[] = {
        Ink::cream(), Ink::coral(), Ink::teal(), Ink::blue(), Ink::mustard(), Ink::plum(), Ink::leaf(),
        juce::Colour (0xff1f5b45), juce::Colour (0xfff0a07a), juce::Colour (0xff3b2a6b)
    };
    constexpr int numPal = 10;

    const float tt = stutHold > 0.0f ? stutT + std::fmod (t - stutT, 0.05f) : t;
    const float energy = juce::jlimit (0.0f, 1.5f, d.level * 1.6f);
    const float warp = 1.1f + d.drive * 1.3f + d.starve * 1.4f + energy * 0.9f;
    const int K = juce::jmax (3, 8 - (int) (d.crush * 5.0f));
    const float edgeW = 0.06f + d.starve * 0.08f + d.octa * 0.04f;
    const int block = 1 + (int) (d.clock * d.clock * 10.0f);    // Clock -> pixels
    const float persist = juce::jlimit (0.0f, 0.85f, d.room * 0.8f);
    const float aspect = (float) lowW / (float) lowH;

    juce::Image::BitmapData bm (img, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < lowH; y += block)
    {
        // tape wobble shears rows; age tears some rows (dropouts)
        const float vy = (float) y / (float) lowH;
        const float shear = d.wow * 0.06f * std::sin (vy * 7.0f + tt * 4.0f) + d.flutter * 0.012f * std::sin (vy * 70.0f + tt * 40.0f);
        const bool torn = d.age > 0.05f && hash2 (y / 3, (int) (tt * 9.0f)) < d.age * 0.08f;

        for (int x = 0; x < lowW; x += block)
        {
            const float u = (float) x / (float) lowW * aspect + shear;
            const float px = u * 2.6f, py = vy * 2.6f;

            const float qx = fbm (px + 0.0f, py + tt * 0.35f, 2);
            const float qy = fbm (px + 5.2f - tt * 0.22f, py + 1.3f, 2);
            const float rx = fbm (px + warp * qx + 1.7f + tt * 0.15f, py + warp * qy + 9.2f, 2);
            const float ry = fbm (px + warp * qx + 8.3f, py + warp * qy + 2.8f - tt * 0.1f, 2);
            float f = fbm (px + warp * rx, py + warp * ry, 3);

            if (d.ghost > 0.01f)
            {
                const float dx = u - 0.5f * aspect, dy = vy - 0.55f;
                f += d.ghost * 0.08f * std::sin (std::sqrt (dx * dx + dy * dy) * 40.0f - ripple * 3.0f);
            }

            const float bf = f * (float) K * 1.7f + pal;
            const float band = std::floor (bf);
            const float frac = bf - band;
            const int ci = ((int) band % numPal + numPal) % numPal;
            const int cn = (ci + 1) % numPal;
            // soft blend into the next band right at the boundary (anti-aliased after upscaling)
            const float aa = 0.035f;
            const float toNext = juce::jlimit (0.0f, 1.0f, (frac - (1.0f - aa)) / aa);
            juce::Colour col = palette[ci].interpolatedWith (palette[cn], toNext * 0.5f);

            // hatching inside bands: line work that follows the field
            const float ang = (float) ci * 0.9f;
            const float hatch = std::sin ((u * std::cos (ang) + vy * std::sin (ang)) * 80.0f + f * 40.0f);
            col = col.darker (0.24f * juce::jlimit (0.0f, 1.0f, (hatch - 0.45f) * 4.0f));

            // contour ink with soft shoulders
            const float dEdge = juce::jmin (frac, 1.0f - frac);
            const float inkA = 1.0f - juce::jlimit (0.0f, 1.0f, (dEdge - edgeW * 0.55f) / (edgeW * 0.6f));
            col = col.interpolatedWith (Ink::ink(), inkA * 0.92f);

            if (torn) col = col.interpolatedWith (Ink::paper(), 0.6f);
            if (d.hiss > 0.01f) { const float n = (hash2 (x * 7 + (int) (tt * 300.0f), y * 13) - 0.5f) * d.hiss * 0.35f; col = n > 0 ? col.brighter (n) : col.darker (-n); }

            for (int by = 0; by < block && y + by < lowH; ++by)
                for (int bx = 0; bx < block && x + bx < lowW; ++bx)
                {
                    auto* pix = (juce::PixelARGB*) bm.getPixelPointer (x + bx, y + by);
                    if (persist > 0.0f)
                    {
                        const juce::Colour old (pix->getUnpremultiplied().getNativeARGB());
                        const juce::Colour mixed = col.interpolatedWith (juce::Colour (old.getARGB()), persist);
                        pix->set (juce::PixelARGB (255, mixed.getRed(), mixed.getGreen(), mixed.getBlue()));
                    }
                    else pix->set (juce::PixelARGB (255, col.getRed(), col.getGreen(), col.getBlue()));
                }
        }
    }
}

void InkArt::paint (juce::Graphics& g)
{
    juce::DropShadow (juce::Colours::black.withAlpha (0.28f), 14, { 2, 6 }).drawForPath (g, deckle);
    g.saveState();
    g.reduceClipRegion (deckle);
    g.setOpacity (1.0f);
    const bool pixelated = d.clock > 0.03f;
    g.setImageResamplingQuality (pixelated ? juce::Graphics::lowResamplingQuality : juce::Graphics::highResamplingQuality);
    g.drawImage (img, getLocalBounds().toFloat().reduced (4.0f));
    // paper tooth over the print
    juce::Random r (9);
    for (int i = 0; i < 900; ++i)
    {
        g.setColour (juce::Colours::white.withAlpha (r.nextFloat() * 0.10f));
        g.fillRect ((float) r.nextInt (getWidth()), (float) r.nextInt (getHeight()), 1.2f, 1.2f);
    }
    g.restoreState();
    g.setColour (Ink::ink().withAlpha (0.25f));
    g.strokePath (deckle, juce::PathStrokeType (0.8f));
}

// ======================================================================= VU
void VUMeter::setLevel (float lin)
{
    const float db = juce::Decibels::gainToDecibels (lin * 1.4f, -40.0f);
    const float target = juce::jlimit (0.0f, 1.08f, (db + 20.0f) / 23.0f);
    // mass-spring ballistics (~300 ms VU)
    vel += (target - needle) * 0.32f;
    vel *= 0.62f;
    needle = juce::jlimit (-0.02f, 1.1f, needle + vel);
    repaint();
}

void VUMeter::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    juce::ColourGradient face (juce::Colour (0xfff7e9c8), b.getCentreX(), b.getY(), juce::Colour (0xffe9d3a4), b.getCentreX(), b.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (b, 4.0f);
    g.setColour (Ink::ink());
    g.drawRoundedRectangle (b, 4.0f, 1.3f);

    const juce::Point<float> pivot (b.getCentreX(), b.getBottom() + b.getHeight() * 0.55f);
    const float R = b.getHeight() * 1.18f;
    auto angFor = [] (float v) { return juce::degreesToRadians (-40.0f + 80.0f * v); };

    juce::Path arc, red;
    arc.addCentredArc (pivot.x, pivot.y, R, R, 0, angFor (0.0f), angFor (20.0f / 23.0f), true);
    red.addCentredArc (pivot.x, pivot.y, R, R, 0, angFor (20.0f / 23.0f), angFor (1.0f), true);
    g.setColour (Ink::ink());
    g.strokePath (arc, juce::PathStrokeType (1.2f));
    g.setColour (Ink::coral().darker (0.2f));
    g.strokePath (red, juce::PathStrokeType (3.0f));

    g.setFont (Ink::serif (9.5f));
    const int marks[] = { -20, -10, -7, -5, -3, 0, 3 };
    for (int m : marks)
    {
        const float a = angFor (((float) m + 20.0f) / 23.0f);
        const auto p1 = pivot.getPointOnCircumference (R, a), p2 = pivot.getPointOnCircumference (R + 5.0f, a);
        g.setColour (m > 0 ? Ink::coral().darker (0.3f) : Ink::ink());
        g.drawLine ({ p1, p2 }, 1.0f);
        const auto tp = pivot.getPointOnCircumference (R + 12.0f, a);
        g.drawText (juce::String (std::abs (m)), juce::Rectangle<float> (tp.x - 9, tp.y - 6, 18, 12), juce::Justification::centred);
    }

    g.setColour (Ink::ink());
    g.setFont (Ink::serif (11.0f, false, true));
    g.drawText (title, b.removeFromBottom (16.0f), juce::Justification::centred);

    g.saveState();
    g.reduceClipRegion (getLocalBounds().reduced (2));
    const auto tip = pivot.getPointOnCircumference (R + 4.0f, angFor (needle));
    g.setColour (juce::Colours::black.withAlpha (0.15f));
    g.drawLine ({ pivot.translated (2, 2), tip.translated (2, 2) }, 1.4f);
    g.setColour (Ink::ink());
    g.drawLine ({ pivot, tip }, 1.3f);
    g.restoreState();
}

// ======================================================================= Scope
void Scope::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (Ink::ink().withAlpha (0.12f));
    for (int i = 1; i < 6; ++i) g.drawVerticalLine ((int) (b.getX() + b.getWidth() * (float) i / 6.0f), b.getY(), b.getBottom());
    g.drawHorizontalLine ((int) b.getCentreY(), b.getX(), b.getRight());

    const int N = PortaWarpProcessor::scopeSize, show = 700;
    int w = proc.scopeWrite.load (std::memory_order_relaxed);
    int start = (w - show - 400 + N) & (N - 1);
    for (int i = 0; i < 400; ++i) // rising zero-crossing trigger
    {
        const int a = (start + i) & (N - 1), c = (a + 1) & (N - 1);
        if (proc.scope[(size_t) a] <= 0.0f && proc.scope[(size_t) c] > 0.0f) { start = a; break; }
    }
    juce::Path p;
    for (int i = 0; i < show; ++i)
    {
        const float s = juce::jlimit (-1.2f, 1.2f, proc.scope[(size_t) ((start + i) & (N - 1))]);
        const float x = b.getX() + b.getWidth() * (float) i / (float) (show - 1);
        const float y = b.getCentreY() - s * b.getHeight() * 0.42f;
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    g.setColour (Ink::blue().withAlpha (0.25f));
    g.strokePath (p, juce::PathStrokeType (3.5f));
    g.setColour (Ink::ink());
    g.strokePath (p, juce::PathStrokeType (1.1f));
}

// ======================================================================= Editor
PortaWarpEditor::PortaWarpEditor (PortaWarpProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      fader (p.apvts, "fader", "fader"), master (p.apvts, "master", "master"), scope (p)
{
    setLookAndFeel (&look);
    auto& s = proc.apvts;

    struct KD { const char* id; const char* label; juce::Colour c; };
    const KD defs[] = {
        { "drop", "drop", Ink::plum() }, { "ghost", "ghost", Ink::plum() },
        { "trim", "trim", Ink::coral() }, { "low", "low", Ink::coral() }, { "high", "high", Ink::coral() },
        { "wow", "wow", Ink::teal() }, { "flutter", "flutter", Ink::teal() }, { "tapesat", "drive", Ink::teal() },
        { "hiss", "hiss", Ink::teal() }, { "age", "age", Ink::teal() },
        { "rate", "rate", Ink::blue() }, { "depth", "depth", Ink::blue() }, { "modlevel", "level", Ink::blue() },
        { "octa", "octa", Ink::mustard() }, { "starve", "starve", Ink::mustard() }, { "clock", "clock", Ink::mustard() },
        { "crush", "\xc2\xb5-crush", Ink::mustard() },
        { "stut", "stutter", Ink::leaf() }, { "slice", "slice", Ink::leaf() }, { "sens", "sense", Ink::leaf() },
        { "room", "room", Ink::plum() }, { "decay", "decay", Ink::plum() }, { "gate", "gate", Ink::plum() },
        { "mix", "mix", Ink::ink() }, { "output", "output", Ink::ink() },
    };
    for (auto& d : defs)
    {
        auto k = std::make_unique<ui::Knob> (s, d.id, juce::CharPointer_UTF8 (d.label), d.c);
        addAndMakeVisible (*k);
        knobs[d.id] = std::move (k);
    }

    auto addPill = [&] (const char* id, const char* cap, juce::Colour c, std::function<juce::String (int)> sn = {})
    {
        auto pl = std::make_unique<ui::Pill> (s, id, cap, c, std::move (sn));
        addAndMakeVisible (*pl);
        pillMap[id] = pl.get();
        pills.push_back (std::move (pl));
    };
    addPill ("inmode", "input", Ink::coral(), [] (int i) { return juce::StringArray { "Hi-Z", "MkI", "MkII" }[i]; });
    addPill ("ghostint", "interval", Ink::plum(), [] (int i) { return juce::String (juce::CharPointer_UTF8 (std::array<const char*, 7> { "\xe2\x88\x92" "2 oct", "\xe2\x88\x92" "oct", "\xe2\x88\x92" "5th", "unison", "+5th", "+oct", "+12th" }[(size_t) i])); });
    addPill ("speed", "ips", Ink::teal(), [] (int i) { return juce::String (juce::CharPointer_UTF8 (std::array<const char*, 3> { "15/16", "1\xe2\x85\x9e", "3\xc2\xbe" }[(size_t) i])); });
    addPill ("dbx", "dbx", Ink::teal());
    addPill ("modmode", "bbd", Ink::blue(), [] (int i) { return juce::StringArray { "CE-2", "CE-1", "VIB" }[i]; });
    addPill ("lock", "lock", Ink::mustard());

    addAndMakeVisible (fader);
    addAndMakeVisible (master);
    addAndMakeVisible (art);
    addAndMakeVisible (vuPre);
    addAndMakeVisible (vuOut);
    addAndMakeVisible (scope);

    // paper grain texture
    grain = juce::Image (juce::Image::ARGB, 400, 400, true);
    {
        juce::Graphics gg (grain);
        juce::Random r (42);
        for (int i = 0; i < 9000; ++i)
        {
            gg.setColour ((r.nextBool() ? juce::Colours::black : juce::Colours::white).withAlpha (r.nextFloat() * 0.05f));
            gg.fillRect ((float) r.nextInt (400), (float) r.nextInt (400), 1.0f + r.nextFloat(), 1.0f + r.nextFloat());
        }
        for (int i = 0; i < 70; ++i) // fibres
        {
            gg.setColour (juce::Colour (0xff8a7a60).withAlpha (0.05f + r.nextFloat() * 0.05f));
            const float x = (float) r.nextInt (400), y = (float) r.nextInt (400), a = r.nextFloat() * 6.28f, l = 6.0f + r.nextFloat() * 18.0f;
            gg.drawLine (x, y, x + std::cos (a) * l, y + std::sin (a) * l, 0.6f);
        }
    }

    setSize (1180, 820);
    lastTime = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (30);
}

PortaWarpEditor::~PortaWarpEditor() { setLookAndFeel (nullptr); }

void PortaWarpEditor::stepPreset (int delta)
{
    const int n = proc.getNumPrograms();
    proc.setCurrentProgram ((proc.getCurrentProgram() + delta + n) % n);
    repaint (presetBar.expanded (40, 4));
}

void PortaWarpEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.getPosition();
    if (leftArrow.contains (pos)) { stepPreset (-1); return; }
    if (rightArrow.contains (pos)) { stepPreset (1); return; }
    if (presetBar.contains (pos))
    {
        juce::PopupMenu menu;
        for (int i = 0; i < proc.getNumPrograms(); ++i)
            menu.addItem (i + 1, proc.getProgramName (i), true, i == proc.getCurrentProgram());
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (presetBar)), [this] (int r)
        {
            if (r > 0) { proc.setCurrentProgram (r - 1); repaint(); }
        });
    }
}

void PortaWarpEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = (float) juce::jlimit (0.001, 0.1, (now - lastTime) * 0.001);
    lastTime = now;

    auto pv = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    const float out = proc.outLevel.load(), preL = proc.preLevel.load();

    ui::InkArt::Drive d;
    d.level = out; d.pre = preL;
    d.drive = pv ("trim") / 40.0f * 0.6f + pv ("fader") * 0.25f + pv ("master") * 0.15f;
    d.starve = pv ("starve"); d.octa = pv ("octa"); d.clock = pv ("clock"); d.crush = pv ("crush");
    d.wow = pv ("wow"); d.flutter = pv ("flutter"); d.age = pv ("age"); d.hiss = pv ("hiss");
    d.modRate = pv ("rate"); d.modLevel = pv ("modlevel"); d.stutter = pv ("stut"); d.ghost = pv ("ghost");
    d.ghostHz = proc.ghostHz.load(); d.room = pv ("room"); d.drop = pv ("drop");
    art.step (d, dt);

    vuPre.setLevel (preL);
    vuOut.setLevel (out);
    scope.repaint();
}

void PortaWarpEditor::paint (juce::Graphics& g)
{
    // paper
    g.fillAll (Ink::paper());
    juce::ColourGradient vign (juce::Colours::transparentBlack, (float) getWidth() * 0.5f, (float) getHeight() * 0.45f,
                               juce::Colour (0x22513f22), 0.0f, 0.0f, true);
    g.setGradientFill (vign);
    g.fillAll();
    g.setTiledImageFill (grain, 0, 0, 1.0f);
    g.fillAll();

    // title block
    g.setColour (Ink::ink());
    g.setFont (Ink::serif (50.0f, true));
    g.drawText ("Porta Warp", 26, 14, 360, 56, juce::Justification::centredLeft);
    g.setFont (Ink::serif (15.0f, false, true));
    g.setColour (Ink::soft());
    g.drawText (juce::String (juce::CharPointer_UTF8 ("Sebastian Blue  \xc2\xb7  four-track preamp, tape & weather")), 30, 66, 420, 20, juce::Justification::centredLeft);

    // preset bar
    g.setColour (Ink::ink());
    g.drawRoundedRectangle (presetBar.toFloat(), 8.0f, 1.4f);
    g.setFont (Ink::serif (22.0f));
    g.drawText (juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x90")), leftArrow, juce::Justification::centred);
    g.drawText (juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x92")), rightArrow, juce::Justification::centred);
    g.setFont (Ink::serif (19.0f));
    g.drawText (proc.getProgramName (proc.getCurrentProgram()), presetBar.reduced (50, 0), juce::Justification::centred);

    // section headings
    for (auto& h : headings)
    {
        g.setColour (Ink::ink());
        g.setFont (Ink::serif (h.size, true, true));
        g.drawText (h.text, h.pos.x, h.pos.y, 300, (int) (h.size * 1.3f), juce::Justification::centredLeft);
    }

    // bottom panel
    g.setColour (Ink::ink());
    g.drawRoundedRectangle (bottomPanel.toFloat(), 10.0f, 1.4f);
    g.setFont (Ink::serif (12.5f).withExtraKerningFactor (0.14f));
    for (auto& [txt, r] : captions) g.drawText (txt, r, juce::Justification::centred);
    g.setColour (Ink::ink().withAlpha (0.35f));
    for (int x : dividers) g.drawVerticalLine (x, (float) bottomPanel.getY() + 18.0f, (float) bottomPanel.getBottom() - 18.0f);
}

void PortaWarpEditor::paintOverChildren (juce::Graphics& g)
{
    // faint ink smudge where the scope sits, so it reads as printed on the page
    g.setColour (Ink::ink().withAlpha (0.5f));
    g.drawRect (scope.getBounds().expanded (2), 1);
    g.setFont (Ink::serif (11.0f, false, true));
    g.drawText ("output trace", scope.getX(), scope.getBottom() + 3, scope.getWidth(), 14, juce::Justification::centredRight);
}

void PortaWarpEditor::resized()
{
    headings.clear(); captions.clear(); dividers.clear();
    const int W = getWidth();

    presetBar = { (W - 380) / 2, 22, 380, 46 };
    leftArrow = presetBar.withWidth (48);
    rightArrow = presetBar.withTrimmedLeft (presetBar.getWidth() - 48);
    vuPre.setBounds (W - 260, 14, 112, 66);
    vuOut.setBounds (W - 140, 14, 112, 66);
    scope.setBounds (presetBar.getRight() + 26, 18, W - 260 - presetBar.getRight() - 46, 56);

    art.setBounds (316, 100, 548, 548);

    auto knobAt = [this] (const char* id, int x, int y, int w = 92, int h = 100) { K (id).setBounds (x, y, w, h); };
    auto pillAt = [this] (const char* id, int x, int y, int w = 66) { pillMap[id]->setBounds (x, y, w, 46); };

    // ---- left column: input + preamp
    int x0 = 24;
    headings.push_back ({ "Input", { x0, 100 }, 32.0f });
    pillAt ("inmode", x0 + 4, 146);
    pillAt ("ghostint", x0 + 80, 146, 78);
    knobAt ("drop", x0, 198);
    knobAt ("ghost", x0 + 96, 198);

    headings.push_back ({ "Preamp", { x0, 306 }, 32.0f });
    knobAt ("trim", x0, 350, 92, 98);
    knobAt ("low", x0, 450, 92, 98);
    knobAt ("high", x0, 550, 92, 98);
    fader.setBounds (x0 + 108, 352, 80, 296);
    master.setBounds (x0 + 192, 352, 80, 296);

    // ---- right column: tape + mod
    x0 = 884;
    headings.push_back ({ "Tape", { x0, 100 }, 32.0f });
    pillAt ("speed", x0 + 4, 146);
    pillAt ("dbx", x0 + 80, 146);
    knobAt ("wow", x0, 198);
    knobAt ("flutter", x0 + 92, 198);
    knobAt ("tapesat", x0 + 184, 198);
    knobAt ("hiss", x0, 300);
    knobAt ("age", x0 + 92, 300);

    headings.push_back ({ "Mod", { x0, 408 }, 32.0f });
    pillAt ("modmode", x0 + 4, 452);
    knobAt ("rate", x0, 500);
    knobAt ("depth", x0 + 92, 500);
    knobAt ("modlevel", x0 + 184, 500);

    // ---- bottom panel
    bottomPanel = { 24, 690, W - 48, 116 };
    const int ky = bottomPanel.getY() + 6, kh = 106, kw = 82;
    int x = bottomPanel.getX() + 14;
    auto group = [&] (const char* title, std::initializer_list<const char*> ids, bool withLock = false)
    {
        const int start = x;
        for (auto* id : ids)
        {
            if (withLock && juce::String (id) == "crush") { pillMap["lock"]->setBounds (x + 6, ky + 30, 56, 46); x += 66; }
            K (id).setBounds (x, ky, kw, kh); x += kw;
        }
        captions.push_back ({ juce::String (title).toUpperCase(), { start, bottomPanel.getY() - 20, x - start, 16 } });
        x += 10;
        dividers.push_back (x - 5);
    };
    group ("Strange", { "octa", "starve", "clock", "crush" }, true);
    group ("Stutter", { "stut", "slice", "sens" });
    group ("Room", { "room", "decay", "gate" });
    group ("Out", { "mix", "output" });
    dividers.pop_back();
}
