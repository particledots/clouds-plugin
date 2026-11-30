#include "PluginEditor.h"

using namespace AnmStyle;
using Kind = AnmSegments::Kind;

namespace
{
    constexpr float kRing = 31.0f;                   // the gold range arc's radius

    // The recording-buffer picture: its box is MonasPanel::kWave*, the drawn columns sit 4 units inside it.
    constexpr float kInX = MonasPanel::kWaveX + 4.0f, kInW = MonasPanel::kWaveW - 8.0f;

    // The flow lines from Position and Size to the recording buffer
    constexpr float kBufferBottom = 156.5f;          // the recording buffer frame's lower line (where the lines arrive)
    constexpr float kPlayTop = 178.5f;               // the playback frame's upper line (where the lines leave the section)
    constexpr float kLaneTop = 161.5f, kLaneLow = 166.5f, kStubEnd = 171.0f;

    // Knobs: centre (panel units), label. The order is the order of the value texts.
    constexpr MonasKnobSpec kKnobs[MonasPanel::kNumKnobs] = {
        { "position",     "POSITION",      58.0f, 232.0f }, { "size",     "SIZE",          143.0f, 232.0f },
        { "density",      "DENSITY",      228.0f, 232.0f }, { "texture",  "TEXTURE",       313.0f, 232.0f },
        { "pitch",        "PITCH",        423.0f, 232.0f },
        { "dry_wet",      "DRY/WET",       67.0f, 388.0f }, { "spread",   "STEREO SPREAD", 172.0f, 388.0f },
        { "feedback",     "FEEDBACK",     278.0f, 388.0f }, { "reverb",   "REVERB",        383.0f, 388.0f },
        { "output_level", "OUTPUT LEVEL", 520.0f, 388.0f } };

    // Section frames, each with its title set into the top line. titleX: -1 = at the left, -2 = centred, else its x.
    struct Frame { float x, y, w, h; const char* title; float titleX; };
    constexpr Frame kFrames[] = { { 14.5f,  48.5f, 651.0f, 108.0f, "RECORDING BUFFER  \xc2\xb7  LIVE INPUT", -2.0f },
                                  { 14.5f, 178.5f, 342.0f, 144.0f, "PLAYBACK", 170.0f },
                                  { 376.5f, 178.5f, 289.0f, 144.0f, "PITCH", -1.0f },
                                  { 14.5f, 334.5f, 421.0f, 144.0f, "BLEND", -1.0f },
                                  { 455.5f, 334.5f, 210.0f, 144.0f, "OUTPUT", -1.0f },
                                  { 14.5f, 490.5f, 500.0f, 136.0f, "ENGINE", -1.0f },
                                  { 534.5f, 490.5f, 131.0f, 136.0f, "PERFORM", -1.0f } };

    // Row titles (baseline y) and the room each has to the right
    struct RowSpec { const char* text; float x, y, room; };
    constexpr RowSpec kRows[] = { { "PITCH SNAP", 468.0f, 204.5f, 190.0f },
                                  { "MODE", 26.0f, 516.5f, 200.0f }, { "QUALITY", 300.0f, 516.5f, 200.0f } };

    const juce::Font& capsFont()  { static const juce::Font f = font (11.0f, false, 2.0f); return f; }
    const juce::Font& knobFont()  { static const juce::Font f = font (11.0f, false, 1.6f); return f; }
    const juce::Font& rowFont()   { static const juce::Font f = font (11.0f, false, 1.5f); return f; }
    const juce::Font& footFont()  { static const juce::Font f = font (11.0f, false, 1.0f); return f; }
    const juce::Font& headFont()  { static const juce::Font f = font (11.0f, false, 1.0f); return f; }
    const char* footerText()      { return "TEXTURE SYNTHESIZER  \xc2\xb7  COMMUNITY PORT  \xc2\xb7  NOT A MUTABLE INSTRUMENTS PRODUCT"; }

    // The labels shown for a switch: the parameter's own choices in capitals (checked against the parameter).
    juce::StringArray labelsFor (const juce::String& id)
    {
        if (id == "pitch_snap") return { "OFF", "STEPS", "SEMITONES" };
        if (id == "mode")       return { "GRANULAR", "PITCH SHIFTER / TIME STRETCH", "LOOPING DELAY", "SPECTRAL MADNESS" };
        if (id == "quality")    return { "STEREO, 16-BIT", "MONO, 16-BIT", "STEREO, 8-BIT (LOW-FI)", "MONO, 8-BIT (LOW-FI)" };
        if (id == "pitch_midi") return { "PITCH FOLLOWS MIDI" };
        if (id == "limiter")    return { "LIMITER" };
        if (id == "freeze")     return { "FREEZE" };
        jassertfalse;
        return {};
    }

    struct SegSpec { const char* id; Kind kind; juce::Rectangle<int> r; float spacing; };

    std::vector<SegSpec> segSpecs()
    {
        const int midiW    = juce::roundToInt (AnmSegments::naturalWidth ("PITCH FOLLOWS MIDI", Kind::Option));
        const int limiterW = juce::roundToInt (AnmSegments::naturalWidth ("LIMITER", Kind::Option));
        const int freezeW  = juce::roundToInt (AnmSegments::naturalWidth ("FREEZE", Kind::Round));
        return { { "pitch_snap", Kind::List,   { 468, 212, 190, 66 }, 1.2f },
                 { "pitch_midi", Kind::Option, { 468, 283, midiW, 26 }, 1.2f },
                 { "limiter",    Kind::Option, { 583, 375, limiterW, 26 }, 1.2f },
                 { "mode",       Kind::List,   { 26, 524, 262, 88 }, 0.8f },
                 { "quality",    Kind::List,   { 300, 524, 205, 88 }, 0.8f },
                 { "freeze",     Kind::Round,  { 546, 523, freezeW, 34 }, 1.2f } };
    }
    constexpr int kTriggerX = 546, kTriggerY = 573;

    // A path with softly rounded corners through the given points.
    juce::Path run (std::initializer_list<juce::Point<float>> pts)
    {
        juce::Path p;
        std::vector<juce::Point<float>> v (pts);
        p.startNewSubPath (v[0]);
        for (size_t i = 1; i < v.size(); ++i) p.lineTo (v[i]);
        return p.createPathWithRoundedCorners (4.0f);
    }

    void stroke (juce::Graphics& g, const juce::Path& p, float w = 0.9f)
    {
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (w));
    }

    void node (juce::Graphics& g, float x, float y)
    {
        g.setColour (panel());
        g.fillEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f);
        g.setColour (gold());
        g.drawEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f, 0.9f);
    }

    // ---------------------------------------------------------------------------------------- the two flow lines
    using Pt = juce::Point<float>;
    struct Plan
    {
        std::vector<Pt> pts[2];                       // [0] Position's line, [1] Size's line; the first point is at the playback frame
        std::vector<std::vector<float>> hops[2];      // per segment: x positions where it hops over the other line
        bool present[2] = { false, false };
        float endX[2] = { 0.0f, 0.0f };
        int crossings = 0;
    };

    bool horizontal (Pt a, Pt b) { return std::abs (a.y - b.y) < 0.01f; }

    // Every place where a horizontal piece of one line meets a vertical piece of the other.
    int crossingsOf (Plan& p, bool record)
    {
        int n = 0;
        for (int i = 0; i < 2; ++i)
        {
            const int j = 1 - i;
            const auto& A = p.pts[i];
            const auto& B = p.pts[j];
            for (size_t a = 0; a + 1 < A.size(); ++a)
            {
                if (! horizontal (A[a], A[a + 1])) continue;
                const float y = A[a].y, xl = juce::jmin (A[a].x, A[a + 1].x), xr = juce::jmax (A[a].x, A[a + 1].x);
                for (size_t b = 0; b + 1 < B.size(); ++b)
                {
                    if (horizontal (B[b], B[b + 1])) continue;
                    const float x = B[b].x, yt = juce::jmin (B[b].y, B[b + 1].y), yb = juce::jmax (B[b].y, B[b + 1].y);
                    if (x > xl + 0.6f && x < xr - 0.6f && y > yt + 0.6f && y < yb - 0.6f)
                    {
                        ++n;
                        if (record) p.hops[i][a].push_back (x);
                    }
                }
            }
        }
        return n;
    }

    Plan makePlanFor (const MonasPanel::FlowEnds& e, int order)
    {
        Plan p;
        const float x[2] = { kKnobs[0].x, kKnobs[1].x };
        p.present[0] = e.position;  p.present[1] = e.size;
        p.endX[0] = e.positionX;    p.endX[1] = e.sizeX;
        const bool both = p.present[0] && p.present[1];
        for (int i = 0; i < 2; ++i)
        {
            float lane = kLaneTop;
            if (both) lane = (order == 0) == (i == 0) ? kLaneTop : kLaneLow;     // order 0: Position on the top lane
            if (! p.present[i])
                p.pts[i] = { { x[i], kPlayTop }, { x[i], kStubEnd } };
            else if (std::abs (p.endX[i] - x[i]) < 1.0f)
                p.pts[i] = { { x[i], kPlayTop }, { x[i], kBufferBottom } };
            else
                p.pts[i] = { { x[i], kPlayTop }, { x[i], lane }, { p.endX[i], lane }, { p.endX[i], kBufferBottom } };
            p.hops[i].assign (p.pts[i].size() - 1, {});
        }
        return p;
    }

    // The lane order with fewer crossings wins (Position on top when equal); remaining crossings are drawn as hops.
    Plan makePlan (const MonasPanel::FlowEnds& e)
    {
        Plan a = makePlanFor (e, 0), b = makePlanFor (e, 1);
        Plan t = a; const int na = crossingsOf (t, false);
        t = b;      const int nb = crossingsOf (t, false);
        Plan& best = nb < na ? b : a;
        best.crossings = crossingsOf (best, true);
        return best;
    }

    juce::Path buildLine (const std::vector<Pt>& v, std::vector<std::vector<float>> hops)
    {
        const float r = 4.0f, halfHop = 5.0f, lift = 7.0f;
        juce::Path p;
        p.startNewSubPath (v[0]);
        for (size_t i = 0; i + 1 < v.size(); ++i)
        {
            const Pt a = v[i], b = v[i + 1];
            const float len = a.getDistanceFrom (b);
            const Pt dir ((b.x - a.x) / len, (b.y - a.y) / len);
            const bool lastSeg = i + 2 >= v.size();
            const float cut = juce::jmin (r, len * 0.5f);
            const Pt end = lastSeg ? b : Pt (b.x - dir.x * cut, b.y - dir.y * cut);
            auto& h = hops[i];
            std::sort (h.begin(), h.end(), [&] (float p1, float p2) { return dir.x > 0 ? p1 < p2 : p1 > p2; });
            for (float hx : h)
            {
                p.lineTo (hx - dir.x * halfHop, a.y);
                p.quadraticTo (hx, a.y - lift, hx + dir.x * halfHop, a.y);
            }
            p.lineTo (end);
            if (! lastSeg)
            {
                const Pt c = v[i + 2];
                const float len2 = b.getDistanceFrom (c);
                const float cut2 = juce::jmin (r, len2 * 0.5f);
                p.quadraticTo (b, Pt (b.x + (c.x - b.x) / len2 * cut2, b.y + (c.y - b.y) / len2 * cut2));
            }
        }
        return p;
    }
}

const MonasKnobSpec& MonasPanel::knobSpec (int i) { return kKnobs[i]; }

const char* MonasPanel::hiddenReason (int code)
{
    return code == 2 ? "No recording buffer in Spectral mode: it works on the spectrum, so there is nothing for Position to point at."
         : code == 3 ? "In this mode Position is the reverb's pre-delay, not a place in a recording."
                     : "Rebuilding the recording buffer...";
}

int MonasPanel::planFlowCrossings (const FlowEnds& e, bool* hopDrawn)
{
    const Plan p = makePlan (e);
    if (hopDrawn != nullptr) *hopDrawn = p.crossings > 0;
    return p.crossings;
}

// ================================================================================================ panel

MonasPanel::MonasPanel (CloudsAudioProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    proc.waveformViewerOpened();           // from now on the audio thread keeps the picture up to date

    // The fixed artwork, drawn once into a stored picture
    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    for (int i = 0; i < kNumKnobs; ++i)
    {
        knobs.push_back (std::make_unique<AnmKnob> (proc.apvts, kKnobs[i].id));
        auto& k = *knobs.back();
        k.setBounds (juce::roundToInt (kKnobs[i].x - kRing), juce::roundToInt (kKnobs[i].y - kRing), 62, 62);
        k.setComponentID (kKnobs[i].id);
        k.textFromValueFunction = [this, i] (double v) { return valueTextFor (i, v); };   // also the drag bubble
        addAndMakeVisible (k);
    }

    for (const auto& s : segSpecs())
    {
        auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (s.id));
        jassert (prm != nullptr);
        segments.push_back (std::make_unique<AnmSegments> (*prm, labelsFor (s.id), s.kind, s.spacing));
        auto& sg = *segments.back();
        sg.setBounds (s.r);
        sg.setComponentID (s.id);
        addAndMakeVisible (sg);
    }

    // Trigger: the module's TRIG input (MIDI note-ons also fire it); not a parameter
    trigger = std::make_unique<AnmButton> ("trigger", "TRIGGER", true);
    trigger->setBounds (kTriggerX, kTriggerY, juce::roundToInt (AnmSegments::naturalWidth ("TRIGGER", Kind::Round)), 34);
    trigger->setComponentID ("trigger");
    trigger->onPress = [this] { proc.requestTrigger(); trigger->flash(); };
    addAndMakeVisible (*trigger);

    updateTexts();
    startTimerHz (30);
}

MonasPanel::~MonasPanel()
{
    stopTimer();
    proc.waveformViewerClosed();
    setLookAndFeel (nullptr);
}

void MonasPanel::readPicture()
{
    if (useInjected) snap = injected;
    else proc.waveform().read (snap);
    haveSnap = true;
}

juce::String MonasPanel::valueTextFor (int i, double v) const
{
    auto raw = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    const juce::String id (kKnobs[i].id);
    if (std::abs (v) < 0.005) v = 0.0;                    // never show "-0.00"
    if (id == "pitch")
    {
        // With Pitch Snap on, the readout shows the note that actually plays (the snapped whole-semitone value).
        const int mode = (int) raw ("pitch_snap");
        if (mode == CloudsEngine::SnapOff) return juce::String (v, 2);
        const int n = (int) std::lround (CloudsEngine::snapPitch ((float) v, mode));
        return n > 0 ? "+" + juce::String (n) : juce::String (n);
    }
    if (id == "output_level") return (v >= 0.0 ? "+" : "") + juce::String (v, 2) + " dB";
    return juce::String (v, 2);
}

juce::Array<juce::Rectangle<int>> MonasPanel::liveAreas()
{
    juce::Array<juce::Rectangle<int>> a;
    a.add ({ 0, 46, panelW, 134 });                         // the recording buffer picture and the moving ends of the two lines
    for (const auto& k : kKnobs)
        a.add ({ juce::roundToInt (k.x) - 40, juce::roundToInt (k.y) + 55, 80, 17 });   // the value under each knob
    return a;
}

void MonasPanel::updateTexts()
{
    const auto areas = liveAreas();
    for (int i = 0; i < kNumKnobs; ++i)
    {
        const auto s = valueTextFor (i, (double) proc.apvts.getRawParameterValue (kKnobs[i].id)->load());
        if (s != values[(size_t) i])
        {
            values[(size_t) i] = s;
            repaint (areas[i + 1]);
        }
    }
}

void MonasPanel::timerCallback()
{
    readPicture();
    updateTexts();
    trigger->tick();
    repaint (liveAreas()[0]);
}

MonasPanel::FlowEnds MonasPanel::getFlowEnds() const
{
    FlowEnds e;
    if (override_)
    {
        e.position = e.size = true;
        e.positionX = overridePos;
        e.sizeX = overrideSize;
        return e;
    }
    if (! haveSnap || snap.hidden != 0 || snap.ringFrames <= 0) return e;
    const float ring = (float) snap.ringFrames;
    auto xOf = [&] (float back) { return kInX + snap.columnOfBack (back, (int) kInW); };
    auto keep = [] (float x) { return juce::jlimit (kInX + 1.0f, kInX + kInW - 1.0f, x); };
    if (snap.hasMarker)
    {
        e.position = true;
        e.positionX = keep (xOf (juce::jlimit (0.0f, ring, snap.markerBack)));
    }
    if (snap.hasBand)
    {
        const float far = juce::jmin (snap.bandFar, ring), len = juce::jlimit (0.0f, ring, snap.bandLen);
        e.size = true;
        e.sizeX = keep ((xOf (far) + xOf (juce::jmax (far - len, 0.0f))) * 0.5f);     // the middle of the shaded band
    }
    return e;
}

std::vector<MonasFitItem> MonasPanel::fitItems()
{
    std::vector<MonasFitItem> v;
    for (const auto& f : kFrames)
    {
        const float x0 = f.titleX >= 0.0f ? f.titleX : f.x + 18.0f;
        v.push_back ({ juce::String ("frame title ") + f.title, juce::String::fromUTF8 (f.title), capsFont(), x0, f.x + f.w - 18.0f });
    }
    auto frameOf = [] (float x, float y) -> const Frame&
    {
        for (const auto& f : kFrames)
            if (x >= f.x && x <= f.x + f.w && y >= f.y && y <= f.y + f.h) return f;
        return kFrames[0];
    };
    for (const auto& k : kKnobs)
    {
        const auto& f = frameOf (k.x, k.y);
        v.push_back ({ juce::String ("knob label ") + k.label, k.label, knobFont(), f.x + 8.0f, f.x + f.w - 8.0f });
        v.push_back ({ juce::String ("value room ") + k.id, "-48.00", font (11.0f), k.x - 40.0f, k.x + 40.0f });
    }
    v.push_back ({ "value room output_level", "+24.00 dB", font (11.0f), 520.0f - 40.0f, 520.0f + 40.0f });
    for (const auto& r : kRows)
        v.push_back ({ juce::String ("row title ") + r.text, r.text, rowFont(), r.x, r.x + r.room });
    for (const auto& s : segSpecs())
    {
        const auto labels = labelsFor (s.id);
        const float x = (float) s.r.getX(), w = (float) s.r.getWidth();
        if (s.kind == Kind::List)
        {
            const auto& f = frameOf (x + 1.0f, (float) s.r.getY() + 1.0f);
            for (const auto& l : labels)
                v.push_back ({ juce::String ("list ") + s.id + ": " + l, l, font (11.0f, false, s.spacing), x + 18.0f, juce::jmin (x + w, f.x + f.w - 8.0f) });
        }
        else if (s.kind == Kind::Round)
            v.push_back ({ juce::String ("button ") + s.id, labels[0], font (AnmDraw::labelSize, false, AnmDraw::labelSpacing),
                           x + 20.0f + AnmDraw::roundR + AnmDraw::roundTextGap, x + w });
        else
            v.push_back ({ juce::String ("option ") + s.id, labels[0], font (AnmDraw::labelSize, false, 1.3f), x + 17.0f, x + w });
    }
    v.push_back ({ "button trigger", "TRIGGER", font (AnmDraw::labelSize, false, AnmDraw::labelSpacing),
                   (float) kTriggerX + 20.0f + AnmDraw::roundR + AnmDraw::roundTextGap,
                   (float) kTriggerX + AnmSegments::naturalWidth ("TRIGGER", Kind::Round) });
    v.push_back ({ "footer", juce::String::fromUTF8 (footerText()), footFont(), 20.0f, 660.0f });
    return v;
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void MonasPanel::paintBackdrop (juce::Graphics& g)
{
    g.setColour (panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);

    // Header: the title between two ornament lines
    textIn (g, titleString(), titleFont(), 340.0f, titleBaseline, goldText(), juce::Justification::centred);
    g.setColour (gold());
    g.fillRect (160.0f, 24.6f, ornamentLeftEnd - 160.0f, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, 520.0f - ornamentRightStart, 0.8f);
    g.fillEllipse (158.2f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (518.2f, 23.2f, 3.6f, 3.6f);
    textAt (g, "PARTICLEDOTS", 22.0f, 29.0f, muted(), 11.0f, juce::Justification::centredLeft, false, 2.5f);

    // Section frames, each with its title set into the top line
    for (const auto& f : kFrames)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (f.x, f.y, f.w, f.h, 10.0f, 0.9f);
        const juce::String t = juce::String::fromUTF8 (f.title);
        const float tw = widthOf (t, capsFont());
        const float tx = f.titleX == -2.0f ? f.x + f.w * 0.5f - tw * 0.5f : f.titleX >= 0.0f ? f.titleX : f.x + 18.0f;
        g.setColour (panel());
        g.fillRect (tx - 6.0f, f.y - 5.0f, tw + 12.0f, 10.0f);
        textIn (g, t, capsFont(), tx, f.y + 4.0f, goldText(), juce::Justification::centredLeft);
    }

    // The picture's box and the fixed parts of the flow lines (each one true: see the README). Where a line ends on a
    // control or a section it ends in a node.
    g.setColour (gold().withAlpha (0.6f));
    g.drawRoundedRectangle (kWaveX + 0.5f, kWaveY + 0.5f, kWaveW - 1.0f, kWaveH - 1.0f, 5.0f, 0.6f);
    //  - Position and Size run up out of the Playback section to the recording buffer (their upper ends move: see paintFlowLines)
    for (int i : { 0, 1 })
    {
        stroke (g, run ({ { kKnobs[i].x, kKnobs[i].y - kRing }, { kKnobs[i].x, kPlayTop } }));
        node (g, kKnobs[i].x, kPlayTop);
    }
    //  - Pitch Snap acts on the Pitch knob: a bracket round its three choices, joined to the knob
    stroke (g, run ({ { 454.0f, 232.0f }, { 458.0f, 232.0f }, { 458.0f, 246.0f }, { 463.0f, 246.0f } }));
    stroke (g, run ({ { 463.0f, 217.0f }, { 463.0f, 275.0f } }));
    node (g, 463.0f, 246.0f);
    //  - the Limiter sits after Output Level
    stroke (g, run ({ { 551.0f, 388.0f }, { 576.0f, 388.0f } }));
    node (g, 576.0f, 388.0f);

    // The knobs' range arcs (7:30 round to 4:30) with a dot at each end, and their labels
    for (const auto& k : kKnobs)
    {
        juce::Path arc;
        arc.addCentredArc (k.x, k.y, kRing, kRing, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        g.setColour (gold());
        g.strokePath (arc, juce::PathStrokeType (0.9f));
        const float d = kRing * 0.70710678f;
        g.fillEllipse (k.x - d - 1.8f, k.y + d - 1.8f, 3.6f, 3.6f);
        g.fillEllipse (k.x + d - 1.8f, k.y + d - 1.8f, 3.6f, 3.6f);
        textIn (g, k.label, knobFont(), k.x, k.y + 52.0f, text(), juce::Justification::centred);
    }

    // Row titles
    for (const auto& r : kRows)
        textIn (g, r.text, rowFont(), r.x, r.y, goldText(), juce::Justification::centredLeft);

    textIn (g, juce::String::fromUTF8 (footerText()), footFont(), 340.0f, 650.0f, footer(), juce::Justification::centred);
}

// ------------------------------------------------------------------------------------------------ live drawing

void MonasPanel::paintBuffer (juce::Graphics& g)
{
    if (! haveSnap) return;
    const bool freezeOn = proc.apvts.getRawParameterValue ("freeze")->load() > 0.5f;
    const float midY = kWaveY + kWaveH * 0.5f;

    if (snap.hidden != 0)
    {   // a mode with nothing to point at: greyed out, with the reason
        g.setColour (muted().withAlpha (0.5f));
        g.drawLine (kInX + 8.0f, midY, kInX + kInW - 8.0f, midY, 1.0f);
        g.setColour (muted());
        g.setFont (font (11.0f));
        g.drawFittedText (hiddenReason (snap.hidden), juce::Rectangle<int> ((int) kInX + 16, (int) kWaveY + 6, (int) kInW - 32, (int) kWaveH - 12),
                          juce::Justification::centred, 3);
        return;
    }

    if (snap.ringFrames <= 0) return;
    const int w = (int) kInW;
    const float ring = (float) snap.ringFrames;
    auto xOf = [&] (float back) { return kInX + snap.columnOfBack (back, w); };

    // the band (Size) and the slice outline, drawn first so the waveform stays readable on top
    auto drawSpan = [&] (float farBack, float len, bool outline)
    {
        len = juce::jlimit (0.0f, ring, len);
        auto one = [&] (float f, float l)
        {   // a stretch from `f` back to `f - l` back, clipped to the picture
            const float x0 = xOf (juce::jmin (f, ring)), x1 = xOf (juce::jmax (f - l, 0.0f));
            if (x1 <= x0) return;
            if (outline) { g.setColour (muted().withAlpha (0.7f)); g.drawRect (x0, kWaveY + 3.0f, x1 - x0, kWaveH - 6.0f, 1.0f); }
            else         { g.setColour (text().withAlpha (0.12f)); g.fillRect (x0, kWaveY + 2.0f, x1 - x0, kWaveH - 4.0f); }
        };
        one (farBack, len);
        if (farBack > ring) one (farBack - ring, juce::jmin (len, farBack - ring));       // the part that wrapped round to the newest end
    };
    if (snap.hasSlice) drawSpan (snap.sliceFar, snap.sliceLen, true);
    if (snap.hasBand)  drawSpan (snap.bandFar, snap.bandLen, false);

    // the waveform: loudest peak under each column, square-rooted so quiet sounds still show; one filled shape
    {
        std::vector<float> col ((size_t) w);
        snap.columns (w, col.data());
        const float half = kWaveH * 0.5f - 4.0f;
        juce::Path envelope;
        envelope.preallocateSpace (6 * w + 16);
        envelope.startNewSubPath (kInX, midY - 0.5f);
        for (int x = 0; x < w; ++x)
            envelope.lineTo (kInX + (float) x + 0.5f, midY - juce::jmax (std::sqrt (juce::jlimit (0.0f, 1.0f, col[(size_t) x])) * half, 0.5f));
        for (int x = w - 1; x >= 0; --x)
            envelope.lineTo (kInX + (float) x + 0.5f, midY + juce::jmax (std::sqrt (juce::jlimit (0.0f, 1.0f, col[(size_t) x])) * half, 0.5f));
        envelope.closeSubPath();
        g.setColour (text().withAlpha (snap.writing ? 0.34f : 0.22f));
        g.fillPath (envelope);
    }

    // the marker at the Position setting: a blue line with a lit lamp (the lamp colour means "chosen")
    if (snap.hasMarker)
    {
        const float x = xOf (juce::jlimit (0.0f, ring, snap.markerBack));
        g.setColour (lamp());
        g.fillRect (x - 0.75f, kWaveY + 14.0f, 1.5f, kWaveH - 16.0f);
        drawLamp (g, x, kWaveY + 12.0f, true, 3.2f);
        const juce::String t = "POSITION  " + juce::String (snap.seconds (juce::jlimit (0.0f, ring, snap.markerBack)), 2) + (snap.kind == 3 ? " S DELAY" : " S BACK");
        const float tw = widthOf (t, headFont());
        const bool left = x + 8.0f + tw > kInX + kInW - 4.0f;
        textIn (g, t, headFont(), left ? x - 8.0f : x + 8.0f, kWaveY + 16.0f, lampText(),
                left ? juce::Justification::centredRight : juce::Justification::centredLeft);
    }

    // the time scale under the picture, and whether the recording is moving or held
    textAt (g, "-" + juce::String (snap.seconds (ring), 1) + " S", 26.0f, 141.0f, muted(), 11.0f, juce::Justification::centredLeft, false, 1.0f);
    textAt (g, "NOW", 654.0f, 141.0f, muted(), 11.0f, juce::Justification::centredRight, false, 1.0f);
    if (! snap.writing && freezeOn)
    {
        const juce::String t = "FROZEN: THE RECORDING IS HELD STILL";
        const float tw = widthOf (t, headFont());
        drawLamp (g, 340.0f - tw * 0.5f - 7.0f, 137.0f, true, 2.6f);
        textIn (g, t, headFont(), 340.0f + 5.0f, 141.0f, lampText(), juce::Justification::centred);
    }
}

void MonasPanel::paintFlowLines (juce::Graphics& g)
{
    const Plan plan = makePlan (getFlowEnds());
    for (int i = 0; i < 2; ++i)
    {
        stroke (g, buildLine (plan.pts[i], plan.hops[i]));
        if (plan.present[i]) node (g, plan.endX[i], kBufferBottom);
    }
}

void MonasPanel::paintOverChildren (juce::Graphics& g)
{
    paintBuffer (g);
    paintFlowLines (g);

    // Values under the knobs
    for (int i = 0; i < kNumKnobs; ++i)
        textAt (g, values[(size_t) i], kKnobs[i].x, kKnobs[i].y + 67.0f, muted(), 11.0f);
}

// ================================================================================================ editor

CloudsEditor::CloudsEditor (CloudsAudioProcessor& p) : juce::AudioProcessorEditor (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    setResizable (false, false);
    setSize (panelW, panelH);
}

void CloudsEditor::paint (juce::Graphics& g)
{
    g.fillAll (window());
}
