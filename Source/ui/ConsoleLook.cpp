#include "LevelMeter.h"
#include "Profile.h"
#include "ConsoleLook.h"
#include "Theme.h"
#include "ToolIcons.h"
#include "Skin.h"
#include "ThemePack.h"
#include "Looks.h"
#include "PluginNames.h"
#include "Pictures.h"

namespace riff
{

namespace
{
    const juce::Identifier knobProperty { "atpKnob" }, ticksProperty { "atpTicks" },
                           lightProperty { "atpLight" }, keyProperty { "atpKey" }, faderProperty { "atpFader" };

    juce::Colour capColour (int knob)
    {
        switch (static_cast<look::Knob> (knob))
        {
            case look::Knob::cream: return theme::knobCream;
            case look::Knob::blue:  return theme::knobBlue;
            case look::Knob::red:   return theme::knobRed;
            case look::Knob::black: break;
        }
        return theme::knobBlack;
    }

    bool isLight (const juce::Component& c)
    {
        return (bool) c.getProperties().getWithDefault (lightProperty, false);
    }

    juce::Point<float> onCircle (juce::Point<float> centre, float radius, float angle)
    {
        return centre + juce::Point<float> (radius * std::sin (angle), -radius * std::cos (angle));
    }

}

//==============================================================================
ConsoleLook::ConsoleLook()
{
    theme::apply (*this);
}

void ConsoleLook::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                    float startAngle, float endAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (1.0f);
    const auto ring = capColour (slider.getProperties().getWithDefault (knobProperty, (int) look::Knob::black));
    const bool fromCentre = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0;
    // Knurled (Slate): a black knob, or with a coloured cap when the knob has one (the bus compressor's Threshold, Make-up)
    if (theme::knobStyle() == 9)
    {
        const auto tint = slider.getProperties()["capTint"];
        if (looks::drawKnurledKnob (g, bounds, sliderPos, startAngle, endAngle, fromCentre, slider.isEnabled(),
                                    tint.isVoid() ? juce::Colour() : juce::Colour ((juce::uint32) (juce::int64) tint)))
            return;
    }
    // Console caps: the cap in the knob's colour, or the pan knob for a pan
    if (theme::knobStyle() == 8
        && looks::drawCapKnob (g, bounds, sliderPos, startAngle, endAngle, fromCentre, slider.isEnabled(), ring, look::isPanKnob (slider)))
        return;
    look::drawNeonKnob (g, bounds, sliderPos, startAngle, endAngle, ring, fromCentre, slider.isEnabled(), isLight (slider));
}

int ConsoleLook::getSliderThumbRadius (juce::Slider& slider)
{
    if (slider.getSliderStyle() == juce::Slider::LinearVertical)
        return 15;
    if (slider.getSliderStyle() == juce::Slider::LinearHorizontal)
        return 7;
    return LookAndFeel_V4::getSliderThumbRadius (slider);
}

void ConsoleLook::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                    float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearVertical && style != juce::Slider::LinearHorizontal)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
        return;
    }

    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
    const auto light = isLight (slider);
    const auto alpha = slider.isEnabled() ? 1.0f : 0.5f;

    if (style == juce::Slider::LinearVertical)
    {
        const auto cx = bounds.getCentreX();

        // Scale marks either side of the slot
        g.setColour ((light ? theme::stripInk : theme::text).withAlpha (0.45f * alpha));
        for (int i = 0; i <= 10; ++i)
        {
            const auto ty = bounds.getY() + bounds.getHeight() * (float) i / 10.0f;
            const auto len = (i % 5 == 0) ? 7.0f : 4.0f;
            g.fillRect (cx - 9.0f - len, ty - 0.5f, len, 1.0f);
            g.fillRect (cx + 9.0f, ty - 0.5f, len, 1.0f);
        }

        // Slot
        const auto slot = juce::Rectangle<float> (cx - 2.5f, bounds.getY() - 4.0f, 5.0f, bounds.getHeight() + 8.0f);
        g.setColour (juce::Colour (0xff141416).withAlpha (alpha));
        g.fillRoundedRectangle (slot, 2.5f);
        g.setColour (juce::Colours::white.withAlpha (light ? 0.5f : 0.08f));
        g.drawLine (slot.getRight() + 0.5f, slot.getY() + 2.0f, slot.getRight() + 0.5f, slot.getBottom() - 2.0f, 1.0f);

        const auto capWidth = juce::jlimit (16.0f, 26.0f, bounds.getWidth() - 4.0f);
        look::drawFaderCap (g, juce::Rectangle<float> (capWidth, 30.0f).withCentre ({ cx, sliderPos }), true);
    }
    else
    {
        const auto cy = bounds.getCentreY();
        const auto slot = juce::Rectangle<float> (bounds.getX(), cy - 2.0f, bounds.getWidth(), 4.0f);
        g.setColour (juce::Colour (0xff1a1a1d).withAlpha (alpha));
        g.fillRoundedRectangle (slot, 2.0f);

        // A faint level fill, so it reads at a glance.
        g.setColour ((light ? theme::knobArc : theme::accent).withAlpha (0.55f * alpha));
        g.fillRoundedRectangle (slot.withRight (sliderPos).reduced (0.0f, 0.5f), 2.0f);

        look::drawFaderCap (g, juce::Rectangle<float> (12.0f, juce::jmin (18.0f, bounds.getHeight())).withCentre ({ sliderPos, cy }), false);
    }
}

namespace
{
    inline void mix (juce::uint64& h, juce::uint64 v) noexcept
    {
        h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    }

    juce::uint64 keyOf (const juce::TextButton& b, const juce::Colour& background, bool over, bool down, float scale)
    {
        juce::uint64 h = theme::paletteKey();
        mix (h, (juce::uint64) b.getWidth() << 32 | (juce::uint64) (juce::uint32) b.getHeight());
        mix (h, (juce::uint64) (over ? 1 : 0) | (down ? 2 : 0) | (b.getToggleState() ? 4 : 0) | (b.isEnabled() ? 8 : 0)
                  | ((juce::uint64) b.getConnectedEdgeFlags() << 4));
        mix (h, (juce::uint64) juce::roundToInt (scale * 1000.0f));
        mix (h, background.getARGB());
        for (const auto id : { juce::TextButton::buttonColourId, juce::TextButton::buttonOnColourId,
                               juce::TextButton::textColourOffId, juce::TextButton::textColourOnId })
            mix (h, b.findColour (id).getARGB());
        mix (h, (juce::uint64) b.getButtonText().hashCode64());
        const auto& props = b.getProperties();
        for (int i = 0; i < props.size(); ++i)
        {
            mix (h, (juce::uint64) props.getName (i).toString().hashCode64());
            mix (h, (juce::uint64) props.getValueAt (i).toString().hashCode64());
        }
        return h;
    }
}

void ConsoleLook::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& backgroundColour,
                                        bool over, bool down)
{
    auto* text = dynamic_cast<juce::TextButton*> (&button);
    if (! cacheKeys || text == nullptr || button.getWidth() <= 0 || button.getHeight() <= 0 || button.getWidth() * button.getHeight() > 40000)
    {
        drawKeyBackground (g, button, backgroundColour, over, down);
        return;
    }

    const auto scale = pictures::scaleOf (g);
    const auto key = keyOf (*text, backgroundColour, over, down, scale);
    pictures::draw (g, key, button, scale, [&] (juce::Graphics& ig)
    {
        drawKeyBackground (ig, button, backgroundColour, over, down);
        drawKeyText (ig, *text, over, down);
    });
    textAlreadyDrawn = &button;   // (its text is in the picture)
}

void ConsoleLook::drawKeyBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& backgroundColour,
                                     bool over, bool down)
{
    const auto style = static_cast<look::Key> ((int) button.getProperties().getWithDefault (keyProperty, (int) look::Key::dark));
    const auto on = button.getToggleState();
    const auto onColour = button.findColour (juce::TextButton::buttonOnColourId);

    auto area = button.getLocalBounds().toFloat().reduced (0.5f);

    // Audio Terminal: every key a grey hardware key with a shadow, lit in its colour when on (its own colour, or
    // amber); the slots are glossy windows (below)
    if (theme::slateSkin() && style != look::Key::slot && ! button.getProperties().contains ("terminalPlain"))
    {
        auto face = area.reduced (1.0f, 1.0f).withTrimmedBottom (1.5f);
        if (down)
            face = face.translated (0.0f, 1.0f);
        const auto lit = onColour.isTransparent() || onColour.getPerceivedBrightness() < 0.25f ? juce::Colour (0xffffd166) : onColour;
        auto top = on ? lit.brighter (0.25f) : juce::Colour (0xffc9ced4);
        auto bottom = on ? lit.darker (0.15f) : juce::Colour (0xff9aa1a9);
        if (over && ! down)
        {
            top = top.brighter (0.07f);
            bottom = bottom.brighter (0.07f);
        }
        const auto corner = juce::jmin (4.0f, face.getHeight() * 0.25f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (face.translated (0.0f, down ? 1.0f : 2.0f), corner);
        if (on)
        {
            g.setColour (lit.withAlpha (0.3f));
            g.fillRoundedRectangle (face.expanded (1.5f), corner + 1.5f);
        }
        g.setGradientFill (juce::ColourGradient (top, 0.0f, face.getY(), bottom, 0.0f, face.getBottom(), false));
        g.fillRoundedRectangle (face, corner);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (face.reduced (0.5f), corner, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.drawHorizontalLine ((int) face.getY() + 1, face.getX() + corner, face.getRight() - corner);
        return;
    }

    // Themes > Buttons: the channel keys (mute, solo, record, monitor, IN) as the photo's keys.
    if (button.getProperties().contains ("packKind") || button.getProperties().contains ("channelKey"))
        if (looks::drawButton (g, area.reduced (1.0f), on, onColour, over, down))
            return;

    // A REAPER theme: its mute / solo / record / monitor buttons, and its insert slots.
    if (theme::reaperSkin())
    {
        if (const auto kind = button.getProperties().getWithDefault ("packKind", {}).toString(); kind.isNotEmpty())
            if (themepack::drawButton (g, kind, on, over, down, button.getLocalBounds().toFloat()))
                return;
        if (style == look::Key::slot)
        {
            const auto used = backgroundColour == theme::stripSlotOn;
            const auto& p = used ? themepack::piece ({ "mcp_fxlist_norm", "tcp_fxlist_norm" }) : themepack::piece ({ "mcp_fxlist_empty", "tcp_fxlist_empty" });
            if (p.isValid())
            {
                themepack::draw (g, p, down ? 2 : over ? 1 : 0, area, true);
                return;
            }
        }
    }

    // Inserts and sends: the picture's slots.
    if (style == look::Key::slot && theme::imageSkin())
        if (const auto kind = button.getProperties().getWithDefault ("atpSkin", {}).toString(); kind.isNotEmpty())
        {
            const auto image = kind == "send" ? skin::send() : skin::slot();
            g.setOpacity (backgroundColour == theme::stripSlot ? 0.92f : 1.0f);
            g.drawImage (image, area);
            if (backgroundColour == theme::stripSlotOn)
            {
                g.setColour (theme::knobArc.withAlpha (0.18f));
                g.fillRoundedRectangle (area.reduced (1.5f), 2.0f);
            }
            if (over)
            {
                g.setColour (juce::Colours::white.withAlpha (0.07f));
                g.fillRoundedRectangle (area, 2.5f);
            }
            return;
        }

    // Xenon: a used slot is the picture's lit slot; an empty one a dark recess with a faint teal edge.
    if (style == look::Key::slot && theme::xenonSkin())
    {
        if (backgroundColour == theme::stripSlotOn)
        {
            g.setColour (juce::Colour (0xff0b1014));
            g.fillRoundedRectangle (area, 3.0f);
            g.setOpacity (0.5f);   // (lit, but dim enough to read the name on it)
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (skin::xenonSlot(), area);
        }
        else
        {
            g.setColour (juce::Colour (0xff0b1014));
            g.fillRoundedRectangle (area, 3.0f);
            g.setColour (theme::accent.withAlpha (0.22f));
            g.drawRoundedRectangle (area.reduced (0.5f), 3.0f, 1.0f);
        }
        if (over)
        {
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRoundedRectangle (area, 3.0f);
        }
        return;
    }

    if (style == look::Key::slot && theme::slateSkin())
    {
        // Audio Terminal: a glossy black window; one in use has a green light on its left
        const auto used = backgroundColour == theme::stripSlotOn;
        looks::drawGlossySlot (g, area, 3.0f);
        if (used && area.getHeight() >= 8.0f)
        {
            const auto led = juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ area.getX() + 6.0f, area.getCentreY() });
            g.setColour (juce::Colour (0xff3ee06b).withAlpha (0.35f));
            g.fillEllipse (led.expanded (1.5f));
            g.setColour (juce::Colour (0xff3ee06b));
            g.fillEllipse (led);
        }
        if (over)
        {
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.fillRoundedRectangle (area, 3.0f);
        }
        return;
    }

    if (style == look::Key::slot && theme::glassSkin())
    {
        // Liquid Glass: an empty slot a soft recess; a used one tinted in the accent with a lit edge
        const auto used = backgroundColour == theme::stripSlotOn;
        const auto corner = juce::jmin (area.getHeight() * 0.5f, 7.0f);
        if (used)
        {
            const auto light = theme::glassLight();
            g.setGradientFill (juce::ColourGradient (theme::accent.withAlpha (light ? 0.95f : 0.48f), area.getX(), area.getY(),
                                                     theme::accent.withAlpha (light ? 0.82f : 0.26f), area.getX(), area.getBottom(), false));
            g.fillRoundedRectangle (area, corner);
            g.setColour (theme::accent.brighter (0.4f).withAlpha (0.55f));
            g.drawRoundedRectangle (area.reduced (0.5f), corner, 1.0f);
        }
        else
        {
            g.setColour ((theme::glassLight() ? juce::Colour (0xff1e2a40) : juce::Colours::black).withAlpha (theme::glassLight() ? 0.06f : 0.28f));
            g.fillRoundedRectangle (area, corner);
            g.setColour ((theme::glassLight() ? juce::Colours::black : juce::Colours::white).withAlpha (0.07f));
            g.drawRoundedRectangle (area.reduced (0.5f), corner, 1.0f);
        }
        if (over)
        {
            g.setColour ((theme::glassLight() ? juce::Colours::black : juce::Colours::white).withAlpha (0.06f));
            g.fillRoundedRectangle (area, corner);
        }
        return;
    }

    if (style == look::Key::slot)
    {
        // Recessed: the slot's own colour says whether it holds something.
        g.setColour (backgroundColour);
        g.fillRoundedRectangle (area, 2.5f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawRoundedRectangle (area, 2.5f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (area.reduced (2.0f, 0.0f).removeFromTop (1.5f).translated (0.0f, 1.0f));
        if (over)
        {
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.fillRoundedRectangle (area, 2.5f);
        }
        return;
    }

    look::drawKey (g, area, style, on, onColour, over && button.isEnabled(), down);

    if (! button.isEnabled())
    {
        g.setColour ((style == look::Key::dark ? theme::toolbar : theme::console).withAlpha (0.5f));
        g.fillRoundedRectangle (area, 3.0f);
    }
}

void ConsoleLook::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool over, bool down)
{
    if (std::exchange (textAlreadyDrawn, nullptr) == &button)
        return;
    drawKeyText (g, button, over, down);
}

void ConsoleLook::drawKeyText (juce::Graphics& g, juce::TextButton& button, bool over, bool down)
{
    // Audio Terminal: dark letters on the grey keys (the slots keep their own colours)
    if (theme::slateSkin() && ! button.getProperties().contains ("terminalPlain")
        && static_cast<look::Key> ((int) button.getProperties().getWithDefault (keyProperty, (int) look::Key::dark)) != look::Key::slot)
    {
        g.setColour (juce::Colour (0xff15181b));
        g.setFont (getTextButtonFont (button, button.getHeight()).boldened());
        g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (3, 0).translated (0, down ? 0 : -1), juce::Justification::centred, 1, 0.7f);
        juce::ignoreUnused (over);
        return;
    }

    // On a photo key (Themes > Buttons): its letter, dark on a lit key.
    if (theme::buttonStyle() >= 1 && (button.getProperties().contains ("packKind") || button.getProperties().contains ("channelKey")))
    {
        g.setColour (looks::buttonTextColour (button.getToggleState(), button.findColour (juce::TextButton::buttonOnColourId)));
        g.setFont (getTextButtonFont (button, button.getHeight()));
        g.drawText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, false);
        return;
    }

    // A REAPER theme's picture already shows the button's letter (mute, solo...).
    if (theme::reaperSkin())
        if (const auto kind = button.getProperties().getWithDefault ("packKind", {}).toString(); kind.isNotEmpty())
        {
            const auto suffix = button.getToggleState() ? "_on" : "_off";
            if (themepack::piece ({ ("mcp_" + kind + suffix).toRawUTF8(), ("track_" + kind + suffix).toRawUTF8(), ("gen_" + kind + suffix).toRawUTF8() }).isValid())
                return;
        }

    if (button.getProperties().getWithDefault ("atpSkin", {}).toString().isEmpty())
    {
        LookAndFeel_V4::drawButtonText (g, button, over, down);
        return;
    }
    const auto font = getTextButtonFont (button, button.getHeight());
    g.setFont (font);
    auto ink = button.findColour (juce::TextButton::textColourOffId);
    if (theme::glassSkin())
    {
        // Liquid Glass slots: white on a used (accent) slot, the strip's ink on an empty one
        const auto used = button.findColour (juce::TextButton::buttonColourId) == theme::stripSlotOn;
        ink = used ? (theme::glassLight() ? juce::Colours::white : theme::stripInk) : theme::stripInkDim;
    }
    g.setColour (ink.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
    const auto area = button.getLocalBounds().reduced (3, 0).withTrimmedLeft ((int) button.getProperties().getWithDefault ("powerInset", 0));   // (past a power button)
    g.drawText (pluginnames::abbreviate (button.getButtonText(), font, (float) area.getWidth()), area, juce::Justification::centred, false);
}

juce::Font ConsoleLook::getTextButtonFont (juce::TextButton& button, int buttonHeight)
{
    const auto style = static_cast<look::Key> ((int) button.getProperties().getWithDefault (keyProperty, (int) look::Key::dark));
    const auto size = juce::jmin (style == look::Key::slot ? 11.5f : 13.0f, (float) buttonHeight * 0.62f,
                                  juce::jmax (9.0f, (float) button.getWidth() * 0.55f));
    return juce::FontOptions (size, style == look::Key::console || style == look::Key::cream ? juce::Font::bold : juce::Font::plain);
}

void ConsoleLook::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool vertical,
                                 int thumbStart, int thumbSize, bool over, bool down)
{
    const auto thumb = vertical ? juce::Rectangle<int> (x, thumbStart, width, thumbSize)
                                : juce::Rectangle<int> (thumbStart, y, thumbSize, height);
    g.setColour (theme::outline.brighter (over || down ? 0.45f : 0.25f));
    g.fillRoundedRectangle (thumb.toFloat().reduced (2.5f), 3.0f);
}

void ConsoleLook::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    if (theme::glassSkin())
    {
        // frosted glass: the panel colour, lit along the top, a soft rim
        g.fillAll (theme::panel);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (theme::glassLight() ? 0.5f : 0.07f), 0.0f, 0.0f,
                                                 juce::Colours::transparentWhite, 0.0f, (float) juce::jmin (height, 60), false));
        g.fillRect (0, 0, width, juce::jmin (height, 60));
        g.setColour ((theme::glassLight() ? juce::Colours::black : juce::Colours::white).withAlpha (0.14f));
        g.drawRect (0, 0, width, height);
        return;
    }
    g.fillAll (theme::panel);
    g.setColour (theme::outline);
    g.drawRect (0, 0, width, height);
}

void ConsoleLook::drawMenuBarBackground (juce::Graphics& g, int width, int height, bool, juce::MenuBarComponent&)
{
    // a strip of glass the width of the window, lit along its top, a hairline under it
    const auto light = theme::glassLight();
    g.setGradientFill (juce::ColourGradient (light ? juce::Colour (0xfff7f8fa) : juce::Colour (0xff2a2e35), 0.0f, 0.0f,
                                             light ? juce::Colour (0xffe3e7ec) : juce::Colour (0xff1a1d22), 0.0f, (float) height, false));
    g.fillAll();
    g.setColour ((light ? juce::Colours::black : juce::Colours::white).withAlpha (light ? 0.12f : 0.08f));
    g.fillRect (0, height - 1, width, 1);
}

void ConsoleLook::drawMenuBarItem (juce::Graphics& g, int width, int height, int itemIndex, const juce::String& itemText,
                                   bool over, bool open, bool, juce::MenuBarComponent& bar)
{
    const auto light = theme::glassLight();
    if (open || over)
    {
        // the chosen menu: a soft pill (teal when open), as the Mac's menu bar shows it
        const auto pill = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (1.0f, 3.0f);
        g.setColour (open ? juce::Colour (0xff19b9b5) : (light ? juce::Colours::black : juce::Colours::white).withAlpha (0.10f));
        g.fillRoundedRectangle (pill, 5.0f);
    }
    g.setColour (open ? juce::Colours::white : light ? juce::Colour (0xff15181c) : juce::Colour (0xffeef2f6));
    g.setFont (getMenuBarFont (bar, itemIndex, itemText));
    g.drawText (itemText, 0, 0, width, height, juce::Justification::centred, false);
}

juce::Font ConsoleLook::getMenuBarFont (juce::MenuBarComponent&, int itemIndex, const juce::String&)
{
    // the first menu is the app's (bold, as on the Mac)
    return juce::FontOptions (13.5f, itemIndex == 0 ? juce::Font::bold : juce::Font::plain);
}

int ConsoleLook::getMenuBarItemWidth (juce::MenuBarComponent& bar, int itemIndex, const juce::String& itemText)
{
    return juce::GlyphArrangement::getStringWidthInt (getMenuBarFont (bar, itemIndex, itemText), itemText) + 22;
}

void ConsoleLook::drawComboBox (juce::Graphics& g, int width, int height, bool down, int bx, int by, int bw, int bh, juce::ComboBox& box)
{
    LookAndFeel_V4::drawComboBox (g, width, height, down, bx, by, bw, bh, box);
    if ((bool) box.getProperties().getWithDefault ("atpToolIcons", false) && box.getSelectedId() > 0)
        toolicons::draw (g, (toolicons::Tool) (box.getSelectedId() - 1),
                         juce::Rectangle<float> (5.0f, 0.0f, (float) height - 8.0f, (float) height).withSizeKeepingCentre ((float) height - 10.0f, (float) height - 10.0f),
                         box.findColour (juce::ComboBox::textColourId));
}

void ConsoleLook::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    LookAndFeel_V4::positionComboBoxText (box, label);
    if ((bool) box.getProperties().getWithDefault ("atpToolIcons", false))
        label.setBounds (label.getBounds().withTrimmedLeft (box.getHeight() - 8));
}

void ConsoleLook::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
{
    // dark glass, white writing (readable in the light theme as in the dark)
    g.fillAll (juce::Colour (0xf0161a20));
    g.setColour (juce::Colours::white.withAlpha (0.15f));
    g.drawRect (0, 0, width, height);

    juce::AttributedString s;
    s.setJustification (juce::Justification::centred);
    s.append (text, juce::FontOptions (13.0f), juce::Colours::white);
    juce::TextLayout layout;
    layout.createLayoutWithBalancedLineLengths (s, (float) width - 8.0f);
    layout.draw (g, { 4.0f, 0.0f, (float) width - 8.0f, (float) height });
}

//==============================================================================
namespace look
{
    void knob (juce::Slider& s, Knob cap, bool ticks)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s.setRotaryParameters (juce::degreesToRadians (220.0f), juce::degreesToRadians (500.0f), true);   // (-140 to +140 degrees)
        s.getProperties().set (knobProperty, (int) cap);
        s.getProperties().set (ticksProperty, ticks);
    }

    void onLight (juce::Component& c, bool light)
    {
        c.getProperties().set (lightProperty, light);
    }

    bool isOnLight (const juce::Component& c)
    {
        return isLight (c);
    }

    void key (juce::Button& b, Key style)
    {
        b.getProperties().set (keyProperty, (int) style);

        switch (style)
        {
            case Key::cream:
            case Key::console:
                b.setColour (juce::TextButton::textColourOffId, theme::ink);
                b.setColour (juce::TextButton::textColourOnId, theme::ink);
                break;
            case Key::slot:
                b.setColour (juce::TextButton::buttonColourId, theme::slotDark);
                b.setColour (juce::TextButton::textColourOffId, theme::text);
                break;
            case Key::dark:
                b.setColour (juce::TextButton::textColourOffId, theme::text);
                b.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
                break;
        }
    }

    void fader (juce::Slider& s)
    {
        s.getProperties().set (faderProperty, true);
        s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    }

    void drawGlassPanel (juce::Graphics& g, juce::Rectangle<float> area, float corner, bool recessed)
    {
        RIFF_PROFILE ("Glass panels");
        const auto light = theme::glassLight();
        if (recessed)
        {
            g.setColour ((light ? juce::Colour (0xff1e2a40) : juce::Colours::black).withAlpha (light ? 0.05f : 0.26f));
            g.fillRoundedRectangle (area, corner);
            g.setColour ((light ? juce::Colours::black : juce::Colours::white).withAlpha (0.07f));
            g.drawRoundedRectangle (area.reduced (0.5f), corner, 1.0f);
            return;
        }
        g.setColour (juce::Colours::black.withAlpha (light ? 0.08f : 0.4f));
        g.fillRoundedRectangle (area.translated (0.0f, 2.0f), corner);
        g.setGradientFill (juce::ColourGradient (theme::stripFace.brighter (light ? 0.0f : 0.14f), 0.0f, area.getY(),
                                                 theme::stripFaceLow, 0.0f, area.getBottom(), false));
        g.fillRoundedRectangle (area, corner);
        g.setColour ((light ? juce::Colour (0xff8a93a3) : juce::Colours::white).withAlpha (light ? 0.3f : 0.13f));
        g.drawRoundedRectangle (area.reduced (0.5f), corner, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (light ? 0.9f : 0.3f));
        g.drawLine (area.getX() + corner, area.getY() + 1.0f, area.getRight() - corner, area.getY() + 1.0f, 1.0f);
    }

    void drawGlassKnob (juce::Graphics& g, juce::Rectangle<float> area, float proportion, float startAngle, float endAngle,
                        juce::Colour ring, bool fromCentre, bool enabled)
    {
        RIFF_PROFILE ("Glass knobs");
        const auto size = juce::jmin (area.getWidth(), area.getHeight());
        const auto c = area.getCentre();
        const auto outer = size * 0.5f;
        const auto alpha = enabled ? 1.0f : 0.4f;
        proportion = juce::jlimit (0.0f, 1.0f, proportion);
        const auto ringR = outer * 0.86f, ringW = juce::jmax (1.6f, outer * 0.13f);
        const auto to = startAngle + proportion * (endAngle - startAngle);
        const auto from = fromCentre ? (startAngle + endAngle) * 0.5f : startAngle;
        // the ring's track, then the lit part (with a soft glow)
        juce::Path track;
        track.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, startAngle, endAngle, true);
        g.setColour ((theme::glassLight() ? juce::Colour (0xff1c2030) : juce::Colours::white).withAlpha (0.13f * alpha));
        g.strokePath (track, juce::PathStrokeType (ringW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (std::abs (to - from) > 0.01f)
        {
            juce::Path lit;
            lit.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, juce::jmin (from, to), juce::jmax (from, to), true);
            g.setColour (ring.withAlpha (0.28f * alpha));
            g.strokePath (lit, juce::PathStrokeType (ringW * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (ring.withAlpha (alpha));
            g.strokePath (lit, juce::PathStrokeType (ringW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        // the knob: matte black, lit from above (the light stays put as it turns)
        const auto r = outer * 0.64f;
        const auto body = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c);
        g.setColour (juce::Colours::black.withAlpha (0.45f * alpha));
        g.fillEllipse (body.translated (0.0f, r * 0.12f).expanded (r * 0.04f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3d3f45).withAlpha (alpha), c.x - r * 0.2f, c.y - r * 0.8f,
                                                 juce::Colour (0xff17181b).withAlpha (alpha), c.x + r * 0.3f, c.y + r, true));
        g.fillEllipse (body);
        g.setColour (juce::Colours::white.withAlpha (0.16f * alpha));
        g.drawEllipse (body.reduced (0.5f), 1.0f);
        // the pointer line
        const auto p0 = onCircle (c, r * 0.18f, to), p1 = onCircle (c, r * 0.82f, to);
        g.setColour (juce::Colour (0xfff2f4f8).withAlpha (alpha));
        g.drawLine (juce::Line<float> (p0, p1), juce::jmax (1.4f, r * 0.13f));
    }

    void drawNeonKnob (juce::Graphics& g, juce::Rectangle<float> area, float proportion, float startAngle, float endAngle,
                       juce::Colour ringColour, bool fromCentre, bool enabled, bool light)
    {
        // Themes > Knobs: a photo knob (or a skin's knob) on any skin.
        if (looks::drawKnob (g, area, proportion, startAngle, endAngle, fromCentre, enabled, ringColour))
            return;
        const bool skinKnobs = theme::knobStyle() < 0;   // (Classic: the drawn knob, whatever the skin)

        // Xenon: the picture's glass knob, turned to the value.
        if (skinKnobs && theme::xenonSkin())
        {
            juce::ignoreUnused (ringColour, light, fromCentre);
            skin::drawXenonKnob (g, area, proportion, startAngle, endAngle, enabled);
            return;
        }
        // A REAPER theme's knob
        if (skinKnobs && theme::reaperSkin() && themepack::drawKnob (g, area, proportion, fromCentre, enabled))
            return;
        // Liquid Glass: a soft-touch black knob with a glowing LED ring showing the setting (its light never turns).
        if (skinKnobs && theme::glassSkin())
        {
            juce::ignoreUnused (light);
            drawGlassKnob (g, area, proportion, startAngle, endAngle,
                           ringColour.getSaturation() > 0.35f ? ringColour : theme::knobArc, fromCentre, enabled);
            return;
        }
        // Studio White: every knob is the photo's knob with its LED ring.
        if (skinKnobs && theme::whiteSkin())
        {
            juce::ignoreUnused (ringColour, light);
            skin::drawPhotoKnob (g, area, proportion, startAngle, endAngle, fromCentre, enabled);
            return;
        }

        // A studio console knob: a scale of ticks printed round it, a thin value ring,
        // and a knurled black knob (or a silver one) with a pointer line.
        const auto size = juce::jmin (area.getWidth(), area.getHeight());
        const auto centre = area.getCentre();
        const auto outer = size * 0.5f;
        const auto alpha = enabled ? 1.0f : 0.45f;
        proportion = juce::jlimit (0.0f, 1.0f, proportion);
        const bool silver = ringColour.getPerceivedBrightness() > 0.85f;
        const auto print = (light ? juce::Colour (0xff15171a) : juce::Colour (0xffc9ccd0)).withAlpha (0.8f * alpha);

        // Printed scale: ticks round the knob, longer at the ends and the middle.
        const auto ticks = outer > 22.0f ? 11 : 9;
        for (int i = 0; i < ticks; ++i)
        {
            const auto a = startAngle + (endAngle - startAngle) * (float) i / (float) (ticks - 1);
            const bool major = i == 0 || i == ticks - 1 || i == ticks / 2;
            g.setColour (print);
            g.drawLine (juce::Line<float> (onCircle (centre, outer * (major ? 0.80f : 0.85f), a), onCircle (centre, outer * 0.97f, a)),
                        juce::jmax (0.8f, outer * (major ? 0.07f : 0.05f)));
        }

        // The knob itself: the picture's knob (black, or white), with its pointer.
        const auto to = startAngle + proportion * (endAngle - startAngle);
        juce::ignoreUnused (fromCentre);
        // On the grey face: black knobs (silver for the white ones); on a black panel: the panel's white knobs.
        const bool white = silver || ! light;
        if (const auto body = silver ? skin::knobWhite() : (light ? skin::knobBlack() : skin::knobBus()); skinKnobs && body.isValid() && theme::imageSkin())
        {
            const auto knobArea = area.withSizeKeepingCentre (outer * 1.5f, outer * 1.5f);
            g.setColour (juce::Colours::black.withAlpha (0.35f * alpha));
            g.fillEllipse (knobArea.translated (outer * 0.03f, outer * 0.08f).reduced (outer * 0.06f));
            skin::drawKnob (g, body, knobArea, to, white ? juce::Colour (0xff141516) : juce::Colours::white, alpha);
            return;
        }

        const auto from = startAngle + (fromCentre ? 0.5f : 0.0f) * (endAngle - startAngle);
        if (std::abs (to - from) > 0.01f)
        {
            juce::Path arc;
            arc.addCentredArc (centre.x, centre.y, outer * 0.75f, outer * 0.75f, 0.0f, juce::jmin (from, to), juce::jmax (from, to), true);
            g.setColour (theme::knobArc.withAlpha (alpha));
            g.strokePath (arc, juce::PathStrokeType (juce::jmax (1.2f, outer * 0.07f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Shadow on the panel.
        const auto skirtRadius = outer * 0.68f;
        const auto skirt = juce::Rectangle<float> (skirtRadius * 2.0f, skirtRadius * 2.0f).withCentre (centre);
        g.setColour (juce::Colours::black.withAlpha ((light ? 0.35f : 0.6f) * alpha));
        g.fillEllipse (skirt.translated (outer * 0.03f, outer * 0.08f).expanded (outer * 0.03f));

        // The skirt: a dark knurled ring.
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3c3f43), centre.x, skirt.getY(), juce::Colour (0xff070809), centre.x, skirt.getBottom(), false));
        g.setOpacity (alpha);
        g.fillEllipse (skirt);
        if (skirtRadius > 9.0f)
        {
            g.setColour (juce::Colours::white.withAlpha (0.07f * alpha));
            const auto grooves = 36;
            for (int i = 0; i < grooves; ++i)
            {
                const auto a = juce::MathConstants<float>::twoPi * (float) i / (float) grooves;
                g.drawLine (juce::Line<float> (onCircle (centre, skirtRadius * 0.8f, a), onCircle (centre, skirtRadius * 0.98f, a)), 0.8f);
            }
        }

        // The top: black with a soft light from above, or brushed silver.
        const auto capRadius = skirtRadius * (silver ? 0.86f : 0.78f);
        const auto cap = juce::Rectangle<float> (capRadius * 2.0f, capRadius * 2.0f).withCentre (centre);
        if (silver)
        {
            juce::ColourGradient metal (juce::Colour (0xfff7f7f5), centre.x, cap.getY(), juce::Colour (0xffb3b6b9), centre.x, cap.getBottom(), false);
            metal.addColour (0.55, juce::Colour (0xffdcdedf));
            g.setGradientFill (metal);
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3d4044), centre.x, cap.getY(), juce::Colour (0xff111214), centre.x, cap.getBottom(), false));
        }
        g.setOpacity (alpha);
        g.fillEllipse (cap);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha ((silver ? 0.5f : 0.14f) * alpha), centre.x, cap.getY(),
                                                 juce::Colours::transparentWhite, centre.x, centre.y, false));
        g.fillEllipse (cap.reduced (capRadius * 0.1f));
        g.setColour (juce::Colours::black.withAlpha (0.75f * alpha));
        g.drawEllipse (cap, 0.8f);

        // The pointer: white on black, black on silver.
        g.setColour ((silver ? juce::Colour (0xff151618) : juce::Colours::white).withAlpha (0.95f * alpha));
        g.drawLine (juce::Line<float> (onCircle (centre, capRadius * (silver ? 0.15f : 0.25f), to), onCircle (centre, skirtRadius * 0.96f, to)),
                    juce::jmax (1.3f, capRadius * 0.17f));
    }

    void drawFaderCap (juce::Graphics& g, juce::Rectangle<float> cap, bool vertical)
    {
        // Themes > Faders: a photo cap
        if (looks::drawFaderCap (g, vertical ? cap.withSizeKeepingCentre (cap.getWidth(), cap.getHeight() * 1.2f) : cap, vertical))
            return;

        // The picture's fader cap.
        if (! theme::imageSkin())
        {
            // The flat skin's cap: a dark block with a lit line across it.
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (cap.translated (0.0f, 1.5f), 2.0f);
            g.setColour (theme::panel.brighter (0.25f));
            g.fillRoundedRectangle (cap, 2.0f);
            g.setColour (theme::panel.brighter (0.45f));
            g.drawRoundedRectangle (cap.reduced (0.5f), 2.0f, 1.0f);
            g.setColour (theme::accent);
            if (vertical)
                g.fillRect (cap.getX() + 2.0f, cap.getCentreY() - 1.0f, cap.getWidth() - 4.0f, 2.0f);
            else
                g.fillRect (cap.getCentreX() - 1.0f, cap.getY() + 2.0f, 2.0f, cap.getHeight() - 4.0f);
            return;
        }
        if (const auto image = skin::faderCap(); image.isValid())
        {
            g.setOpacity (1.0f);
            g.drawImage (image, cap.withSizeKeepingCentre (juce::jmin (cap.getWidth(), cap.getHeight() * 21.0f / 36.0f), cap.getHeight()));
            return;
        }

        // A light grey plastic cap with a dark line across its middle.
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (cap.translated (1.0f, 2.5f), 2.5f);

        juce::ColourGradient body (juce::Colour (0xfff2f3f3), cap.getX(), cap.getY(), juce::Colour (0xff8e9195), cap.getX(), cap.getBottom(), false);
        body.addColour (0.44, juce::Colour (0xffc8cacd));
        body.addColour (0.5, juce::Colour (0xff7d8084));
        body.addColour (0.56, juce::Colour (0xffd9dbdd));
        g.setGradientFill (body);
        g.fillRoundedRectangle (cap, 2.5f);

        // Grip ridges
        if (vertical)
        {
            for (const auto f : { 0.14f, 0.24f, 0.76f, 0.86f })
            {
                g.setColour (juce::Colours::black.withAlpha (0.22f));
                g.fillRect (cap.getX() + 2.0f, cap.getY() + cap.getHeight() * f, cap.getWidth() - 4.0f, 1.0f);
                g.setColour (juce::Colours::white.withAlpha (0.5f));
                g.fillRect (cap.getX() + 2.0f, cap.getY() + cap.getHeight() * f + 1.0f, cap.getWidth() - 4.0f, 0.8f);
            }
        }

        // The line
        g.setColour (juce::Colour (0xff1a1c1e));
        if (vertical)
            g.fillRect (cap.getX() + 1.5f, cap.getCentreY() - 1.0f, cap.getWidth() - 3.0f, 2.0f);
        else
            g.fillRect (cap.getCentreX() - 1.0f, cap.getY() + 1.5f, 2.0f, cap.getHeight() - 3.0f);

        g.setColour (juce::Colour (0xff3a3c3f));
        g.drawRoundedRectangle (cap.reduced (0.5f), 2.5f, 1.0f);
    }

    void drawKey (juce::Graphics& g, juce::Rectangle<float> area, Key style, bool on, juce::Colour onColour, bool over, bool down)
    {
        if (theme::slateSkin() && style != Key::slot)
        {
            // Audio Terminal: a grey hardware key with a shadow, lit in its colour when on
            auto face = area.reduced (1.0f).withTrimmedBottom (1.5f);
            if (down)
                face = face.translated (0.0f, 1.0f);
            const auto lit = onColour.isTransparent() || onColour.getPerceivedBrightness() < 0.25f ? juce::Colour (0xffffd166) : onColour;
            auto top = on ? lit.brighter (0.25f) : juce::Colour (0xffc9ced4);
            auto bottom = on ? lit.darker (0.15f) : juce::Colour (0xff9aa1a9);
            if (over && ! down)
            {
                top = top.brighter (0.07f);
                bottom = bottom.brighter (0.07f);
            }
            const auto corner = juce::jmin (4.0f, face.getHeight() * 0.25f);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillRoundedRectangle (face.translated (0.0f, down ? 1.0f : 2.0f), corner);
            if (on)
            {
                g.setColour (lit.withAlpha (0.3f));
                g.fillRoundedRectangle (face.expanded (1.5f), corner + 1.5f);
            }
            g.setGradientFill (juce::ColourGradient (top, 0.0f, face.getY(), bottom, 0.0f, face.getBottom(), false));
            g.fillRoundedRectangle (face, corner);
            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (face.reduced (0.5f), corner, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.45f));
            g.drawHorizontalLine ((int) face.getY() + 1, face.getX() + corner, face.getRight() - corner);
            return;
        }
        if (theme::glassSkin())
        {
            // Liquid Glass: a rounded glass pill, lit along its top edge; on, it glows in its colour
            const auto light = theme::glassLight();
            const auto corner = juce::jmin (area.getHeight() * 0.5f, 9.0f);
            if (on)
            {
                g.setColour (onColour.withAlpha (0.30f));
                g.fillRoundedRectangle (area.expanded (1.5f), corner + 1.5f);
                g.setGradientFill (juce::ColourGradient (onColour.brighter (0.25f), area.getX(), area.getY(),
                                                         onColour.darker (0.12f), area.getX(), area.getBottom(), false));
            }
            else
                g.setGradientFill (light ? juce::ColourGradient (juce::Colour (0xfffdfdfe), area.getX(), area.getY(), juce::Colour (0xffeef0f4), area.getX(), area.getBottom(), false)
                                         : juce::ColourGradient (juce::Colours::white.withAlpha (0.14f), area.getX(), area.getY(),
                                                                 juce::Colours::white.withAlpha (0.05f), area.getX(), area.getBottom(), false));
            g.fillRoundedRectangle (area, corner);
            if (over && ! on)
            {
                g.setColour ((light ? juce::Colours::black : juce::Colours::white).withAlpha (0.06f));
                g.fillRoundedRectangle (area, corner);
            }
            if (down)
            {
                g.setColour (juce::Colours::black.withAlpha (0.12f));
                g.fillRoundedRectangle (area, corner);
            }
            // the rim: bright along the top, faint round the rest
            g.setColour ((light ? juce::Colour (0xff9aa3b2) : juce::Colours::white).withAlpha (light ? 0.35f : 0.16f));
            g.drawRoundedRectangle (area.reduced (0.5f), corner, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (on ? 0.5f : (light ? 0.9f : 0.32f)));
            g.drawLine (area.getX() + corner, area.getY() + 1.0f, area.getRight() - corner, area.getY() + 1.0f, 1.0f);
            return;
        }
        juce::Colour top, bottom, edge;
        auto corner = 3.5f;

        switch (style)
        {
            case Key::cream:
                top = theme::cream.brighter (0.15f); bottom = theme::creamShade; edge = theme::creamDeep.darker (0.45f);
                break;
            case Key::console:
                if (theme::whiteSkin())
                {
                    // Studio White: light grey keys, as on the white console.
                    top = juce::Colour (0xfff7f6f3); bottom = juce::Colour (0xffdcd9d2); edge = juce::Colour (0xffa9a59c);
                }
                else
                {
                    top = juce::Colour (0xff53575c); bottom = juce::Colour (0xff33363a); edge = juce::Colour (0xff15171a);
                }
                corner = 2.5f;
                break;
            case Key::dark:
            case Key::slot:
                top = theme::toolbar.brighter (0.32f); bottom = theme::toolbar.brighter (0.08f); edge = theme::toolbarDark.darker (0.3f);
                break;
        }

        if (on)
        {
            // Backlit: the key glows in its colour.
            g.setColour (onColour.withAlpha (0.28f));
            g.fillRoundedRectangle (area.expanded (2.0f), corner + 2.0f);
            top = onColour.brighter (0.35f);
            bottom = onColour.darker (0.05f);
            edge = onColour.darker (0.7f);
        }

        if (down)
        {
            std::swap (top, bottom);
            top = top.darker (0.08f);
        }
        else if (over)
        {
            top = top.brighter (0.07f);
            bottom = bottom.brighter (0.07f);
        }

        // Shadow under the key
        g.setColour (juce::Colours::black.withAlpha (down ? 0.15f : 0.35f));
        g.fillRoundedRectangle (area.translated (0.0f, 1.2f), corner);

        g.setGradientFill (juce::ColourGradient (top, area.getX(), area.getY(), bottom, area.getX(), area.getBottom(), false));
        g.fillRoundedRectangle (area, corner);

        g.setColour (juce::Colours::white.withAlpha (on ? 0.25f : 0.35f));
        g.drawLine (area.getX() + corner, area.getY() + 1.0f, area.getRight() - corner, area.getY() + 1.0f, 1.0f);

        g.setColour (edge);
        g.drawRoundedRectangle (area, corner, 1.0f);
    }
}

//==============================================================================
IconButton::IconButton (const juce::String& name, Icon i, juce::Colour on)
    : juce::Button (name), icon (i), onColour (on)
{
    setWantsKeyboardFocus (false);
}

void IconButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds().toFloat().reduced (0.5f, 0.5f).withTrimmedBottom (1.0f);
    const bool on = getToggleState();

    // A REAPER theme's transport buttons
    if (theme::reaperSkin())
    {
        const char* name = nullptr;
        const char* nameOn = nullptr;
        switch (icon)
        {
            case Icon::toStart: name = "transport_home"; break;
            case Icon::rewind:  name = "transport_previous"; break;
            case Icon::forward: name = "transport_next"; break;
            case Icon::stop:    name = "transport_stop"; break;
            case Icon::play:    name = "transport_play"; nameOn = "transport_play_on"; break;
            case Icon::record:  name = "transport_record"; nameOn = "transport_record_on"; break;
            case Icon::cycle:   name = "transport_repeat_off"; nameOn = "transport_repeat_on"; break;
            default: break;
        }
        if (name != nullptr)
        {
            const auto& p = on && nameOn != nullptr ? themepack::piece ({ nameOn, name }) : themepack::piece ({ name });
            if (p.isValid())
            {
                themepack::draw (g, p, down ? 2 : (over && isEnabled()) ? 1 : 0, getLocalBounds().toFloat(), false, isEnabled() ? 1.0f : 0.4f);
                return;
            }
        }
    }
    look::drawKey (g, area, look::Key::cream, on, onColour, over && isEnabled(), down);

    auto colour = on ? (onColour.getPerceivedBrightness() > 0.6f ? theme::ink : juce::Colours::white) : theme::ink;
    if (theme::slateSkin())
        colour = juce::Colour (0xff1b1e22);   // (Audio Terminal: dark icons on the grey keys)
    if (icon == Icon::record && ! on)
        colour = theme::danger;
    if (! isEnabled())
        colour = colour.withAlpha (0.35f);

    const auto iconArea = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), area.getHeight()) * 0.5f,
                                                      juce::jmin (area.getWidth(), area.getHeight()) * 0.5f);
    drawIcon (g, icon, iconArea, colour);
}

void IconButton::drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> r, juce::Colour colour)
{
    g.setColour (colour);
    juce::Path p;

    auto triangle = [&p] (juce::Rectangle<float> box, bool right)
    {
        if (right) p.addTriangle (box.getX(), box.getY(), box.getRight(), box.getCentreY(), box.getX(), box.getBottom());
        else       p.addTriangle (box.getRight(), box.getY(), box.getX(), box.getCentreY(), box.getRight(), box.getBottom());
    };

    switch (icon)
    {
        case Icon::play:
            triangle (r.reduced (r.getWidth() * 0.08f, 0.0f).translated (r.getWidth() * 0.06f, 0.0f), true);
            break;

        case Icon::stop:
            p.addRectangle (r.reduced (r.getWidth() * 0.1f));
            break;

        case Icon::record:
            p.addEllipse (r.reduced (r.getWidth() * 0.04f));
            break;

        case Icon::rewind:
        case Icon::forward:
        {
            const bool right = icon == Icon::forward;
            auto box = r.reduced (0.0f, r.getHeight() * 0.12f);
            triangle (box.removeFromLeft (box.getWidth() * 0.5f), right);
            triangle (box, right);
            break;
        }

        case Icon::toStart:
        {
            auto box = r.reduced (0.0f, r.getHeight() * 0.12f);
            p.addRectangle (box.removeFromLeft (box.getWidth() * 0.16f));
            triangle (box.removeFromLeft (box.getWidth() * 0.5f), false);
            triangle (box, false);
            break;
        }

        case Icon::cycle:
        {
            const auto c = r.getCentre();
            const auto rad = r.getWidth() * 0.42f;
            juce::Path arc;
            arc.addCentredArc (c.x, c.y, rad, rad * 0.72f, 0.0f, juce::degreesToRadians (-60.0f), juce::degreesToRadians (250.0f), true);
            g.strokePath (arc, juce::PathStrokeType (r.getWidth() * 0.13f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const auto tip = arc.getCurrentPosition();
            p.addTriangle (tip.x - rad * 0.38f, tip.y - rad * 0.35f, tip.x + rad * 0.12f, tip.y + rad * 0.3f, tip.x + rad * 0.38f, tip.y - rad * 0.42f);
            break;
        }

        case Icon::metronome:
        {
            const auto b = r.reduced (r.getWidth() * 0.12f, 0.0f);
            juce::Path body;
            body.addTriangle (b.getCentreX(), b.getY(), b.getRight(), b.getBottom(), b.getX(), b.getBottom());
            g.strokePath (body, juce::PathStrokeType (r.getWidth() * 0.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawLine (b.getCentreX(), b.getBottom() - b.getHeight() * 0.25f, b.getRight() + b.getWidth() * 0.1f, b.getY() + b.getHeight() * 0.1f,
                        r.getWidth() * 0.1f);
            break;
        }

        case Icon::punch:
        {
            // Two locators with the recorded stretch between them.
            const auto h = r.getHeight();
            g.fillRect (r.getX() + r.getWidth() * 0.12f, r.getY(), r.getWidth() * 0.09f, h);
            g.fillRect (r.getRight() - r.getWidth() * 0.21f, r.getY(), r.getWidth() * 0.09f, h);
            g.fillRoundedRectangle (r.getX() + r.getWidth() * 0.3f, r.getCentreY() - h * 0.17f, r.getWidth() * 0.4f, h * 0.34f, 1.5f);
            return;
        }

        case Icon::replace:
            g.setFont (juce::FontOptions (r.getHeight() * 0.75f, juce::Font::bold));
            g.drawText ("REPL", r.expanded (r.getWidth() * 0.5f, 0.0f), juce::Justification::centred, false);
            return;

        case Icon::returnToStart:
        {
            // A bar at the left and an arrow curling back to it.
            const auto w = r.getWidth(), h = r.getHeight();
            g.fillRect (r.getX(), r.getY() + h * 0.1f, w * 0.12f, h * 0.8f);
            juce::Path hook;
            hook.startNewSubPath (r.getX() + w * 0.36f, r.getCentreY() + h * 0.12f);
            hook.lineTo (r.getRight() - w * 0.2f, r.getCentreY() + h * 0.12f);
            hook.quadraticTo (r.getRight(), r.getCentreY() + h * 0.12f, r.getRight(), r.getCentreY() - h * 0.12f);
            hook.quadraticTo (r.getRight(), r.getY() + h * 0.12f, r.getRight() - w * 0.25f, r.getY() + h * 0.12f);
            g.strokePath (hook, juce::PathStrokeType (w * 0.11f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            p.addTriangle (r.getX() + w * 0.2f, r.getCentreY() + h * 0.12f,
                           r.getX() + w * 0.42f, r.getCentreY() - h * 0.12f,
                           r.getX() + w * 0.42f, r.getCentreY() + h * 0.36f);
            break;
        }

        case Icon::bypass:
        {
            // The power sign: a ring open at the top, a bar through the gap
            const auto c = r.getCentre();
            const auto rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.42f;
            juce::Path ring;
            ring.addCentredArc (c.x, c.y + rad * 0.08f, rad, rad, 0.0f, juce::degreesToRadians (35.0f), juce::degreesToRadians (325.0f), true);
            g.strokePath (ring, juce::PathStrokeType (rad * 0.24f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawLine (c.x, c.y - rad * 1.05f, c.x, c.y - rad * 0.1f, rad * 0.24f);
            return;
        }

        case Icon::clipStop:
            g.setFont (juce::FontOptions (r.getHeight() * 0.75f, juce::Font::bold));
            g.drawText ("CLIP", r.expanded (r.getWidth() * 0.5f, 0.0f), juce::Justification::centred, false);
            return;

        case Icon::countIn:
            g.setFont (juce::FontOptions (r.getHeight() * 0.75f, juce::Font::bold));
            g.drawText ("1234", r.expanded (r.getWidth() * 0.5f, 0.0f), juce::Justification::centred, false);
            return;

        case Icon::mixer:
        {
            const auto w = r.getWidth();
            for (int i = 0; i < 3; ++i)
            {
                const auto x = r.getX() + w * (0.17f + 0.33f * (float) i);
                g.fillRect (x - w * 0.03f, r.getY(), w * 0.06f, r.getHeight());
                const auto capY = r.getY() + r.getHeight() * (i == 1 ? 0.25f : (i == 0 ? 0.6f : 0.45f));
                p.addRoundedRectangle (x - w * 0.11f, capY, w * 0.22f, r.getHeight() * 0.22f, 1.0f);
            }
            break;
        }

        case Icon::pianoRoll:
        {
            const auto b = r.reduced (0.0f, r.getHeight() * 0.08f);
            g.drawRect (b, juce::jmax (1.0f, r.getWidth() * 0.07f));
            const auto keyWidth = b.getWidth() / 4.0f;
            for (int i = 1; i < 4; ++i)
                g.fillRect (b.getX() + keyWidth * (float) i - 0.5f, b.getY(), 1.0f, b.getHeight());
            for (const auto f : { 1.0f, 2.0f, 3.0f })
                p.addRectangle (b.getX() + keyWidth * f - keyWidth * 0.28f, b.getY(), keyWidth * 0.56f, b.getHeight() * 0.58f);
            break;
        }

        case Icon::inspector:
        {
            // A window with its left column filled (Logic's Inspector key).
            const auto b = r.reduced (r.getWidth() * 0.02f);
            g.drawRoundedRectangle (b, 2.0f, juce::jmax (1.0f, r.getWidth() * 0.08f));
            g.fillRect (b.withWidth (b.getWidth() * 0.34f).reduced (1.0f));
            return;
        }

        case Icon::library:
        {
            // A window with its right column filled (Logic's Library key).
            const auto b = r.reduced (r.getWidth() * 0.02f);
            g.drawRoundedRectangle (b, 2.0f, juce::jmax (1.0f, r.getWidth() * 0.08f));
            g.fillRect (b.withTrimmedLeft (b.getWidth() * 0.66f).reduced (1.0f));
            return;
        }

        case Icon::smartControls:
        {
            // Three knobs in a row along the bottom of a window.
            const auto b = r.reduced (r.getWidth() * 0.02f);
            g.drawRoundedRectangle (b, 2.0f, juce::jmax (1.0f, r.getWidth() * 0.08f));
            const auto d = b.getWidth() * 0.2f;
            for (int i = 0; i < 3; ++i)
                g.fillEllipse (b.getX() + b.getWidth() * (0.2f + 0.3f * (float) i) - d * 0.5f, b.getBottom() - d * 1.5f, d, d);
            return;
        }

        case Icon::quickHelp:
        {
            const auto b = r.reduced (r.getWidth() * 0.04f);
            g.drawEllipse (b, juce::jmax (1.0f, r.getWidth() * 0.08f));
            g.setFont (juce::FontOptions (b.getHeight() * 0.7f, juce::Font::bold));
            g.drawText ("?", b, juce::Justification::centred, false);
            return;
        }

        case Icon::toolbar:
        {
            // A window with a bar of keys along its top.
            const auto b = r.reduced (r.getWidth() * 0.02f);
            g.drawRoundedRectangle (b, 2.0f, juce::jmax (1.0f, r.getWidth() * 0.08f));
            g.fillRect (b.withHeight (b.getHeight() * 0.3f).reduced (1.0f));
            return;
        }

        case Icon::listEditors:
        {
            const auto t = juce::jmax (1.2f, r.getHeight() * 0.1f);
            for (int i = 0; i < 4; ++i)
            {
                const auto y = r.getY() + r.getHeight() * (0.15f + 0.23f * (float) i);
                g.fillEllipse (r.getX(), y - t, t * 2.0f, t * 2.0f);
                g.fillRect (r.getX() + r.getWidth() * 0.28f, y - t * 0.5f, r.getWidth() * 0.72f, t);
            }
            return;
        }

        case Icon::notepad:
        {
            const auto b = r.reduced (r.getWidth() * 0.1f, 0.0f);
            g.drawRoundedRectangle (b, 2.0f, juce::jmax (1.0f, r.getWidth() * 0.08f));
            for (int i = 1; i < 4; ++i)
                g.fillRect (b.getX() + b.getWidth() * 0.2f, b.getY() + b.getHeight() * 0.22f * (float) i, b.getWidth() * 0.6f, juce::jmax (1.0f, r.getHeight() * 0.07f));
            return;
        }

        case Icon::loopBrowser:
        {
            // Logic's loop: a ring with an arrow.
            const auto b = r.reduced (r.getWidth() * 0.08f);
            juce::Path ring;
            ring.addCentredArc (b.getCentreX(), b.getCentreY(), b.getWidth() * 0.5f, b.getHeight() * 0.5f, 0.0f, 0.4f, 5.6f, true);
            g.strokePath (ring, juce::PathStrokeType (juce::jmax (1.2f, r.getWidth() * 0.09f)));
            juce::Path head;
            const auto x = b.getCentreX() + b.getWidth() * 0.5f * std::sin (5.6f), y = b.getCentreY() - b.getHeight() * 0.5f * std::cos (5.6f);
            head.addTriangle (x - 3.0f, y - 3.0f, x + 3.0f, y - 1.0f, x - 1.0f, y + 3.0f);
            g.fillPath (head);
            return;
        }

        case Icon::browser:
        {
            // A folder.
            const auto b = r.reduced (0.0f, r.getHeight() * 0.12f);
            juce::Path folder;
            folder.startNewSubPath (b.getX(), b.getBottom());
            folder.lineTo (b.getX(), b.getY());
            folder.lineTo (b.getX() + b.getWidth() * 0.4f, b.getY());
            folder.lineTo (b.getX() + b.getWidth() * 0.5f, b.getY() + b.getHeight() * 0.2f);
            folder.lineTo (b.getRight(), b.getY() + b.getHeight() * 0.2f);
            folder.lineTo (b.getRight(), b.getBottom());
            folder.closeSubPath();
            g.strokePath (folder, juce::PathStrokeType (juce::jmax (1.0f, r.getWidth() * 0.08f)));
            return;
        }

        case Icon::keys:
        {
            const auto b = r.reduced (r.getWidth() * 0.02f);
            g.drawRoundedRectangle (b, 2.0f, juce::jmax (1.0f, r.getWidth() * 0.08f));
            g.setFont (juce::FontOptions (b.getHeight() * 0.62f, juce::Font::bold));
            g.drawText ("K", b, juce::Justification::centred, false);
            return;
        }

        case Icon::screen:
        {
            // A monitor with a recording dot.
            const auto b = r.withTrimmedBottom (r.getHeight() * 0.24f);
            g.drawRoundedRectangle (b.reduced (0.5f), 2.0f, juce::jmax (1.2f, r.getWidth() * 0.09f));
            g.fillRect (r.getCentreX() - r.getWidth() * 0.06f, b.getBottom(), r.getWidth() * 0.12f, r.getHeight() * 0.12f);
            g.fillRect (r.getCentreX() - r.getWidth() * 0.26f, r.getBottom() - r.getHeight() * 0.08f, r.getWidth() * 0.52f, r.getHeight() * 0.08f);
            const auto d = b.getHeight() * 0.42f;
            g.setColour (juce::Colour (0xffd8352d));
            g.fillEllipse (b.getCentreX() - d * 0.5f, b.getCentreY() - d * 0.5f, d, d);
            return;
        }

        case Icon::chat:
        {
            // A speech bubble with three dots.
            const auto b = r.withTrimmedBottom (r.getHeight() * 0.22f);
            juce::Path bubble;
            bubble.addRoundedRectangle (b, b.getHeight() * 0.3f);
            bubble.startNewSubPath (b.getX() + b.getWidth() * 0.22f, b.getBottom() - 1.0f);
            bubble.lineTo (b.getX() + b.getWidth() * 0.16f, r.getBottom());
            bubble.lineTo (b.getX() + b.getWidth() * 0.44f, b.getBottom() - 1.0f);
            bubble.closeSubPath();
            g.fillPath (bubble);

            g.setColour (juce::Colour (0xfff1e4c1));
            const auto d = b.getHeight() * 0.18f;
            for (int i = -1; i <= 1; ++i)
                g.fillEllipse (b.getCentreX() + (float) i * d * 1.9f - d * 0.5f, b.getCentreY() - d * 0.5f, d, d);
            return;
        }

        case Icon::generate:
        {
            // A four-pointed spark and a small one: "make something".
            auto spark = [&p] (juce::Point<float> c, float radius)
            {
                juce::Path s;
                for (int i = 0; i < 8; ++i)
                {
                    const auto angle = juce::MathConstants<float>::pi * 0.25f * (float) i;
                    const auto rr = i % 2 == 0 ? radius : radius * 0.28f;
                    const juce::Point<float> pt (c.x + rr * std::sin (angle), c.y - rr * std::cos (angle));
                    if (i == 0) s.startNewSubPath (pt); else s.lineTo (pt);
                }
                s.closeSubPath();
                p.addPath (s);
            };
            spark ({ r.getX() + r.getWidth() * 0.42f, r.getY() + r.getHeight() * 0.56f }, r.getHeight() * 0.44f);
            spark ({ r.getRight() - r.getWidth() * 0.14f, r.getY() + r.getHeight() * 0.16f }, r.getHeight() * 0.2f);
            break;
        }

        case Icon::plus:
        {
            const auto t = r.getWidth() * 0.16f;
            p.addRectangle (r.getCentreX() - t * 0.5f, r.getY(), t, r.getHeight());
            p.addRectangle (r.getX(), r.getCentreY() - t * 0.5f, r.getWidth(), t);
            break;
        }
    }

    g.fillPath (p);
}

//==============================================================================
void GainReductionMeter::push (float reductionDb)
{
    const auto target = juce::jlimit (0.0f, fullScaleDb, reductionDb);
    // Moving-coil ballistics: quick to swing over, slower to fall back.
    const auto next = needle + (target - needle) * LevelMeter::eased (target > needle ? 0.45f : 0.16f);
    if (std::abs (next - needle) < 0.03f && std::abs (next - target) < 0.03f)
        return;   // (resting: nothing that moves on screen)
    needle = next;
    repaint();
}

void GainReductionMeter::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    // Audio Terminal: the black compression meter, drawn - a dark bezel with a chrome edge, a black glass face,
    // thick white ticks 0 to 20 (left to right), "dB COMPRESSION", a white needle, a glossy glass and a screw below
    if (theme::slateSkin())
    {
        auto frame = bounds.reduced (1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (frame.translated (0.0f, 3.0f), 4.0f);
        juce::ColourGradient bezel (juce::Colour (0xff3a3c40), 0.0f, frame.getY(), juce::Colour (0xff1a1b1d), 0.0f, frame.getBottom(), false);
        bezel.addColour (0.5, juce::Colour (0xff232528));
        g.setGradientFill (bezel);
        g.fillRoundedRectangle (frame, 4.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (frame.reduced (0.5f), 4.0f, 1.0f);
        g.setColour (juce::Colour (0xff55585d));
        g.drawHorizontalLine ((int) frame.getY() + 1, frame.getX() + 4.0f, frame.getRight() - 4.0f);

        auto face = frame.reduced (7.0f).withTrimmedBottom (10.0f);
        g.setColour (juce::Colour (0xff8c9096));
        g.drawRoundedRectangle (face.expanded (1.0f), 2.5f, 1.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff141516), face.getCentreX(), face.getY() + face.getHeight() * 0.4f,
                                                 juce::Colour (0xff030303), face.getX(), face.getBottom(), true));
        g.fillRoundedRectangle (face, 2.0f);

        {
            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (face.toNearestInt());
            // the drawing's units: a 330 x 160 window (x from 4, y from 20) fitted into the face
            const auto k = juce::jmin (face.getWidth() / 330.0f, face.getHeight() / 160.0f);
            const auto ox = face.getCentreX() - (4.0f + 165.0f) * k, oy = face.getCentreY() - (20.0f + 80.0f) * k;
            const auto P = [&] (float x, float y) { return juce::Point<float> (ox + x * k, oy + y * k); };
            const auto angleOf = [] (float gr) { return juce::degreesToRadians (-33.0f + 66.0f * juce::jlimit (0.0f, 1.0f, gr / fullScaleDb)); };
            const auto at = [&] (float a, float r) { return P (169.0f + r * std::sin (a), 280.0f - r * std::cos (a)); };
            const auto ink = juce::Colour (0xffd9dcdf);
            g.setFont (juce::FontOptions (24.0f * k));
            for (const auto gr : { 0.0f, 4.0f, 8.0f, 12.0f, 16.0f, 20.0f })
            {
                const auto a = angleOf (gr);
                juce::Path tick;
                tick.startNewSubPath (at (a, 200.0f));
                tick.lineTo (at (a, 228.0f));
                g.setColour (ink);
                g.strokePath (tick, juce::PathStrokeType (5.0f * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                const auto c = at (a, 240.0f);
                juce::Graphics::ScopedSaveState turn (g);
                g.addTransform (juce::AffineTransform::rotation (a, c.x, c.y));
                g.drawText (juce::String ((int) gr), juce::Rectangle<float> (40.0f * k, 26.0f * k).withCentre (c), juce::Justification::centred, false);
            }
            g.setColour (juce::Colour (0xffc9cdd1));
            g.setFont (juce::FontOptions (19.0f * k));
            g.drawText ("dB", juce::Rectangle<float> (120.0f * k, 22.0f * k).withCentre (P (169.0f, 121.0f)), juce::Justification::centred, false);
            g.drawText ("COMPRESSION", juce::Rectangle<float> (220.0f * k, 22.0f * k).withCentre (P (169.0f, 145.0f)), juce::Justification::centred, false);
            const auto a = angleOf (needle);
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.drawLine ({ at (a, 120.0f) + juce::Point<float> (2.0f * k, 2.0f * k), at (a, 234.0f) + juce::Point<float> (2.0f * k, 2.0f * k) }, 4.0f * k);
            g.setColour (juce::Colour (0xfff4f5f6));
            g.drawLine ({ at (a, 120.0f), at (a, 234.0f) }, juce::jmax (1.2f, 3.0f * k));
        }
        // the glass: a shine over the top left, stopping at a crisp edge; a bright line along the top
        {
            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (face.toNearestInt());
            juce::Path shine;
            shine.startNewSubPath (face.getTopLeft());
            shine.lineTo (face.getX() + face.getWidth() * 0.62f, face.getY());
            shine.lineTo (face.getX(), face.getY() + face.getHeight() * 0.78f);
            shine.closeSubPath();
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.20f), face.getX(), face.getY(),
                                                     juce::Colours::white.withAlpha (0.06f), face.getX() + face.getWidth() * 0.3f, face.getY() + face.getHeight() * 0.4f, false));
            g.fillPath (shine);
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.0f), face.getX(), 0.0f, juce::Colours::white.withAlpha (0.0f), face.getRight(), 0.0f, false));
            juce::ColourGradient line (juce::Colours::transparentWhite, face.getX(), 0.0f, juce::Colours::transparentWhite, face.getRight(), 0.0f, false);
            line.addColour (0.5, juce::Colours::white.withAlpha (0.45f));
            g.setGradientFill (line);
            g.fillRect (face.getX() + 3.0f, face.getY() + 2.0f, face.getWidth() - 6.0f, 1.0f);
        }
        // the screw
        const auto screw = juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ frame.getCentreX(), frame.getBottom() - 6.0f });
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb9bcc0), screw.getX() + 2.5f, screw.getY() + 2.0f, juce::Colour (0xff4f5256), screw.getRight(), screw.getBottom(), true));
        g.fillEllipse (screw);
        g.setColour (juce::Colour (0xff0b0b0c));
        g.drawEllipse (screw, 0.8f);
        g.setColour (juce::Colour (0xff1c1d1f));
        g.drawLine (screw.getX() + 1.6f, screw.getCentreY() + 1.0f, screw.getRight() - 1.6f, screw.getCentreY() - 1.0f, 1.1f);
        return;
    }

    // Themes > Bus Comp meter: a photo meter, our needle on it.
    if (looks::drawMeter (g, bounds, needle))
        return;

    // Bezel
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c2c2f), bounds.getX(), bounds.getY(),
                                             juce::Colour (0xff0c0c0d), bounds.getX(), bounds.getBottom(), false));
    g.fillRoundedRectangle (bounds, 6.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);

    auto face = bounds.reduced (9.0f, 8.0f).withTrimmedBottom (10.0f);

    // The picture's VU face (its needle taken off); the needle is drawn here.
    if (theme::imageSkin())
    {
        g.setOpacity (1.0f);
        g.drawImage (skin::vuFace(), face);
    }
    else
    {
        // Flat: a dark window with a lit scale
        g.setColour (theme::lcd);
        g.fillRoundedRectangle (face, 3.0f);
        g.setColour (theme::lcdDim);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText ("GAIN REDUCTION", face.withTrimmedTop (face.getHeight() * 0.55f), juce::Justification::centred, false);

        // The scale: dB of reduction, 20 at the left to 0 at the right (on the needle's own arc)
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (face.toNearestInt());
        const auto pivot = juce::Point<float> (face.getCentreX(), face.getBottom() + face.getHeight() * 0.55f);
        const auto radius = face.getHeight() * 1.35f;
        constexpr float left = -0.72f, rest = 0.38f;
        auto angleOf = [] (float db)
        {
            const auto pos = 1.0f - std::log10 (1.0f + db) / std::log10 (1.0f + fullScaleDb);
            return left + (rest - left) * pos;
        };
        juce::Path arc;
        arc.addCentredArc (pivot.x, pivot.y, radius * 0.93f, radius * 0.93f, 0.0f, angleOf (fullScaleDb), angleOf (0.0f), true);
        g.setColour (theme::lcdText.withAlpha (0.7f));
        g.strokePath (arc, juce::PathStrokeType (1.0f));
        g.setFont (juce::FontOptions (juce::jlimit (8.0f, 12.0f, face.getHeight() * 0.13f), juce::Font::bold));
        for (const auto db : { 20.0f, 10.0f, 7.0f, 5.0f, 3.0f, 2.0f, 1.0f, 0.0f })
        {
            if (db > fullScaleDb)
                continue;
            const auto a = angleOf (db);
            g.setColour (db >= 10.0f ? juce::Colour (0xffff6a5a) : theme::lcdText);
            g.drawLine (juce::Line<float> (onCircle (pivot, radius * 0.93f, a), onCircle (pivot, radius * 0.98f, a)), 1.2f);
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (22.0f, 12.0f).withCentre (onCircle (pivot, radius * 0.86f, a)),
                        juce::Justification::centred, false);
        }
    }
    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (face.toNearestInt());

        // 0 dB of reduction rests on the right (the face's 0), 20 swings to the left end.
        const auto pivot = juce::Point<float> (face.getCentreX(), face.getBottom() + face.getHeight() * 0.55f);
        const auto radius = face.getHeight() * 1.35f;
        constexpr float left = -0.72f, rest = 0.38f;
        const auto pos = 1.0f - std::log10 (1.0f + needle) / std::log10 (1.0f + fullScaleDb);
        const auto a = left + (rest - left) * pos;

        const juce::Point<float> shadow (1.5f, 1.5f);
        g.setColour (juce::Colours::black.withAlpha (0.2f));
        g.drawLine (juce::Line<float> (onCircle (pivot, radius * 0.55f, a) + shadow, onCircle (pivot, radius * 0.97f, a) + shadow), 1.6f);
        g.setColour (theme::imageSkin() ? juce::Colour (0xff141414) : theme::accent);
        g.drawLine (juce::Line<float> (onCircle (pivot, radius * 0.55f, a), onCircle (pivot, radius * 0.97f, a)), 1.4f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (face, 2.0f, 1.5f);

    // Screw under the window
    const auto screw = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ bounds.getCentreX(), bounds.getBottom() - 8.5f });
    g.setColour (juce::Colour (0xff6a6a6e));
    g.fillEllipse (screw);
    g.setColour (juce::Colour (0xff202022));
    g.drawLine (screw.getX() + 1.5f, screw.getCentreY(), screw.getRight() - 1.5f, screw.getCentreY(), 1.0f);
}

} // namespace riff
