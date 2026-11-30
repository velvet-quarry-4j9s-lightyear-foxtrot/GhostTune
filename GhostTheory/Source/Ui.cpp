#include "Ui.h"
#include "../../Shared/GhostUI.h"
#include "../../GhostSynth/Source/PluginProcessor.h"
#include <set>

using namespace juce;
namespace ui = ghostui2;
void gthSetVolume (float);

namespace gth
{
// ================================================================================================= style
const Colour teal { 0xff5ce1e6 }, red { 0xffff5c7a }, okGreen { 0xff7ee0a1 };
static Font font (float s, bool b = false) { return ui::font (s, b); }

static Colour levelColour (const String& level)
{
    if (level.startsWithIgnoreCase ("BEG")) return ui::green;
    if (level.startsWithIgnoreCase ("INT")) return ui::accent2;
    if (level.startsWithIgnoreCase ("ADV")) return ui::warm;
    if (level.startsWithIgnoreCase ("EXP")) return ui::pink;
    return ui::accent;
}
static Colour calloutColour (const String& k)
{
    if (k == "TIP") return ui::accent2;
    if (k == "REMEMBER") return ui::warm;
    if (k == "PRODUCER") return ui::pink;
    if (k == "WATCH OUT") return red;
    if (k == "EAR") return okGreen;
    if (k == "FL STUDIO") return Colour (0xffff9f43);
    if (k == "ANY SYNTH") return Colour (0xff6b8cff);
    if (k == "MEMORY TRICK") return Colour (0xffffd166);
    return ui::accent;
}

static AttributedString rich (const String& text, float size, Colour col)
{
    AttributedString as;
    as.setWordWrap (AttributedString::byWord);
    as.setLineSpacing (size * 0.28f);
    bool bold = false, code = false;
    String cur;
    auto push = [&]
    {
        if (cur.isEmpty()) return;
        as.append (cur, font (size, bold || code), code ? teal : (bold ? Colours::white : col));
        cur.clear();
    };
    for (int i = 0; i < text.length(); ++i)
    {
        if (text[i] == '*' && i + 1 < text.length() && text[i + 1] == '*') { push(); bold = ! bold; ++i; continue; }
        if (text[i] == '`') { push(); code = ! code; continue; }
        cur << text[i];
    }
    push();
    return as;
}
int drawRich (Graphics& g, const String& text, Rectangle<int> area, float size, Colour col, bool measureOnly)
{
    TextLayout tl;
    tl.createLayout (rich (text, size, col), (float) area.getWidth());
    if (! measureOnly) tl.draw (g, area.toFloat().withHeight (tl.getHeight() + 2));
    return (int) std::ceil (tl.getHeight());
}
static int richHeight (const String& text, int width, float size)
{
    TextLayout tl; tl.createLayout (rich (text, size, Colours::white), (float) width);
    return (int) std::ceil (tl.getHeight());
}

// ================================================================================================= context
Ctx::Ctx (GhostTheoryProcessor& p) : proc (p)
{
    auto mb = GhostTheoryProcessor::bravuraFont();
    bravura = Typeface::createSystemTypefaceFor (mb.getData(), mb.getSize());
}
void Ctx::answered (const String& cardKey, const String& skill, bool right, bool firstTry)
{
    proc.progress.answer (cardKey, skill, right, firstTry, day());
    proc.saveProgress();
    if (progressChanged) progressChanged();
}
static Font music (Ctx& c, float staffSpace) { return Font (FontOptions (c.bravura).withPointHeight (staffSpace * 4.0f)); }
static String glyph (juce_wchar c) { return String::charToString (c); }

// ================================================================================================= MIDI export
static File writeMidi (const String& name, const std::vector<std::vector<int>>& steps, const std::vector<double>& beats, double bpm)
{
    MidiMessageSequence seq;
    const int ppq = 96;
    double t = 0;
    for (size_t i = 0; i < steps.size(); ++i)
    {
        const double len = i < beats.size() ? beats[i] : 1.0;
        for (int m : steps[i])
        {
            seq.addEvent (MidiMessage::noteOn (1, m, (uint8) 96), t * ppq);
            seq.addEvent (MidiMessage::noteOff (1, m), (t + len) * ppq - 1);
        }
        t += len;
    }
    seq.updateMatchedPairs();
    MidiMessageSequence tempo;
    tempo.addEvent (MidiMessage::tempoMetaEvent ((int) (60000000.0 / bpm)), 0);
    MidiFile mf; mf.setTicksPerQuarterNote (ppq);
    mf.addTrack (tempo); mf.addTrack (seq);
    auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("GhostTheory");
    dir.createDirectory();
    auto f = dir.getChildFile (File::createLegalFileName (name.isEmpty() ? String ("GhostTheory") : name).substring (0, 60) + ".mid");
    f.deleteFile();
    FileOutputStream os (f);
    if (os.openedOk()) mf.writeTo (os);
    return f;
}

// ================================================================================================= piano keys
static bool isBlack (int m) { const int p = mod12 (m); return p == 1 || p == 3 || p == 6 || p == 8 || p == 10; }

class PianoKeys : public Component, private Timer
{
public:
    PianoKeys (Ctx& c, int lo, int hi, bool interactive) : ctx (c), low (lo), high (hi), canPlay (interactive) { startTimerHz (30); }
    std::map<int, Colour> marks;          // exact keys
    std::map<int, Colour> pcMarks;        // every octave
    std::map<int, String> labels;         // text on keys
    std::set<int> lit;                    // currently sounding (from examples)
    bool showC = true;
    std::function<void (int)> onKey;      // non-playing keyboards (pictures) report clicks

    void setRange (int lo, int hi) { low = lo; high = hi; repaint(); }
    void fitTo (const std::vector<int>& notes, int minWhite = 15)
    {
        if (notes.empty()) return;
        int lo = *std::min_element (notes.begin(), notes.end()), hi = *std::max_element (notes.begin(), notes.end());
        lo = lo - mod12 (lo); hi = hi + (11 - mod12 (hi));
        while (whiteCount (lo, hi) < minWhite) { if (whiteCount (lo, hi) % 2) hi += 12; else lo -= 12; hi = std::min (hi, 108); lo = std::max (lo, 21); if (lo <= 21 && hi >= 108) break; }
        setRange (lo, hi);
    }
    static int whiteCount (int lo, int hi) { int n = 0; for (int m = lo; m <= hi; ++m) if (! isBlack (m)) ++n; return n; }

    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        const int nw = whiteCount (low, high);
        if (nw <= 0) return;
        const float ww = b.getWidth() / (float) nw;
        int wi = 0;
        for (int m = low; m <= high; ++m)
        {
            if (isBlack (m)) continue;
            auto r = Rectangle<float> (b.getX() + wi * ww, b.getY(), ww, b.getHeight()).reduced (0.5f, 0);
            Colour c (0xffe9e6f0);
            if (auto it = pcMarks.find (mod12 (m)); it != pcMarks.end()) c = it->second.interpolatedWith (Colours::white, 0.35f);
            if (auto it = marks.find (m); it != marks.end()) c = it->second;
            if (down (m)) c = ui::accent.brighter (0.2f);
            g.setColour (c); g.fillRoundedRectangle (r.withTrimmedTop (-4), 3);
            g.setColour (Colour (0xff2a2733)); g.drawRoundedRectangle (r.withTrimmedTop (-4), 3, 0.8f);
            drawLabel (g, m, r, false);
            ++wi;
        }
        wi = 0;
        for (int m = low; m <= high; ++m)
        {
            if (! isBlack (m)) { ++wi; continue; }
            const float x = b.getX() + wi * ww - ww * 0.31f;
            auto r = Rectangle<float> (x, b.getY(), ww * 0.62f, b.getHeight() * 0.62f);
            Colour c (0xff1b1922);
            if (auto it = pcMarks.find (mod12 (m)); it != pcMarks.end()) c = it->second.darker (0.25f);
            if (auto it = marks.find (m); it != marks.end()) c = it->second.darker (0.1f);
            if (down (m)) c = ui::accent;
            g.setColour (c); g.fillRoundedRectangle (r, 2.5f);
            g.setColour (Colours::black); g.drawRoundedRectangle (r, 2.5f, 0.8f);
            drawLabel (g, m, r, true);
        }
    }
    void mouseDown (const MouseEvent& e) override { press (noteAt (e.position)); }
    void mouseDrag (const MouseEvent& e) override { const int n = noteAt (e.position); if (n != held) { release(); press (n); } }
    void mouseUp (const MouseEvent&) override { release(); }

private:
    bool down (int m) const { return lit.count (m) || (canPlay && ctx.proc.keyboard.isNoteOnForChannels (0xffff, m)); }
    void drawLabel (Graphics& g, int m, Rectangle<float> r, bool black)
    {
        String t;
        if (auto it = labels.find (m); it != labels.end()) t = it->second;
        else if (showC && mod12 (m) == 0 && ! black) t = ctx.midiName (m);
        if (t.isEmpty()) return;
        const float fs = jlimit (8.0f, 12.0f, r.getWidth() * 0.42f);
        g.setFont (font (fs, labels.count (m) > 0));
        g.setColour (black ? Colours::white : (labels.count (m) ? Colour (0xff15131b) : Colour (0xff8a8496)));
        g.drawFittedText (t, r.removeFromBottom (fs + 6).toNearestInt(), Justification::centred, 1, 0.6f);
    }
    int noteAt (Point<float> p) const
    {
        auto b = getLocalBounds().toFloat();
        const int nw = whiteCount (low, high);
        const float ww = b.getWidth() / (float) nw;
        if (p.y < b.getHeight() * 0.62f)
        {
            int wi = 0;
            for (int m = low; m <= high; ++m)
            {
                if (! isBlack (m)) { ++wi; continue; }
                const float x = wi * ww - ww * 0.31f;
                if (p.x >= x && p.x <= x + ww * 0.62f) return m;
            }
        }
        int wi = (int) (p.x / ww);
        for (int m = low; m <= high; ++m) { if (isBlack (m)) continue; if (wi-- == 0) return m; }
        return -1;
    }
    void press (int n)
    {
        if (n < 0) return;
        held = n;
        if (canPlay) ctx.proc.keyboard.noteOn (1, n, 0.8f);
        else if (onKey) onKey (n);
        repaint();
    }
    void release() { if (held >= 0 && canPlay) ctx.proc.keyboard.noteOff (1, held, 0.0f); held = -1; repaint(); }
    void timerCallback() override { if (canPlay || ! lit.empty()) repaint(); }

    Ctx& ctx;
    int low, high, held = -1;
    bool canPlay;
};

// ================================================================================================= staff
class StaffView : public Component
{
public:
    StaffView (Ctx& c) : ctx (c) {}
    std::vector<Note> notes;
    String clef = "auto";      // treble | bass | grand | auto
    bool chord = false;        // stacked vs left-to-right
    Key key; bool showKey = false;
    std::vector<String> captions;   // under each note (sequence mode)

    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (6, 4);
        String cl = clef;
        if (cl == "auto")
        {
            int lo = 999, hi = -999;
            for (auto& n : notes) { lo = std::min (lo, n.midi()); hi = std::max (hi, n.midi()); }
            cl = notes.empty() ? "treble" : (lo < 53 && hi > 67) ? "grand" : (lo < 57 ? "bass" : "treble");
        }
        const bool grand = cl == "grand";
        const float s = jlimit (6.0f, 11.0f, b.getHeight() / (grand ? 22.0f : 12.0f));
        const float trebleBottom = grand ? b.getCentreY() - 2.5f * s : b.getCentreY() + 2.0f * s;
        const float bassBottom = grand ? b.getCentreY() + 6.5f * s : b.getCentreY() + 2.0f * s;
        const bool hasTreble = cl == "treble" || grand, hasBass = cl == "bass" || grand;
        auto drawStaff = [&] (float bottom)
        {
            g.setColour (ui::dimText.withAlpha (0.8f));
            for (int i = 0; i < 5; ++i) g.drawHorizontalLine ((int) (bottom - i * s), b.getX(), b.getRight());
        };
        if (hasTreble) drawStaff (trebleBottom);
        if (hasBass) drawStaff (bassBottom);
        g.setFont (music (ctx, s));
        g.setColour (ui::textCol);
        float x = b.getX() + s * 0.5f;
        if (hasTreble) g.drawSingleLineText (glyph (0xE050), (int) x, (int) (trebleBottom - s));          // G clef on the G line
        if (hasBass) g.drawSingleLineText (glyph (0xE062), (int) x, (int) (bassBottom - 3 * s));          // F clef on the F line
        if (grand) { g.drawLine (b.getX(), trebleBottom - 4 * s, b.getX(), bassBottom, 1.5f); }
        x += s * 3.6f;
        auto yFor = [&] (const Note& n, bool treble)
        {
            const int ref = treble ? 4 * 7 + 2 : 2 * 7 + 4;   // E4 / G2 bottom lines
            return (treble ? trebleBottom : bassBottom) - (float) (n.diatonic() - ref) * s * 0.5f;
        };
        if (showKey)
        {
            auto sig = key.signature();
            static const char* trebleSharp[7] = { "F5", "C5", "G5", "D5", "A4", "E5", "B4" };
            static const char* trebleFlat[7] = { "B4", "E5", "A4", "D5", "G4", "C5", "F4" };
            for (size_t i = 0; i < sig.size() && i < 7; ++i)
            {
                const bool sharp = sig[i].acc > 0;
                auto pos = Note::of (sharp ? trebleSharp[i] : trebleFlat[i]);
                if (hasTreble) g.drawSingleLineText (glyph (sharp ? 0xE262 : 0xE260), (int) x, (int) yFor (pos, true));
                if (hasBass) { auto pb = pos; pb.oct -= 2; g.drawSingleLineText (glyph (sharp ? 0xE262 : 0xE260), (int) x, (int) yFor (pb, false)); }
                x += s * 1.1f;
            }
            x += s * 0.8f;
        }
        if (notes.empty()) return;
        const float avail = b.getRight() - x - s;
        const float step = chord ? 0.0f : avail / (float) notes.size();
        float prevX = -1; int prevD = -100;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];
            const bool treble = grand ? n.midi() >= 60 : cl == "treble";
            float nx = chord ? x + avail * 0.4f : x + step * ((float) i + 0.35f);
            if (chord && prevX >= 0 && n.diatonic() - prevD == 1) nx = prevX + s * 1.25f;   // seconds sit side by side
            const float y = yFor (n, treble);
            // ledger lines
            const float bottom = treble ? trebleBottom : bassBottom, top = bottom - 4 * s;
            g.setColour (ui::dimText.withAlpha (0.8f));
            for (float ly = bottom + s; ly <= y + 0.1f; ly += s) g.drawLine (nx - s * 0.5f, ly, nx + s * 1.7f, ly, 1.0f);
            for (float ly = top - s; ly >= y - 0.1f; ly -= s) g.drawLine (nx - s * 0.5f, ly, nx + s * 1.7f, ly, 1.0f);
            g.setColour (ui::textCol);
            g.drawSingleLineText (glyph (0xE0A2), (int) nx, (int) y);
            if (n.acc != 0)
            {
                const juce_wchar a = n.acc == 1 ? 0xE262 : n.acc == -1 ? 0xE260 : n.acc == 2 ? 0xE263 : 0xE264;
                g.drawSingleLineText (glyph (a), (int) (nx - s * (std::abs (n.acc) == 2 ? 1.7f : 1.3f)), (int) y);
            }
            if (! chord && i < captions.size())
            {
                g.setFont (font (11.0f, true)); g.setColour (ui::dimText);
                g.drawText (captions[i], Rectangle<float> (nx - 20, b.getBottom() - 14, 44, 14), Justification::centred);
                g.setFont (music (ctx, s)); g.setColour (ui::textCol);
            }
            prevX = nx; prevD = n.diatonic();
        }
    }
private:
    Ctx& ctx;
};

// ================================================================================================= rhythm
class RhythmView : public Component, private Timer
{
public:
    RhythmView (Ctx& c) : ctx (c) { startTimerHz (30); }
    std::vector<RhythmEvent> events;
    double startTime = 0; int clipId = -1; double bpm = 90; double countIn = 0; int barBeats = 4;
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (8, 4);
        double total = 0; for (auto& e : events) total = std::max (total, e.beat + e.length);
        if (total <= 0) return;
        const int beats = (int) std::ceil (total - 1e-6);
        const float bw = b.getWidth() / (float) beats;
        // beat grid
        for (int i = 0; i <= beats; ++i)
        {
            const float x = b.getX() + i * bw;
            g.setColour (i % barBeats == 0 ? ui::line.brighter (0.4f) : ui::line);
            g.drawVerticalLine ((int) x, b.getY(), b.getBottom() - 14);
            if (i < beats) { g.setColour (ui::dimText); g.setFont (font (11.0f, i % barBeats == 0)); g.drawText (String (i % barBeats + 1), Rectangle<float> (x + 2, b.getBottom() - 14, 20, 14), Justification::left); }
        }
        const float s = jlimit (6.0f, 10.0f, b.getHeight() / 7.0f);
        g.setFont (music (ctx, s));
        const float baseY = b.getY() + b.getHeight() * 0.62f;
        for (size_t i = 0; i < events.size(); ++i)
        {
            const auto& e = events[i];
            const float x = b.getX() + (float) e.beat * bw + 4;
            double base = e.length; bool dotted = false, trip = false;
            auto near = [] (double a, double c) { return std::abs (a - c) < 1e-3; };
            for (double v : { 4.0, 2.0, 1.0, 0.5, 0.25, 0.125 }) { if (near (base, v * 1.5)) { base = v; dotted = true; break; } if (near (base, v * 2.0 / 3.0)) { base = v; trip = true; break; } }
            juce_wchar gl;
            if (e.rest) gl = near (base, 4) ? 0xE4E3 : near (base, 2) ? 0xE4E4 : near (base, 1) ? 0xE4E5 : near (base, 0.5) ? 0xE4E6 : near (base, 0.25) ? 0xE4E7 : 0xE4E8;
            else gl = near (base, 4) ? 0xECA2 : near (base, 2) ? 0xECA3 : near (base, 1) ? 0xECA5 : near (base, 0.5) ? 0xECA7 : near (base, 0.25) ? 0xECA9 : 0xECAB;
            const bool on = playingIndex == (int) i;
            g.setColour (on ? ui::accent : (e.rest ? ui::dimText : ui::textCol));
            g.drawSingleLineText (glyph (gl), (int) x, (int) (e.rest ? baseY - s * 2 : baseY));
            if (dotted) g.drawSingleLineText (glyph (0xECB7), (int) (x + s * 1.6f), (int) baseY);
            if (trip) { g.setFont (font (10.0f, true)); g.drawText ("3", Rectangle<float> (x - 2, b.getY(), 14, 12), Justification::centred); g.setFont (music (ctx, s)); }
        }
        if (playhead >= 0)
        {
            const float x = b.getX() + (float) playhead * bw;
            g.setColour (ui::accent.withAlpha (0.8f)); g.drawLine (x, b.getY(), x, b.getBottom() - 14, 2.0f);
        }
    }
private:
    void timerCallback() override
    {
        double ph = -1; int idx = -1;
        if (clipId > 0 && ctx.proc.playingId() == clipId)
        {
            ph = (ctx.proc.playPosition() - 0.05) / (60.0 / bpm) - countIn;
            for (size_t i = 0; i < events.size(); ++i) if (ph >= events[i].beat && ph < events[i].beat + events[i].length) idx = (int) i;
            if (ph < 0) ph = -1;
        }
        if (std::abs (ph - playhead) > 0.01 || idx != playingIndex) { playhead = ph; playingIndex = idx; repaint(); }
    }
    Ctx& ctx;
    double playhead = -1; int playingIndex = -1;
};

// ================================================================================================= drum grid
struct GridLane { String name; int inst = click; int note = 36; double step = 0.25; String pattern; };
class GridView : public Component, private Timer
{
public:
    GridView (Ctx& c) : ctx (c) { startTimerHz (30); }
    std::vector<GridLane> lanes; double bpm = 140; int clipId = -1; double lengthBeats = 4;
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().reduced (6, 4);
        const int rowH = jmin (24, b.getHeight() / jmax (1, (int) lanes.size()));
        const int nameW = 74;
        for (size_t li = 0; li < lanes.size(); ++li)
        {
            auto row = b.removeFromTop (rowH);
            g.setColour (ui::dimText); g.setFont (font (11.5f, true));
            g.drawText (lanes[li].name.toUpperCase(), row.removeFromLeft (nameW), Justification::centredLeft);
            const int steps = (int) std::round (lengthBeats / lanes[li].step);
            const float cw = (float) row.getWidth() / (float) steps;
            int si = 0;
            for (auto ch : lanes[li].pattern)
            {
                if (ch == ' ' || ch == '|') continue;
                if (si >= steps) break;
                auto cell = Rectangle<float> (row.getX() + si * cw, (float) row.getY(), cw, (float) rowH).reduced (1.2f, 2.5f);
                const bool hit = ch == 'x' || ch == 'X';
                const double beat = si * lanes[li].step;
                const bool beatStart = std::abs (beat - std::round (beat)) < 1e-6;
                g.setColour (hit ? (ch == 'X' ? ui::accent.brighter (0.3f) : ui::accent) : (beatStart ? ui::panelHi.brighter (0.08f) : ui::panelHi));
                if (playhead >= beat && playhead < beat + lanes[li].step && hit) g.setColour (Colours::white);
                g.fillRoundedRectangle (cell, 2.5f);
                ++si;
            }
        }
        if (playhead >= 0)
        {
            auto area = getLocalBounds().reduced (6, 4).withTrimmedLeft (nameW);
            const float x = area.getX() + (float) (playhead / lengthBeats) * area.getWidth();
            g.setColour (ui::warm.withAlpha (0.7f)); g.drawLine (x, (float) area.getY(), x, (float) area.getY() + rowH * (float) lanes.size(), 2.0f);
        }
    }
private:
    void timerCallback() override
    {
        double ph = -1;
        if (clipId > 0 && ctx.proc.playingId() == clipId) ph = std::fmod ((ctx.proc.playPosition() - 0.05) / (60.0 / bpm), lengthBeats);
        if (std::abs (ph - playhead) > 0.005) { playhead = ph; repaint(); }
    }
    Ctx& ctx; double playhead = -1;
};

// ================================================================================================= circle of fifths
class CircleView : public Component
{
public:
    CircleView (Ctx& c) : ctx (c) {}
    int selected = 0; bool selMinor = false;
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        const float R = std::min (b.getWidth(), b.getHeight()) * 0.5f - 4;
        const auto c = b.getCentre();
        static const char* majors[12] = { "C", "G", "D", "A", "E", "B", "F#/Gb", "Db", "Ab", "Eb", "Bb", "F" };
        static const char* minors[12] = { "Am", "Em", "Bm", "F#m", "C#m", "G#m", "D#m/Ebm", "Bbm", "Fm", "Cm", "Gm", "Dm" };
        static const char* sigs[12] = { "0", "1#", "2#", "3#", "4#", "5#", "6# / 6b", "5b", "4b", "3b", "2b", "1b" };
        for (int i = 0; i < 12; ++i)
        {
            const float a0 = (i - 0.5f) * MathConstants<float>::twoPi / 12 - MathConstants<float>::halfPi;
            const float a1 = a0 + MathConstants<float>::twoPi / 12;
            for (int ring = 0; ring < 2; ++ring)
            {
                const float r0 = ring == 0 ? R * 0.62f : R * 0.36f, r1 = ring == 0 ? R : R * 0.62f;
                Path p; p.addPieSegment (c.x - r1, c.y - r1, r1 * 2, r1 * 2, a0 + MathConstants<float>::halfPi, a1 + MathConstants<float>::halfPi, r0 / r1);
                const bool sel = i == selected && (ring == 1) == selMinor;
                g.setColour (sel ? ui::accent : (ring == 0 ? ui::panelHi : ui::panel.brighter (0.05f)));
                g.fillPath (p);
                g.setColour (ui::line); g.strokePath (p, PathStrokeType (1.0f));
                const float am = (a0 + a1) * 0.5f, rm = (r0 + r1) * 0.5f;
                g.setColour (sel ? Colours::white : (ring == 0 ? ui::textCol : ui::dimText));
                g.setFont (font (ring == 0 ? (i == 6 ? 11.0f : 16.0f) : (i == 6 ? 9.0f : 12.5f), true));
                g.drawText (ring == 0 ? majors[i] : minors[i], Rectangle<float> (c.x + std::cos (am) * rm - 30, c.y + std::sin (am) * rm - 10, 60, 20), Justification::centred);
            }
            const float am = (a0 + a1) * 0.5f;
            g.setColour (ui::dimText); g.setFont (font (10.0f));
            g.drawText (sigs[i], Rectangle<float> (c.x + std::cos (am) * R * 0.26f - 22, c.y + std::sin (am) * R * 0.26f - 7, 44, 14), Justification::centred);
        }
        g.setColour (ui::dimText); g.setFont (font (10.0f, true));
        g.drawText ("click a key", Rectangle<float> (c.x - 40, c.y - 7, 80, 14), Justification::centred);
    }
    void mouseDown (const MouseEvent& e) override
    {
        auto b = getLocalBounds().toFloat();
        const float R = std::min (b.getWidth(), b.getHeight()) * 0.5f - 4;
        const auto d = e.position - b.getCentre();
        const float r = d.getDistanceFromOrigin();
        if (r < R * 0.36f || r > R) return;
        float a = std::atan2 (d.y, d.x) + MathConstants<float>::halfPi;
        if (a < 0) a += MathConstants<float>::twoPi;
        selected = (int) std::floor (a / (MathConstants<float>::twoPi / 12) + 0.5f) % 12;
        selMinor = r < R * 0.62f;
        static const char* keysMaj[12] = { "C", "G", "D", "A", "E", "B", "F#", "Db", "Ab", "Eb", "Bb", "F" };
        Key k; Key::parse (keysMaj[selected], k);
        if (selMinor) k = k.relative();
        Chord ch; Chord::parse (k.tonic.name() + (selMinor ? "m" : ""), ch);
        ctx.playSteps ({ ch.voicing (55, true) }, { 2 }, 90);
        if (onKey) onKey (k);
        repaint();
    }
    std::function<void (const Key&)> onKey;
private:
    Ctx& ctx;
};

// ================================================================================================= text blocks
class TextBlock : public Component
{
public:
    explicit TextBlock (const Block& b) : block (b) {}
    int heightFor (int w) const
    {
        switch (block.type)
        {
            case Block::heading: return richHeight (block.text, w, 19.0f) + 14;
            case Block::bullet: return richHeight (block.text, w - 22, 15.0f) + 6;
            case Block::callout: return richHeight (block.text, w - 34, 14.5f) + 40;
            default: return richHeight (block.text, w, 15.0f) + 10;
        }
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds();
        switch (block.type)
        {
            case Block::heading: drawRich (g, block.text, r.withTrimmedTop (8), 19.0f, Colours::white); break;
            case Block::bullet:
                g.setColour (ui::accent); g.fillEllipse (6.0f, 8.0f, 6, 6);
                drawRich (g, block.text, r.withTrimmedLeft (22), 15.0f, ui::textCol); break;
            case Block::callout:
            {
                const auto c = calloutColour (block.kind);
                auto box = r.reduced (0, 3).toFloat();
                g.setColour (c.withAlpha (0.12f)); g.fillRoundedRectangle (box, 9);
                g.setColour (c); g.fillRoundedRectangle (box.removeFromLeft (4), 2);
                g.setFont (font (11.0f, true)); g.drawText (block.kind, r.reduced (16, 8).removeFromTop (14), Justification::centredLeft);
                drawRich (g, block.text, r.reduced (16, 0).withTrimmedTop (26), 14.5f, ui::textCol);
                break;
            }
            default: drawRich (g, block.text, r.withTrimmedTop (2), 15.0f, ui::textCol);
        }
    }
private:
    Block block;
};

// ================================================================================================= chord chips
class ChordChips : public Component, private Timer
{
public:
    ChordChips (Ctx& c) : ctx (c) { startTimerHz (20); }
    std::vector<Chord> chords; std::vector<std::vector<int>> voicings; double beats = 2, bpm = 90; int clipId = -1;
    std::function<void (int)> onClick;
    void paint (Graphics& g) override
    {
        if (chords.empty()) return;
        const float w = (float) getWidth() / (float) chords.size();
        for (size_t i = 0; i < chords.size(); ++i)
        {
            auto r = Rectangle<float> (i * w, 0, w, (float) getHeight()).reduced (3, 2);
            const bool on = (int) i == playing;
            g.setColour (on ? ui::accent : ui::panelHi); g.fillRoundedRectangle (r, 8);
            g.setColour (on ? ui::accent.brighter() : ui::line); g.drawRoundedRectangle (r, 8, 1);
            g.setColour (Colours::white); g.setFont (font (jlimit (12.0f, 19.0f, w * 0.2f), true));
            g.drawFittedText (chords[i].symbol (true), r.withTrimmedBottom (r.getHeight() * 0.38f).toNearestInt(), Justification::centredBottom, 1, 0.6f);
            g.setColour (on ? Colours::white : teal); g.setFont (font (12.0f, true));
            g.drawFittedText (chords[i].label, r.withTrimmedTop (r.getHeight() * 0.62f).toNearestInt(), Justification::centredTop, 1, 0.6f);
        }
    }
    void mouseDown (const MouseEvent& e) override
    {
        if (chords.empty()) return;
        const int i = jlimit (0, (int) chords.size() - 1, (int) (e.position.x / ((float) getWidth() / (float) chords.size())));
        if (onClick) onClick (i);
    }
private:
    void timerCallback() override
    {
        int p = -1;
        if (clipId > 0 && ctx.proc.playingId() == clipId) p = (int) ((ctx.proc.playPosition() - 0.05) / (beats * 60.0 / bpm));
        if (p >= (int) chords.size()) p = -1;
        if (p != playing) { playing = p; repaint(); }
    }
    Ctx& ctx; int playing = -1;
};

// ================================================================================================= lab knobs (GhostSynth)
class LabKnob : public Component
{
public:
    LabKnob (AudioProcessorValueTreeState& s, const String& id) : paramId (id)
    {
        auto* p = s.getParameter (id);
        name = p != nullptr ? p->getName (30) : id;
        if (auto* c = dynamic_cast<AudioParameterChoice*> (p))
        {
            box.addItemList (c->choices, 1); addAndMakeVisible (box);
            ca = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, id, box);
        }
        else if (dynamic_cast<AudioParameterBool*> (p) != nullptr)
        {
            toggle.setButtonText ("On"); addAndMakeVisible (toggle);
            ba = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, id, toggle);
        }
        else if (p != nullptr)
        {
            slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 16);
            addAndMakeVisible (slider);
            sa = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
            auto* rp = dynamic_cast<RangedAudioParameter*> (p);
            const auto label = p->getLabel();
            const auto range = rp != nullptr ? rp->getNormalisableRange().end - rp->getNormalisableRange().start : 1.0f;
            const bool isInt = dynamic_cast<AudioParameterInt*> (p) != nullptr;
            slider.textFromValueFunction = [label, range, isInt] (double v)
            {
                if (isInt) return String (roundToInt (v)) + (label.isNotEmpty() ? " " + label : String());
                if (label == "Hz") return v >= 1000 ? String (v / 1000.0, 2) + " kHz" : String (roundToInt (v)) + " Hz";
                if (label == "s") return v < 1.0 ? String (v * 1000.0, v < 0.01 ? 1 : 0) + " ms" : String (v, 2) + " s";
                if (label == "dB") return String (v, 1) + " dB";
                if (label == "ct") return String (v, 0) + " ct";
                return String (v, range > 50 ? 0 : range > 5 ? 1 : 2);
            };
            slider.updateText();
        }
    }
    void paint (Graphics& g) override
    {
        g.setColour (ui::dimText); g.setFont (font (11.0f, true));
        g.drawFittedText (name, getLocalBounds().removeFromTop (16), Justification::centred, 1, 0.6f);
        g.setColour (teal.withAlpha (0.7f)); g.setFont (font (9.5f));
        g.drawFittedText ("`" + paramId + "`", getLocalBounds().removeFromBottom (12), Justification::centred, 1, 0.6f);
    }
    void resized() override
    {
        auto r = getLocalBounds().withTrimmedTop (16).withTrimmedBottom (12);
        if (box.isVisible()) box.setBounds (r.withSizeKeepingCentre (r.getWidth() - 6, 26));
        else if (toggle.isVisible()) toggle.setBounds (r.withSizeKeepingCentre (70, 26));
        else slider.setBounds (r);
    }
private:
    String paramId, name;
    Slider slider; ComboBox box; ToggleButton toggle;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> sa;
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> ca;
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> ba;
};

/** Applies "key=value" settings to the lab GhostSynth. Values can be numbers or choice names; preset= loads a factory preset. */
static void applyLab (GhostSynthProcessor& lab, const std::map<String, String>& args)
{
    if (auto it = args.find ("preset"); it != args.end())
    {
        for (int i = 0; i < lab.getNumPrograms(); ++i) if (lab.getProgramName (i).equalsIgnoreCase (it->second)) { lab.setCurrentProgram (i); break; }
    }
    for (auto& [k, v] : args)
    {
        if (k == "preset" || k == "notes" || k == "beats" || k == "bpm") continue;
        auto* p = lab.apvts.getParameter (k);
        if (p == nullptr) continue;
        if (auto* c = dynamic_cast<AudioParameterChoice*> (p))
        {
            int idx = c->choices.indexOf (v, true);
            if (idx < 0) idx = v.getIntValue();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) jlimit (0, c->choices.size() - 1, idx)));
        }
        else p->setValueNotifyingHost (p->convertTo0to1 (v.getFloatValue()));
    }
}

// ================================================================================================= media cards
class MediaCard : public Component
{
public:
    MediaCard (Ctx& c, const Block& b) : ctx (c), block (b)
    {
        title = b.text;
        const auto& k = b.kind;
        playButton.setButtonText ("PLAY");
        playButton.onClick = [this] { play(); };
        drag.makeFile = [this] { return writeMidi (title.isNotEmpty() ? title : block.spec, steps, beats, bpm); };
        drag.onHint = [this] (const String& s) { if (ctx.toast) ctx.toast (s); };
        bpm = b.arg ("bpm", "90").getDoubleValue();
        if (k == "play" || k == "chord" || k == "keys" || k == "staff" || k == "interval")
        {
            std::vector<Note> ns;
            std::vector<double> lens;
            auto spec = b.spec;
            String clef = "auto";
            if (k == "staff") { auto first = spec.upToFirstOccurrenceOf (" ", false, false); if (first == "treble" || first == "bass" || first == "grand") { clef = first; spec = spec.fromFirstOccurrenceOf (" ", false, false); } }
            std::vector<std::vector<int>> groups;
            for (auto& tok : StringArray::fromTokens (spec, " ", ""))
            {
                const double len = tok.containsChar (':') ? tok.fromFirstOccurrenceOf (":", false, false).getDoubleValue() : 1.0;
                std::vector<int> group;
                for (auto& part : StringArray::fromTokens (tok.upToFirstOccurrenceOf (":", false, false), "+", ""))
                {
                    Note n; if (! Note::parse (part, n, true)) continue;
                    ns.push_back (n); group.push_back (n.midi());
                }
                if (! group.empty()) { groups.push_back (group); lens.push_back (len); }
            }
            const bool together = k == "chord" || (k == "keys" && ! b.args.count ("seq")) || (k == "staff" && b.args.count ("chord"));
            if (together) { steps = { qz::midiOf (ns) }; beats = { 3 }; }
            else if (k == "interval" && ns.size() == 2) { steps = { { ns[0].midi() }, { ns[1].midi() }, { ns[0].midi(), ns[1].midi() } }; beats = { 1, 1, 2.5 }; }
            else for (size_t i = 0; i < groups.size(); ++i) { steps.push_back (groups[i]); beats.push_back (lens[i] * (k == "play" ? 1.0 : 0.75)); }
            if (k == "play" || k == "chord" || k == "keys" || k == "interval")
            {
                keysView = std::make_unique<PianoKeys> (ctx, 48, 72, false);
                for (auto& n : ns) { keysView->marks[n.midi()] = ui::accent2; keysView->labels[n.midi()] = n.name (false, true); }
                keysView->fitTo (qz::midiOf (ns));
                keysView->onKey = [this] (int m) { ctx.playSteps ({ { m } }, { 1 }, 90); };
                addAndMakeVisible (*keysView);
            }
            if (k == "staff" || k == "chord" || k == "interval")
            {
                staff = std::make_unique<StaffView> (ctx);
                staff->notes = ns; staff->clef = clef; staff->chord = together;
                if (b.args.count ("key")) { Key kk; if (Key::parse (b.arg ("key"), kk)) { staff->key = kk; staff->showKey = true; } }
                if (k == "interval" && ns.size() == 2) staff->captions = { "", Interval::between (ns[0], ns[1]).shortName() };
                addAndMakeVisible (*staff);
            }
            if (k == "keys" && b.args.count ("scale") == 0) {}
            canDrag = k != "staff";
        }
        else if (k == "chords" || k == "roman" || k == "drag")
        {
            auto spec = b.spec; auto kind = k;
            if (k == "drag") { kind = spec.upToFirstOccurrenceOf (" ", false, false); spec = spec.fromFirstOccurrenceOf (" ", false, false); }
            Key key; Key::parse (b.arg ("key", "C"), key);
            const double perChord = b.arg ("beats", "2").getDoubleValue();
            chips = std::make_unique<ChordChips> (ctx);
            std::vector<int> prev;
            for (auto& tok : StringArray::fromTokens (spec, " ", ""))
            {
                Chord ch;
                const bool ok = kind == "roman" ? parseRoman (tok, key, ch) : Chord::parse (tok, ch);
                if (! ok) { bad << tok << " "; continue; }
                if (kind != "roman") ch.label = {};
                if (kind == "roman") { /* show the chord symbol too */ }
                auto v = voiceLead (ch, prev, b.arg ("center", "62").getIntValue());
                prev = std::vector<int> (v.begin() + 1, v.end());
                chips->chords.push_back (ch); chips->voicings.push_back (v);
                steps.push_back (v); beats.push_back (perChord);
            }
            chips->beats = perChord; chips->bpm = bpm;
            chips->onClick = [this] (int i) { ctx.playSteps ({ chips->voicings[(size_t) i] }, { 2 }, bpm); };
            addAndMakeVisible (*chips);
            canDrag = true;
        }
        else if (k == "scale")
        {
            auto tName = b.spec.upToFirstOccurrenceOf (" ", false, false), sName = b.spec.fromFirstOccurrenceOf (" ", false, false);
            Note tonic; tonic.oct = 4;
            if (Note::parse (tName, tonic) && findScale (sName) != nullptr)
            {
                if (b.args.count ("oct")) tonic.oct = b.arg ("oct").getIntValue();
                scaleNotes = scale (tonic, sName.toRawUTF8());
                for (auto& n : scaleNotes) { steps.push_back ({ n.midi() }); beats.push_back (0.5); }
                steps.push_back ({ tonic.midi() + 12 }); beats.push_back (0.5);
                for (int i = (int) scaleNotes.size() - 1; i >= 0; --i) { steps.push_back ({ scaleNotes[(size_t) i].midi() }); beats.push_back (i == 0 ? 1.5 : 0.5); }
                keysView = std::make_unique<PianoKeys> (ctx, 48, 84, false);
                for (size_t i = 0; i < scaleNotes.size(); ++i) { const int m = scaleNotes[i].midi(); keysView->marks[m] = i == 0 ? ui::warm : ui::accent2; keysView->labels[m] = scaleNotes[i].name (false, true); }
                keysView->marks[tonic.midi() + 12] = ui::warm; keysView->labels[tonic.midi() + 12] = tonic.name (false, true);
                std::vector<int> ms = qz::midiOf (scaleNotes); ms.push_back (tonic.midi() + 12);
                keysView->fitTo (ms);
                keysView->onKey = [this] (int m) { ctx.playSteps ({ { m } }, { 1 }, 90); };
                addAndMakeVisible (*keysView);
                if (title.isEmpty()) title = tonic.name (false, true) + " " + sName;
                bpm = b.arg ("bpm", "120").getDoubleValue();
                canDrag = true;
            }
            else bad = b.spec;
        }
        else if (k == "rhythm")
        {
            rhythm = std::make_unique<RhythmView> (ctx);
            rhythm->events = parseRhythm (b.spec); rhythm->bpm = bpm; rhythm->barBeats = jmax (1, b.arg ("bar", "4").getIntValue());
            addAndMakeVisible (*rhythm);
        }
        else if (k == "grid")
        {
            grid = std::make_unique<GridView> (ctx); grid->bpm = b.arg ("bpm", "140").getDoubleValue(); bpm = grid->bpm;
            for (auto& tok : StringArray::fromTokens (b.spec, " ", ""))
            {
                GridLane l;
                auto name = tok.upToFirstOccurrenceOf ("=", false, false); l.pattern = tok.fromFirstOccurrenceOf ("=", false, false);
                if (name.endsWith ("/32")) { l.step = 0.125; name = name.dropLastCharacters (3); }
                if (name.endsWith ("/t")) { l.step = 1.0 / 6.0; name = name.dropLastCharacters (2); }
                l.name = name;
                static const std::map<String, int> inst { { "kick", kick }, { "snare", snare }, { "clap", clap }, { "hat", hat }, { "openhat", openhat }, { "808", sub808 }, { "perc", click }, { "click", click } };
                if (auto it = inst.find (name.toLowerCase()); it != inst.end()) l.inst = it->second;
                grid->lanes.push_back (l);
            }
            double len = 0;
            for (auto& l : grid->lanes) { int n = 0; for (auto ch : l.pattern) if (ch != ' ' && ch != '|') ++n; len = std::max (len, n * l.step); }
            grid->lengthBeats = std::max (1.0, std::round (len * 4) / 4);
            addAndMakeVisible (*grid);
        }
        else if (k == "circle")
        {
            circle = std::make_unique<CircleView> (ctx);
            addAndMakeVisible (*circle);
        }
        else if (k == "synth")
        {
            synthArgs = b.args;
            for (auto& tok : StringArray::fromTokens (b.spec, " ", "\""))
                if (tok.containsChar ('=')) synthArgs[tok.upToFirstOccurrenceOf ("=", false, false)] = tok.fromFirstOccurrenceOf ("=", false, false).unquoted().replace ("_", " ", false);
            playButton.setButtonText ("LOAD + PLAY");
            auto notes = synthArgs.count ("notes") ? synthArgs["notes"] : String ("C3");
            std::vector<int> chordNotes;
            for (auto& tok : StringArray::fromTokens (notes, " ,", "")) { Note n; if (Note::parse (tok, n, true)) chordNotes.push_back (n.midi()); }
            const double hold = synthArgs.count ("beats") ? synthArgs["beats"].getDoubleValue() : 2.0;
            if (notes.contains (",")) for (int m : chordNotes) { steps.push_back ({ m }); beats.push_back (hold); }
            else { steps = { chordNotes }; beats = { hold }; }
            inst = lab;
        }
        else if (k == "knobs")
        {
            for (auto& id : StringArray::fromTokens (b.spec, " ", ""))
                if (ctx.proc.lab().apvts.getParameter (id) != nullptr) { knobs.add (new LabKnob (ctx.proc.lab().apvts, id)); addAndMakeVisible (knobs.getLast()); }
            savePreset.setButtonText ("SAVE AS GHOSTSYNTH PRESET");
            savePreset.onClick = [this]
            {
                const auto name = "GhostTheory " + Time::getCurrentTime().formatted ("%m-%d %H%M");
                const bool ok = ctx.proc.lab().saveUserPreset (name);
                if (ctx.toast) ctx.toast (ok ? "Saved \"" + name + "\". Open GhostSynth > PRESETS > User to load it." : "Couldn't save the preset.");
            };
            addAndMakeVisible (savePreset);
        }
        const bool hasPlay = ! steps.empty() || rhythm != nullptr || grid != nullptr;
        if (hasPlay) addAndMakeVisible (playButton);
        if (canDrag && ! steps.empty()) { drag.label = "DRAG MIDI"; addAndMakeVisible (drag); }
    }
    bool usesLab() const { return block.kind == "synth" || block.kind == "knobs"; }
    bool isSynth() const { return block.kind == "synth"; }
    void applyNow() { if (isSynth()) applyLab (ctx.proc.lab(), synthArgs); }
    String problems() const { return bad; }

    int heightFor (int w) const
    {
        const auto& k = block.kind;
        int body = 0;
        if (k == "play" || k == "keys") body = 96;
        else if (k == "chord" || k == "interval") body = 120;
        else if (k == "staff") body = 120;
        else if (k == "chords" || k == "roman" || k == "drag") body = 64;
        else if (k == "scale") body = 100;
        else if (k == "rhythm") body = 96;
        else if (k == "grid") body = (int) grid->lanes.size() * 24 + 12;
        else if (k == "circle") body = jmin (360, w - 40);
        else if (k == "synth") body = 0;
        else if (k == "knobs") { const int per = jmax (1, (w - 24) / 96); body = ((knobs.size() + per - 1) / per) * 104 + 34; }
        return 44 + body + 12;
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0, 4);
        g.setColour (ui::panel); g.fillRoundedRectangle (r, 11);
        g.setColour (usesLab() ? ui::pink.withAlpha (0.5f) : ui::line); g.drawRoundedRectangle (r.reduced (0.5f), 11, 1);
        auto head = getLocalBounds().reduced (14, 4).removeFromTop (40);
        g.setColour (usesLab() ? ui::pink : teal); g.setFont (font (11.0f, true));
        static const std::map<String, String> kindName { { "play", "LISTEN" }, { "chord", "CHORD" }, { "chords", "PROGRESSION" }, { "roman", "PROGRESSION" }, { "scale", "SCALE" },
            { "interval", "INTERVAL" }, { "keys", "KEYBOARD" }, { "staff", "NOTATION" }, { "rhythm", "RHYTHM" }, { "grid", "DRUM PATTERN" }, { "circle", "CIRCLE OF FIFTHS" },
            { "drag", "TAKE IT TO FL" }, { "synth", "GHOSTSYNTH LAB" }, { "knobs", "GHOSTSYNTH LAB: TURN THE KNOBS, PLAY THE KEYBOARD BELOW" } };
        auto it = kindName.find (block.kind);
        g.drawText (it != kindName.end() ? it->second : block.kind.toUpperCase(), head.removeFromTop (18), Justification::centredLeft);
        g.setColour (ui::textCol); g.setFont (font (14.0f, true));
        String t = title;
        if (block.kind == "roman" || block.kind == "chords") t << (t.isNotEmpty() ? "   " : "") << (block.args.count ("key") ? "(" + block.arg ("key") + ")" : String());
        g.drawFittedText (t, head.withTrimmedRight (240), Justification::centredLeft, 1, 0.7f);
        if (bad.isNotEmpty()) { g.setColour (red); g.drawText ("?? " + bad, head, Justification::centredRight); }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 8);
        auto head = r.removeFromTop (36);
        if (playButton.isVisible()) playButton.setBounds (head.removeFromRight (block.kind == "synth" ? 120 : 84).reduced (0, 4));
        if (drag.isVisible()) { head.removeFromRight (8); drag.setBounds (head.removeFromRight (112).reduced (0, 3)); }
        r.removeFromTop (4);
        if (staff && keysView) { staff->setBounds (r.removeFromLeft (jmin (300, r.getWidth() / 2))); r.removeFromLeft (10); keysView->setBounds (r.withTrimmedTop (r.getHeight() - 96)); }
        else if (staff) staff->setBounds (r.withWidth (jmin (r.getWidth(), 520)));
        else if (keysView) keysView->setBounds (r.withSizeKeepingCentre (jmin (r.getWidth(), PianoKeys::whiteCount (48, 84) * 26), r.getHeight()));
        if (chips) chips->setBounds (r);
        if (rhythm) rhythm->setBounds (r);
        if (grid) grid->setBounds (r);
        if (circle) circle->setBounds (r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight()), r.getHeight()));
        if (! knobs.isEmpty())
        {
            savePreset.setBounds (head.removeFromRight (230).reduced (0, 4));
            const int per = jmax (1, r.getWidth() / 96);
            for (int i = 0; i < knobs.size(); ++i) knobs[i]->setBounds (r.getX() + (i % per) * 96, r.getY() + (i / per) * 104, 92, 100);
        }
    }
    void play()
    {
        if (block.kind == "synth") applyLab (ctx.proc.lab(), synthArgs);
        if (rhythm)
        {
            std::vector<double> on; double total = 0;
            for (auto& e : rhythm->events) { if (! e.rest) on.push_back (e.beat); total = std::max (total, e.beat + e.length); }
            const int countIn = block.arg ("countin", "4").getIntValue();
            rhythm->countIn = countIn; rhythm->clipId = ctx.play (ClipMaker::rhythm (on, total, bpm, countIn, 0, block.arg ("sound") == "snare" ? snare : click));
            return;
        }
        if (grid)
        {
            auto c = std::make_shared<Clip>();
            const double spb = 60.0 / bpm; const int loops = block.arg ("loops", "2").getIntValue();
            for (int lp = 0; lp < loops; ++lp)
                for (auto& l : grid->lanes)
                {
                    int si = 0;
                    for (auto ch : l.pattern)
                    {
                        if (ch == ' ' || ch == '|') continue;
                        if (ch == 'x' || ch == 'X') c->events.push_back ({ 0.05 + (lp * grid->lengthBeats + si * l.step) * spb, 0.1, l.inst == sub808 ? 36 : 76, ch == 'X' ? 1.0f : (l.inst == hat ? 0.6f : 0.85f), l.inst });
                        ++si;
                    }
                }
            std::sort (c->events.begin(), c->events.end(), [] (auto& a, auto& b) { return a.time < b.time; });
            c->length = 0.05 + loops * grid->lengthBeats * spb + 0.6;
            grid->clipId = ctx.play (c);
            return;
        }
        const int id = ctx.playSteps (steps, beats, bpm, inst);
        if (chips) chips->clipId = id;
    }
private:
    Ctx& ctx;
    Block block;
    String title, bad;
    std::vector<std::vector<int>> steps; std::vector<double> beats; double bpm = 90; int inst = keys;
    std::vector<Note> scaleNotes;
    std::map<String, String> synthArgs;
    bool canDrag = false;
    TextButton playButton, savePreset;
    ui::DragOut drag { "DRAG MIDI", ui::accent };
    std::unique_ptr<PianoKeys> keysView;
    std::unique_ptr<StaffView> staff;
    std::unique_ptr<ChordChips> chips;
    std::unique_ptr<RhythmView> rhythm;
    std::unique_ptr<GridView> grid;
    std::unique_ptr<CircleView> circle;
    OwnedArray<LabKnob> knobs;
};

// ================================================================================================= quiz panel
class QuizPanel : public Component, private Timer
{
public:
    QuizPanel (Ctx& c, const Question& question, String cardKey = {}, String skillName = {})
        : ctx (c), q (question), key (std::move (cardKey)), skill (std::move (skillName))
    {
        for (int i = 0; i < q.options.size(); ++i)
        {
            auto* b = options.add (new TextButton (q.options[i]));
            b->onClick = [this, i] { choose (i); };
            addAndMakeVisible (b);
        }
        listen.setButtonText (q.input == Question::choice && ! q.autoPlay ? "HEAR IT" : "LISTEN");
        listen.onClick = [this] { playQuestion(); };
        if (! q.steps.empty()) addAndMakeVisible (listen);
        submit.setButtonText ("CHECK"); submit.onClick = [this] { checkKeys(); };
        clear.setButtonText ("CLEAR"); clear.onClick = [this] { played.clear(); taps.clear(); feedback.clear(); repaint(); };
        tapBtn.setButtonText ("TAP  (space)"); tapBtn.onClick = [this] { tap (Time::getMillisecondCounterHiRes() * 0.001); };
        tryAgain.setButtonText ("TRY AGAIN"); tryAgain.onClick = [this] { state = waiting; played.clear(); taps.clear(); feedback.clear(); update(); if (q.autoPlay) playQuestion(); };
        reveal.setButtonText ("SHOW ANSWER"); reveal.onClick = [this] { resolve (false, true); };
        if (q.input == Question::keysSet || q.input == Question::keysSeq) { addAndMakeVisible (clear); if (q.input == Question::keysSet) addAndMakeVisible (submit); }
        if (q.input == Question::taps) { addAndMakeVisible (tapBtn); addAndMakeVisible (clear); }
        addChildComponent (tryAgain); addChildComponent (reveal);
        if (! q.showStaff.empty())
        {
            staff = std::make_unique<StaffView> (ctx); staff->notes = q.showStaff; staff->clef = q.staffClef == "bass" ? "bass" : "auto";
            if (q.staffClef == "bass" || q.staffClef == "treble") staff->clef = q.staffClef;
            addAndMakeVisible (*staff);
        }
        startTimerHz (20);
    }
    ~QuizPanel() override { ctx.releaseKeys (this); ctx.releaseTaps (this); }

    std::function<void (bool firstTry)> onResolved;
    bool isResolved() const { return state == right || state == shown; }
    bool needsInput() const { return q.input != Question::choice; }
    void activate()
    {
        if (isResolved()) return;
        if (q.input == Question::keysSet || q.input == Question::keysSeq) ctx.claimKeys (this, [this] (int n, bool on, double t) { key_ (n, on, t); });
        if (q.input == Question::taps) { ctx.claimTaps (this, [this] (double t) { tap (t); }); ctx.claimKeys (this, [this] (int, bool on, double t) { if (on) tap (t); }); }
        if (q.autoPlay && ! autoPlayed) { autoPlayed = true; playQuestion(); }
        active = true; repaint();
    }

    int heightFor (int w) const
    {
        int h = 16 + richHeight (q.prompt, w - 32, 16.0f) + 12;
        if (staff) h += 110;
        if (! q.options.isEmpty()) { const int cols = optionCols (w); h += ((q.options.size() + cols - 1) / cols) * 46 + 6; }
        if (needsInput()) h += 54;
        if (! q.steps.empty() || needsInput()) h += 0;
        h += 44;   // listen / action row
        if (feedback.isNotEmpty() || state == wrong || isResolved()) h += richHeight (feedbackText(), w - 32, 14.0f) + 20;
        return h;
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0, 4);
        const Colour edge = state == right ? okGreen : state == shown ? ui::warm : state == wrong ? red : (active ? ui::accent : ui::line);
        g.setColour (ui::panelHi.withAlpha (0.65f)); g.fillRoundedRectangle (r, 12);
        g.setColour (edge.withAlpha (0.85f)); g.drawRoundedRectangle (r.reduced (0.75f), 12, 1.5f);
        auto area = getLocalBounds().reduced (16, 12);
        g.setColour (ui::accent); g.setFont (font (11.0f, true));
        g.drawText (badge(), area.removeFromTop (14), Justification::centredLeft);
        drawRich (g, q.prompt, area.withTrimmedTop (2), 16.0f, Colours::white);
        if (needsInput())
        {
            auto ir = inputArea.toFloat();
            g.setColour (ui::bg.withAlpha (0.6f)); g.fillRoundedRectangle (ir, 8);
            g.setColour (ui::dimText); g.setFont (font (13.0f));
            String t;
            if (q.input == Question::taps) t = "Taps: " + String ((int) taps.size()) + " / " + String ((int) q.wantOnsets.size());
            else
            {
                StringArray names; for (int m : played) names.add (ctx.midiName (m));
                t = played.empty() ? String ("Play on the keyboard below (or your MIDI keyboard)...") : "You played: " + names.joinIntoString ("  ");
            }
            g.setColour (played.empty() && taps.empty() ? ui::dimText : ui::textCol);
            g.drawFittedText (t, inputArea.reduced (12, 0).withTrimmedRight (needsInput() ? 190 : 0), Justification::centredLeft, 1, 0.7f);
        }
        if (feedbackArea.getHeight() > 0)
        {
            const Colour c = state == right ? okGreen : state == shown ? ui::warm : red;
            g.setColour (c); g.setFont (font (13.0f, true));
            drawRich (g, feedbackText(), feedbackArea, 14.0f, ui::textCol);
        }
    }
    void resized() override
    {
        auto area = getLocalBounds().reduced (16, 12);
        area.removeFromTop (16 + richHeight (q.prompt, getWidth() - 32, 16.0f) + 10);
        if (staff) staff->setBounds (area.removeFromTop (106).withWidth (jmin (area.getWidth(), 300)));
        if (! q.options.isEmpty())
        {
            const int cols = optionCols (getWidth());
            const int rows = (q.options.size() + cols - 1) / cols;
            auto grid = area.removeFromTop (rows * 46);
            const int cw = grid.getWidth() / cols;
            for (int i = 0; i < options.size(); ++i) options[i]->setBounds (grid.getX() + (i % cols) * cw + 3, grid.getY() + (i / cols) * 46 + 3, cw - 6, 40);
            area.removeFromTop (6);
        }
        if (needsInput())
        {
            inputArea = area.removeFromTop (46);
            auto br = inputArea.reduced (6, 7);
            if (q.input == Question::taps) { tapBtn.setBounds (br.removeFromRight (120)); br.removeFromRight (6); clear.setBounds (br.removeFromRight (70)); }
            else { if (submit.isVisible()) { submit.setBounds (br.removeFromRight (90)); br.removeFromRight (6); } clear.setBounds (br.removeFromRight (80)); }
            area.removeFromTop (8);
        }
        else inputArea = {};
        auto row = area.removeFromTop (36);
        if (listen.isVisible()) { listen.setBounds (row.removeFromLeft (110)); row.removeFromLeft (8); }
        reveal.setBounds (row.removeFromRight (130)); row.removeFromRight (8);
        tryAgain.setBounds (row.removeFromRight (110));
        area.removeFromTop (8);
        feedbackArea = (feedback.isNotEmpty() || state == wrong || isResolved()) ? area : Rectangle<int>();
    }

private:
    enum State { waiting, wrong, right, shown };
    static int optionCols (int w) { return w > 620 ? 2 : 1; }
    String badge() const
    {
        if (q.input == Question::keysSet || q.input == Question::keysSeq) return "PLAY IT";
        if (q.input == Question::taps) return "TAP IT";
        if (q.autoPlay) return "EAR TRAINING";
        return "QUIZ";
    }
    String feedbackText() const
    {
        if (state == right) return "**Correct!** " + (q.explain.isNotEmpty() ? q.explain : String());
        if (state == shown) return "**Answer: " + q.reveal + ".** " + q.explain;
        if (state == wrong) return feedback.isNotEmpty() ? feedback : String ("**Not quite.** Try again, or show the answer.");
        return feedback;
    }
    void playQuestion()
    {
        if (q.steps.empty()) return;
        if (q.rhythmClicks)
        {
            double total = 0; for (auto b : q.stepBeats) total += b;
            ctx.play (ClipMaker::rhythm (q.wantOnsets, total, q.bpm, 4));
        }
        else ctx.playSteps (q.steps, q.stepBeats, q.bpm);
    }
    void choose (int i)
    {
        if (isResolved()) return;
        if (i == q.correct) { options[i]->setColour (TextButton::buttonColourId, okGreen.darker (0.3f)); resolve (true, false); }
        else
        {
            options[i]->setColour (TextButton::buttonColourId, red.darker (0.4f));
            options[i]->setEnabled (false);
            ++attempts; state = wrong; feedback = "**Not quite.** \"" + q.options[i] + "\" isn't it. Try again" + (q.autoPlay ? " (press LISTEN to hear it again)." : ".");
            update();
        }
    }
    void key_ (int n, bool on, double)
    {
        if (isResolved() || ! on) return;
        if (state == wrong) { state = waiting; feedback.clear(); }
        played.push_back (n);
        if (q.input == Question::keysSeq)
        {
            if (played.size() >= q.wantPcs.size())
            {
                if (qz::gradeSeq (q, played)) resolve (true, false);
                else { ++attempts; state = wrong; StringArray names; for (int m : played) names.add (ctx.midiName (m)); feedback = "**Not quite.** You played " + names.joinIntoString (" ") + ". LISTEN again and retry."; played.clear(); update(); }
            }
        }
        else
        {
            // auto-check when what's held is exactly right
            std::vector<int> held; for (int m = 0; m < 128; ++m) if (ctx.proc.keyboard.isNoteOnForChannels (0xffff, m)) held.push_back (m);
            if (! held.empty() && qz::gradeSet (q, held)) { played = held; resolve (true, false); }
        }
        repaint();
    }
    void checkKeys()
    {
        if (isResolved()) return;
        if (qz::gradeSet (q, played)) { resolve (true, false); return; }
        ++attempts; state = wrong;
        std::vector<int> pcs; for (int m : played) pcs.push_back (mod12 (m));
        std::set<int> have (pcs.begin(), pcs.end()), want (q.wantPcs.begin(), q.wantPcs.end());
        int missing = 0, extra = 0; for (int p : want) if (! have.count (p)) ++missing; for (int p : have) if (! want.count (p)) ++extra;
        feedback = "**Not quite.** " + (missing ? String (missing) + " note" + (missing > 1 ? "s" : "") + " missing" : String()) + (missing && extra ? ", " : "") + (extra ? String (extra) + " extra note" + (extra > 1 ? "s" : "") : String())
                 + (missing == 0 && extra == 0 && q.wantBassPc >= 0 ? "Right notes, but the lowest note should be " + Note::fromMidi (q.wantBassPc + 60).name (false, true) + "." : String()) + " CLEAR and try again.";
        update();
    }
    void tap (double t)
    {
        if (isResolved() || q.input != Question::taps) return;
        if (state == wrong) { state = waiting; feedback.clear(); }
        if (! taps.empty() && t - taps.back() < 0.06) return;   // debounce
        taps.push_back (t);
        if (taps.size() == q.wantOnsets.size())
        {
            double acc = 0;
            if (qz::gradeTaps (q, taps, acc)) resolve (true, false);
            else { ++attempts; state = wrong; feedback = "**Close, but the timing was off** (" + String (roundToInt (acc * 100)) + "% accurate). LISTEN again and count along out loud."; taps.clear(); update(); }
        }
        repaint();
    }
    void resolve (bool correct, bool revealed)
    {
        if (isResolved()) return;
        const bool first = correct && attempts == 0;
        state = revealed ? shown : right;
        if (revealed && q.correct >= 0 && q.correct < options.size()) options[q.correct]->setColour (TextButton::buttonColourId, ui::warm.darker (0.4f));
        for (auto* b : options) b->setEnabled (false);
        ctx.answered (key, skill, correct, first);
        ctx.releaseKeys (this); ctx.releaseTaps (this);
        if (correct && q.autoPlay == false && ! q.steps.empty() && q.input == Question::choice) playQuestion();
        update();
        if (onResolved) onResolved (first);
    }
    void update()
    {
        tryAgain.setVisible (state == wrong);
        reveal.setVisible (! isResolved() && (attempts >= 1 || q.input == Question::taps));
        submit.setEnabled (! isResolved()); clear.setEnabled (! isResolved()); tapBtn.setEnabled (! isResolved());
        if (auto* p = getParentComponent()) p->resized();
        resized(); repaint();
    }
    void timerCallback() override { if (needsInput() && ! isResolved()) repaint (inputArea); }

    Ctx& ctx;
    Question q;
    String key, skill, feedback;
    State state = waiting;
    int attempts = 0;
    bool active = false, autoPlayed = false;
    std::vector<int> played;
    std::vector<double> taps;
    OwnedArray<TextButton> options;
    TextButton listen, submit, clear, tapBtn, tryAgain, reveal;
    std::unique_ptr<StaffView> staff;
    Rectangle<int> inputArea, feedbackArea;
};

// ================================================================================================= page + lesson player
class PageView : public Component
{
public:
    struct Item { std::unique_ptr<Component> comp; std::function<int (int)> height; };
    std::vector<Item> items;
    int layoutFor (int w)
    {
        int y = 8;
        for (auto& it : items) { const int h = it.height (w); it.comp->setBounds (0, y, w, h); y += h + 6; }
        return y + 30;
    }
    void resized() override {}
};

class LessonPlayer : public Component
{
public:
    LessonPlayer (Ctx& c, const Course& co, bool plug) : ctx (c), course (co), pluginCourse (plug)
    {
        vp.setViewedComponent (&pageView, false);
        vp.setScrollBarsShown (true, false);
        vp.setScrollBarThickness (10);
        addAndMakeVisible (vp);
        back.setButtonText ("< BACK"); back.onClick = [this] { if (finished) { finished = false; showPage (page); return; } if (page > 0) showPage (page - 1); };
        next.setButtonText ("NEXT >"); next.onClick = [this] { advance(); };
        addAndMakeVisible (back); addAndMakeVisible (next);
        addChildComponent (nextLesson); addChildComponent (replay);
        nextLesson.setButtonText ("NEXT LESSON >"); nextLesson.onClick = [this] { if (onNextLesson) onNextLesson(); };
        replay.setButtonText ("REPLAY LESSON"); replay.onClick = [this] { open (*lesson, 0); };
        nextLesson.setColour (TextButton::buttonColourId, ui::accent);
    }
    ~LessonPlayer() override { ctx.proc.labActive.store (false); }
    std::function<void()> onNextLesson, onChanged;
    const Lesson* current() const { return lesson; }

    void open (const Lesson& l, int startPage = -1)
    {
        lesson = &l; finished = false; firstTry = 0; quizzesSeen = 0; resolvedKeys.clear();
        auto& st = ctx.proc.progress.lessons[l.id];
        int p = startPage >= 0 ? startPage : (st.done ? 0 : st.page);
        (pluginCourse ? ctx.proc.progress.lastPluginLesson : ctx.proc.progress.lastLesson) = l.id;
        showPage (jlimit (0, jmax (0, (int) l.pages.size() - 1), p));
    }
    void visibilityChanged() override { if (! isShowing()) ctx.proc.labActive.store (false); else updateLab(); }

    void paint (Graphics& g) override
    {
        if (lesson == nullptr) return;
        auto head = getLocalBounds().reduced (20, 10).removeFromTop (54);
        const auto& u = course.units[(size_t) lesson->unitIndex];
        g.setColour (levelColour (u.level)); g.setFont (font (11.0f, true));
        g.drawText ((pluginCourse ? String() : "UNIT " + u.id + "  /  ") + u.title.toUpperCase() + "   " + u.level, head.removeFromTop (16), Justification::centredLeft);
        g.setColour (Colours::white); g.setFont (font (24.0f, true));
        g.drawFittedText ((pluginCourse ? String() : lesson->id + "  ") + lesson->title, head.removeFromTop (32), Justification::centredLeft, 1, 0.7f);
        // page dots
        const int n = (int) lesson->pages.size();
        auto dots = getLocalBounds().reduced (20, 10).removeFromTop (54).removeFromRight (jmin (300, n * 18)).withTrimmedTop (22).removeFromTop (12);
        for (int i = 0; i < n; ++i)
        {
            auto d = Rectangle<float> ((float) dots.getRight() - (n - i) * 18.0f, (float) dots.getY(), 12, 12);
            g.setColour (i < page || finished ? ui::accent : (i == page ? Colours::white : ui::line));
            g.fillEllipse (d);
        }
        auto foot = getLocalBounds().reduced (20, 10).removeFromBottom (40);
        g.setColour (ui::dimText); g.setFont (font (12.0f));
        if (! finished && ! pageDone()) g.drawText ("Answer the question" + String (openQuizzes() > 1 ? "s" : "") + " to continue", foot.withSizeKeepingCentre (360, 40), Justification::centred);
        if (finished) paintFinished (g);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (20, 10);
        r.removeFromTop (60);
        auto foot = r.removeFromBottom (40);
        back.setBounds (foot.removeFromLeft (110).reduced (0, 4));
        next.setBounds (foot.removeFromRight (130).reduced (0, 4));
        r.removeFromBottom (6);
        vp.setBounds (finished ? Rectangle<int>() : r);
        layoutPage();
        if (finished)
        {
            auto b = r.withSizeKeepingCentre (jmin (r.getWidth(), 640), r.getHeight());
            auto row = b.removeFromBottom (50);
            nextLesson.setBounds (row.removeFromRight (200).reduced (0, 6));
            replay.setBounds (row.removeFromRight (170).reduced (6, 6));
        }
    }
    void layoutPage()
    {
        const int w = vp.getWidth() - 14;
        if (w <= 0) return;
        pageView.setSize (w, pageView.layoutFor (w));
    }

private:
    int openQuizzes() const { int n = 0; for (auto* qp : quizzes) if (! qp->isResolved()) ++n; return n; }
    bool pageDone() const { return openQuizzes() == 0; }
    void updateLab()
    {
        bool lab = false;
        for (auto& it : pageView.items) if (auto* m = dynamic_cast<MediaCard*> (it.comp.get())) if (m->usesLab()) lab = true;
        ctx.proc.labActive.store (lab && isShowing() && ! finished);
    }
    void showPage (int p)
    {
        ctx.releaseKeys (nullptr);
        quizzes.clear(); pageView.items.clear(); pageView.removeAllChildren();
        page = p;
        if (lesson == nullptr || lesson->pages.empty()) return;
        ctx.proc.progress.lessons[lesson->id].page = p;
        const auto& pg = lesson->pages[(size_t) p];
        for (auto& b : pg.blocks)
        {
            if (b.type == Block::media)
            {
                auto* m = new MediaCard (ctx, b);
                pageView.items.push_back ({ std::unique_ptr<Component> (m), [m] (int w) { return m->heightFor (w); } });
            }
            else
            {
                auto* t = new TextBlock (b);
                pageView.items.push_back ({ std::unique_ptr<Component> (t), [t] (int w) { return t->heightFor (w); } });
            }
        }
        for (size_t qi = 0; qi < pg.quizzes.size(); ++qi)
        {
            auto question = qz::make (pg.quizzes[qi], ctx.rnd);
            if (! question.valid) continue;
            const auto cardKey = lesson->id + "#" + String (p) + "." + String ((int) qi);
            const auto skill = pg.quizzes[qi].type + (pg.quizzes[qi].sub.isNotEmpty() ? " " + pg.quizzes[qi].sub : String());
            auto* qp = new QuizPanel (ctx, question, resolvedKeys.count (cardKey) ? String() : cardKey, skill);
            qp->onResolved = [this, cardKey] (bool first)
            {
                if (! resolvedKeys.count (cardKey)) { resolvedKeys.insert (cardKey); ++quizzesSeen; if (first) ++firstTry; }
                activateNext(); next.setEnabled (pageDone()); repaint();
                if (onChanged) onChanged();
            };
            quizzes.add (qp);
            pageView.items.push_back ({ std::unique_ptr<Component> (qp), [qp] (int w) { return qp->heightFor (w); } });
        }
        for (auto& it : pageView.items) pageView.addAndMakeVisible (*it.comp);
        // the lab starts from the page's first patch (the others load when you press LOAD + PLAY)
        for (auto& it : pageView.items) if (auto* m = dynamic_cast<MediaCard*> (it.comp.get())) if (m->isSynth()) { m->applyNow(); break; }
        next.setEnabled (pageDone());
        next.setButtonText (p + 1 >= (int) lesson->pages.size() ? "FINISH" : "NEXT >");
        back.setEnabled (p > 0);
        layoutPage();
        vp.setViewPosition (0, 0);
        activateNext();
        updateLab();
        repaint();
        if (onChanged) onChanged();
    }
    void activateNext() { for (auto* qp : quizzes) if (! qp->isResolved()) { qp->activate(); return; } }
    void advance()
    {
        if (lesson == nullptr || ! pageDone()) return;
        if (page + 1 < (int) lesson->pages.size()) { showPage (page + 1); return; }
        // finished
        finished = true;
        const int total = lesson->quizCount();
        score = total == 0 ? 100 : roundToInt (100.0 * firstTry / jmax (1, total));
        const bool firstTime = ! ctx.proc.progress.lessons[lesson->id].done;
        ctx.proc.progress.finishLesson (lesson->id, score, ctx.day());
        ctx.proc.saveProgress();
        if (ctx.progressChanged) ctx.progressChanged();
        if (ctx.toast) ctx.toast (firstTime ? "Lesson complete: +50 XP" : "Lesson complete");
        pageView.items.clear(); pageView.removeAllChildren(); quizzes.clear();
        ctx.proc.labActive.store (false);
        nextLesson.setVisible (true); replay.setVisible (true);
        next.setVisible (false);
        resized(); repaint();
        if (onChanged) onChanged();
    }
    void paintFinished (Graphics& g)
    {
        auto r = getLocalBounds().reduced (20, 10).withTrimmedTop (70).withTrimmedBottom (110);
        auto b = r.withSizeKeepingCentre (jmin (r.getWidth(), 640), r.getHeight());
        g.setColour (ui::panel); g.fillRoundedRectangle (b.toFloat(), 14);
        g.setColour (ui::accent.withAlpha (0.6f)); g.drawRoundedRectangle (b.toFloat().reduced (0.5f), 14, 1.5f);
        auto in = b.reduced (26, 22);
        g.setColour (okGreen); g.setFont (font (13.0f, true)); g.drawText ("LESSON COMPLETE", in.removeFromTop (18), Justification::centredLeft);
        g.setColour (Colours::white); g.setFont (font (26.0f, true)); g.drawText (lesson->title, in.removeFromTop (38), Justification::centredLeft);
        g.setColour (ui::textCol); g.setFont (font (15.0f));
        const int total = lesson->quizCount();
        g.drawText (total > 0 ? "First-try score: " + String (score) + "%  (" + String (firstTry) + " of " + String (total) + ")" : String ("Nice. On to the next one."), in.removeFromTop (26), Justification::centredLeft);
        in.removeFromTop (10);
        if (! lesson->takeaways.isEmpty())
        {
            g.setColour (ui::warm); g.setFont (font (12.0f, true)); g.drawText ("KEY TAKEAWAYS", in.removeFromTop (18), Justification::centredLeft);
            for (auto& t : lesson->takeaways)
            {
                const int h = richHeight (t, in.getWidth() - 22, 14.5f);
                if (h > in.getHeight()) break;
                g.setColour (ui::accent); g.fillEllipse ((float) in.getX() + 4, (float) in.getY() + 7, 6, 6);
                drawRich (g, t, in.removeFromTop (h + 6).withTrimmedLeft (20), 14.5f, ui::textCol);
            }
        }
        if (total > 0 && ! pluginCourse)
        {
            g.setColour (ui::dimText); g.setFont (font (12.0f));
            g.drawFittedText ("These questions are now in your Daily Review (PRACTICE tab). They come back in 1, 3, 7, 16 and 35 days, which is how memories stick.", in.removeFromBottom (36), Justification::bottomLeft, 2);
        }
    }

    Ctx& ctx;
    const Course& course;
    bool pluginCourse;
    const Lesson* lesson = nullptr;
    int page = 0, firstTry = 0, quizzesSeen = 0, score = 0;
    bool finished = false;
    std::set<String> resolvedKeys;
    Viewport vp;
    PageView pageView;
    Array<QuizPanel*> quizzes;   // owned by pageView items
    TextButton back, next, nextLesson, replay;
};

// ================================================================================================= course list
class CourseList : public Component
{
public:
    CourseList (Ctx& c, const Course& co) : ctx (c), course (co) { if (! course.units.empty()) expanded.insert (0); }
    std::function<void (const Lesson&)> onSelect;
    String currentId;
    void expandFor (const String& id) { for (size_t u = 0; u < course.units.size(); ++u) for (auto& l : course.units[u].lessons) if (l.id == id) expanded.insert ((int) u); rebuild(); }
    void rebuild()
    {
        rows.clear();
        for (size_t u = 0; u < course.units.size(); ++u)
        {
            rows.push_back ({ (int) u, -1 });
            if (expanded.count ((int) u)) for (size_t l = 0; l < course.units[u].lessons.size(); ++l) rows.push_back ({ (int) u, (int) l });
        }
        int total = 0; for (auto& r : rows) total += heightOf (r);
        setSize (getWidth(), total + 10);
        repaint();
    }
    void paint (Graphics& g) override
    {
        int y = 0;
        for (auto& r : rows)
        {
            const int rowH = heightOf (r);
            auto area = Rectangle<int> (0, y, getWidth(), rowH);
            const auto& unit = course.units[(size_t) r.unit];
            if (r.lesson < 0)
            {
                int done = 0; for (auto& l : unit.lessons) if (ctx.proc.progress.lessons.count (l.id) && ctx.proc.progress.lessons.at (l.id).done) ++done;
                g.setColour (ui::panelHi); g.fillRoundedRectangle (area.reduced (2, 2).toFloat(), 7);
                g.setColour (levelColour (unit.level)); g.fillRoundedRectangle (area.reduced (2, 2).removeFromLeft (4).toFloat(), 2);
                auto t = area.reduced (14, 6);
                g.setFont (font (10.0f, true));
                g.drawText (unit.level + (unit.id.containsOnly ("0123456789") ? "  /  UNIT " + unit.id : String()), t.removeFromTop (14), Justification::centredLeft);
                g.setColour (Colours::white); g.setFont (font (13.5f, true));
                g.drawFittedText (unit.title, t.withTrimmedRight (40), Justification::centredLeft, 1, 0.7f);
                g.setColour (done == (int) unit.lessons.size() ? okGreen : ui::dimText); g.setFont (font (11.0f, true));
                g.drawText (String (done) + "/" + String ((int) unit.lessons.size()), t, Justification::centredRight);
            }
            else
            {
                const auto& l = unit.lessons[(size_t) r.lesson];
                const bool done = ctx.proc.progress.lessons.count (l.id) && ctx.proc.progress.lessons.at (l.id).done;
                const bool cur = l.id == currentId;
                if (cur) { g.setColour (ui::accent.withAlpha (0.22f)); g.fillRoundedRectangle (area.reduced (2, 1).toFloat(), 6); }
                auto dot = Rectangle<float> (16, (float) y + rowH * 0.5f - 7, 14, 14);
                if (done) { g.setColour (okGreen); g.fillEllipse (dot); g.setColour (ui::bg); Path tick; tick.startNewSubPath (dot.getX() + 3.5f, dot.getCentreY()); tick.lineTo (dot.getX() + 6, dot.getBottom() - 4); tick.lineTo (dot.getRight() - 3, dot.getY() + 4); g.strokePath (tick, PathStrokeType (1.8f)); }
                else { g.setColour (cur ? ui::accent : ui::line.brighter (0.4f)); g.drawEllipse (dot, 1.5f); }
                g.setColour (cur ? Colours::white : ui::textCol); g.setFont (font (13.0f, cur));
                g.drawFittedText (l.title, area.withTrimmedLeft (40).withTrimmedRight (44), Justification::centredLeft, 1, 0.75f);
                g.setColour (ui::dimText); g.setFont (font (10.5f));
                g.drawText (String (l.minutes) + "m", area.withTrimmedRight (10), Justification::centredRight);
            }
            y += rowH;
        }
    }
    void mouseDown (const MouseEvent& e) override
    {
        int i = -1, y = 0;
        for (size_t k = 0; k < rows.size(); ++k) { const int h = heightOf (rows[k]); if (e.y >= y && e.y < y + h) { i = (int) k; break; } y += h; }
        if (! isPositiveAndBelow (i, (int) rows.size())) return;
        const auto r = rows[(size_t) i];
        if (r.lesson < 0) { if (expanded.count (r.unit)) expanded.erase (r.unit); else expanded.insert (r.unit); rebuild(); return; }
        if (onSelect) onSelect (course.units[(size_t) r.unit].lessons[(size_t) r.lesson]);
    }
private:
    struct Row { int unit, lesson; };
    Ctx& ctx; const Course& course;
    std::vector<Row> rows;
    std::set<int> expanded;
    static int heightOf (const Row& r) { return r.lesson < 0 ? 52 : 38; }
};

class CourseTab : public Component
{
public:
    CourseTab (Ctx& c, const Course& co, bool plug) : ctx (c), course (co), pluginCourse (plug), list (c, co), player (c, co, plug)
    {
        listVp.setViewedComponent (&list, false); listVp.setScrollBarsShown (true, false); listVp.setScrollBarThickness (8);
        addAndMakeVisible (listVp);
        addChildComponent (player);
        list.onSelect = [this] (const Lesson& l) { openLesson (l); };
        player.onNextLesson = [this] { if (auto* n = nextAfter (player.current())) openLesson (*n); };
        player.onChanged = [this] { list.repaint(); };
        cont.setButtonText ("CONTINUE"); cont.setColour (TextButton::buttonColourId, ui::accent);
        cont.onClick = [this] { if (auto* l = resumeLesson()) openLesson (*l); };
        addAndMakeVisible (cont);
        list.rebuild();
    }
    void paint (Graphics& g) override
    {
        auto left = getLocalBounds().removeFromLeft (leftW);
        g.setColour (ui::panel); g.fillRect (left);
        g.setColour (ui::line); g.drawVerticalLine (leftW - 1, 0.0f, (float) getHeight());
        auto h = left.reduced (14, 10).removeFromTop (64);
        g.setColour (Colours::white); g.setFont (font (16.0f, true));
        g.drawText (course.name.toUpperCase(), h.removeFromTop (22), Justification::centredLeft);
        int done = 0; for (auto& u : course.units) for (auto& l : u.lessons) if (ctx.proc.progress.lessons.count (l.id) && ctx.proc.progress.lessons.at (l.id).done) ++done;
        const int total = course.lessonCount();
        g.setColour (ui::dimText); g.setFont (font (11.5f));
        g.drawText (String (done) + " of " + String (total) + " lessons done", h.removeFromTop (16), Justification::centredLeft);
        auto bar = h.removeFromTop (10).toFloat().withTrimmedRight (110);
        g.setColour (ui::panelHi); g.fillRoundedRectangle (bar, 4);
        g.setColour (ui::accent); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) done / (float) jmax (1, total)), 4);
        if (! player.isVisible()) paintWelcome (g, getLocalBounds().withTrimmedLeft (leftW).reduced (40, 30));
    }
    void resized() override
    {
        auto r = getLocalBounds();
        auto left = r.removeFromLeft (leftW);
        cont.setBounds (left.getRight() - 112, 32, 98, 28);
        listVp.setBounds (left.withTrimmedTop (80).reduced (6, 4));
        list.setSize (listVp.getWidth() - 10, list.getHeight());
        player.setBounds (r);
    }
    void visibilityChanged() override { if (isShowing()) list.repaint(); }
private:
    const Lesson* resumeLesson() const
    {
        const auto& last = pluginCourse ? ctx.proc.progress.lastPluginLesson : ctx.proc.progress.lastLesson;
        if (auto* l = course.find (last)) { if (! (ctx.proc.progress.lessons.count (l->id) && ctx.proc.progress.lessons.at (l->id).done)) return l; if (auto* n = nextAfter (l)) return n; return l; }
        for (auto& u : course.units) for (auto& l : u.lessons) if (! (ctx.proc.progress.lessons.count (l.id) && ctx.proc.progress.lessons.at (l.id).done)) return &l;
        return course.units.empty() || course.units[0].lessons.empty() ? nullptr : &course.units[0].lessons[0];
    }
    const Lesson* nextAfter (const Lesson* l) const
    {
        if (l == nullptr) return nullptr;
        bool found = false;
        for (auto& u : course.units) for (auto& x : u.lessons) { if (found) return &x; if (&x == l) found = true; }
        return nullptr;
    }
    void openLesson (const Lesson& l)
    {
        player.setVisible (true);
        player.open (l);
        list.currentId = l.id; list.expandFor (l.id);
        repaint();
    }
    void paintWelcome (Graphics& g, Rectangle<int> r)
    {
        g.setColour (ui::accent); g.setFont (font (13.0f, true));
        g.drawText (pluginCourse ? "GHOST PLUGINS" : "GHOSTTHEORY", r.removeFromTop (20), Justification::centredLeft);
        g.setColour (Colours::white); g.setFont (font (30.0f, true));
        g.drawText (pluginCourse ? "Learn every Ghost plugin, knob by knob" : "Music theory, from your first note to expert", r.removeFromTop (44), Justification::centredLeft);
        r.removeFromTop (8);
        const String text = pluginCourse
            ? "Pick a plugin on the left. Each guide walks through what the plugin is for, the fastest workflow in FL Studio, and what **every control** does, with exact settings to start from.\n\nThe **Sound Design** units teach synthesis inside a real copy of **GhostSynth** built into this tab: the knobs on those pages are live, the keyboard at the bottom plays the patch, and you can save what you make as a GhostSynth preset. The lessons teach **how synthesis works**, not just where GhostSynth's knobs are, and **ANY SYNTH** notes give the other names the same controls go by, so you can make your own sounds on any synth."
            : "The course follows the order of a university theory sequence (fundamentals, diatonic harmony, chromatic harmony, form, jazz and pop, rhythm, post-tonal), with producer moves for FL Studio in every lesson.\n\n**How it makes things stick:** short lessons, a question every couple of minutes (testing yourself beats rereading), everything you hear you can play on the keyboard below, and a **Daily Review** that brings questions back right before you'd forget them (1, 3, 7, 16 and 35 days later). Mixing different topics in review is on purpose: it's harder, and it works better.\n\nPress **CONTINUE**, or pick any lesson on the left. Already know the basics? Jump ahead: nothing is locked.";
        for (auto& para : StringArray::fromLines (text))
        {
            if (para.isEmpty()) { r.removeFromTop (10); continue; }
            const int h = richHeight (para, jmin (r.getWidth(), 760), 16.0f);
            drawRich (g, para, r.removeFromTop (h + 4).withWidth (jmin (r.getWidth(), 760)), 16.0f, ui::textCol);
        }
        r.removeFromTop (20);
        // unit overview
        g.setColour (ui::dimText); g.setFont (font (12.0f, true)); g.drawText ("WHAT'S INSIDE", r.removeFromTop (18), Justification::centredLeft);
        const int cols = 3, cw = jmin (r.getWidth(), 900) / cols;
        int i = 0;
        for (auto& u : course.units)
        {
            auto cell = Rectangle<int> (r.getX() + (i % cols) * cw, r.getY() + (i / cols) * 24, cw - 10, 22);
            if (cell.getBottom() > getHeight() - 10) break;
            g.setColour (levelColour (u.level)); g.fillEllipse (cell.removeFromLeft (14).withSizeKeepingCentre (8, 8).toFloat());
            g.setColour (ui::textCol); g.setFont (font (12.5f));
            g.drawFittedText ((u.id.containsOnly ("0123456789") ? u.id + ". " : String()) + u.title, cell, Justification::centredLeft, 1, 0.7f);
            ++i;
        }
    }
    Ctx& ctx; const Course& course; bool pluginCourse;
    Viewport listVp;
    CourseList list;
    LessonPlayer player;
    TextButton cont;
    const int leftW = 310;
};

// ================================================================================================= practice
struct Drill { String name, skill, desc; std::function<QuizSpec (Random&, int level)> make; };

static QuizSpec spec (String type, String sub, String body, std::map<String, String> args = {}) { QuizSpec s; s.type = type; s.sub = sub; s.spec = body; s.args = args; return s; }

static const std::vector<Drill>& drills()
{
    static const std::vector<Drill> d {
        { "Note names (staff)", "name note", "Read notes on the treble and bass clef.", [] (Random& r, int lv) { return spec ("name", "note", String (r.nextBool() ? "treble" : "bass") + (lv >= 1 ? " ledger" : "") + (lv >= 2 ? " accidentals" : "")); } },
        { "Find the note", "build notes", "Play the note on the keyboard.", [] (Random& r, int lv) { const char* nat[] = { "C", "D", "E", "F", "G", "A", "B" }; const char* acc[] = { "C#", "Eb", "F#", "Ab", "Bb", "Db", "G#", "D#", "Gb", "A#" };
            return spec ("build", "notes", lv == 0 ? nat[r.nextInt (7)] : (r.nextBool() ? nat[r.nextInt (7)] : acc[r.nextInt (10)])); } },
        { "Intervals (written)", "name interval", "Count the letters, then the half steps.", [] (Random&, int lv) { return spec ("name", "interval", "random " + String (lv == 0 ? 6 : lv == 1 ? 10 : 13)); } },
        { "Intervals (ear)", "ear interval", "Hear an interval, name it.", [] (Random&, int lv) {
            return spec ("ear", "interval", lv == 0 ? "M2 M3 P4 P5 P8" : lv == 1 ? "m2 M2 m3 M3 P4 P5 M6 m7 P8" : "m2 M2 m3 M3 P4 A4 P5 m6 M6 m7 M7 P8", { { "dir", lv == 2 ? "mixed" : "up" } }); } },
        { "Intervals together (ear)", "ear interval", "Both notes at once: the harmonic sound of each interval.", [] (Random&, int lv) {
            return spec ("ear", "interval", lv == 0 ? "M3 P4 P5 P8" : lv == 1 ? "m3 M3 P4 P5 M6 m7 P8" : "m2 M2 m3 M3 P4 A4 P5 m6 M6 m7 M7", { { "dir", "harmonic" } }); } },
        { "Spell chords", "spell chord", "Pick the correct spelling.", [] (Random&, int lv) { return spec ("spell", "chord", lv == 0 ? "random \"\" m" : lv == 1 ? "random \"\" m dim aug 7 maj7 m7" : "random 7 maj7 m7 m7b5 dim7 9 maj9 m9 7b9 6 m6"); } },
        { "Play chords", "build chord", "Build the chord on the keyboard.", [] (Random&, int lv) { return spec ("build", "chord", lv == 0 ? "random \"\" m" : lv == 1 ? "random \"\" m dim aug sus4 7" : "random maj7 m7 7 m7b5 dim7 add9"); } },
        { "Chord quality (ear)", "ear chord", "Major, minor, diminished, augmented...", [] (Random&, int lv) { return spec ("ear", "chord", lv == 0 ? "major minor" : lv == 1 ? "major minor dim aug" : "major minor dim aug sus2 sus4"); } },
        { "Seventh chords (ear)", "ear seventh", "The five classic sevenths.", [] (Random&, int lv) { return spec ("ear", "seventh", lv == 0 ? "maj7 7 m7" : lv == 1 ? "maj7 7 m7 m7b5" : "maj7 7 m7 m7b5 dim7 mMaj7"); } },
        { "Spell scales", "spell scale", "Which spelling is right?", [] (Random&, int lv) { return spec ("spell", "scale", lv == 0 ? "random major" : lv == 1 ? (Random::getSystemRandom().nextBool() ? "random natural minor" : "random harmonic minor") : (Random::getSystemRandom().nextBool() ? "random dorian" : "random mixolydian")); } },
        { "Scales (ear)", "ear scale", "Hear a scale, name it.", [] (Random&, int lv) { return spec ("ear", "scale", lv == 0 ? "major \"natural minor\"" : lv == 1 ? "major \"natural minor\" \"harmonic minor\" \"melodic minor\"" : "major dorian phrygian lydian mixolydian \"natural minor\" locrian"); } },
        { "Key signatures", "keysig", "How many sharps or flats?", [] (Random&, int) { QuizSpec s; s.type = "keysig"; s.spec = "random"; return s; } },
        { "Key signature notes", "spell key", "Which sharps or flats, in order?", [] (Random&, int) { return spec ("spell", "key", "random"); } },
        { "Roman numerals", "name roman", "Name the chord's job in the key.", [] (Random& r, int lv) {
            Key k; k.tonic = Note::of (qz::commonRoots()[r.nextInt (12)].toRawUTF8()); k.minor = lv >= 1 && r.nextBool();
            const auto nums = diatonicNumerals (k.minor, lv == 2);
            Chord c; parseRoman (nums[r.nextInt (nums.size())], k, c);
            return spec ("name", "roman", c.symbol(), { { "key", k.name() } }); } },
        { "Progressions (ear)", "ear progression", "Hear the chords move.", [] (Random&, int lv) {
            return spec ("ear", "progression", lv == 0 ? "I-IV-V-I | I-V-vi-IV | I-vi-IV-V" : lv == 1 ? "I-IV-V-I | I-V-vi-IV | I-vi-IV-V | vi-IV-I-V | ii-V-I | I-IV-I-V" : "i-VI-III-VII | i-iv-V-i | i-VII-VI-V | I-bVII-IV-I | ii7-V7-Imaj7 | I-iii-IV-iv"); } },
        { "Cadences (ear)", "ear cadence", "How does the phrase end?", [] (Random&, int lv) { return spec ("ear", "cadence", lv == 0 ? "PAC HC" : lv == 1 ? "PAC HC deceptive plagal" : "PAC IAC HC deceptive plagal"); } },
        { "Rhythm (tap)", "tap", "Tap the rhythm back in time.", [] (Random& r, int lv) {
            static const char* easy[] = { "q q q q", "h q q", "q q h", "q e e q q", "e e q e e q", "h h" };
            static const char* med[] = { "q. e q q", "e e e e q q", "q e e e e q", "q rq e e q", "s s s s q q q", "e q e q q" };
            static const char* hard[] = { "e q e q. e", "s s e q q. e", "e. s e. s q q", "q3 q3 q3 q q", "e e3 e3 e3 q q", "rs s s s q q. e" };
            QuizSpec s; s.type = "tap"; s.spec = lv == 0 ? easy[r.nextInt (6)] : lv == 1 ? med[r.nextInt (6)] : hard[r.nextInt (6)]; s.args["bpm"] = lv == 2 ? "75" : "85"; return s; } },
        { "Melody playback", "playback", "Hear a melody, play it back.", [] (Random& r, int lv) {
            QuizSpec s; s.type = "playback"; s.spec = "random"; s.args["len"] = String (3 + lv * 2);
            s.args["key"] = lv == 0 ? "C" : qz::commonRoots()[r.nextInt (12)]; return s; } },
    };
    return d;
}

class PracticeTab : public Component, private ListBoxModel
{
public:
    explicit PracticeTab (Ctx& c) : ctx (c)
    {
        list.setModel (this); list.setRowHeight (46); list.setColour (ListBox::backgroundColourId, ui::panel);
        addAndMakeVisible (list);
        for (int i = 0; i < 3; ++i)
        {
            auto* b = levels.add (new TextButton (StringArray { "EASY", "MEDIUM", "HARD" }[i]));
            b->setClickingTogglesState (true); b->setRadioGroupId (77);
            b->onClick = [this, i] { level = i; newQuestion(); };
            addAndMakeVisible (b);
        }
        levels[0]->setToggleState (true, dontSendNotification);
        nextBtn.setButtonText ("NEXT QUESTION >"); nextBtn.onClick = [this] { newQuestion(); };
        nextBtn.setColour (TextButton::buttonColourId, ui::accent);
        addAndMakeVisible (nextBtn);
        list.selectRow (0);
    }
    int getNumRows() override { return (int) drills().size() + 1; }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool sel) override
    {
        auto r = Rectangle<int> (0, 0, w, h).reduced (6, 2);
        if (sel) { g.setColour (ui::accent.withAlpha (0.25f)); g.fillRoundedRectangle (r.toFloat(), 7); }
        if (row == 0)
        {
            const int due = (int) ctx.proc.progress.due (ctx.day(), 999).size();
            g.setColour (ui::warm); g.setFont (font (14.0f, true)); g.drawText ("Daily Review", r.reduced (10, 0).withTrimmedBottom (h / 2 - 4), Justification::bottomLeft);
            g.setColour (ui::dimText); g.setFont (font (11.5f)); g.drawText (due > 0 ? String (due) + " due today (spaced repetition)" : "Nothing due. Finish lessons to add cards.", r.reduced (10, 0).withTrimmedTop (h / 2), Justification::topLeft);
            return;
        }
        const auto& d = drills()[(size_t) row - 1];
        g.setColour (Colours::white); g.setFont (font (14.0f, true)); g.drawText (d.name, r.reduced (10, 0).withTrimmedBottom (h / 2 - 4), Justification::bottomLeft);
        auto it = ctx.proc.progress.skills.find (d.skill);
        String stat = d.desc;
        if (it != ctx.proc.progress.skills.end() && it->second.second > 0) stat = String (roundToInt (100.0 * it->second.first / it->second.second)) + "% of " + String (it->second.second) + "   " + d.desc;
        g.setColour (ui::dimText); g.setFont (font (11.5f)); g.drawFittedText (stat, r.reduced (10, 0).withTrimmedTop (h / 2), Justification::topLeft, 1, 0.8f);
    }
    void selectedRowsChanged (int) override { session = 0; sessionRight = 0; streak = 0; reviewQueue.clear(); newQuestion(); }
    void paint (Graphics& g) override
    {
        auto right = getLocalBounds().withTrimmedLeft (leftW).reduced (24, 16);
        auto h = right.removeFromTop (60);
        g.setColour (ui::accent); g.setFont (font (12.0f, true));
        const int row = list.getSelectedRow();
        g.drawText (row <= 0 ? "DAILY REVIEW" : "DRILL", h.removeFromTop (18), Justification::centredLeft);
        g.setColour (Colours::white); g.setFont (font (24.0f, true));
        g.drawText (row <= 0 ? "Review what you've learned" : drills()[(size_t) row - 1].name, h.removeFromTop (32), Justification::centredLeft);
        g.setColour (ui::dimText); g.setFont (font (13.0f));
        g.drawText ("This session: " + String (sessionRight) + " / " + String (session) + "   streak " + String (streak) + (bestStreak > 1 ? "  (best " + String (bestStreak) + ")" : String()),
                    getLocalBounds().withTrimmedLeft (leftW).reduced (24, 16).removeFromBottom (40), Justification::centredLeft);
        if (quiz == nullptr && message.isNotEmpty())
        {
            g.setColour (ui::textCol); g.setFont (font (16.0f));
            g.drawFittedText (message, right.withHeight (120), Justification::topLeft, 5);
        }
    }
    void resized() override
    {
        auto r = getLocalBounds();
        list.setBounds (r.removeFromLeft (leftW).reduced (0, 6));
        auto right = r.reduced (24, 16);
        auto top = right.removeFromTop (60);
        auto lv = top.removeFromRight (270).withTrimmedTop (20).withHeight (30);
        for (auto* b : levels) b->setBounds (lv.removeFromLeft (88).reduced (2, 0));
        auto foot = right.removeFromBottom (40);
        nextBtn.setBounds (foot.removeFromRight (190).reduced (0, 4));
        right.removeFromTop (10);
        if (quiz) quiz->setBounds (right.withHeight (jmin (right.getHeight(), quiz->heightFor (right.getWidth()))));
    }
private:
    void newQuestion()
    {
        quiz.reset(); message.clear();
        const int row = list.getSelectedRow();
        QuizSpec s; String cardKey, skill;
        if (row <= 0)
        {
            if (reviewQueue.empty()) reviewQueue = ctx.proc.progress.due (ctx.day(), 20);
            // find the next card that still exists
            while (! reviewQueue.empty())
            {
                cardKey = reviewQueue.front(); reviewQueue.erase (reviewQueue.begin());
                if (findCard (cardKey, s)) break;
                cardKey.clear();
            }
            if (cardKey.isEmpty()) { message = session > 0 ? "Review done for today. Come back tomorrow: the spacing is what makes it stick." : "Nothing to review yet. Finish a lesson in LEARN and its questions show up here on a schedule (1, 3, 7, 16, 35 days)."; repaint(); return; }
            skill = s.type + (s.sub.isNotEmpty() ? " " + s.sub : String());
        }
        else { s = drills()[(size_t) row - 1].make (ctx.rnd, level); skill = drills()[(size_t) row - 1].skill; }
        auto question = qz::make (s, ctx.rnd);
        if (! question.valid) { message = "Couldn't make that question; press NEXT."; repaint(); return; }
        quiz = std::make_unique<QuizPanel> (ctx, question, cardKey, skill);
        quiz->onResolved = [this] (bool first) { ++session; if (first) { ++sessionRight; ++streak; bestStreak = jmax (bestStreak, streak); } else streak = 0; list.repaintRow (list.getSelectedRow()); repaint(); };
        addAndMakeVisible (*quiz);
        resized();
        quiz->activate();
        repaint();
    }
    bool findCard (const String& key, QuizSpec& out) const
    {
        const auto id = key.upToFirstOccurrenceOf ("#", false, false);
        const auto pq = key.fromFirstOccurrenceOf ("#", false, false);
        const int p = pq.upToFirstOccurrenceOf (".", false, false).getIntValue(), qi = pq.fromFirstOccurrenceOf (".", false, false).getIntValue();
        for (auto* c : { &ctx.proc.theory, &ctx.proc.plugins })
            if (auto* l = c->find (id))
                if (isPositiveAndBelow (p, (int) l->pages.size()) && isPositiveAndBelow (qi, (int) l->pages[(size_t) p].quizzes.size())) { out = l->pages[(size_t) p].quizzes[(size_t) qi]; return true; }
        return false;
    }
    Ctx& ctx;
    ListBox list;
    OwnedArray<TextButton> levels;
    TextButton nextBtn;
    std::unique_ptr<QuizPanel> quiz;
    std::vector<String> reviewQueue;
    String message;
    int level = 0, session = 0, sessionRight = 0, streak = 0, bestStreak = 0;
    const int leftW = 300;
};

// ================================================================================================= tools
class ToolsTab : public Component, private Timer
{
public:
    explicit ToolsTab (Ctx& c) : ctx (c), keysView (c, 48, 84, false), circle (c)
    {
        static const char* roots[] = { "C", "C#", "Db", "D", "Eb", "E", "F", "F#", "Gb", "G", "Ab", "A", "Bb", "B" };
        for (int i = 0; i < 14; ++i) rootBox.addItem (roots[i], i + 1);
        rootBox.setSelectedId (1, dontSendNotification);
        int id = 1; for (auto& s : scaleTypes()) scaleBox.addItem (String (s.name).substring (0, 1).toUpperCase() + String (s.name).substring (1), id++);
        scaleBox.setSelectedId (2, dontSendNotification);
        rootBox.onChange = scaleBox.onChange = [this] { rebuild(); };
        sevenths.setButtonText ("7th chords"); sevenths.onClick = [this] { rebuild(); };
        playScale.setButtonText ("PLAY SCALE"); playScale.onClick = [this] { ctx.playSteps (scaleSteps, std::vector<double> (scaleSteps.size(), 0.5), 120); };
        for (auto* comp : std::initializer_list<Component*> { &rootBox, &scaleBox, &sevenths, &playScale, &keysView, &chips, &circle, &dragScale, &dragChords }) addAndMakeVisible (comp);
        chips.onClick = [this] (int i) { ctx.playSteps ({ chips.voicings[(size_t) i] }, { 2 }, 90); };
        keysView.onKey = [this] (int m) { ctx.playSteps ({ { m } }, { 1 }, 90); };
        dragScale.makeFile = [this] { return writeMidi (rootBox.getText() + " " + scaleBox.getText() + " scale", scaleSteps, std::vector<double> (scaleSteps.size(), 0.5), 120); };
        dragChords.makeFile = [this] { std::vector<double> b (chips.voicings.size(), 4.0); return writeMidi (rootBox.getText() + " " + scaleBox.getText() + " chords", chips.voicings, b, 90); };
        circle.onKey = [this] (const Key& k)
        {
            static const char* roots2[] = { "C", "C#", "Db", "D", "Eb", "E", "F", "F#", "Gb", "G", "Ab", "A", "Bb", "B" };
            for (int i = 0; i < 14; ++i) if (k.tonic.name() == roots2[i]) rootBox.setSelectedId (i + 1, dontSendNotification);
            scaleBox.setSelectedId (k.minor ? 2 : 1, dontSendNotification);
            rebuild();
        };
        rebuild();
        startTimerHz (15);
    }
    void visibilityChanged() override
    {
        if (isShowing()) ctx.claimKeys (this, [this] (int, bool, double) {});
        else ctx.releaseKeys (this);
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().reduced (20, 14);
        auto left = r.removeFromLeft (r.getWidth() - 400);
        g.setColour (ui::accent); g.setFont (font (12.0f, true)); g.drawText ("SCALE + CHORD EXPLORER", left.removeFromTop (18), Justification::centredLeft);
        left.removeFromTop (44);
        // notes with degrees
        auto row = left.removeFromTop (56);
        const int n = (int) notes.size();
        for (int i = 0; i < n; ++i)
        {
            auto cell = row.withWidth (row.getWidth() / jmax (1, n)).withX (row.getX() + i * (row.getWidth() / jmax (1, n))).reduced (3, 0);
            g.setColour (ui::panelHi); g.fillRoundedRectangle (cell.toFloat(), 7);
            g.setColour (i == 0 ? ui::warm : Colours::white); g.setFont (font (18.0f, true));
            g.drawText (notes[(size_t) i].name (false, true), cell.withTrimmedBottom (20), Justification::centred);
            g.setColour (teal); g.setFont (font (11.0f, true));
            g.drawText (degreeText[(size_t) i], cell.withTrimmedTop (32), Justification::centred);
        }
        left.removeFromTop (8 + 110 + 10);
        g.setColour (ui::dimText); g.setFont (font (12.0f, true));
        g.drawText (n == 7 ? "CHORDS IN THIS SCALE (click to hear)" : "Chords are listed for 7-note scales.", left.removeFromTop (18), Justification::centredLeft);
        left.removeFromTop (74);
        g.setColour (ui::dimText); g.setFont (font (12.0f, true)); g.drawText ("CHORD FINDER", left.removeFromTop (20), Justification::centredLeft);
        g.setColour (Colours::white); g.setFont (font (22.0f, true));
        g.drawText (finder.isNotEmpty() ? finder : String ("Hold notes on the keyboard below..."), left.removeFromTop (34), Justification::centredLeft);
        g.setColour (ui::dimText); g.setFont (font (13.0f));
        g.drawText (finderNotes, left.removeFromTop (20), Justification::centredLeft);
        g.setColour (ui::accent); g.setFont (font (12.0f, true));
        g.drawText ("CIRCLE OF FIFTHS", r.removeFromTop (18).withTrimmedLeft (20), Justification::centredLeft);
        g.setColour (ui::dimText); g.setFont (font (12.0f));
        g.drawFittedText (keyInfo, r.removeFromBottom (60).withTrimmedLeft (20), Justification::topLeft, 3);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (20, 14);
        auto right = r.removeFromRight (400);
        circle.setBounds (right.withTrimmedTop (24).withTrimmedBottom (64).reduced (10));
        auto left = r;
        left.removeFromTop (22);
        auto ctl = left.removeFromTop (34);
        rootBox.setBounds (ctl.removeFromLeft (80)); ctl.removeFromLeft (8);
        scaleBox.setBounds (ctl.removeFromLeft (200)); ctl.removeFromLeft (8);
        playScale.setBounds (ctl.removeFromLeft (110)); ctl.removeFromLeft (8);
        dragScale.setBounds (ctl.removeFromLeft (130));
        left.removeFromTop (8 + 56 + 8);
        keysView.setBounds (left.removeFromTop (110));
        left.removeFromTop (10);
        auto chordHead = left.removeFromTop (18);
        sevenths.setBounds (chordHead.removeFromRight (230).removeFromLeft (100).withHeight (20));
        dragChords.setBounds (Rectangle<int> (chordHead.getRight() + 110, chordHead.getY() - 6, 120, 28));
        chips.setBounds (left.removeFromTop (66));
    }
private:
    void rebuild()
    {
        Note tonic; Note::parse (rootBox.getText(), tonic); tonic.oct = 4;
        const auto& st = scaleTypes()[(size_t) jmax (0, scaleBox.getSelectedId() - 1)];
        notes = scale (tonic, st);
        degreeText.clear();
        for (size_t i = 0; i < notes.size(); ++i) degreeText.push_back (Interval::between (tonic, notes[i]).shortName());
        keysView.marks.clear(); keysView.labels.clear();
        scaleSteps.clear();
        for (size_t i = 0; i < notes.size(); ++i) { keysView.marks[notes[i].midi()] = i == 0 ? ui::warm : ui::accent2; keysView.labels[notes[i].midi()] = notes[i].name (false, true); scaleSteps.push_back ({ notes[i].midi() }); }
        scaleSteps.push_back ({ tonic.midi() + 12 });
        keysView.marks[tonic.midi() + 12] = ui::warm; keysView.labels[tonic.midi() + 12] = tonic.name (false, true);
        keysView.setRange (48, 84);
        // chords: stack thirds inside the scale
        chips.chords.clear(); chips.voicings.clear();
        if (notes.size() == 7)
        {
            static const char* romans[7] = { "I", "II", "III", "IV", "V", "VI", "VII" };
            std::vector<int> prev;
            for (int d = 0; d < 7; ++d)
            {
                std::vector<int> ms;
                for (int k = 0; k < (sevenths.getToggleState() ? 4 : 3); ++k)
                {
                    auto nn = notes[(size_t) ((d + 2 * k) % 7)];
                    int m = nn.midi() + 12 * ((d + 2 * k) / 7);
                    ms.push_back (m);
                }
                Chord ch;
                if (Chord::identify (ms, ch))
                {
                    ch.root = notes[(size_t) d];
                    String suf = ch.type->suffix;
                    String rn = romans[d];
                    const bool minorish = suf.startsWith ("m") && ! suf.startsWith ("maj");
                    const bool dimish = suf == "dim" || suf == "m7b5" || suf == "dim7";
                    if (minorish || dimish) rn = rn.toLowerCase();
                    // accidentals vs major
                    // minor scales use minor-key numerals (III, VI, VII); modes are numbered against major (bVII, bII...)
                    const int iv = Interval::between (tonic, notes[(size_t) d]).semis;
                    static const int majSemis[7] = { 0, 2, 4, 5, 7, 9, 11 };
                    const bool minorKey = String (st.name).contains ("minor");
                    if (! minorKey) { if (iv < majSemis[d]) rn = "b" + rn; else if (iv > majSemis[d]) rn = "#" + rn; }
                    if (suf == "dim") rn << String (CharPointer_UTF8 ("\xc2\xb0"));
                    else if (suf == "aug") rn << "+";
                    else if (suf == "m7b5") rn << String (CharPointer_UTF8 ("\xc3\xb8" "7"));
                    else if (suf == "dim7") rn << String (CharPointer_UTF8 ("\xc2\xb0" "7"));
                    else if (suf == "maj7") rn << "maj7";
                    else if (suf == "7" || suf == "m7") rn << "7";
                    else if (suf == "mMaj7") rn << "(maj7)";
                    else if (suf == "maj7#5") rn << "+maj7";
                    ch.label = rn;
                    auto v = voiceLead (ch, prev); prev = std::vector<int> (v.begin() + 1, v.end());
                    chips.chords.push_back (ch); chips.voicings.push_back (v);
                }
            }
        }
        chips.repaint();
        Key k { tonic, String (st.name) == "natural minor" };
        keyInfo = (String (st.name) == "major" || String (st.name) == "natural minor")
                ? k.name (true) + ": " + (k.signature().empty() ? String ("no sharps or flats") : String ((int) k.signature().size()) + (k.fifths() > 0 ? " sharps" : " flats") + " (" + qz::noteList (k.signature()) + ")") + ".  Relative " + (k.minor ? "major" : "minor") + ": " + k.relative().name (true) + ".  Parallel: " + k.parallel().name (true) + "."
                : String ("Modes and other scales borrow a key signature: ") + tonic.name (false, true) + " " + st.name + " has the notes " + qz::noteList (notes) + ".";
        repaint();
    }
    void timerCallback() override
    {
        std::vector<int> held; for (int m = 0; m < 128; ++m) if (ctx.proc.keyboard.isNoteOnForChannels (0xffff, m)) held.push_back (m);
        String f, fn;
        if (held.size() >= 2)
        {
            Chord c;
            if (Chord::identify (held, c)) f = c.symbol (true) + "   (" + c.type->name + ")";
            else f = "No standard chord name";
        }
        else if (held.size() == 1) f = ctx.midiName (held[0]);
        StringArray names; for (int m : held) names.add (ctx.midiName (m));
        fn = names.joinIntoString ("  ");
        if (held.size() == 2) fn << "   =  " << Interval::between (Note::fromMidi (held[0]), Note::fromMidi (held[1])).longName() << " (" << (held[1] - held[0]) << " half steps)";
        if (f != finder || fn != finderNotes) { finder = f; finderNotes = fn; repaint(); }
    }
    Ctx& ctx;
    ComboBox rootBox, scaleBox;
    ToggleButton sevenths;
    TextButton playScale;
    PianoKeys keysView;
    ChordChips chips { ctx };
    CircleView circle;
    ui::DragOut dragScale { "DRAG SCALE", ui::accent }, dragChords { "DRAG CHORDS", ui::accent };
    std::vector<Note> notes; std::vector<String> degreeText; std::vector<std::vector<int>> scaleSteps;
    String finder, finderNotes, keyInfo;
};

// ================================================================================================= progress
class ProgressTab : public Component
{
public:
    explicit ProgressTab (Ctx& c) : ctx (c)
    {
        flNames.setButtonText ("FL Studio octave names (middle C = C5)");
        flNames.setToggleState (ctx.proc.progress.flNames, dontSendNotification);
        flNames.onClick = [this] { ctx.proc.progress.flNames = flNames.getToggleState(); ctx.proc.saveProgress(); if (ctx.progressChanged) ctx.progressChanged(); getTopLevelComponent()->repaint(); };
        volume.setSliderStyle (Slider::LinearHorizontal); volume.setRange (0, 1); volume.setValue (ctx.proc.progress.volume, dontSendNotification);
        volume.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        volume.onValueChange = [this] { ctx.proc.progress.volume = (float) volume.getValue(); ::gthSetVolume ((float) volume.getValue()); };
        reset.setButtonText ("RESET PROGRESS");
        reset.onClick = [this]
        {
            if (! armed) { armed = true; reset.setButtonText ("CLICK AGAIN TO ERASE EVERYTHING"); return; }
            const bool fl = ctx.proc.progress.flNames; const float v = ctx.proc.progress.volume;
            ctx.proc.progress = {}; ctx.proc.progress.flNames = fl; ctx.proc.progress.volume = v; ctx.proc.saveProgress();
            armed = false; reset.setButtonText ("RESET PROGRESS");
            if (ctx.progressChanged) ctx.progressChanged();
            repaint();
        };
        review.setButtonText ("START DAILY REVIEW"); review.setColour (TextButton::buttonColourId, ui::accent);
        review.onClick = [this] { if (ctx.showTab) ctx.showTab (1); };
        for (auto* comp : std::initializer_list<Component*> { &flNames, &volume, &reset, &review }) addAndMakeVisible (comp);
    }
    void visibilityChanged() override { if (isShowing()) repaint(); }
    void paint (Graphics& g) override
    {
        auto& p = ctx.proc.progress;
        auto r = getLocalBounds().reduced (30, 20);
        auto top = r.removeFromTop (120);
        // rank card
        auto card = top.removeFromLeft (top.getWidth() / 2 - 10);
        ui::panelBox (g, card);
        auto in = card.reduced (20, 14);
        g.setColour (ui::accent); g.setFont (font (12.0f, true)); g.drawText ("RANK", in.removeFromTop (16), Justification::centredLeft);
        g.setColour (Colours::white); g.setFont (font (30.0f, true)); g.drawText (p.rankName(), in.removeFromTop (40), Justification::centredLeft);
        g.setColour (ui::dimText); g.setFont (font (13.0f));
        g.drawText (String (p.xp) + " XP" + (p.rankIndex() + 1 < (int) ranks().size() ? "   (next rank at " + String (p.nextRankXp()) + ")" : String()), in.removeFromTop (20), Justification::centredLeft);
        auto bar = in.removeFromTop (12).toFloat();
        g.setColour (ui::panelHi); g.fillRoundedRectangle (bar, 5);
        g.setColour (ui::accent); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * p.rankProgress()), 5);
        top.removeFromLeft (20);
        ui::panelBox (g, top);
        in = top.reduced (20, 14);
        g.setColour (ui::warm); g.setFont (font (12.0f, true)); g.drawText ("STREAK", in.removeFromTop (16), Justification::centredLeft);
        g.setColour (Colours::white); g.setFont (font (30.0f, true)); g.drawText (String (p.streakNow (ctx.day())) + (p.streakNow (ctx.day()) == 1 ? " day" : " days"), in.removeFromTop (40), Justification::centredLeft);
        g.setColour (ui::dimText); g.setFont (font (13.0f));
        g.drawText ("Best: " + String (p.bestStreak) + "   Answers: " + String (p.correct) + " right of " + String (p.answered), in.removeFromTop (20), Justification::centredLeft);
        g.drawText (String ((int) p.due (ctx.day(), 999).size()) + " review cards due today", in.removeFromTop (20), Justification::centredLeft);
        r.removeFromTop (20);
        // units
        auto cols = r.removeFromTop (r.getHeight() - 110);
        auto colA = cols.removeFromLeft (cols.getWidth() / 2 - 10); cols.removeFromLeft (20);
        paintCourse (g, ctx.proc.theory, colA);
        paintSkills (g, cols);
        g.setColour (ui::dimText); g.setFont (font (12.0f, true));
        g.drawText ("SETTINGS", r.removeFromTop (20), Justification::centredLeft);
        g.drawText ("Sound volume", r.removeFromTop (30).withTrimmedLeft (440), Justification::centredLeft);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (30, 20);
        auto bottom = r.removeFromBottom (90).withTrimmedTop (20);
        auto row = bottom.removeFromTop (30);
        flNames.setBounds (row.removeFromLeft (330));
        row.removeFromLeft (110);
        volume.setBounds (row.removeFromLeft (200));
        reset.setBounds (row.removeFromRight (270));
        review.setBounds (getLocalBounds().reduced (30, 20).removeFromTop (120).removeFromRight (190).withTrimmedTop (76).withTrimmedBottom (8).translated (-14, 0));
    }
private:
    void paintCourse (Graphics& g, const Course& c, Rectangle<int> r)
    {
        g.setColour (ui::accent); g.setFont (font (12.0f, true)); g.drawText ("THEORY UNITS", r.removeFromTop (20), Justification::centredLeft);
        const int rowH = jmax (14, jmin (22, r.getHeight() / jmax (1, (int) c.units.size())));
        for (auto& u : c.units)
        {
            auto row = r.removeFromTop (rowH);
            int done = 0; for (auto& l : u.lessons) if (ctx.proc.progress.lessons.count (l.id) && ctx.proc.progress.lessons.at (l.id).done) ++done;
            g.setColour (ui::textCol); g.setFont (font (11.5f));
            g.drawFittedText (u.id + ". " + u.title, row.removeFromLeft (row.getWidth() * 55 / 100), Justification::centredLeft, 1, 0.7f);
            auto bar = row.reduced (4, rowH / 2 - 4).toFloat();
            g.setColour (ui::panelHi); g.fillRoundedRectangle (bar, 3);
            g.setColour (levelColour (u.level)); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) done / (float) jmax (1, (int) u.lessons.size())), 3);
        }
    }
    void paintSkills (Graphics& g, Rectangle<int> r)
    {
        g.setColour (ui::accent); g.setFont (font (12.0f, true)); g.drawText ("SKILLS (first-try accuracy)", r.removeFromTop (20), Justification::centredLeft);
        std::vector<std::pair<String, std::pair<int, int>>> v (ctx.proc.progress.skills.begin(), ctx.proc.progress.skills.end());
        std::sort (v.begin(), v.end(), [] (auto& a, auto& b) { return a.second.second > b.second.second; });
        if (v.empty()) { g.setColour (ui::dimText); g.setFont (font (13.0f)); g.drawText ("Answer some questions and your strong and weak spots show up here.", r.removeFromTop (20), Justification::centredLeft); return; }
        for (auto& [k, s] : v)
        {
            if (r.getHeight() < 20) break;
            auto row = r.removeFromTop (20);
            const float pct = s.second > 0 ? (float) s.first / (float) s.second : 0.0f;
            g.setColour (ui::textCol); g.setFont (font (11.5f));
            g.drawText (k, row.removeFromLeft (170), Justification::centredLeft);
            g.drawText (String (roundToInt (pct * 100)) + "%  (" + String (s.second) + ")", row.removeFromRight (90), Justification::centredRight);
            auto bar = row.reduced (4, 6).toFloat();
            g.setColour (ui::panelHi); g.fillRoundedRectangle (bar, 3);
            g.setColour (pct >= 0.8f ? okGreen : pct >= 0.6f ? ui::warm : red); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * pct), 3);
        }
    }
    Ctx& ctx;
    ToggleButton flNames; Slider volume; TextButton reset, review;
    bool armed = false;
};

// ================================================================================================= keyboard bar
class KeyboardBar : public Component, private Timer
{
public:
    explicit KeyboardBar (Ctx& c) : ctx (c), keysView (c, 36, 96, true)
    {
        addAndMakeVisible (keysView);
        tap.setButtonText ("TAP"); tap.onClick = [this] { if (ctx.tapTarget) ctx.tapTarget (Time::getMillisecondCounterHiRes() * 0.001); };
        addAndMakeVisible (tap);
        startTimerHz (10);
    }
    void paint (Graphics& g) override
    {
        g.setColour (ui::panel); g.fillRect (getLocalBounds());
        g.setColour (ui::line); g.drawHorizontalLine (0, 0.0f, (float) getWidth());
        auto info = getLocalBounds().removeFromLeft (150).reduced (12, 10);
        const bool lab = ctx.proc.labActive.load();
        g.setColour (lab ? ui::pink : ui::accent2); g.setFont (font (11.0f, true));
        g.drawText (lab ? "PLAYING: GHOSTSYNTH LAB" : "PLAYING: PIANO", info.removeFromTop (16), Justification::centredLeft);
        g.setColour (ui::dimText); g.setFont (font (10.5f));
        g.drawFittedText (ctx.proc.progress.flNames ? "Middle C = C5 (FL Studio names)" : "Middle C = C4 (FL Studio calls it C5)", info.removeFromTop (30), Justification::topLeft, 2);
        g.drawFittedText (ctx.keysOwner != nullptr ? "A question is listening to the keys" : "Your MIDI keyboard works here too", info.removeFromTop (30), Justification::topLeft, 2);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (0, 6);
        r.removeFromLeft (150);
        tap.setBounds (r.removeFromRight (90).reduced (8, 10));
        keysView.setBounds (r.reduced (4, 0));
    }
private:
    void timerCallback() override
    {
        tap.setEnabled (ctx.tapTarget != nullptr);
        repaint (getLocalBounds().removeFromLeft (150));
    }
    Ctx& ctx;
    PianoKeys keysView;
    TextButton tap;
};

// ================================================================================================= factories
std::unique_ptr<Component> makeCourseTab (Ctx& c, const Course& co, bool plug) { return std::make_unique<CourseTab> (c, co, plug); }
std::unique_ptr<Component> makePracticeTab (Ctx& c) { return std::make_unique<PracticeTab> (c); }
std::unique_ptr<Component> makeToolsTab (Ctx& c) { return std::make_unique<ToolsTab> (c); }
std::unique_ptr<Component> makeProgressTab (Ctx& c) { return std::make_unique<ProgressTab> (c); }
std::unique_ptr<Component> makeKeyboardBar (Ctx& c) { return std::make_unique<KeyboardBar> (c); }
} // namespace gth
