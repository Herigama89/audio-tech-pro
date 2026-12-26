#include "ConsoleSkin.h"
#include "ConsoleSkinData.h"

namespace atpconsole::ui::skin
{

namespace
{
    constexpr int knobFrames = 61, knobFrame = 112;    // (px: the knob is 88 px in the middle of each frame)
    constexpr float knobInFrame = 88.0f / 112.0f;

    juce::Image load (const void* data, int size)
    {
        return juce::ImageCache::getFromMemory (data, size);
    }

    struct Images
    {
        juce::Image knobRed    = load (ConsoleSkinData::knob_red_png, ConsoleSkinData::knob_red_pngSize);
        juce::Image knobWhite  = load (ConsoleSkinData::knob_white_png, ConsoleSkinData::knob_white_pngSize);
        juce::Image faderWhite = load (ConsoleSkinData::fader_white_png, ConsoleSkinData::fader_white_pngSize);
        juce::Image faderRed   = load (ConsoleSkinData::fader_red_png, ConsoleSkinData::fader_red_pngSize);
        juce::Image vuFace     = load (ConsoleSkinData::vu_face_png, ConsoleSkinData::vu_face_pngSize);
        juce::Image vuBezel    = load (ConsoleSkinData::vu_bezel_png, ConsoleSkinData::vu_bezel_pngSize);
        juce::Image panel      = load (ConsoleSkinData::panel_png, ConsoleSkinData::panel_pngSize);
        juce::Image plate      = load (ConsoleSkinData::fader_plate_png, ConsoleSkinData::fader_plate_pngSize);
        juce::Image bridge     = load (ConsoleSkinData::bridge_png, ConsoleSkinData::bridge_pngSize);
        juce::Image armrest    = load (ConsoleSkinData::armrest_png, ConsoleSkinData::armrest_pngSize);
        juce::Image switchOff  = load (ConsoleSkinData::switch_off_png, ConsoleSkinData::switch_off_pngSize);
        juce::Image switchRed  = load (ConsoleSkinData::switch_red_png, ConsoleSkinData::switch_red_pngSize);
        juce::Image switchWhite = load (ConsoleSkinData::switch_white_png, ConsoleSkinData::switch_white_pngSize);
        juce::Image screw      = load (ConsoleSkinData::screw_png, ConsoleSkinData::screw_pngSize);
    };

    const Images& images()
    {
        static const Images i;
        return i;
    }

    void stretch (juce::Graphics& g, const juce::Image& img, juce::Rectangle<float> r)
    {
        if (img.isValid())
            g.drawImage (img, r, juce::RectanglePlacement::stretchToFit);
    }

    // The VU scale: dB -> needle angle (degrees from upright), as printed on the face
    float needleAngle (float db)
    {
        static const float marks[][2] = { { -20, -46 }, { -10, -30 }, { -7, -21 }, { -5, -13 }, { -3, -4 }, { -2, 2 },
                                          { -1, 8 }, { 0, 15 }, { 1, 25 }, { 2, 34 }, { 3, 45 } };
        if (db <= marks[0][0]) return -50.0f;
        for (size_t i = 0; i + 1 < std::size (marks); ++i)
            if (db <= marks[i + 1][0])
                return juce::jmap (db, marks[i][0], marks[i + 1][0], marks[i][1], marks[i + 1][1]);
        return 50.0f;
    }
}

void drawKnob (juce::Graphics& g, juce::Rectangle<float> bounds, float proportion, Knob kind)
{
    const auto& strip = kind == Knob::red ? images().knobRed : images().knobWhite;
    if (! strip.isValid())
        return;
    const int frame = juce::jlimit (0, knobFrames - 1, juce::roundToInt (proportion * (float) (knobFrames - 1)));
    const float d = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const float full = d / knobInFrame;
    const auto dest = juce::Rectangle<float> (full, full).withCentre (bounds.getCentre());
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (strip, juce::roundToInt (dest.getX()), juce::roundToInt (dest.getY()), juce::roundToInt (full), juce::roundToInt (full),
                 0, frame * knobFrame, knobFrame, knobFrame);
}

void drawFaderCap (juce::Graphics& g, juce::Rectangle<float> cap, bool red)
{
    const auto& img = red ? images().faderRed : images().faderWhite;
    if (! img.isValid())
        return;
    // (the image: a 60 x 96 px cap at (14, 14), on 88 x 124 px with its shadow)
    const float s = cap.getWidth() / 60.0f;
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (img, juce::Rectangle<float> (cap.getX() - 14.0f * s, cap.getY() - 14.0f * s, 88.0f * s, 124.0f * s),
                 juce::RectanglePlacement::stretchToFit);
}

void drawSwitch (juce::Graphics& g, juce::Rectangle<float> r, Switch state)
{
    const auto& img = state == Switch::red ? images().switchRed : state == Switch::white ? images().switchWhite : images().switchOff;
    if (state != Switch::off)
    {
        // (the light around a lit switch)
        const auto c = state == Switch::red ? juce::Colour (0xffff2a1a) : juce::Colour (0xfff2f2f6);
        g.setGradientFill (juce::ColourGradient (c.withAlpha (0.45f), r.getCentreX(), r.getCentreY(),
                                                 c.withAlpha (0.0f), r.getCentreX() + r.getWidth() * 0.9f, r.getCentreY(), true));
        g.fillEllipse (r.expanded (r.getWidth() * 0.45f, r.getHeight() * 0.8f));
    }
    // (the image: 40 x 28 px switch at (6, 6) on 52 x 40 px)
    const float sx = r.getWidth() / 40.0f, sy = r.getHeight() / 28.0f;
    stretch (g, img, juce::Rectangle<float> (r.getX() - 6.0f * sx, r.getY() - 6.0f * sy, 52.0f * sx, 40.0f * sy));
}

void drawVu (juce::Graphics& g, juce::Rectangle<float> area, float levelDb)
{
    const auto& im = images();
    // face 152 x 116 px inside a 172 x 136 px bezel
    const float s = juce::jmin (area.getWidth() / 86.0f, area.getHeight() / 68.0f);
    const auto bezel = juce::Rectangle<float> (86.0f * s, 68.0f * s).withCentre (area.getCentre());
    const auto face = bezel.reduced (5.0f * s);
    stretch (g, im.vuFace, face);

    // the needle, its shadow on the face, and the pivot cover
    {
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (face.toNearestInt());
    const auto pivot = juce::Point<float> (face.getCentreX(), face.getY() + face.getHeight() * 1.02f);
    const float length = face.getHeight() * 0.68f + 2.0f * s;
    const float a = juce::degreesToRadians (needleAngle (levelDb));
    const auto tip = pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * length;
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.drawLine (juce::Line<float> (pivot.translated (2.0f * s, 2.5f * s), tip.translated (2.0f * s, 2.5f * s)), 1.2f * s);
    g.setColour (juce::Colour (0xff101012));
    g.drawLine (juce::Line<float> (pivot, tip), 0.9f * s);
    g.setColour (juce::Colour (0xff121214));
    g.fillEllipse (juce::Rectangle<float> (face.getWidth() * 0.18f, face.getHeight() * 0.40f).withCentre (pivot));
    // (glass)
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.22f), face.getX(), face.getY(),
                                             juce::Colours::white.withAlpha (0.0f), face.getX(), face.getCentreY(), false));
    g.fillRect (face);
    }
    stretch (g, im.vuBezel, bezel);
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> r)       { stretch (g, images().panel, r); }
void drawFaderPlate (juce::Graphics& g, juce::Rectangle<float> r)  { stretch (g, images().plate, r); }
void drawBridge (juce::Graphics& g, juce::Rectangle<float> r)      { stretch (g, images().bridge, r); }
void drawArmrest (juce::Graphics& g, juce::Rectangle<float> r)     { stretch (g, images().armrest, r); }

void drawScrew (juce::Graphics& g, juce::Point<float> c)
{
    stretch (g, images().screw, juce::Rectangle<float> (9.0f, 9.0f).withCentre (c));
}

void drawTape (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRect (r.translated (0.5f, 1.5f));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff3f0e4), r.getX(), r.getY(),
                                             juce::Colour (0xffe0dbc8), r.getX(), r.getBottom(), false));
    g.fillRect (r);
    g.setColour (juce::Colours::black.withAlpha (0.08f));
    g.fillRect (r.removeFromLeft (1.5f));
}

} // namespace atpconsole::ui::skin
