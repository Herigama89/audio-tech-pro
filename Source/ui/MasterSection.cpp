#include "MasterSection.h"
#include "MasterTap.h"
#include "Mixer.h"
#include "Theme.h"
#include "../model/Identifiers.h"

namespace riff
{
namespace
{
    constexpr int keysHeight = 30, footHeight = 178, titleHeight = 20;
    const char* const partNames[] { "Scope", "Bus Comp", "MultiMeter", "LUFS" };
    const char* const partTitles[] { "Stereo Scope", "Bus Compressor", "MultiMeter", "Loudness" };

    juce::Colour boxFill()   { return theme::slotDark; }
    juce::Colour boxEdge()   { return theme::outline; }
    juce::String dbText (float db, int places = 1) { return db <= -99.0f ? juce::String (juce::CharPointer_UTF8 ("-\xe2\x88\x9e")) : juce::String (db, places); }

    void drawBox (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (boxFill());
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (boxEdge());
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
    }

    void drawReadout (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, juce::Colour colour)
    {
        g.setColour (theme::lcd);
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (boxEdge());
        g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.0f);
        g.setColour (colour);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::plain));
        g.drawText (text, r.reduced (4.0f, 0.0f), juce::Justification::centredRight, false);
    }
}

//==============================================================================
/** The show / hide keys along the top: lit (a teal line under) when that part shows. */
struct MasterSection::Keys final : public juce::Component
{
    explicit Keys (MasterSection& o) : owner (o) {}
    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().reduced (6, 5).toFloat();
        const auto w = area.getWidth() / (float) partCount;
        for (int i = 0; i < partCount; ++i)
        {
            const auto r = area.removeFromLeft (w).reduced (1.5f, 0.0f);
            const bool on = owner.shows ((Part) i);
            g.setColour (on ? theme::panel.brighter (0.18f) : theme::slotDark);
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (theme::stripEdge);
            g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
            if (on)
            {
                g.setColour (theme::accent);
                g.fillRect (r.withTop (r.getBottom() - 2.0f).reduced (3.0f, 0.0f));
            }
            g.setColour (on ? theme::text : theme::dimText);
            g.setFont (juce::FontOptions (10.0f));
            g.drawFittedText (partNames[i], r.toNearestInt(), juce::Justification::centred, 1, 0.8f);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto w = (float) (getWidth() - 12) / (float) partCount;
        const auto i = juce::jlimit (0, partCount - 1, (int) (((float) e.x - 6.0f) / w));
        owner.setShown ((Part) i, ! owner.shows ((Part) i));
    }
    MasterSection& owner;
};

//==============================================================================
/** The stereo image: each sample pair a dot (mid up, side across), fading. */
struct MasterSection::ScopeView final : public juce::Component
{
    static constexpr int height = 196;
    void take (const float* l, const float* r, int n)
    {
        for (int i = 0; i < n; i += 2)
        {
            points[(size_t) pos] = { (r[i] - l[i]) * 0.7071f, (l[i] + r[i]) * 0.7071f };
            pos = (pos + 1) % (int) points.size();
        }
        if (n > 0) repaint();
    }
    void paint (juce::Graphics& g) override
    {
        const auto box = getLocalBounds().toFloat().reduced (1.0f);
        drawBox (g, box);
        const auto c = box.getCentre();
        const auto radius = juce::jmin (box.getWidth(), box.getHeight()) * 0.46f;
        g.setColour (theme::accent.withAlpha (0.35f));
        g.drawLine (box.getX() + 6, box.getY() + 6, box.getRight() - 6, box.getBottom() - 6, 1.0f);
        g.drawLine (box.getRight() - 6, box.getY() + 6, box.getX() + 6, box.getBottom() - 6, 1.0f);
        g.drawLine (c.x, box.getY() + 6, c.x, box.getBottom() - 6, 1.0f);
        g.drawLine (box.getX() + 6, c.y, box.getRight() - 6, c.y, 1.0f);
        g.setColour (theme::accent.withAlpha (0.15f));
        for (auto f : { 0.33f, 0.66f, 1.0f })
            g.drawEllipse (juce::Rectangle<float> (radius * 2.0f * f, radius * 2.0f * f).withCentre (c), 1.0f);
        // (the louder, the bigger: scaled so a full-scale mono signal reaches the edge)
        g.setColour (theme::accent.brighter (0.4f).withAlpha (0.7f));
        for (const auto& p : points)
        {
            const auto x = c.x + juce::jlimit (-1.0f, 1.0f, p.x) * radius, y = c.y - juce::jlimit (-1.0f, 1.0f, p.y) * radius;
            g.fillRect (x - 0.6f, y - 0.6f, 1.2f, 1.2f);
        }
        g.setColour (theme::dimText);
        g.setFont (juce::FontOptions (9.0f));
        g.drawText ("L", juce::Rectangle<float> (box.getX() + 8, box.getY() + 6, 12, 12), juce::Justification::centredLeft);
        g.drawText ("R", juce::Rectangle<float> (box.getRight() - 20, box.getY() + 6, 12, 12), juce::Justification::centredRight);
        g.drawText ("M", juce::Rectangle<float> (c.x + 4, box.getY() + 4, 12, 12), juce::Justification::centredLeft);
    }
    std::vector<juce::Point<float>> points = std::vector<juce::Point<float>> (1024);
    int pos = 0;
};

//==============================================================================
/** A small MultiMeter: the spectrum (third-octave bars), the correlation, and the peak and RMS of each side. */
struct MasterSection::MeterView final : public juce::Component
{
    static constexpr int height = 196, fftOrder = 11, fftSize = 1 << fftOrder, bandCount = 30;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> history = std::vector<float> (fftSize, 0.0f), work = std::vector<float> (fftSize * 2, 0.0f);
    int historyPos = 0;
    float bands[bandCount] {};
    float peak[2] { -100.0f, -100.0f }, rms[2] { -100.0f, -100.0f }, correlation = 1.0f;
    double rate = 48000.0;

    MeterView() { std::fill (std::begin (bands), std::end (bands), -100.0f); }

    void take (const float* l, const float* r, int n, double sampleRate, double seconds)
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        const auto fall = (float) (24.0 * seconds);
        double sq[2] {}, lr = 0.0;
        float pk[2] {};
        for (int i = 0; i < n; ++i)
        {
            history[(size_t) historyPos] = 0.5f * (l[i] + r[i]);
            historyPos = (historyPos + 1) % fftSize;
            pk[0] = juce::jmax (pk[0], std::abs (l[i]));
            pk[1] = juce::jmax (pk[1], std::abs (r[i]));
            sq[0] += (double) l[i] * l[i];
            sq[1] += (double) r[i] * r[i];
            lr += (double) l[i] * r[i];
        }
        for (int c = 0; c < 2; ++c)
        {
            const auto p = juce::Decibels::gainToDecibels (pk[c], -100.0f);
            peak[c] = p > peak[c] ? p : juce::jmax (p, peak[c] - fall);
            const auto m = n > 0 ? juce::Decibels::gainToDecibels ((float) std::sqrt (sq[c] / n), -100.0f) : -100.0f;
            rms[c] = m > rms[c] ? m : juce::jmax (m, rms[c] - fall);
        }
        if (n > 0 && sq[0] > 1.0e-9 && sq[1] > 1.0e-9)
            correlation += ((float) (lr / std::sqrt (sq[0] * sq[1])) - correlation) * 0.2f;
        else if (n > 0)
            correlation += (1.0f - correlation) * 0.05f;

        // the spectrum: an FFT of the latest samples, summed into third-octave bands
        for (int i = 0; i < fftSize; ++i)
            work[(size_t) i] = history[(size_t) ((historyPos + i) % fftSize)];
        std::fill (work.begin() + fftSize, work.end(), 0.0f);
        window.multiplyWithWindowingTable (work.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (work.data());
        for (int b = 0; b < bandCount; ++b)
        {
            const auto f0 = 25.0 * std::pow (2.0, b / 3.0), f1 = f0 * std::pow (2.0, 1.0 / 3.0);
            const auto k0 = juce::jlimit (1, fftSize / 2 - 1, (int) (f0 / rate * fftSize)), k1 = juce::jlimit (k0 + 1, fftSize / 2, (int) (f1 / rate * fftSize) + 1);
            double sum = 0.0;
            for (int k = k0; k < k1; ++k)
                sum += (double) work[(size_t) k] * work[(size_t) k];
            const auto db = juce::Decibels::gainToDecibels ((float) std::sqrt (sum) * 4.0f / (float) fftSize, -100.0f);
            bands[b] = db > bands[b] ? db : juce::jmax (db, bands[b] - fall);
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        auto display = area.removeFromTop (112.0f).reduced (1.0f);
        drawBox (g, display);
        const auto plot = display.reduced (4.0f, 4.0f).withTrimmedBottom (12.0f);
        g.setColour (theme::outline.withAlpha (0.5f));
        for (int i = 1; i < 4; ++i)
            g.drawHorizontalLine (juce::roundToInt (plot.getY() + plot.getHeight() * (float) i / 4.0f), plot.getX(), plot.getRight());
        const auto bw = plot.getWidth() / (float) bandCount;
        for (int b = 0; b < bandCount; ++b)
        {
            const auto level = juce::jlimit (0.0f, 1.0f, (bands[b] + 72.0f) / 72.0f);
            if (level <= 0.0f) continue;
            const auto bar = juce::Rectangle<float> (plot.getX() + (float) b * bw + 0.5f, plot.getBottom() - level * plot.getHeight(), bw - 1.0f, level * plot.getHeight());
            juce::ColourGradient grad (theme::accent.brighter (0.4f), 0.0f, plot.getY(), theme::accent.withAlpha (0.25f), 0.0f, plot.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRect (bar);
        }
        g.setColour (theme::dimText);
        g.setFont (juce::FontOptions (8.5f));
        for (auto [f, t] : { std::pair { 50.0, "50" }, { 200.0, "200" }, { 1000.0, "1k" }, { 5000.0, "5k" }, { 15000.0, "15k" } })
        {
            const auto x = plot.getX() + (float) (std::log2 (f / 25.0) * 3.0) / (float) bandCount * plot.getWidth();
            g.drawText (t, juce::Rectangle<float> (x - 12.0f, display.getBottom() - 13.0f, 24.0f, 11.0f), juce::Justification::centred);
        }

        // the correlation: -1 (out of phase) to +1 (mono), the needle a white mark
        area.removeFromTop (8.0f);
        auto row = area.removeFromTop (12.0f);
        g.setFont (juce::FontOptions (8.5f));
        g.drawText ("-1", row.removeFromLeft (14.0f), juce::Justification::centredLeft);
        g.drawText ("+1", row.removeFromRight (14.0f), juce::Justification::centredRight);
        const auto bar = row.withSizeKeepingCentre (row.getWidth() - 6.0f, 6.0f);
        juce::ColourGradient grad (theme::danger.withAlpha (0.45f), bar.getX(), 0.0f, theme::meterGreen.withAlpha (0.45f), bar.getRight(), 0.0f, false);
        grad.addColour (0.5, theme::meterAmber.withAlpha (0.35f));
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (theme::text);
        g.fillRect (juce::Rectangle<float> (bar.getX() + (correlation + 1.0f) * 0.5f * bar.getWidth() - 1.5f, bar.getY() - 2.0f, 3.0f, bar.getHeight() + 4.0f));

        // peak and RMS, left and right
        area.removeFromTop (8.0f);
        for (auto [name, values] : { std::pair { "Peak", peak }, std::pair { "RMS", rms } })
        {
            auto line = area.removeFromTop (20.0f);
            g.setColour (theme::text.withAlpha (0.85f));
            g.setFont (juce::FontOptions (10.0f));
            g.drawText (name, line.removeFromLeft (60.0f), juce::Justification::centredLeft);
            const auto right = line.removeFromRight (58.0f).reduced (0.0f, 2.0f);
            line.removeFromRight (6.0f);
            const auto left = line.removeFromRight (58.0f).reduced (0.0f, 2.0f);
            drawReadout (g, left, dbText (values[0]), theme::accent.brighter (0.3f));
            drawReadout (g, right, dbText (values[1]), theme::accent.brighter (0.3f));
        }
    }
};

//==============================================================================
/** Loudness (EBU R128): momentary, short-term, integrated, the loudest peak, the range, and a history. */
struct MasterSection::LoudnessView final : public juce::Component, public juce::SettableTooltipClient
{
    static constexpr int height = 228;
    LoudnessMeter meter;
    double prepared = 0.0;
    float maxPeak = -100.0f;
    std::vector<float> history;
    double sinceHistory = 0.0;

    void take (const float* l, const float* r, int n, double rate, double seconds)
    {
        if (rate > 0.0 && std::abs (rate - prepared) > 0.5)
        {
            meter.prepare (rate);
            prepared = rate;
        }
        if (prepared <= 0.0 || n <= 0)
            return;
        meter.process (l, r, n);
        for (int i = 0; i < n; ++i)
            maxPeak = juce::jmax (maxPeak, juce::Decibels::gainToDecibels (juce::jmax (std::abs (l[i]), std::abs (r[i])), -100.0f));
        sinceHistory += seconds;
        if (sinceHistory >= 0.1)
        {
            sinceHistory = 0.0;
            history.push_back ((float) meter.shortTerm());
            if (history.size() > 300)
                history.erase (history.begin());
        }
        repaint();
    }
    void reset() { meter.reset(); maxPeak = -100.0f; history.clear(); repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { reset(); }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        const auto lufs = [] (double v) { return std::isfinite (v) && v > -99.0 ? juce::String (v, 1) + " LUFS" : juce::String ("-"); };
        struct Row { const char* name; juce::String value; bool big; };
        const Row rows[] {
            { "Momentary", lufs (meter.momentary()), false },
            { "Short-term", lufs (meter.shortTerm()), false },
            { "Integrated", lufs (meter.integrated()), true },
            { "Max peak", maxPeak > -99.0f ? juce::String (maxPeak, 1) + " dB" : juce::String ("-"), false },
            { "Range", std::isfinite (meter.range()) && meter.range() > 0.0 ? juce::String (meter.range(), 1) + " LU" : juce::String ("-"), false },
        };
        for (const auto& row : rows)
        {
            auto line = area.removeFromTop (19.0f);
            g.setColour (theme::text.withAlpha (0.85f));
            g.setFont (juce::FontOptions (10.0f));
            g.drawText (row.name, line.removeFromLeft (90.0f), juce::Justification::centredLeft);
            drawReadout (g, line.removeFromRight (96.0f).reduced (0.0f, 2.0f), row.value, row.big ? theme::solo : theme::accent.brighter (0.3f));
        }
        area.removeFromTop (6.0f);
        auto graph = area.reduced (1.0f);
        drawBox (g, graph);
        graph = graph.reduced (4.0f);
        const auto yOf = [&graph] (float v) { return graph.getBottom() - juce::jlimit (0.0f, 1.0f, (v + 40.0f) / 40.0f) * graph.getHeight(); };
        g.setColour (theme::outline.withAlpha (0.5f));
        for (int i = 1; i < 4; ++i)
            g.drawHorizontalLine (juce::roundToInt (graph.getY() + graph.getHeight() * (float) i / 4.0f), graph.getX(), graph.getRight());
        // the target (-14 LUFS: the streaming services' level)
        const auto target = yOf (-14.0f);
        g.setColour (theme::solo.withAlpha (0.8f));
        const float dashes[] { 4.0f, 3.0f };
        g.drawDashedLine (juce::Line<float> (graph.getX(), target, graph.getRight(), target), dashes, 2, 1.0f);
        g.setFont (juce::FontOptions (8.5f));
        g.drawText ("-14", juce::Rectangle<float> (graph.getRight() - 24.0f, target - 12.0f, 22.0f, 10.0f), juce::Justification::centredRight);
        if (history.size() > 1)
        {
            juce::Path p;
            const auto step = graph.getWidth() / 300.0f;
            const auto x0 = graph.getRight() - (float) (history.size() - 1) * step;
            for (size_t i = 0; i < history.size(); ++i)
            {
                const auto v = std::isfinite (history[i]) ? history[i] : -60.0f;
                const juce::Point<float> pt (x0 + (float) i * step, yOf (v));
                i == 0 ? p.startNewSubPath (pt) : p.lineTo (pt);
            }
            auto fill = p;
            fill.lineTo (graph.getRight(), graph.getBottom());
            fill.lineTo (x0, graph.getBottom());
            fill.closeSubPath();
            g.setColour (theme::accent.withAlpha (0.15f));
            g.fillPath (fill);
            g.setColour (theme::accent);
            g.strokePath (p, juce::PathStrokeType (1.5f));
        }
    }
};

//==============================================================================
/** Master Vol: a big ring knob that is the master fader. Drag up and down (Shift: fine); double-click: 0 dB. */
struct MasterSection::VolumeKnob final : public juce::Component, public juce::SettableTooltipClient
{
    explicit VolumeKnob (MasterSection& o) : owner (o) { setRepaintsOnMouseActivity (false); }

    static float proportionFor (double gain)
    {
        const auto db = juce::Decibels::gainToDecibels ((float) gain, -90.0f);
        if (db <= -90.0f) return 0.0f;
        return juce::jlimit (0.0f, 1.0f, std::pow (juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f), 1.6f));
    }
    static double gainFor (float proportion)
    {
        if (proportion <= 0.001f) return 0.0;
        const auto db = std::pow (proportion, 1.0f / 1.6f) * 66.0f - 60.0f;
        return juce::Decibels::decibelsToGain ((double) juce::jlimit (-60.0f, 6.0f, db));
    }
    double gain() const { return (double) owner.project.getProperty (ids::masterGain, 0.8); }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        auto label = area.removeFromBottom (20.0f);
        const auto size = juce::jmin (area.getWidth(), area.getHeight()) - 6.0f;
        const auto c = area.getCentre();
        const auto span = juce::MathConstants<float>::pi * 1.5f;
        const auto p = proportionFor (gain());
        const auto ring = size * 0.47f;

        const auto from = -juce::MathConstants<float>::pi * 0.75f, to = from + span;
        juce::Path back, lit;
        back.addCentredArc (c.x, c.y, ring, ring, 0.0f, from, to, true);
        lit.addCentredArc (c.x, c.y, ring, ring, 0.0f, from, from + span * p, true);
        g.setColour (theme::slotDark);
        g.strokePath (back, juce::PathStrokeType (size * 0.07f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (p > 0.0f)
        {
            g.setColour (theme::accent.withAlpha (0.3f));
            g.strokePath (lit, juce::PathStrokeType (size * 0.11f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (theme::accent);
            g.strokePath (lit, juce::PathStrokeType (size * 0.06f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        // the knob
        const auto body = juce::Rectangle<float> (size * 0.76f, size * 0.76f).withCentre (c);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (body.translated (0.0f, 3.0f));
        juce::ColourGradient face (theme::panel.brighter (0.35f), body.getX() + body.getWidth() * 0.3f, body.getY() + body.getHeight() * 0.2f,
                                   theme::panel.darker (0.4f), body.getRight(), body.getBottom(), true);
        g.setGradientFill (face);
        g.fillEllipse (body);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawEllipse (body.reduced (1.0f), 1.5f);
        const auto a = from + span * p;
        g.setColour (theme::accent.brighter (0.3f));
        g.drawLine (c.x + std::sin (a) * body.getWidth() * 0.22f, c.y - std::cos (a) * body.getWidth() * 0.22f,
                    c.x + std::sin (a) * body.getWidth() * 0.42f, c.y - std::cos (a) * body.getWidth() * 0.42f, juce::jmax (2.5f, size * 0.03f));
        // the level, and the name
        const auto db = juce::Decibels::gainToDecibels ((float) gain(), -90.0f);
        g.setColour (theme::dimText);
        g.setFont (juce::FontOptions (9.0f));
        g.drawText (db <= -89.0f ? juce::String (juce::CharPointer_UTF8 ("-\xe2\x88\x9e dB")) : (db > 0.05f ? "+" : "") + juce::String (db, 1) + " dB",
                    juce::Rectangle<float> (c.x - 40.0f, c.y + size * 0.42f - 4.0f, 80.0f, 12.0f), juce::Justification::centred);
        g.setColour (theme::text);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ("Master Vol", label, juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        owner.undoManager.beginNewTransaction ("Master Volume");
        startProportion = proportionFor (gain());
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto travel = e.mods.isShiftDown() ? 800.0f : 200.0f;
        set (juce::jlimit (0.0f, 1.0f, startProportion - (float) e.getDistanceFromDragStartY() / travel));
    }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        owner.undoManager.beginNewTransaction ("Master Volume");
        owner.project.setProperty (ids::masterGain, 1.0, &owner.undoManager);
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        set (juce::jlimit (0.0f, 1.0f, proportionFor (gain()) + w.deltaY * 0.08f));
    }
    void set (float proportion)
    {
        if (owner.project.isValid())
            owner.project.setProperty (ids::masterGain, gainFor (proportion), &owner.undoManager);
    }
    MasterSection& owner;
    float startProportion = 0.0f;
};

//==============================================================================
MasterSection::MasterSection (AudioEngine& e, juce::UndoManager& um, MasterBusCompressorPanel& bc)
    : engine (e), undoManager (um), busComp (bc)
{
    keys = std::make_unique<Keys> (*this);
    scopeView = std::make_unique<ScopeView>();
    meterView = std::make_unique<MeterView>();
    loudnessView = std::make_unique<LoudnessView>();
    volume = std::make_unique<VolumeKnob> (*this);
    addAndMakeVisible (*keys);
    addAndMakeVisible (viewport);
    addAndMakeVisible (*volume);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (6);
    content.addChildComponent (*scopeView);
    content.addChildComponent (*meterView);
    content.addChildComponent (*loudnessView);
    for (int i = 0; i < partCount; ++i)
    {
        titles[i].setText (partTitles[i], juce::dontSendNotification);
        titles[i].setJustificationType (juce::Justification::centred);
        titles[i].setFont (juce::FontOptions (11.5f));
        titles[i].setInterceptsMouseClicks (false, false);
        content.addChildComponent (titles[i]);
    }
    hint.setText ("Everything here is hidden. Click a key above to show it.", juce::dontSendNotification);
    hint.setJustificationType (juce::Justification::centred);
    hint.setFont (juce::FontOptions (11.0f));
    content.addChildComponent (hint);
    loudnessView->setTooltip ("Double-click to start the measurement again");
    volume->setTooltip ("Master Vol: the master fader. Drag up and down (Shift: finer), double-click for 0 dB");
    startTimerHz (30);   // (only when the screen's frames don't come)
    screenFrames = std::make_unique<juce::VBlankAttachment> (this, [this] { frame(); });
}

MasterSection::~MasterSection()
{
    if (busComp.getParentComponent() == &content)
        content.removeChildComponent (&busComp);
    if (tapOn)
        engine.setMasterTap (false);
}

void MasterSection::setProject (juce::ValueTree p)
{
    project.removeListener (this);
    project = p;
    project.addListener (this);
    loudnessView->reset();
    layoutContent();
    repaint();
}

bool MasterSection::shows (Part p) const
{
    const auto hidden = project.getProperty ("masterSectionHidden", "").toString();
    return ! juce::StringArray::fromTokens (hidden, ",", "").contains (juce::String ((int) p));
}

void MasterSection::setShown (Part p, bool on)
{
    auto hidden = juce::StringArray::fromTokens (project.getProperty ("masterSectionHidden", "").toString(), ",", "");
    hidden.removeString (juce::String ((int) p));
    if (! on)
        hidden.add (juce::String ((int) p));
    project.setProperty ("masterSectionHidden", hidden.joinIntoString (","), nullptr);   // (a view setting: not undoable)
    keys->repaint();
    layoutContent();
}

void MasterSection::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    if (tree == project && property == ids::masterGain)
        volume->repaint();
}

void MasterSection::paint (juce::Graphics& g)
{
    g.fillAll (theme::stripFace.darker (0.12f));
    g.setColour (theme::stripEdge);
    g.drawVerticalLine (0, 0.0f, (float) getHeight());
    g.drawVerticalLine (getWidth() - 1, 0.0f, (float) getHeight());
    g.drawHorizontalLine (keysHeight, 0.0f, (float) getWidth());
    g.drawHorizontalLine (getHeight() - footHeight, 0.0f, (float) getWidth());
}

void MasterSection::resized()
{
    auto area = getLocalBounds();
    keys->setBounds (area.removeFromTop (keysHeight));
    volume->setBounds (area.removeFromBottom (footHeight).reduced (20, 8));
    viewport.setBounds (area.withTrimmedTop (1).withTrimmedBottom (1));
    layoutContent();
}

void MasterSection::layoutContent()
{
    const auto width = juce::jmax (40, viewport.getWidth() - 8);
    int y = 0;
    const auto place = [&] (juce::Component& c, Part p, int height)
    {
        const bool on = shows (p);
        if (&c == &busComp)
        {
            if (on && busComp.getParentComponent() != &content)
                content.addAndMakeVisible (busComp);
            busComp.setVisible (on);
        }
        else
            c.setVisible (on);
        titles[(int) p].setVisible (on);
        if (! on)
            return;
        titles[(int) p].setColour (juce::Label::textColourId, theme::text);
        titles[(int) p].setBounds (0, y + 6, width, titleHeight);
        y += titleHeight + 6;
        c.setBounds (10, y, width - 14, height);
        y += height + 4;
    };
    place (*scopeView, scope, ScopeView::height);
    place (busComp, comp, MasterBusCompressorPanel::slateHeight);
    place (*meterView, meter, MeterView::height);
    place (*loudnessView, loudness, LoudnessView::height);
    const bool none = y == 0;
    hint.setVisible (none);
    if (none)
        hint.setBounds (10, 40, width - 14, 60);
    content.setSize (width, juce::jmax (y + 8, none ? 140 : 0));
    content.repaint();
}

void MasterSection::visibilityChanged()
{
    if (! isVisible() && tapOn)
    {
        engine.setMasterTap (false);
        tapOn = false;
    }
}

void MasterSection::timerCallback()
{
    if (juce::Time::getMillisecondCounterHiRes() - lastFrameMs < 250.0)
        return;
    frame();
}

void MasterSection::frame()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto seconds = juce::jlimit (0.002, 0.25, lastFrameMs > 0.0 ? (now - lastFrameMs) * 0.001 : 1.0 / 60.0);
    lastFrameMs = now;
    if (! isShowing())
        return;
    if (! tapOn)
    {
        engine.setMasterTap (true);
        tapOn = true;
    }
    const auto n = mastertap::read (engine, this, readL.data(), readR.data(), (int) readL.size());
    const auto rate = engine.getSampleRate() > 0.0 ? engine.getSampleRate() : 48000.0;
    if (shows (scope)) scopeView->take (readL.data(), readR.data(), n);
    if (shows (meter)) meterView->take (readL.data(), readR.data(), n, rate, seconds);
    loudnessView->take (readL.data(), readR.data(), n, rate, seconds);   // (measured even when hidden: integrated loudness needs it all)
}
}
