#include "Looks.h"
#include "Theme.h"
#include "Skin.h"
#include <BinaryData.h>
#include <map>

namespace riff::looks
{

namespace
{
    #define RIFF_LOOK_IMAGE(fn, name) \
        juce::Image fn() { static const juce::Image image = juce::ImageCache::getFromMemory (BinaryData::name, BinaryData::name##Size); return image; }

    RIFF_LOOK_IMAGE (capBlack,      look_cap_black_png)
    RIFF_LOOK_IMAGE (capBlackRed,   look_cap_black_red_png)
    RIFF_LOOK_IMAGE (capSilver,     look_cap_silver_png)
    RIFF_LOOK_IMAGE (knobBlack,     look_knob_black_png)
    RIFF_LOOK_IMAGE (knobBlackGold, look_knob_blackyellow_png)
    RIFF_LOOK_IMAGE (knobYellow,    look_knob_yellow_png)
    RIFF_LOOK_IMAGE (knobRed,       look_knob_red_png)
    RIFF_LOOK_IMAGE (buttonWhite,   look_btn_square_white_png)
    RIFF_LOOK_IMAGE (buttonGrey,    look_btn_square_grey_png)
    RIFF_LOOK_IMAGE (buttonRound,   look_btn_round_png)
    RIFF_LOOK_IMAGE (meterBlack,    look_vu_black_png)
    RIFF_LOOK_IMAGE (meterCream,    look_vu_cream_png)
    RIFF_LOOK_IMAGE (meterAmber,    look_vu_amber_png)   // the Dark VU theme's pieces
    RIFF_LOOK_IMAGE (capDark,       look_cap_dark_png)
    RIFF_LOOK_IMAGE (capWhiteGlass, look_cap_whiteglass_png)
    RIFF_LOOK_IMAGE (knobDark,      look_knob_dark_png)
    RIFF_LOOK_IMAGE (buttonDark,    look_btn_dark_png)
    RIFF_LOOK_IMAGE (cap_blue, look_cap_ssl_blue_png)
    RIFF_LOOK_IMAGE (cap_red, look_cap_ssl_red_png)
    RIFF_LOOK_IMAGE (cap_green, look_cap_ssl_green_png)
    RIFF_LOOK_IMAGE (cap_dkgreen, look_cap_ssl_dkgreen_png)
    RIFF_LOOK_IMAGE (cap_brown, look_cap_ssl_brown_png)
    RIFF_LOOK_IMAGE (cap_gold, look_cap_ssl_gold_png)
    RIFF_LOOK_IMAGE (cap_purple, look_cap_ssl_purple_png)
    RIFF_LOOK_IMAGE (cap_white, look_cap_ssl_white_png)
    RIFF_LOOK_IMAGE (cap_grey, look_cap_ssl_grey_png)
    RIFF_LOOK_IMAGE (cap_black, look_cap_ssl_black_png)
    RIFF_LOOK_IMAGE (panKnob, look_knob_pan_png)
    RIFF_LOOK_IMAGE (silverKnob, look_knob_silver_png)
    #undef RIFF_LOOK_IMAGE

    juce::Image capFor (int style)
    {
        switch (style)
        {
            case 4: return skin::whiteCapBlack();
            case 5: return capBlack();
            case 6: return capBlackRed();
            case 7: return capSilver();
            case 8: return capDark();
            case 9: return skin::faderCap();   // (Studio Grey's, with any skin)
            case 10: return capWhiteGlass();   // (the white glass cap: stays white, not in the track's colour)
            default: return {};
        }
    }

    juce::Image knobFor (int style)
    {
        switch (style)
        {
            case 1: return knobBlack();
            case 2: return knobBlackGold();
            case 3: return knobYellow();
            case 4: return knobRed();
            case 7: return knobDark();
            default: return {};
        }
    }

    /** Console caps: the cap knob in the colour nearest a section's (grey when none). */
    juce::Image capIn (juce::Colour c)
    {
        if (c.isTransparent() || c.getSaturation() < 0.22f)
        {
            const auto b = c.isTransparent() ? 0.5f : c.getPerceivedBrightness();
            return b > 0.78f ? cap_white() : b < 0.22f ? cap_black() : cap_grey();
        }
        const auto h = c.getHue(), b = c.getBrightness();
        if (h < 0.04f || h > 0.94f) return cap_red();
        if (h < 0.075f) return b < 0.62f ? cap_brown() : cap_red();
        if (h < 0.18f)  return b < 0.5f ? cap_brown() : cap_gold();
        if (h < 0.47f)  return b < 0.5f ? cap_dkgreen() : cap_green();
        if (h < 0.72f)  return cap_blue();
        return cap_purple();
    }

    /** A key's photo, lit in a colour or unlit (made once per colour: cached). Its bright parts take the colour; the bezel stays. */
    juce::Image keyIn (int style, bool on, juce::Colour colour)
    {
        static std::map<juce::String, juce::Image> cache;
        const auto source = style == 1 ? buttonWhite() : style == 2 ? buttonGrey() : style == 4 ? buttonDark() : buttonRound();
        const auto key = juce::String (style) + (on ? colour.toString() : juce::String ("off"));
        if (auto it = cache.find (key); it != cache.end())
            return it->second;

        auto image = source.convertedToFormat (juce::Image::ARGB);
        image = image.createCopy();
        {
            juce::Image::BitmapData data (image, juce::Image::BitmapData::readWrite);
            for (int y = 0; y < image.getHeight(); ++y)
                for (int x = 0; x < image.getWidth(); ++x)
                {
                    const auto p = data.getPixelColour (x, y);
                    const auto l = p.getPerceivedBrightness();
                    juce::Colour c;
                    if (style == 4)
                    {
                        // The dark key: lit, its face fills with the colour (a little shaded, as the picture's FX key)
                        c = on && p.getAlpha() > 200 && l > 0.07f
                                ? p.interpolatedWith (colour.withMultipliedBrightness (0.62f + 0.9f * l), 0.82f)
                                : p;
                    }
                    else if (style == 2)
                    {
                        // A grey cap: unlit as photographed; lit, its face takes the colour.
                        c = on ? p.interpolatedWith (colour.withBrightness (juce::jmin (1.0f, colour.getBrightness() * (0.55f + 0.6f * l))),
                                                     juce::jlimit (0.0f, 0.85f, (l - 0.25f) * 2.0f))
                               : p;
                    }
                    else if (on)
                    {
                        // Backlit: the light in the key is the colour, brightest where the photo is.
                        const auto lit = juce::Colour::fromHSV (colour.getHue(), colour.getSaturation() * (1.0f - 0.2f * l * l),
                                                                juce::jmin (1.0f, 0.35f + l * 0.85f), 1.0f);
                        c = p.interpolatedWith (lit, juce::jlimit (0.0f, 1.0f, (l - 0.15f) * 1.6f));
                    }
                    else
                    {
                        // Unlit: the same key, its light off (dimmer, greyer).
                        const auto grey = juce::Colour::fromHSV (p.getHue(), p.getSaturation() * 0.25f, p.getBrightness() * 0.42f, 1.0f);
                        c = grey;
                    }
                    data.setPixelColour (x, y, c.withAlpha (p.getAlpha()));
                }
        }
        return cache[key] = image;
    }

    /** A meter photo and where its needle turns: pivot (in the photo's pixels), length, the window it shows in,
        and the needle's angle (radians, 0 = up) at each marked reduction. */
    struct MeterFace
    {
        juce::Image image;
        juce::Point<float> pivot;
        float length;
        juce::Rectangle<float> window;
        std::vector<std::pair<float, float>> marks;   // (dB of reduction, angle)
        juce::Colour needle;
    };

    const MeterFace* meterFor (int style)
    {
        auto deg = [] (float d) { return juce::degreesToRadians (d); };
        static const MeterFace black { meterBlack(), { 266.5f, 325.5f }, 250.0f, { 38.0f, 43.0f, 480.0f, 212.0f },
                                       { { 0.0f, deg (-37.2f) }, { 4.0f, deg (-21.7f) }, { 8.0f, deg (-6.5f) },
                                         { 12.0f, deg (8.8f) }, { 16.0f, deg (24.3f) }, { 20.0f, deg (39.1f) } },
                                       juce::Colour (0xffeceeee) };
        // A VU's scale read as reduction: 0 at the "0" mark, 20 at "20" (its other marks between).
        static const MeterFace cream { meterCream(), { 200.0f, 322.6f }, 212.0f, { 12.0f, 12.0f, 398.0f, 216.0f },
                                       { { 0.0f, deg (16.7f) }, { 1.0f, deg (10.9f) }, { 3.0f, deg (0.0f) }, { 5.0f, deg (-9.96f) },
                                         { 7.0f, deg (-18.85f) }, { 10.0f, deg (-24.3f) }, { 20.0f, deg (-32.6f) } },
                                       juce::Colour (0xff1b1a18) };
        // The Dark VU theme's amber meter, read as reduction: 0 at its "0" (where the red starts), 20 at the far left.
        static const MeterFace amber { meterAmber(), { 82.3f, 103.0f }, 88.0f, { 3.0f, 3.0f, 161.0f, 73.0f },
                                       { { 0.0f, deg (15.5f) }, { 1.0f, deg (8.0f) }, { 2.0f, deg (1.5f) }, { 3.0f, deg (-5.5f) },
                                         { 5.0f, deg (-15.5f) }, { 7.0f, deg (-23.0f) }, { 10.0f, deg (-32.0f) }, { 20.0f, deg (-45.5f) } },
                                       juce::Colour (0xffeadfc4) };
        return style == 1 ? &black : style == 2 ? &cream : style == 3 ? &amber : nullptr;
    }

    /** The same amber meter as a VU (its marks: -20, -10, -7, -5, -3, -2, -1, 0, +1, +2, +3) */
    const MeterFace& levelVu()
    {
        auto deg = [] (float d) { return juce::degreesToRadians (d); };
        static const MeterFace vu { meterAmber(), { 82.3f, 103.0f }, 88.0f, { 3.0f, 3.0f, 161.0f, 73.0f },
                                    { { -20.0f, deg (-45.5f) }, { -10.0f, deg (-32.0f) }, { -7.0f, deg (-23.0f) }, { -5.0f, deg (-15.5f) },
                                      { -3.0f, deg (-5.5f) }, { -2.0f, deg (1.5f) }, { -1.0f, deg (8.0f) }, { 0.0f, deg (15.5f) },
                                      { 1.0f, deg (25.0f) }, { 2.0f, deg (34.5f) }, { 3.0f, deg (46.5f) } },
                                    juce::Colour (0xffeadfc4) };
        return vu;
    }

    float meterAngle (const MeterFace& m, float db)
    {
        db = juce::jlimit (m.marks.front().first, m.marks.back().first, db);
        for (size_t i = 1; i < m.marks.size(); ++i)
            if (db <= m.marks[i].first)
            {
                const auto [d0, a0] = m.marks[i - 1];
                const auto [d1, a1] = m.marks[i];
                return a0 + (a1 - a0) * (db - d0) / juce::jmax (1.0e-3f, d1 - d0);
            }
        return m.marks.back().second;
    }
}

juce::StringArray faderNames()
{
    return { "Skin's own", "Classic", "Studio White (photo cap)", "Xenon (glass cap)", "REAPER theme's",
             "Black (photo)", "Black long-throw", "Black, red line", "Silver console", "Dark VU (picture)",
             "Studio Grey (picture)", "White glass", "Slate (teal-lit)" };
}

juce::StringArray knobNames()
{
    return { "Skin's own", "Classic", "Black, white line", "Black, yellow pointer", "Yellow cap", "Red",
             "Studio White (LED ring)", "Xenon (glass)", "Dark VU (picture)", "Console caps", "Knurled black" };
}

juce::StringArray buttonNames()
{
    return { "Skin's own", "Classic", "Square backlit", "Square grey", "Round lamp", "Dark square (picture)" };
}

juce::StringArray meterNames()
{
    return { "Skin's own", "Classic", "Black compression meter", "Cream VU", "Amber VU (picture)" };
}

namespace
{
    /** Slate's fader cap: two-tone slate, rounded, a hairline edge, a teal line just above its middle. */
    bool slateCapRed = false;

    void drawSlateCap (juce::Graphics& g, juce::Rectangle<float> r, bool vertical, float opacity)
    {
        juce::Graphics::ScopedSaveState state (g);
        g.setOpacity (opacity);
        if (! vertical)
        {
            // (lying on its side: drawn upright, turned)
            g.addTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi, r.getCentreX(), r.getCentreY()));
            r = juce::Rectangle<float> (r.getHeight(), r.getWidth()).withCentre (r.getCentre());
        }
        // Audio Terminal: a dark ridged cap with a white line across it (red on the master), casting a long soft shadow
        const auto radius = juce::jmin (3.0f, r.getWidth() * 0.12f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (r.translated (4.0f, 14.0f).expanded (3.0f), radius + 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (r.translated (2.0f, 6.0f).expanded (1.0f), radius + 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.9f));
        g.fillRoundedRectangle (r.translated (0.0f, 1.0f), radius);
        juce::ColourGradient body (juce::Colour (0xff3b4148), 0.0f, r.getY(), juce::Colour (0xff3b4148), 0.0f, r.getBottom(), false);
        body.addColour (0.40, juce::Colour (0xff23272c));
        body.addColour (0.50, juce::Colour (0xff0e1012));
        body.addColour (0.60, juce::Colour (0xff23272c));
        g.setGradientFill (body);
        g.fillRoundedRectangle (r, radius);
        g.setColour (juce::Colour (0xff7a838c));
        g.drawHorizontalLine (juce::roundToInt (r.getY() + 1.0f), r.getX() + radius, r.getRight() - radius);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
        const auto line = juce::Rectangle<float> (r.getX() + 2.0f, r.getCentreY() - 1.0f, r.getWidth() - 4.0f, 2.0f);
        if (slateCapRed)
        {
            g.setColour (juce::Colour (0xffff3b30).withAlpha (0.45f));
            g.fillRect (line.expanded (0.0f, 1.5f));
            g.setColour (juce::Colour (0xffff3b30));
        }
        else
            g.setColour (juce::Colour (0xfff2f4f6));
        g.fillRect (line);
    }
}

void setRedCapLine (bool red) noexcept { slateCapRed = red; }

float capWidthForHeight (float height)
{
    if (theme::faderStyle() == 11)
        return height * 30.0f / 44.0f;
    const auto cap = capFor (theme::faderStyle());
    return cap.isValid() ? height * (float) cap.getWidth() / (float) juce::jmax (1, cap.getHeight()) : height * 0.55f;
}

juce::Image whiteGlassCap() { return capWhiteGlass(); }

bool drawFaderCap (juce::Graphics& g, juce::Rectangle<float> cap, bool vertical, float opacity)
{
    if (theme::faderStyle() == 11)
    {
        drawSlateCap (g, vertical ? juce::Rectangle<float> (cap.getHeight() * 30.0f / 44.0f, cap.getHeight()).withCentre (cap.getCentre()) : cap,
                      vertical, opacity);
        return true;
    }
    const auto image = capFor (theme::faderStyle());
    if (! image.isValid())
        return false;
    juce::Graphics::ScopedSaveState state (g);
    g.setOpacity (opacity);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    const auto aspect = (float) image.getWidth() / (float) image.getHeight();
    if (vertical)
    {
        const auto h = cap.getHeight();
        g.drawImage (image, juce::Rectangle<float> (h * aspect, h).withCentre (cap.getCentre()));
    }
    else
    {
        // Lying on its side (the track headers' faders run across): its width across the slot.
        const auto s = cap.getHeight() / (float) image.getWidth();
        g.drawImageTransformed (image, juce::AffineTransform::translation (-(float) image.getWidth() * 0.5f, -(float) image.getHeight() * 0.5f)
                                           .scaled (s)
                                           .rotated (juce::MathConstants<float>::halfPi)
                                           .translated (cap.getCentreX(), cap.getCentreY()));
    }
    return true;
}

bool drawKnurledKnob (juce::Graphics& g, juce::Rectangle<float> area, float proportion, float startAngle, float endAngle,
                      bool fromCentre, bool enabled, juce::Colour cap, juce::Colour ring)
{
    // Audio Terminal's console knob: a black knurled body raised off the panel (a soft shadow), a lit rim,
    // a coloured cap set into its top (silver unless the knob has its own), a glossy highlight, and a
    // white pointer with a dark outline. Drawn in a 40-unit box.
    juce::ignoreUnused (fromCentre);
    const auto size = juce::jmin (area.getWidth(), area.getHeight());
    if (size < 6.0f)
        return false;
    const auto u = size / 40.0f;
    const auto alpha = enabled ? 1.0f : 0.45f;
    proportion = juce::jlimit (0.0f, 1.0f, proportion);
    const auto to = startAngle + proportion * (endAngle - startAngle);
    const auto box = juce::Rectangle<float> (size, size).withCentre (area.getCentre());
    const auto c = juce::Point<float> (box.getX() + 19.0f * u, box.getY() + 18.6f * u);
    const auto at = [&] (float r) { return juce::Rectangle<float> (r * 2.0f * u, r * 2.0f * u).withCentre (c); };

    // the scale's two ends
    g.setColour (juce::Colour (0xffcfd5db).withAlpha (alpha));
    for (const auto a : { startAngle, endAngle })
        g.fillEllipse (juce::Rectangle<float> (2.0f * u, 2.0f * u).withCentre (c + juce::Point<float> (18.0f * u * std::sin (a), -18.0f * u * std::cos (a))));

    // the shadow: soft, down and to the right
    for (int i = 4; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.12f * alpha));
        g.fillEllipse (at (14.0f + (float) i * 0.9f).translated (1.2f * u, 3.4f * u));
    }

    // the side (the knurled skirt below the top)
    const auto side = at (14.0f).translated (0.0f, 1.6f * u);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c3035), 0.0f, side.getY(), juce::Colour (0xff08090a), 0.0f, side.getBottom(), false));
    g.setOpacity (alpha);
    g.fillEllipse (side);
    {
        const int ridges = juce::jlimit (30, 90, juce::roundToInt (size * 1.8f));
        g.setColour (juce::Colours::black.withAlpha (0.5f * alpha));
        const auto sc = side.getCentre();
        for (int i = 0; i < ridges; ++i)
        {
            const auto a = juce::MathConstants<float>::twoPi * (float) i / (float) ridges;
            g.drawLine (sc.x + std::cos (a) * 12.8f * u, sc.y + std::sin (a) * 12.8f * u, sc.x + std::cos (a) * 14.0f * u, sc.y + std::sin (a) * 14.0f * u, juce::jmax (0.5f, 0.6f * u));
        }
    }

    // the top, lit from the top left, with a rim light above and dark below
    const auto top = at (13.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4b5157), top.getX() + top.getWidth() * 0.38f, top.getY() + top.getHeight() * 0.28f,
                                             juce::Colour (0xff16181b), top.getRight(), top.getBottom(), true));
    g.setOpacity (alpha);
    g.fillEllipse (top);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff8d959d).withAlpha (alpha), 0.0f, top.getY(), juce::Colour (0xff0b0c0e).withAlpha (alpha), 0.0f, top.getBottom(), false));
    g.drawEllipse (top.reduced (0.45f * u), 0.9f * u);

    // the cap: silver unless the knob has its own colour; dished (dark above, light below), a bright rim
    const auto capArea = at (7.4f);
    const auto tint = cap.isTransparent() ? juce::Colour (0xffcfd4da) : cap;
    g.setColour (tint.withMultipliedAlpha (alpha));
    g.fillEllipse (capArea);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.38f * alpha), 0.0f, capArea.getY(),
                                             juce::Colours::white.withAlpha (0.32f * alpha), 0.0f, capArea.getBottom(), false));
    g.fillEllipse (capArea);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.7f * alpha), 0.0f, capArea.getY(),
                                             juce::Colours::black.withAlpha (0.6f * alpha), 0.0f, capArea.getBottom(), false));
    g.drawEllipse (capArea, 0.8f * u);

    if (! ring.isTransparent())
    {
        g.setColour (ring.withMultipliedAlpha (alpha));
        g.drawEllipse (at (8.6f), 1.3f * u);
    }

    // gloss: a highlight curving along the top left, a soft shine, a spot on the cap
    {
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, 11.0f * u, 11.0f * u, 0.0f, -1.95f, 0.55f, true);
        g.setColour (juce::Colours::white.withAlpha (0.32f * alpha));
        g.strokePath (arc, juce::PathStrokeType (1.6f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (juce::Colours::white.withAlpha (0.16f * alpha));
        g.fillEllipse (juce::Rectangle<float> (11.6f * u, 4.6f * u).withCentre ({ box.getX() + 16.4f * u, box.getY() + 11.2f * u }));
        juce::Path spot;
        spot.addEllipse (juce::Rectangle<float> (6.8f * u, 3.4f * u).withCentre ({ box.getX() + 16.9f * u, box.getY() + 15.9f * u }));
        spot.applyTransform (juce::AffineTransform::rotation (-0.49f, box.getX() + 16.9f * u, box.getY() + 15.9f * u));
        g.setColour (juce::Colours::white.withAlpha (0.42f * alpha));
        g.fillPath (spot);
    }

    // the pointer: white, outlined dark, from the cap to the edge
    const auto p0 = c + juce::Point<float> (2.6f * u * std::sin (to), -2.6f * u * std::cos (to));
    const auto p1 = c + juce::Point<float> (12.2f * u * std::sin (to), -12.2f * u * std::cos (to));
    g.setColour (juce::Colours::black.withAlpha (0.6f * alpha));
    g.drawLine ({ p0, p1 }, 2.6f * u);
    g.setColour (juce::Colour (0xfff4f6f8).withAlpha (alpha));
    g.drawLine ({ p0, p1 }, 1.5f * u);
    return true;
}

void drawMetalPanel (juce::Graphics& g, juce::Rectangle<float> area, float corner)
{
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (area.translated (0.0f, 3.0f).expanded (0.5f), corner + 1.0f);
    juce::ColourGradient metal (juce::Colour (0xff262628), area.getX(), 0.0f, juce::Colour (0xff262628), area.getRight(), 0.0f, false);
    metal.addColour (0.12, juce::Colour (0xff3b3b3f));
    metal.addColour (0.88, juce::Colour (0xff37373b));
    g.setGradientFill (metal);
    g.fillRoundedRectangle (area, corner);
    // fine brushing
    {
        juce::Graphics::ScopedSaveState state (g);
        juce::Path clip;
        clip.addRoundedRectangle (area, corner);
        g.reduceClipRegion (clip);
        juce::Random rnd (7);
        for (float y = area.getY(); y < area.getBottom(); y += 2.0f)
        {
            g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.018f + 0.02f * rnd.nextFloat()));
            g.fillRect (area.getX(), y, area.getWidth(), 1.0f);
        }
    }
    g.setColour (juce::Colour (0xff111111));
    g.drawRoundedRectangle (area.reduced (0.5f), corner, 1.0f);
    g.setColour (juce::Colour (0xff5a5a60));
    g.drawLine (area.getX() + corner, area.getY() + 1.5f, area.getRight() - corner, area.getY() + 1.5f, 1.0f);
}

void drawGlossySlot (juce::Graphics& g, juce::Rectangle<float> area, float corner, juce::Colour base)
{
    g.setColour (base);
    g.fillRoundedRectangle (area, corner);
    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (area.withHeight (area.getHeight() * 0.5f).toNearestInt());
        juce::ColourGradient shine (juce::Colours::white.withAlpha (0.16f), 0.0f, area.getY(), juce::Colours::white.withAlpha (0.04f), 0.0f, area.getCentreY(), false);
        g.setGradientFill (shine);
        g.fillRoundedRectangle (area, corner);
    }
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawLine (area.getX() + corner, area.getY() + 1.0f, area.getRight() - corner, area.getY() + 1.0f, 1.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (area.reduced (0.5f), corner, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.1f));
    g.drawLine (area.getX() + corner, area.getBottom() + 0.5f, area.getRight() - corner, area.getBottom() + 0.5f, 1.0f);
}

bool drawKnob (juce::Graphics& g, juce::Rectangle<float> area, float proportion, float startAngle, float endAngle,
               bool fromCentre, bool enabled, juce::Colour section, bool pan)
{
    const auto style = theme::knobStyle();
    if (style == 9)
        return drawKnurledKnob (g, area, proportion, startAngle, endAngle, fromCentre, enabled, section);
    if (style == 8)
        return drawCapKnob (g, area, proportion, startAngle, endAngle, fromCentre, enabled, section, pan);
    if (style == 5)
    {
        skin::drawPhotoKnob (g, area, proportion, startAngle, endAngle, fromCentre, enabled);
        return true;
    }
    if (style == 6)
    {
        skin::drawXenonKnob (g, area, proportion, startAngle, endAngle, enabled);
        return true;
    }
    const auto image = knobFor (style);
    if (! image.isValid())
        return false;

    const auto size = juce::jmin (area.getWidth(), area.getHeight());
    const auto centre = area.getCentre();
    const auto alpha = enabled ? 1.0f : 0.45f;
    proportion = juce::jlimit (0.0f, 1.0f, proportion);
    const auto to = startAngle + proportion * (endAngle - startAngle);

    // Its scale: dots round it, the ones up to the value lit (from the centre for pan and gains).
    const auto dotRadius = size * 0.47f;
    const auto from = startAngle + (fromCentre ? 0.5f : 0.0f) * (endAngle - startAngle);
    const int dots = size > 40.0f ? 11 : 7;
    for (int i = 0; i < dots; ++i)
    {
        const auto a = startAngle + (endAngle - startAngle) * (float) i / (float) (dots - 1);
        const bool lit = (a >= juce::jmin (from, to) - 0.01f && a <= juce::jmax (from, to) + 0.01f);
        const auto p = juce::Point<float> (centre.x + dotRadius * std::sin (a), centre.y - dotRadius * std::cos (a));
        const auto r = juce::jmax (0.9f, size * 0.025f);
        g.setColour ((lit ? theme::accent : juce::Colour (0xffb9bcc0)).withAlpha ((lit ? 0.95f : 0.55f) * alpha));
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (p));
    }

    // The knob, turned (the photo's pointer is up), with a soft shadow under it.
    const auto knobSize = size * 0.78f;
    const auto knob = juce::Rectangle<float> (knobSize, knobSize).withCentre (centre);
    g.setColour (juce::Colours::black.withAlpha (0.35f * alpha));
    g.fillEllipse (knob.translated (knobSize * 0.03f, knobSize * 0.06f));
    juce::Graphics::ScopedSaveState state (g);
    g.setOpacity (alpha);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    const auto scale = knobSize / (float) image.getWidth();
    g.drawImageTransformed (image, juce::AffineTransform::translation (-(float) image.getWidth() * 0.5f, -(float) image.getHeight() * 0.5f)
                                       .scaled (scale)
                                       .rotated (to)
                                       .translated (centre.x, centre.y));
    return true;
}

juce::Image silverKnobIn (juce::Colour skirt)
{
    static std::map<juce::uint32, juce::Image> made;
    const auto plain = skirt.isTransparent() || skirt.getPerceivedBrightness() < 0.06f;
    const auto key = plain ? 0u : skirt.getARGB();
    if (auto it = made.find (key); it != made.end())
        return it->second;
    auto source = silverKnob();
    if (! source.isValid())
        return {};
    if (plain)
        return made[key] = source;
    // Only the skirt (outside the silver cap) painted: its own light and shade kept, a little of its shine on top
    auto image = source.convertedToFormat (juce::Image::ARGB).createCopy();
    const int w = image.getWidth(), h = image.getHeight();
    const auto half = (float) w * 0.5f, capR = 58.6f / 88.0f;
    juce::Image::BitmapData data (image, juce::Image::BitmapData::readWrite);
    std::vector<float> ring;
    for (int y = 0; y < h; y += 2)
        for (int x = 0; x < w; x += 2)
        {
            const auto r = std::hypot ((float) x - half + 0.5f, (float) y - half + 0.5f) / half;
            if (r > 0.72f && r < 0.95f)
            {
                const auto c = data.getPixelColour (x, y);
                ring.push_back ((c.getFloatRed() + c.getFloatGreen() + c.getFloatBlue()) / 3.0f);
            }
        }
    std::nth_element (ring.begin(), ring.begin() + (long) ring.size() / 2, ring.end());
    const auto base = ring.empty() ? 0.12f : juce::jmax (1.0e-3f, ring[ring.size() / 2]);
    const float col[] { skirt.getFloatRed(), skirt.getFloatGreen(), skirt.getFloatBlue() };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const auto r = std::hypot ((float) x - half + 0.5f, (float) y - half + 0.5f) / half;
            const auto amount = juce::jlimit (0.0f, 1.0f, (r - capR) * half / 1.2f);
            if (amount <= 0.0f)
                continue;
            const auto c = data.getPixelColour (x, y);
            if (c.getAlpha() == 0)
                continue;
            const auto lum = (c.getFloatRed() + c.getFloatGreen() + c.getFloatBlue()) / 3.0f;
            const auto shade = juce::jlimit (0.25f, 2.6f, lum / base) * 0.58f;
            const auto spec = juce::jmax (0.0f, lum - base * 1.6f) * 0.7f;
            const float was[] { c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue() };
            float out[3];
            for (int k = 0; k < 3; ++k)
                out[k] = was[k] * (1.0f - amount) + juce::jlimit (0.0f, 1.0f, col[k] * shade + spec) * amount;
            data.setPixelColour (x, y, juce::Colour::fromFloatRGBA (out[0], out[1], out[2], c.getFloatAlpha()));
        }
    return made[key] = image;
}

bool drawSilverKnob (juce::Graphics& g, juce::Rectangle<float> area, float proportion, float startAngle, float endAngle,
                     juce::Colour skirt, juce::Colour ring, bool fromCentre, bool enabled)
{
    const auto image = silverKnobIn (skirt);
    if (! image.isValid())
        return false;
    const auto size = juce::jmin (area.getWidth(), area.getHeight());
    const auto centre = area.getCentre();
    proportion = juce::jlimit (0.0f, 1.0f, proportion);
    const auto to = startAngle + proportion * (endAngle - startAngle);
    const auto alpha = enabled ? 1.0f : 0.45f;
    // its ring: a faint track, the setting's part glowing in the ring's colour
    const auto ringR = size * 0.5f - juce::jmax (2.0f, size * 0.04f);
    const auto width = juce::jmax (1.6f, size * 0.035f);
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, ringR, ringR, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colours::white.withAlpha (0.13f * alpha));
    g.strokePath (track, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (! ring.isTransparent())
    {
        const auto from = fromCentre ? (startAngle + endAngle) * 0.5f : startAngle;
        if (std::abs (to - from) > 0.01f)
        {
            juce::Path lit;
            lit.addCentredArc (centre.x, centre.y, ringR, ringR, 0.0f, juce::jmin (from, to), juce::jmax (from, to), true);
            g.setColour (ring.withAlpha (0.28f * alpha));
            g.strokePath (lit, juce::PathStrokeType (width * 3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (ring.withAlpha (0.5f * alpha));
            g.strokePath (lit, juce::PathStrokeType (width * 1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (ring.brighter (0.35f).withAlpha (alpha));
            g.strokePath (lit, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
    // the knob (it doesn't turn: its light stays where it is), its shadow under it
    const auto body = juce::Rectangle<float> (size * 0.78f, size * 0.78f).withCentre (centre);
    g.setColour (juce::Colours::black.withAlpha (0.4f * alpha));
    g.fillEllipse (body.translated (size * 0.012f, size * 0.03f).expanded (size * 0.01f));
    {
        juce::Graphics::ScopedSaveState state (g);
        g.setOpacity (alpha);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (image, body, juce::RectanglePlacement::stretchToFit);
    }
    // the pointer: a line on the skirt, turned round the knob's centre (only it moves)
    const auto bodyR = body.getWidth() * 0.5f;
    const juce::Point<float> dir (std::sin (to), -std::cos (to));
    const auto light = skirt.isTransparent() || skirt.getPerceivedBrightness() < 0.45f;
    const auto lineW = juce::jmax (1.4f, bodyR * 0.09f);
    if (! light)
    {
        g.setColour (juce::Colours::white.withAlpha (0.28f * alpha));
        g.drawLine ({ centre + dir * (bodyR * 0.70f) + juce::Point<float> (0.6f, 1.0f), centre + dir * (bodyR * 0.94f) + juce::Point<float> (0.6f, 1.0f) }, lineW);
    }
    g.setColour ((light ? juce::Colour (0xfff0f0ec) : juce::Colour (0xff111113)).withAlpha (alpha));
    g.drawLine ({ centre + dir * (bodyR * 0.70f), centre + dir * (bodyR * 0.94f) }, lineW);
    return true;
}

bool drawCapKnob (juce::Graphics& g, juce::Rectangle<float> area, float proportion, float startAngle, float endAngle,
                  bool fromCentre, bool enabled, juce::Colour section, bool pan)
{
    const auto image = pan ? panKnob() : capIn (section);
    if (! image.isValid())
        return false;
    const auto size = juce::jmin (area.getWidth(), area.getHeight());
    const auto centre = area.getCentre();
    const auto alpha = enabled ? 1.0f : 0.45f;
    proportion = juce::jlimit (0.0f, 1.0f, proportion);
    const auto to = startAngle + proportion * (endAngle - startAngle);
    // Its printed scale: short white ticks round it (big enough to print), longer at the ends and the middle
    if (size > 30.0f)
    {
        const int ticks = size > 56.0f ? 21 : 11;
        for (int i = 0; i < ticks; ++i)
        {
            const auto a = startAngle + (endAngle - startAngle) * (float) i / (float) (ticks - 1);
            const bool major = i == 0 || i == ticks - 1 || i == ticks / 2;
            const auto r0 = size * 0.43f, r1 = size * (major ? 0.5f : 0.47f);
            g.setColour (juce::Colours::white.withAlpha ((major ? 0.75f : 0.45f) * alpha));
            g.drawLine ({ centre.x + r0 * std::sin (a), centre.y - r0 * std::cos (a), centre.x + r1 * std::sin (a), centre.y - r1 * std::cos (a) },
                        juce::jmax (0.8f, size * 0.018f));
        }
    }
    juce::ignoreUnused (fromCentre);
    // The knob (its shadow ring is in the picture), turned: its pointer is up in the picture
    const auto knobSize = size * (size > 30.0f ? 0.84f : 0.98f);
    juce::Graphics::ScopedSaveState state (g);
    g.setOpacity (alpha);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    const auto scale = knobSize / (float) image.getWidth();
    g.drawImageTransformed (image, juce::AffineTransform::translation (-(float) image.getWidth() * 0.5f, -(float) image.getHeight() * 0.5f)
                                       .scaled (scale)
                                       .rotated (to)
                                       .translated (centre.x, centre.y));
    return true;
}

bool drawButton (juce::Graphics& g, juce::Rectangle<float> area, bool on, juce::Colour onColour, bool over, bool down)
{
    const auto style = theme::buttonStyle();
    if (style < 1 || style > 4 || area.isEmpty())
        return false;

    const auto image = keyIn (style, on, onColour);
    juce::Graphics::ScopedSaveState state (g);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    auto target = area;
    if (style == 3)
        target = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), area.getHeight()), juce::jmin (area.getWidth(), area.getHeight()));
    if (down)
        target = target.reduced (0.6f);
    if (on)
    {
        // The light spills round it a little.
        g.setColour (onColour.withAlpha (0.25f));
        if (style == 3)
            g.fillEllipse (target.expanded (2.0f));
        else
            g.fillRoundedRectangle (target.expanded (1.5f), 3.0f);
    }
    g.setOpacity (1.0f);   // (an image is drawn at the current colour's opacity)
    g.drawImage (image, target);
    if (over && ! down)
    {
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        if (style == 3)
            g.fillEllipse (target.reduced (target.getWidth() * 0.15f));
        else
            g.fillRect (target.reduced (target.getWidth() * 0.15f, target.getHeight() * 0.15f));
    }
    return true;
}

juce::Colour buttonTextColour (bool on, juce::Colour onColour)
{
    const auto style = theme::buttonStyle();
    if (style == 2)
        return on ? (onColour.getPerceivedBrightness() > 0.55f ? juce::Colour (0xff111214) : juce::Colours::white) : juce::Colour (0xff1c1d20);
    if (on)
        return juce::Colour (0xff111214);    // dark on the lit key
    return juce::Colour (0xffd9dcdf);
}

static bool drawFace (juce::Graphics& g, juce::Rectangle<float> area, const MeterFace& face, float value, bool keepProportion);

static int meterStyleOverride = -2;
void setMeterStyleOverride (int style) noexcept { meterStyleOverride = style; }

bool drawMeter (juce::Graphics& g, juce::Rectangle<float> area, float reductionDb)
{
    const auto* m = meterFor (meterStyleOverride != -2 ? meterStyleOverride : theme::meterStyle());
    if (m == nullptr || ! m->image.isValid())
        return false;
    return drawFace (g, area, *m, reductionDb, true);
}

bool drawLevelVu (juce::Graphics& g, juce::Rectangle<float> area, float vu, bool stretch)
{
    return drawFace (g, area, levelVu(), vu, ! stretch);
}

bool drawStripCompMeter (juce::Graphics& g, juce::Rectangle<float> area, float reductionDb)
{
    const auto* black = meterFor (1);
    return black != nullptr && drawFace (g, area, *black, reductionDb, false);
}

static bool drawFace (juce::Graphics& g, juce::Rectangle<float> area, const MeterFace& face, float value, bool keepProportion)
{
    const auto* m = &face;
    const auto reductionDb = value;
    if (! m->image.isValid())
        return false;

    // The photo, kept in proportion, centred in the area (or filling it: a strip's VU is as wide as the strip).
    const auto iw = (float) m->image.getWidth(), ih = (float) m->image.getHeight();
    const auto sx = keepProportion ? juce::jmin (area.getWidth() / iw, area.getHeight() / ih) : area.getWidth() / iw;
    const auto sy = keepProportion ? sx : area.getHeight() / ih;
    const auto scale = juce::jmin (sx, sy);
    const auto placed = keepProportion ? juce::Rectangle<float> (iw * sx, ih * sy).withCentre (area.getCentre()) : area;
    const auto toArea = [placed, sx, sy] (juce::Point<float> p) { return placed.getPosition() + juce::Point<float> (p.x * sx, p.y * sy); };

    juce::Graphics::ScopedSaveState state (g);
    // The photo, scaled once for this size (a scaled photo on every needle move, on every strip, was heavy)
    if (placed.getWidth() >= 1.0f && placed.getHeight() >= 1.0f)
    {
        const auto at = placed.getSmallestIntegerContainer();
        const auto image = m->image;
        skin::drawCached (g, "meterFace" + juce::String ((juce::int64) image.getPixelData().get()), at,
                          [image, size = at.withZeroOrigin().toFloat()] (juce::Graphics& ig)
                          {
                              ig.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                              ig.drawImage (image, size, juce::RectanglePlacement::stretchToFit);
                          });
    }

    // The needle, in the window only.
    const auto window = juce::Rectangle<float> (toArea (m->window.getPosition()), toArea (m->window.getBottomRight()));
    g.reduceClipRegion (window.toNearestInt());
    const auto pivot = toArea (m->pivot);
    const auto a = meterAngle (*m, reductionDb);
    const auto tip = toArea ({ m->pivot.x + m->length * std::sin (a), m->pivot.y - m->length * std::cos (a) });
    const auto width = juce::jmax (1.0f, 2.2f * scale * 2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.drawLine (juce::Line<float> (pivot.translated (3.0f * scale * 2.0f, 2.0f * scale * 2.0f), tip.translated (3.0f * scale * 2.0f, 2.0f * scale * 2.0f)), width);
    g.setColour (m->needle);
    g.drawLine (juce::Line<float> (pivot, tip), width);
    return true;
}

} // namespace riff::looks
