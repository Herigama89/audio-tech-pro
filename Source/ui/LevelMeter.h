#pragma once

#include "Theme.h"
#include "Skin.h"
#include "Pictures.h"
#include "Profile.h"
#include "NativeLayers.h"

namespace riff
{

/** Meters moving all over the mixer, redrawn as one area a frame rather than dozens of little ones: each little
    repaint costs a walk through the whole window (and on some systems they're merged anyway), so while a batch is
    open (the mixer's meter update) the areas are collected - per "batch root" (a component with the property
    "repaintBatchRoot", e.g. the strips' holder) - and repainted together when it closes. */
namespace repaintbatch
{
    inline bool active = false;
    inline std::vector<std::pair<juce::Component::SafePointer<juce::Component>, juce::Rectangle<int>>> pending;

    inline void request (juce::Component& c, juce::Rectangle<int> area)
    {
        if (! active)
        {
            c.repaint (area);
            return;
        }
        juce::Component* root = c.getParentComponent();
        while (root != nullptr && ! root->getProperties().contains ("repaintBatchRoot"))
            root = root->getParentComponent();
        // (no holder marked as a batch's root - the Inspector's strips, the editor's meters: each redraws itself.
        //  Batched up to the window instead, the Inspector's meter stuck on one reading while the mixer's moved.)
        if (root == nullptr)
        {
            c.repaint (area);
            return;
        }
        const auto inRoot = root->getLocalArea (&c, area.toFloat()).getSmallestIntegerContainer();
        // Joined only with an area in the same row (the meters with the meters, the VUs up top with the VUs): one
        // area round a VU at the top and a meter at the bottom would be the whole strip, knobs and all
        for (auto& [r, a] : pending)
            if (r.getComponent() == root)
            {
                const auto overlap = juce::jmin (a.getBottom(), inRoot.getBottom()) - juce::jmax (a.getY(), inRoot.getY());
                if (overlap >= juce::jmin (a.getHeight(), inRoot.getHeight()) / 2)
                {
                    a = a.getUnion (inRoot);
                    return;
                }
            }
        pending.emplace_back (root, inRoot);
    }
    inline void request (juce::Component& c) { request (c, c.getLocalBounds()); }

    struct Scope
    {
        Scope() { active = true; }
        ~Scope()
        {
            active = false;
            for (auto& [r, a] : pending)
                if (auto* root = r.getComponent())
                    root->repaint (a);
            pending.clear();
        }
    };
}

/** A stereo peak meter with instant attack and gentle release, -60..0 dBFS. */
class LevelMeter final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit LevelMeter (juce::String labelText) : label (std::move (labelText))
    {
        // Without a caption it fills itself: its updates (30 a second) don't redraw what's behind it.
        setOpaque (label.isEmpty());
    }

    /** How every meter's peak marks behave (as Pro Tools' meter options, right-click any meter): how long a peak
        stays (ticks of 1/30 s; -1 for ever, 0 none), and how fast the bars fall back (a factor a tick). */
    struct Ballistics { int holdTicks = 60; float release = 0.85f; };

    /** How many 30ths of a second this update stands for (the mixer updates with the screen, 60 or 30 times a
        second: the meters fall and hold for the same time either way). */
    inline static float frameTicks = 1.0f;
    /** A per-30th-of-a-second easing step, for this update's length. */
    static float eased (float perTick) noexcept { return 1.0f - std::pow (1.0f - perTick, frameTicks); }
    static Ballistics& ballistics() { static Ballistics b; return b; }
    /** Called when they're changed from a meter's menu (the app keeps them). */
    static inline std::function<void()> onBallisticsChanged;
    /** Clears every meter's held peaks and clip lights. */
    static void resetAllPeaks() { ++resetGeneration(); }

    void push (float left, float right)
    {
        const auto& b = ballistics();
        if (seenReset != resetGeneration())
        {
            seenReset = resetGeneration();
            peakL = peakR = 0.0f;
            clipHold = 0.0f;
            repaintbatch::request (*this);
        }
        // Silent and already dark: nothing to draw (many quiet meters cost nothing).
        if (wantsLayers && (peakSegL > 0 || peakSegR > 0) && left < 1.0e-4f && right < 1.0e-4f)
            updateLayers();   // (a held peak's layer follows the meter when it scrolls)
        if (left < 1.0e-4f && right < 1.0e-4f && levelL < 1.0e-4f && levelR < 1.0e-4f && ! clipLit()
            && (b.holdTicks < 0 || (peakL < 1.0e-4f && peakR < 1.0e-4f)))
            return;
        const auto release = std::pow (b.release, frameTicks);
        levelL = juce::jmax (left,  levelL * release);
        levelR = juce::jmax (right, levelR * release);
        if (levelL < 1.0e-4f) levelL = 0.0f;
        if (levelR < 1.0e-4f) levelR = 0.0f;
        const auto wasClipped = clipLit();
        if (juce::jmax (left, right) >= 0.999f)
            clipHold = b.holdTicks < 0 ? -1.0f : (float) juce::jmax (60, b.holdTicks);   // the clip light: as long as the peaks (2 s at least)
        else if (clipHold > 0)
            clipHold = juce::jmax (0.0f, clipHold - frameTicks);

        // The peak marks: held, then falling back with the bars
        auto updatePeak = [&b, release] (float level, float& peak, float& age)
        {
            if (b.holdTicks == 0) { peak = 0.0f; return; }
            if (level >= peak) { peak = level; age = 0.0f; return; }
            if (b.holdTicks < 0 || (age += frameTicks) <= (float) b.holdTicks) return;
            peak = juce::jmax (level, peak * release);
            if (peak < 1.0e-4f) peak = 0.0f;
        };
        updatePeak (levelL, peakL, peakAgeL);
        updatePeak (levelR, peakR, peakAgeR);

        // Redrawn only when what it shows changes: a segment more or less lit, a peak mark, the clip light (with
        // dozens of strips, redrawing every meter 30 times a second whether it moved or not made the mixer crawl)
        const auto shownL = segmentsLit (levelL), shownR = segmentsLit (levelR);
        const auto markL = segmentsLit (peakL), markR = segmentsLit (peakR);
        const bool changed = shownL != litL || shownR != litR || markL != peakSegL || markR != peakSegR;
        litL = shownL;
        litR = shownR;
        peakSegL = markL;
        peakSegR = markR;
        // As layers (macOS): the graphics card moves the lit bars, nothing is drawn again
        if (wantsLayers && updateLayers())
            return;
        if (changed || wasClipped != (clipLit()) || photoLeds)
            repaintbatch::request (*this);
    }

    /** Its lit bars as Core Animation layers when they can be (the mixer's meters, on a Mac): moving them is the
        graphics card's job, as Logic's meters - the window isn't drawn again 60 times a second. */
    void useNativeLayers (bool shouldUse)
    {
        wantsLayers = shouldUse;
        if (! shouldUse)
        {
            overlay.reset();
            if (inLayers) { inLayers = false; repaint(); }
        }
    }

    /** Right-click: the meter's menu - peak hold and release (every meter), and anything `addToMenu` adds
        (e.g. hide the meters). A click clears the peaks. */
    std::function<void (juce::PopupMenu&)> addToMenu;
    std::function<void()> onMenu;   // (instead of the menu, when set)
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            resetAllPeaks(), repaint();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            return;
        if (onMenu) { onMenu(); return; }
        showBallisticsMenu (addToMenu);
    }

    static void showBallisticsMenu (const std::function<void (juce::PopupMenu&)>& extra = {})
    {
        auto& b = ballistics();
        juce::PopupMenu hold, release, menu;
        const std::pair<const char*, int> holds[] { { "Off", 0 }, { "1 second", 30 }, { "2 seconds", 60 }, { "3 seconds", 90 },
                                                     { "5 seconds", 150 }, { "10 seconds", 300 }, { "Infinite (until cleared)", -1 } };
        for (const auto& [name, ticks] : holds)
            hold.addItem (name, true, b.holdTicks == ticks, [t = ticks] { ballistics().holdTicks = t; resetAllPeaks(); if (onBallisticsChanged) onBallisticsChanged(); });
        const std::pair<const char*, float> releases[] { { "Fast", 0.75f }, { "Medium", 0.85f }, { "Slow", 0.92f }, { "Very slow", 0.96f } };
        for (const auto& [name, factor] : releases)
            release.addItem (name, true, juce::approximatelyEqual (b.release, factor),
                             [f = factor] { ballistics().release = f; if (onBallisticsChanged) onBallisticsChanged(); });
        menu.addSectionHeader ("Meters");
        menu.addSubMenu ("Peak Hold", hold);
        menu.addSubMenu ("Release (how fast they fall)", release);
        menu.addItem ("Clear Peaks and Clip Lights", [] { resetAllPeaks(); });
        if (extra)
        {
            menu.addSeparator();
            extra (menu);
        }
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
    }

    /** The master meter in Studio White: the photo's blue LED segments and red clip light. */
    void usePhotoLeds (bool shouldUse) { photoLeds = shouldUse; repaint(); }

    void paint (juce::Graphics& g) override
    {
        RIFF_PROFILE ("Level meters");
        auto area = getLocalBounds();

        if (label.isNotEmpty())
        {
            g.setColour (theme::dimText);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (label, area.removeFromBottom (16), juce::Justification::centred);
        }

        // Black housing with two LED columns (Slate: no housing, the slim bars on the strip)
        auto housing = area.toFloat();
        if (theme::slateSkin())
        {
            // Audio Terminal: LED columns in a black housing set into the metal
            const auto [colL, colR] = columns();
            const auto box = colL.getUnion (colR).expanded (2, 2).toFloat();
            g.setColour (juce::Colour (0xff060708));
            g.fillRoundedRectangle (box, 2.0f);
            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (box.reduced (0.5f), 2.0f, 1.0f);
            const auto shownL = inLayers ? 0 : litL, shownR = inLayers ? 0 : litR;
            drawColumn (g, colL, shownL, inLayers ? 0 : peakSegL);
            drawColumn (g, colR, shownR, inLayers ? 0 : peakSegR);
            return;
        }
        g.setColour (juce::Colour (0xff0d0e10));
        if (isOpaque())
            g.fillRect (housing);
        else
            g.fillRoundedRectangle (housing, 2.5f);
        g.setColour (juce::Colours::black);
        if (isOpaque())
            g.drawRect (area, 1);   // (a plain edge: a rounded one was a path to fill, every frame)
        else
            g.drawRoundedRectangle (housing.reduced (0.5f), 2.5f, 1.0f);

        auto bars = housing.reduced (2.0f, 3.0f);
        const auto barWidth = (bars.getWidth() - 2.0f) / 2.0f;
        if (photoLeds && theme::xenonSkin())
        {
            drawXenonBar (g, bars.removeFromLeft (barWidth), levelL, clipLit());
            bars.removeFromLeft (2.0f);
            drawXenonBar (g, bars.removeFromLeft (barWidth), levelR, clipLit());
            return;
        }
        if (photoLeds && theme::whiteSkin())
        {
            drawPhotoBar (g, bars.removeFromLeft (barWidth), levelL, clipLit());
            bars.removeFromLeft (2.0f);
            drawPhotoBar (g, bars.removeFromLeft (barWidth), levelR, clipLit());
            return;
        }
        // The LED columns: drawn once (dark and lit) for this size, then each frame just the two pictures,
        // the lit one up to the level
        const auto [colL, colR] = columns();
        // (as layers: only the dark columns here, the lit parts are the layers over them)
        const auto shownL = inLayers ? 0 : litL, shownR = inLayers ? 0 : litR;
        const auto markL = inLayers ? 0 : peakSegL, markR = inLayers ? 0 : peakSegR;
        if (theme::levelMeters() == 1)
        {
            // Smooth bars (Themes > Level meters), with a peak line
            drawSmooth (g, colL, shownL, markL);
            drawSmooth (g, colR, shownR, markR);
            return;
        }
        drawColumn (g, colL, shownL, markL);
        drawColumn (g, colR, shownR, markR);
    }

private:
    static constexpr float segment = 3.0f, gap = 1.0f;

    std::pair<juce::Rectangle<int>, juce::Rectangle<int>> columns() const
    {
        auto inner = getLocalBounds().withTrimmedBottom (label.isNotEmpty() ? 16 : 0).reduced (2, 3);
        if (theme::slateSkin() && inner.getWidth() > 8)
            inner = inner.withSizeKeepingCentre (9, inner.getHeight()).reduced (0, 2);   // (Audio Terminal: two 4 px LED columns)
        const auto columnWidth = juce::jmax (1, (inner.getWidth() - 2) / 2);
        return { inner.withWidth (columnWidth), inner.withTrimmedLeft (columnWidth + 2).withWidth (columnWidth) };
    }

    /** The lit column, whole, as one picture at the screen's pixels (the layers show the part that's lit). */
    const juce::Image& litPicture (juce::Rectangle<int> column, bool smooth)
    {
        auto scale = juce::Component::getApproximateScaleFactorForComponent (this);
        if (auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()))
            scale *= (float) display->scale;
        auto key = theme::paletteKey();
        pictures::mix (key, (juce::uint64) (juce::uint32) column.getWidth() << 32 | (juce::uint64) (juce::uint32) column.getHeight());
        pictures::mix (key, (juce::uint64) juce::roundToInt (scale * 1000.0f));
        pictures::mix (key, smooth ? 0x5301ull : 0x5302ull);
        pictures::mix (key, theme::meterGreen.getARGB());
        pictures::mix (key, theme::meterAmber.getARGB());
        pictures::mix (key, theme::meterRed.getARGB());
        if (key == layerPictureKey && layerPicture.isValid())
            return layerPicture;
        layerPictureKey = key;
        const auto w = juce::jmax (1, juce::roundToInt ((float) column.getWidth() * scale));
        const auto h = juce::jmax (1, juce::roundToInt ((float) column.getHeight() * scale));
        layerPicture = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
        juce::Graphics ig (layerPicture);
        ig.addTransform (juce::AffineTransform::scale ((float) w / (float) column.getWidth(), (float) h / (float) column.getHeight()));
        const auto local = column.withZeroOrigin().toFloat();
        if (smooth)
        {
            juce::ColourGradient grad (theme::meterRed, 0.0f, local.getY(), theme::meterGreen.darker (0.15f), 0.0f, local.getBottom(), false);
            grad.addColour (0.04, theme::meterRed);
            grad.addColour (0.10, theme::meterAmber);
            grad.addColour (0.30, theme::meterGreen.brighter (0.2f));
            ig.setGradientFill (grad);
            ig.fillRect (local);
        }
        else
            drawBar (ig, local, 1.0f);
        return layerPicture;
    }

    /** The layers placed for the levels now; false when they can't be used (the meter draws everything). */
    bool updateLayers()
    {
        if (overlay == nullptr)
            overlay = std::make_unique<layers::Overlay> (*this, 4);
        const auto [colL, colR] = columns();
        const bool on = ! photoLeds && overlay->update (colL.getUnion (colR).toFloat());
        if (on != inLayers)
        {
            inLayers = on;
            repaint();
        }
        if (! on)
            return false;
        const bool smooth = theme::levelMeters() == 1;
        const auto& picture = litPicture (colL, smooth);
        const auto count = segmentCount();
        auto place = [&] (int barIndex, int peakIndex, juce::Rectangle<int> r, int lit, int peak)
        {
            const auto full = r.toFloat();
            auto rows = [&] (int from, int to)   // as drawColumn's lightUpTo: segments [from, to) from the bottom
            {
                if (to <= from)
                    return juce::Rectangle<float>();
                const auto top = std::floor ((float) r.getHeight() - (float) to * (segment + gap) + gap - 0.5f);
                const auto bottom = std::ceil ((float) r.getHeight() - (float) from * (segment + gap) + 0.5f);
                return full.withTop (full.getY() + juce::jmax (0.0f, top)).withBottom (full.getY() + juce::jmin ((float) r.getHeight(), bottom));
            };
            if (smooth)
            {
                const auto heightOf = [&] (int segments) { return juce::roundToInt ((float) r.getHeight() * (float) segments / (float) juce::jmax (1, count)); };
                const auto h = heightOf (lit);
                overlay->picture (barIndex, full, h > 0 ? full.withTop (full.getBottom() - (float) h) : juce::Rectangle<float>(), picture);
                if (peak > 0)
                {
                    const auto y = juce::jlimit (r.getY(), r.getBottom() - 2, r.getBottom() - heightOf (peak));
                    overlay->solid (peakIndex, juce::Rectangle<int> (r.getX(), y, r.getWidth(), 2).toFloat(),
                                    peak >= count ? theme::meterRed : juce::Colour (0xffe8e9ec));
                }
                else
                    overlay->solid (peakIndex, {}, juce::Colours::transparentBlack);
                return;
            }
            overlay->picture (barIndex, full, rows (0, lit), picture);
            overlay->picture (peakIndex, full, peak > lit ? rows (peak - 1, peak) : juce::Rectangle<float>(), picture);
        };
        place (0, 2, colL, litL, peakSegL);
        place (1, 3, colR, litR, peakSegR);
        return true;
    }
    int segmentCount() const
    {
        const auto h = (float) getHeight() - (label.isNotEmpty() ? 16.0f : 0.0f) - 6.0f;
        // (smooth bars: one step a pixel, so they glide at the screen's full frame rate - not in 4-pixel jumps)
        if (theme::levelMeters() == 1)
            return juce::jmax (1, (int) h);
        return juce::jmax (1, (int) ((h + gap) / (segment + gap)));
    }
    int segmentsLit (float linear) const
    {
        const auto count = segmentCount();
        const auto lit = juce::jmap (juce::Decibels::gainToDecibels (linear, -60.0f), -60.0f, 0.0f, 0.0f, 1.0f);
        return juce::jlimit (0, count, (int) std::floor (lit * (float) count + 0.5f));
    }

    void drawColumn (juce::Graphics& g, juce::Rectangle<int> r, int lit, int peak) const
    {
        if (r.isEmpty())
            return;
        // (keyed by a number, not a string built every frame: dozens of meters move 30 times a second)
        const auto scale = pictures::scaleOf (g);
        if (std::abs (scale - std::round (scale)) > 1.0e-3f)
        {
            // Drawn scaled (the mixer's Narrow): pictures would be resampled, which is slow - the LEDs drawn directly are quicker
            drawSegments (g, r.toFloat(), lit, peak);
            return;
        }
        auto key = theme::paletteKey();
        pictures::mix (key, (juce::uint64) (juce::uint32) r.getWidth() << 32 | (juce::uint64) (juce::uint32) r.getHeight());
        pictures::mix (key, (juce::uint64) juce::roundToInt (scale * 1000.0f));
        pictures::mix (key, theme::meterGreen.getARGB());
        pictures::mix (key, theme::meterAmber.getARGB());
        pictures::mix (key, theme::meterRed.getARGB());
        auto keyOn = key;
        pictures::mix (keyOn, 0x5151u);
        const auto local = r.withZeroOrigin().toFloat();
        pictures::drawArea (g, key, r, scale, true, [local] (juce::Graphics& ig) { drawBar (ig, local, 0.0f); });
        const auto& onPicture = pictures::pictureOf (keyOn, r, scale, true, [local] (juce::Graphics& ig) { drawBar (ig, local, 1.0f); });
        auto lightUpTo = [&] (int from, int to)   // segments [from, to) lit, counted from the bottom
        {
            if (to <= from)
                return;
            const auto top = (float) r.getHeight() - (float) to * (segment + gap) + gap - 0.5f;
            const auto bottom = (float) r.getHeight() - (float) from * (segment + gap) + 0.5f;
            pictures::drawRows (g, onPicture, r, (int) std::floor (top), (int) std::ceil (bottom));
        };
        lightUpTo (0, lit);
        if (peak > lit)
            lightUpTo (peak - 1, peak);   // the held peak: its one segment lit above the bar
    }

    /** A smooth bar up to `lit` segments' height, shading green to yellow to red, and a line at the held peak. */
    void drawSmooth (juce::Graphics& g, juce::Rectangle<int> r, int lit, int peak) const
    {
        if (r.isEmpty())
            return;
        const auto count = segmentCount();
        const auto heightOf = [&] (int segments) { return juce::roundToInt ((float) r.getHeight() * (float) segments / (float) juce::jmax (1, count)); };
        g.setColour (juce::Colour (0xff15171a));
        g.fillRect (r);
        const auto paintBar = [] (juce::Graphics& ig, juce::Rectangle<float> area)
        {
            juce::ColourGradient grad (theme::meterRed, 0.0f, area.getY(), theme::meterGreen.darker (0.15f), 0.0f, area.getBottom(), false);
            grad.addColour (0.04, theme::meterRed);
            grad.addColour (0.10, theme::meterAmber);
            grad.addColour (0.30, theme::meterGreen.brighter (0.2f));
            ig.setGradientFill (grad);
            ig.fillRect (area);
        };
        const auto h = heightOf (lit);
        const auto scale = pictures::scaleOf (g);
        if (h > 0)
        {
            if (std::abs (scale - std::round (scale)) > 1.0e-3f)
            {
                juce::Graphics::ScopedSaveState state (g);
                g.reduceClipRegion (r.withTop (r.getBottom() - h));
                paintBar (g, r.toFloat());
            }
            else
            {
                auto key = theme::paletteKey();
                pictures::mix (key, (juce::uint64) (juce::uint32) r.getWidth() << 32 | (juce::uint64) (juce::uint32) r.getHeight());
                pictures::mix (key, (juce::uint64) juce::roundToInt (scale * 1000.0f));
                pictures::mix (key, 0x5300ull);
                const auto local = r.withZeroOrigin().toFloat();
                const auto& bar = pictures::pictureOf (key, r, scale, true, [&] (juce::Graphics& ig) { paintBar (ig, local); });
                pictures::drawRows (g, bar, r, r.getHeight() - h, r.getHeight());
            }
        }
        if (peak > 0)
        {
            const auto y = r.getBottom() - heightOf (peak);
            g.setColour (peak >= count ? theme::meterRed : juce::Colour (0xffe8e9ec));
            g.fillRect (r.getX(), juce::jlimit (r.getY(), r.getBottom() - 2, y), r.getWidth(), 2);
        }
    }

    /** The column's LEDs, `lit` of them on from the bottom, and the held peak's. */
    static void drawSegments (juce::Graphics& g, juce::Rectangle<float> r, int lit, int peak)
    {
        g.setColour (juce::Colour (0xff0d0e10));
        g.fillRect (r);
        const auto count = juce::jmax (1, (int) ((r.getHeight() + gap) / (segment + gap)));
        for (int i = 0; i < count; ++i)
        {
            const auto segDb = juce::jmap ((float) (i + 1) / (float) count, -60.0f, 0.0f);
            const auto colour = segDb > -1.0f ? theme::meterRed
                              : segDb > -6.0f ? theme::meterAmber
                              : segDb > -18.0f ? theme::meterGreen.brighter (0.25f)
                              : theme::meterGreen;
            const bool on = i < lit || i == peak - 1;
            g.setColour (on ? colour : colour.withAlpha (0.13f));
            g.fillRect (r.getX(), r.getBottom() - (float) (i + 1) * (segment + gap) + gap, r.getWidth(), segment);
        }
    }

    static void drawBar (juce::Graphics& g, juce::Rectangle<float> r, float linear)
    {
        g.setColour (juce::Colour (0xff0d0e10));
        g.fillRect (r);
        const auto db = juce::Decibels::gainToDecibels (linear, -60.0f);
        const auto lit = juce::jmap (db, -60.0f, 0.0f, 0.0f, 1.0f);

        const auto count = juce::jmax (1, (int) ((r.getHeight() + gap) / (segment + gap)));

        for (int i = 0; i < count; ++i)
        {
            const auto proportion = (float) (i + 1) / (float) count;
            const auto segDb = juce::jmap (proportion, -60.0f, 0.0f);
            // Console LEDs: green, brighter green, yellow near the top, red at 0 dB.
            const auto colour = segDb > -1.0f ? theme::meterRed
                              : segDb > -6.0f ? theme::meterAmber
                              : segDb > -18.0f ? theme::meterGreen.brighter (0.25f)
                              : theme::meterGreen;
            const auto y = r.getBottom() - (float) (i + 1) * (segment + gap) + gap;
            const bool on = proportion <= lit + 0.5f / (float) count;
            if (on)
            {
                g.setColour (colour.withAlpha (0.25f));
                g.fillRect (r.getX() - 0.5f, y - 0.5f, r.getWidth() + 1.0f, segment + 1.0f);
            }
            g.setColour (on ? colour : colour.withAlpha (0.13f));
            g.fillRect (r.getX(), y, r.getWidth(), segment);
        }
    }

    /** Xenon: the picture's teal meter column, lit from the bottom to the level (the rest faint); red at the top when it clipped. */
    static void drawXenonBar (juce::Graphics& g, juce::Rectangle<float> r, float linear, bool clipped)
    {
        const auto image = skin::xenonMeter();
        const auto clipArea = r.removeFromTop (juce::jmax (3.0f, r.getWidth()));
        g.setColour (theme::meterRed.withAlpha (clipped ? 1.0f : 0.18f));
        g.fillRect (clipArea);
        r.removeFromTop (2.0f);
        const auto lit = juce::jlimit (0.0f, 1.0f, juce::jmap (juce::Decibels::gainToDecibels (linear, -60.0f), -60.0f, 0.0f, 0.0f, 1.0f));
        // The column, faint and lit, made once for its size (a scaled photo 30 times a second was heavy on a Retina screen)
        const auto column = r.toNearestInt();
        auto paintColumn = [image, column] (float opacity)
        {
            return [image, column, opacity] (juce::Graphics& ig)
            {
                ig.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                ig.setOpacity (opacity);
                ig.drawImage (image, column.withZeroOrigin().toFloat(), juce::RectanglePlacement::stretchToFit);
            };
        };
        juce::Graphics::ScopedSaveState state (g);
        skin::drawCached (g, "xenonMeterFaint", column, paintColumn (0.16f));
        if (lit > 0.0f)
        {
            g.reduceClipRegion (r.withTop (r.getBottom() - r.getHeight() * lit).getSmallestIntegerContainer());
            skin::drawCached (g, "xenonMeterLit", column, paintColumn (1.0f));
        }
    }

    static void drawPhotoBar (juce::Graphics& g, juce::Rectangle<float> r, float linear, bool clipped)
    {
        // The clip light on top, then the blue segments (lit ones bright, the rest faint).
        const auto led = skin::quarterTurn (skin::whiteLed()), clip = skin::quarterTurn (skin::whiteClip());
        const auto segHeight = juce::jmax (3.0f, r.getWidth() * (float) led.getHeight() / (float) led.getWidth());
        const auto clipArea = r.removeFromTop (juce::jmax (3.0f, r.getWidth() * (float) clip.getHeight() / (float) clip.getWidth()));
        g.setOpacity (clipped ? 1.0f : 0.22f);
        g.drawImage (clip, clipArea);
        r.removeFromTop (2.0f);

        const auto lit = juce::jmap (juce::Decibels::gainToDecibels (linear, -60.0f), -60.0f, 0.0f, 0.0f, 1.0f);
        const auto count = juce::jmax (1, (int) (r.getHeight() / segHeight));
        for (int i = 0; i < count; ++i)
        {
            const auto proportion = (float) (i + 1) / (float) count;
            const bool on = proportion <= lit + 0.5f / (float) count;
            g.setOpacity (on ? 1.0f : 0.14f);
            g.drawImage (led, juce::Rectangle<float> (r.getX(), r.getBottom() - (float) (i + 1) * segHeight, r.getWidth(), segHeight));
        }
        g.setOpacity (1.0f);
    }

    juce::String label;
    bool photoLeds = false;
    float clipHold = 0.0f;   // (30ths of a second left; -1 for ever)
    bool clipLit() const noexcept { return clipHold > 0.0f || clipHold < 0.0f; }
    int litL = 0, litR = 0, peakSegL = 0, peakSegR = 0;
    float peakAgeL = 0.0f, peakAgeR = 0.0f;
    float levelL = 0, levelR = 0, peakL = 0, peakR = 0;
    static int& resetGeneration() { static int g = 0; return g; }
    int seenReset = 0;
    bool wantsLayers = false, inLayers = false;
    std::unique_ptr<layers::Overlay> overlay;
    juce::Image layerPicture;
    juce::uint64 layerPictureKey = 0;
};

} // namespace riff
