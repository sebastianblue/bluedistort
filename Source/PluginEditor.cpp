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
    // palimpsest: keep a ring of old frames (one every 2 s) to haunt the present
    ghostTimer += dt;
    if (ghostTimer > 2.0f && img.isValid()) { ghostTimer = 0.0f; ghosts[ghostIdx] = img.createCopy(); ghostIdx = (ghostIdx + 1) % 4; }
    flicker = d.battery > 0.01f ? juce::jlimit (0.0f, 1.0f, flicker * 0.6f + rng.nextFloat() * 0.5f * (rng.nextFloat() < d.battery * 0.5f ? 1.6f : 0.3f)) : 0.0f;
    humRoll += dt * 0.35f;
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

    for (auto& sp : splinters) sp.life -= dt / (sp.kind == 1 ? 2.4f : 1.5f);
    splinters.erase (std::remove_if (splinters.begin(), splinters.end(), [] (const Splinter& sp) { return sp.life <= 0.0f; }), splinters.end());

    render();
    repaint();
}

void InkArt::addGrain (float pan, float wear, float len, float shift, int kind, bool rev)
{
    if (splinters.size() > 90) splinters.erase (splinters.begin());
    splinters.push_back ({ 0.5f + pan * 0.42f + (rng.nextFloat() - 0.5f) * 0.06f,
                           juce::jlimit (0.06f, 0.94f, 0.5f - shift * 0.018f + (rng.nextFloat() - 0.5f) * 0.55f),
                           juce::jlimit (0.05f, 0.42f, len * 0.4f), 1.0f, wear, shift, kind, rev });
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

    if (d.loop > 0.01f) prev = img.createCopy();
    const float fbAmt = juce::jlimit (0.0f, 0.8f, d.loop * 0.75f);
    const float fbZoom = 0.955f - d.loop * 0.02f, fbRot = 0.012f + d.weather * 0.01f;
    std::unique_ptr<juce::Image::BitmapData> pm;
    if (fbAmt > 0.0f && prev.isValid()) pm = std::make_unique<juce::Image::BitmapData> (prev, juce::Image::BitmapData::readOnly);
    const float tear = d.snag; // live stall depth from the tape

    juce::Image::BitmapData bm (img, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < lowH; y += block)
    {
        // tape wobble shears rows; age tears some rows (dropouts)
        const float vy = (float) y / (float) lowH;
        const float shear = d.wow * 0.06f * std::sin (vy * 7.0f + tt * 4.0f) + d.flutter * 0.012f * std::sin (vy * 70.0f + tt * 40.0f);
        const bool torn = d.age > 0.05f && hash2 (y / 3, (int) (tt * 9.0f)) < d.age * 0.08f;
        const float tearShift = tear > 0.0005f ? (hash2 (y / 6, (int) (tt * 30.0f)) - 0.5f) * juce::jmin (1.0f, tear * 40.0f) * 0.25f : 0.0f;

        for (int x = 0; x < lowW; x += block)
        {
            const float u = (float) x / (float) lowW * aspect + shear + tearShift;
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

            const float bf = f * (float) K * 1.7f + pal + d.weather * d.wx * 0.6f;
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
            if (pm != nullptr) // send loop -> video feedback: the previous frame, zoomed and turned, bleeds in
            {
                const float cx = (float) lowW * 0.5f, cy = (float) lowH * 0.5f;
                const float dx = ((float) x - cx) * fbZoom, dy = ((float) y - cy) * fbZoom;
                const int sx = juce::jlimit (0, lowW - 1, (int) (cx + dx * std::cos (fbRot) - dy * std::sin (fbRot)));
                const int sy = juce::jlimit (0, lowH - 1, (int) (cy + dx * std::sin (fbRot) + dy * std::cos (fbRot)));
                const auto* pp = (const juce::PixelARGB*) pm->getPixelPointer (sx, sy);
                col = col.interpolatedWith (juce::Colour (pp->getRed(), pp->getGreen(), pp->getBlue()).withRotatedHue (0.01f), fbAmt);
            }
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
    const auto area = getLocalBounds().toFloat().reduced (4.0f);
    // palimpsest: an older print showing through
    if (d.palimp > 0.01f)
        if (auto& gh = ghosts[ghostIdx]; gh.isValid())
        {
            g.setOpacity (d.palimp * 0.5f);
            g.drawImage (gh, area);
            g.setOpacity (1.0f);
        }
    // side B: the print mirrored, as if read from the wrong side
    if (d.sideB > 0.01f)
    {
        g.setOpacity (d.sideB * 0.4f);
        g.drawImageTransformed (img, juce::AffineTransform::scale (-area.getWidth() / (float) lowW, area.getHeight() / (float) lowH)
                                        .translated (area.getRight(), area.getY()));
        g.setOpacity (1.0f);
    }
    // bounce: generation loss - smear and a sepia cast per generation
    if (d.bounce > 0.5f)
    {
        g.setOpacity (0.12f * d.bounce);
        g.drawImage (img, area.translated (1.6f * d.bounce, 0.7f * d.bounce));
        g.setOpacity (1.0f);
        g.setColour (Ink::mustard().withAlpha (0.035f * d.bounce));
        g.fillRect (area);
    }
    // battery: brownout flicker and rolling hum bars
    if (d.battery > 0.01f)
    {
        g.setColour (juce::Colours::black.withAlpha (juce::jlimit (0.0f, 0.6f, d.battery * (0.08f + 0.3f * flicker))));
        g.fillRect (area);
        for (int b = 0; b < 2; ++b)
        {
            const float yy = area.getY() + std::fmod (humRoll * area.getHeight() + (float) b * area.getHeight() * 0.5f, area.getHeight());
            juce::ColourGradient bar (juce::Colours::transparentBlack, 0, yy - 40, juce::Colours::transparentBlack, 0, yy + 40, false);
            bar.addColour (0.5, juce::Colours::black.withAlpha (0.22f * d.battery));
            g.setGradientFill (bar);
            g.fillRect (area.getX(), yy - 40, area.getWidth(), 80.0f);
        }
    }
    // blue room: each grain it plays is a splinter of ink on the print
    if (! splinters.empty())
    {
        static const juce::Colour kc[] = { Ink::ink(), Ink::blue(), Ink::coral(), Ink::teal(), Ink::mustard(), Ink::plum(), Ink::soft() };
        for (auto& sp : splinters)
        {
            const float x = area.getX() + sp.x * area.getWidth(), y = area.getY() + sp.y * area.getHeight();
            const float L = sp.len * area.getWidth(), a = juce::jlimit (0.0f, 1.0f, sp.life);
            auto c = kc[juce::jlimit (0, 6, sp.kind)].interpolatedWith (Ink::soft(), sp.wear * 0.8f);
            if (sp.kind == 1) // holding: a soft cloud
            {
                g.setColour (c.withAlpha (0.22f * a));
                g.fillEllipse (x - L * 0.7f, y - L * 0.3f, L * 1.4f, L * 0.6f);
            }
            g.setColour (Ink::paper().withAlpha (0.85f * a));
            g.fillRect (x - L * 0.5f - 4.0f, y - 6.0f, L + 8.0f, 12.0f);
            g.setColour (Ink::ink().withAlpha (0.5f * a));
            g.drawRect (x - L * 0.5f - 4.0f, y - 6.0f, L + 8.0f, 12.0f, 0.6f);
            g.setColour (c.withAlpha (0.9f * a));
            if (sp.wear > 0.25f) // worn grains break up into dashes
            {
                const float dash[] = { 5.0f, 2.0f + sp.wear * 6.0f };
                juce::Path pth; pth.startNewSubPath (x - L * 0.5f, y); pth.lineTo (x + L * 0.5f, y);
                juce::Path dashed; juce::PathStrokeType (3.4f).createDashedStroke (dashed, pth, dash, 2);
                g.fillPath (dashed);
            }
            else g.drawLine (x - L * 0.5f, y, x + L * 0.5f, y, sp.kind == 2 ? 2.6f : 4.0f);
            const float hx = sp.rev ? x - L * 0.5f : x + L * 0.5f, dir = sp.rev ? 1.0f : -1.0f;
            g.drawLine (hx, y, hx + dir * 6.0f, y - 4.5f, 1.6f);
            g.drawLine (hx, y, hx + dir * 6.0f, y + 4.5f, 1.6f);
        }
    }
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

// ======================================================================= Weather panel
WeatherPanel::WeatherPanel (juce::AudioProcessorValueTreeState& s)
{
    struct KD { const char* id; const char* label; juce::Colour c; const char* cap; };
    const KD defs[] = {
        { "battery", "battery", Ink::coral(),   "the adapter is dying: rails sag, motor drags" },
        { "snag",    "snag",    Ink::mustard(), "pinch roller slips, tape stalls and lurches" },
        { "palimp",  "palimpsest", Ink::plum(), "an old take, half-erased, seven seconds back" },
        { "sideb",   "side b",  Ink::blue(),    "the other side of the tape, leaking backwards" },
        { "bounce",  "bounce",  Ink::teal(),    "tape to tape to tape: generation loss" },
        { "loop",    "send loop", Ink::leaf(),  "effect send patched into its own input" },
        { "weather", "weather", Ink::ink(),     "a strange attractor drifting the deck" },
    };
    for (auto& d : defs)
    {
        auto k = std::make_unique<Knob> (s, d.id, d.label, d.c);
        addAndMakeVisible (*k);
        knobs.push_back (std::move (k));
        captions.add (d.cap);
    }
}

void WeatherPanel::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (2.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.25f), 18, { 0, 6 }).drawForRectangle (g, b.toNearestInt());
    g.setColour (Ink::paper().withAlpha (0.93f));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (Ink::ink());
    g.drawRoundedRectangle (b.reduced (5.0f), 4.0f, 1.0f);
    g.drawRoundedRectangle (b.reduced (9.0f), 3.0f, 0.5f);

    g.setFont (Ink::serif (34.0f, true, true));
    g.drawText ("The Weather", b.reduced (28, 22).removeFromTop (40), juce::Justification::centredLeft);
    g.setFont (Ink::serif (15.0f, false, true));
    g.setColour (Ink::soft());
    g.drawFittedText (forecast, b.reduced (30, 0).withTrimmedTop (64).removeFromTop (40).toNearestInt(), juce::Justification::topLeft, 2);

    g.setFont (Ink::serif (12.5f, false, true));
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        auto kb = knobs[i]->getBounds();
        const int cw = i < 4 ? 112 : 136;
        g.drawFittedText (captions[(int) i], kb.getCentreX() - cw / 2, kb.getBottom() + 4, cw, 52, juce::Justification::centredTop, 3, 1.0f);
    }
}

void WeatherPanel::resized()
{
    auto b = getLocalBounds().reduced (30);
    b.removeFromTop (96);
    const int kw = 104, kh = 108;
    b.removeFromTop (juce::jmax (0, (b.getHeight() - 2 * (kh + 70)) / 2));
    auto row1 = b.removeFromTop (kh + 70);
    auto row2 = b.removeFromTop (kh + 70);
    const int pad1 = (row1.getWidth() - 4 * kw) / 5;
    for (int i = 0; i < 4; ++i) knobs[(size_t) i]->setBounds (row1.getX() + pad1 + i * (kw + pad1), row1.getY(), kw, kh);
    const int pad2 = (row2.getWidth() - 3 * kw) / 4;
    for (int i = 0; i < 3; ++i) knobs[(size_t) (4 + i)]->setBounds (row2.getX() + pad2 + i * (kw + pad2), row2.getY() + 12, kw, kh);
}

// ======================================================================= InkButton
void InkButton::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    if (loud)
    {
        g.setColour (Ink::coral().withAlpha (0.85f));
        g.fillRect (b.reduced (1.0f));
        g.setColour (Ink::ink());
        g.drawRect (b.reduced (1.0f), 1.2f);
        g.setFont (Ink::serif (13.0f, true).withExtraKerningFactor (0.12f));
        g.drawText (text, b, juce::Justification::centred);
        return;
    }
    if (selected)
    {
        g.setColour (Ink::blue().withAlpha (0.16f));
        g.fillRoundedRectangle (b.reduced (1.0f), 3.0f);
    }
    g.setColour (Ink::ink());
    g.setFont (Ink::serif (15.0f, false, ! selected));
    g.drawText (text, b, juce::Justification::centred);
    const float w = juce::GlyphArrangement::getStringWidth (Ink::serif (15.0f, false, ! selected), text);
    g.setColour (Ink::ink().withAlpha (selected ? 0.9f : 0.35f));
    g.drawHorizontalLine ((int) b.getBottom() - 3, b.getCentreX() - w * 0.5f, b.getCentreX() + w * 0.5f);
}

// ======================================================================= Blue Room panel
BlueRoomPanel::BlueRoomPanel (pw::BlueHost& p) : proc (p)
{
    auto& s = p.hostState();
    struct KD { const char* id; const char* label; juce::Colour c; };
    const KD main[] = { { "nerve", "nerve", Ink::blue() }, { "gvol", "volume", Ink::blue() }, { "groom", "room", Ink::plum() }, { "shimmer", "shimmer", Ink::mustard() },
                        { "octaves", "octaves", Ink::mustard() }, { "soft", "softness", Ink::teal() }, { "track", "track", Ink::ink() }, { "wear", "wear", Ink::soft() } };
    const KD dmg[] = { { "gstut", "stutter", Ink::coral() }, { "grev", "backwards", Ink::coral() }, { "gdrunk", "drunk", Ink::coral() },
                       { "gdive", "dive", Ink::coral() }, { "gcrush", "crush", Ink::coral() }, { "gring", "ring", Ink::coral() } };
    for (auto& d : main) { knobs.push_back (std::make_unique<Knob> (s, d.id, d.label, d.c)); addAndMakeVisible (*knobs.back()); }
    for (auto& d : dmg)  { damage.push_back (std::make_unique<Knob> (s, d.id, d.label, d.c)); addAndMakeVisible (*damage.back()); }
    pills.push_back (std::make_unique<Pill> (s, "grain", "grains", Ink::blue()));
    if (s.getParameter ("gsrc") != nullptr)
        pills.push_back (std::make_unique<Pill> (s, "gsrc", "listens to", Ink::teal(), [] (int i) { return juce::StringArray { "deck", "strings" }[i]; }));
    pills.push_back (std::make_unique<Pill> (s, "gmem", "memory", Ink::mustard(), [] (int i) { return juce::StringArray { "30 s", "1 min", "3 min" }[i]; }));
    for (auto& pl : pills) addAndMakeVisible (*pl);
    for (int i = 0; i < (int) pw::grainPresets().size(); ++i)
    {
        presets.push_back (std::make_unique<InkButton> (pw::grainPresets()[(size_t) i].name, [this, i]
        {
            proc.applyGrainPreset (i);
            if (auto* prm = proc.hostState().getParameter ("grain"); prm && prm->getValue() < 0.5f) prm->setValueNotifyingHost (1.0f);
            refresh();
        }));
        addAndMakeVisible (*presets.back());
    }
    putBack = std::make_unique<InkButton> ("put it back", [this] { proc.putItBack(); });
    panic = std::make_unique<InkButton> ("PANIC", [this] { proc.grainPanic(); pushLog ("Panic. Everything stopped and went back to normal."); refresh(); });
    panic->loud = true;
    addAndMakeVisible (*putBack);
    addAndMakeVisible (*panic);
    refresh();
}

void BlueRoomPanel::refresh()
{
    const int sel = proc.hostState().state.getProperty ("grainPreset", 0);
    for (int i = 0; i < (int) presets.size(); ++i) { presets[(size_t) i]->selected = i == sel; presets[(size_t) i]->repaint(); }
}

void BlueRoomPanel::pushLog (const juce::String& line)
{
    if (line.isEmpty() || (log.size() > 0 && log[0] == line)) return;
    log.insert (0, line);
    while (log.size() > 4) log.remove (log.size() - 1);
    repaint (logArea.expanded (4));
}

void BlueRoomPanel::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (2.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.25f), 18, { 0, 6 }).drawForRectangle (g, b.toNearestInt());
    g.setColour (Ink::paper().withAlpha (0.94f));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (Ink::blue().withAlpha (0.8f));
    g.drawRoundedRectangle (b.reduced (5.0f), 4.0f, 1.0f);
    g.drawRoundedRectangle (b.reduced (9.0f), 3.0f, 0.5f);

    g.setColour (Ink::ink());
    g.setFont (Ink::serif (34.0f, true, true));
    g.drawText (title, 28, 22, 240, 40, juce::Justification::centredLeft);
    g.setFont (Ink::serif (14.0f, false, true));
    g.setColour (Ink::soft());
    g.drawText (subtitle, 30, 62, getWidth() - 60, 18, juce::Justification::centredLeft);

    g.setColour (Ink::ink());
    g.setFont (Ink::serif (11.0f).withExtraKerningFactor (0.14f));
    g.drawText ("DAMAGE", damageCap, juce::Justification::centredLeft);
    g.drawText ("PRESETS", presetCap, juce::Justification::centredLeft);
    g.setColour (Ink::ink().withAlpha (0.3f));
    g.drawHorizontalLine (damageCap.getCentreY(), (float) damageCap.getX() + 64.0f, (float) putBack->getX() - 8.0f);

    auto la = logArea;
    g.setColour (Ink::ink());
    g.setFont (Ink::serif (11.0f).withExtraKerningFactor (0.14f));
    g.drawText ("WHAT IT DECIDED", la.removeFromTop (16), juce::Justification::centredLeft);
    const bool on = proc.hostState().getRawParameterValue ("grain")->load() > 0.5f;
    if (! on)
    {
        g.setColour (Ink::soft());
        g.setFont (Ink::serif (14.0f, false, true));
        g.drawFittedText ("Asleep. Turn the grains on, or pick a preset, and it starts listening.", la.removeFromTop (20), juce::Justification::centredLeft, 1);
        return;
    }
    for (int i = 0; i < log.size(); ++i)
    {
        g.setColour (Ink::ink().withAlpha (i == 0 ? 0.95f : 0.65f - 0.15f * (float) i));
        g.setFont (Ink::serif (i == 0 ? 15.0f : 13.5f, false, true));
        g.drawFittedText (log[i], la.removeFromTop (i == 0 ? 22 : 19), juce::Justification::centredLeft, 1, 0.9f);
    }
}

void BlueRoomPanel::resized()
{
    const int W = getWidth();
    // pills top right
    int px = W - 30 - (int) pills.size() * 74 + 4;
    for (auto& pl : pills) { pl->setBounds (px, 20, 70, 44); px += 74; }

    // eight main knobs, two rows of four
    const int kw = 96, kh = 80, x0 = 28, span = W - 56;
    for (int i = 0; i < 8; ++i)
    {
        const int row = i / 4, col = i % 4;
        knobs[(size_t) i]->setBounds (x0 + col * span / 4 + (span / 4 - kw) / 2, 90 + row * (kh + 4), kw, kh);
    }
    damageCap = { 30, 262, 200, 16 };
    putBack->setBounds (W - 30 - 96, 260, 96, 20);
    for (int i = 0; i < 6; ++i)
        damage[(size_t) i]->setBounds (x0 + i * span / 6 + (span / 6 - 76) / 2, 280, 76, 70);

    presetCap = { 30, 358, 80, 24 };
    int bx = 96;
    for (auto& pbtn : presets)
    {
        const int w = (int) juce::GlyphArrangement::getStringWidth (Ink::serif (15.0f, false, true), pbtn->text) + 12;
        pbtn->setBounds (bx, 356, w, 26); bx += w + 2;
    }
    panic->setBounds (W - 30 - 62, 357, 62, 24);
    logArea = { 30, 394, W - 60, getHeight() - 394 - 22 };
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
      fader (p.apvts, "fader", "fader"), master (p.apvts, "master", "master"), scope (p), weatherPanel (p.apvts), bluePanel (p)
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
    addChildComponent (weatherPanel);
    addChildComponent (bluePanel);
    lastSerial = proc.blue.intentSerial.load();
    lastEvent = proc.blue.eventW.load();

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
    if (blueLink.contains (pos))
    {
        blueOpen = ! blueOpen;
        bluePanel.setVisible (blueOpen);
        if (blueOpen) { weatherOpen = false; weatherPanel.setVisible (false); bluePanel.refresh(); }
        repaint();
        return;
    }
    if (weatherLink.contains (pos))
    {
        weatherOpen = ! weatherOpen;
        weatherPanel.setVisible (weatherOpen);
        if (weatherOpen) { blueOpen = false; bluePanel.setVisible (false); }
        repaint();
        forecastTimer = 1.0f;
        repaint (weatherLink.expanded (20, 4));
        return;
    }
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
    d.battery = pv ("battery"); d.snag = proc.snagLevel.load(); d.palimp = pv ("palimp"); d.sideB = pv ("sideb");
    d.loop = pv ("loop"); d.bounce = pv ("bounce"); d.weather = pv ("weather");
    d.wx = proc.wx.load(); d.wy = proc.wy.load(); d.wz = proc.wz.load();
    art.step (d, dt);

    forecastTimer += dt;
    if (weatherOpen && (forecastTimer > 0.5f || weatherPanel.getForecastEmpty()))
    {
        forecastTimer = 0.0f;
        juce::String f;
        if (d.weather < 0.02f) f = "Calm. The deck is behaving, more or less.";
        else
        {
            juce::StringArray bits;
            bits.add (d.wx > 0.4f ? "gusts of wow from the west" : d.wx < -0.4f ? "a still, glassy capstan" : "light, variable flutter");
            if (d.wy > 0.3f) bits.add ("oxide shedding");
            if (d.wz > 0.3f) bits.add ("brownouts likely");
            if (std::abs (d.wy * d.wx) > 0.3f) bits.add ("chance of snags");
            f = "Forecast: " + bits.joinIntoString (", ") + ".";
        }
        weatherPanel.setForecast (f);
    }

    // blue room: splinters on the print, and what it decided
    {
        const int w = proc.blue.eventW.load (std::memory_order_acquire);
        if (w - lastEvent > 40) lastEvent = w - 40;
        const bool on = pv ("grain") > 0.5f;
        for (; lastEvent < w; ++lastEvent)
        {
            const auto& e = proc.blue.events[(size_t) (lastEvent % (int) proc.blue.events.size())];
            if (on) art.addGrain (e.pan, e.wear, e.len, e.shift, e.kind, e.rev);
        }
        const int sr = proc.blue.intentSerial.load();
        if (sr != lastSerial) { lastSerial = sr; if (on) bluePanel.pushLog (describeIntent()); }
        if (blueOpen) bluePanel.repaint (0, 380, bluePanel.getWidth(), bluePanel.getHeight() - 380);
    }

    vuPre.setLevel (preL);
    vuOut.setLevel (out);
    scope.repaint();
}

juce::String PortaWarpEditor::describeIntent()
{
    // in the voice of the original's log
    const int k = proc.blue.intentKind.load();
    const float ago = proc.blue.intentAgo.load(), sh = proc.blue.intentShift.load();
    auto when = [ago] { return ago < 0 ? juce::String ("just now") : ago < 60 ? juce::String (juce::roundToInt (ago)) + " seconds back" : juce::String (ago / 60.0f, 1) + " minutes back"; };
    auto shift = [sh] () -> juce::String
    {
        const int s = juce::roundToInt (sh);
        if (s == 0) return {};
        if (s == 12) return ", an octave up"; if (s == -12) return ", an octave down"; if (s == 19) return ", an octave and a fifth up";
        if (s == 7) return ", up a fifth"; if (s == -5) return ", down a fourth"; if (s == 5) return ", up a fourth";
        return ", nudged " + juce::String (s > 0 ? "up " : "down ") + juce::String (std::abs (s)) + (std::abs (s) == 1 ? " semitone" : " semitones");
    };
    juce::Random r;
    switch (k)
    {
        case 1: return ago < 0 ? "Holding this under you." : "Holding this under you, stretched out of a note from " + when() + shift() + ".";
        case 2: return juce::StringArray { "Lots of notes. Throwing some back at you.", "Scattering your attacks around the room.",
                                           "That got busy. Joining in, in pieces.", "Oh, we're doing this? Fine. Shrapnel." }[r.nextInt (4)];
        case 3: return ago < 0 ? "Retracing your playing." : "Retracing your playing from " + when() + shift() + ". I'll jump when the harmony pulls me somewhere else.";
        case 4: return "Echoing that phrase back to you, a beat late.";
        case 5: return "Answering with something from " + when() + shift() + ". You probably forgot playing it.";
        case 6: return juce::StringArray { "Laying out.", "Laying out. Your turn.", "Quiet for a bit." }[r.nextInt (3)];
        default: return "Listening. Play something.";
    }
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

    // weather link above the print
    g.setColour (Ink::ink());
    g.setFont (Ink::serif (17.0f, false, true));
    g.drawText (juce::String (juce::CharPointer_UTF8 (weatherOpen ? "\xe2\x86\x90 back to the print" : "the weather \xe2\x86\x97")), weatherLink, juce::Justification::centredRight);
    g.drawHorizontalLine (weatherLink.getBottom() - 2, (float) weatherLink.getRight() - (weatherOpen ? 150.0f : 112.0f), (float) weatherLink.getRight());
    {
        const juce::String bt = juce::String (juce::CharPointer_UTF8 (blueOpen ? "\xe2\x86\x90 back to the print" : "the blue room \xe2\x86\x97"));
        const bool on = proc.apvts.getRawParameterValue ("grain")->load() > 0.5f;
        g.setColour (on ? Ink::blue() : Ink::ink());
        g.drawText (bt, blueLink.withTrimmedLeft (on ? 16 : 0), juce::Justification::centredLeft);
        const float bw = juce::GlyphArrangement::getStringWidth (Ink::serif (17.0f, false, true), bt);
        g.drawHorizontalLine (blueLink.getBottom() - 2, (float) blueLink.getX() + (on ? 16.0f : 0.0f), (float) blueLink.getX() + (on ? 16.0f : 0.0f) + bw);
        if (on) g.fillEllipse ((float) blueLink.getX() + 2.0f, (float) blueLink.getCentreY() - 4.0f, 8.0f, 8.0f);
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
    weatherPanel.setBounds (art.getBounds().reduced (14));
    weatherLink = { art.getRight() - 200, 74, 196, 24 };
    blueLink = { art.getX() + 6, 74, 200, 24 };
    bluePanel.setBounds (art.getBounds().reduced (14));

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
