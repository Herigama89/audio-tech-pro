#include "ConsoleUI.h"
#include <algorithm>

namespace atpconsole::ui
{

juce::Font font (float height, bool bold)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

namespace
{
    constexpr int stripWidth = 104, stripGap = 3;
    constexpr int bridgeHeight = 74;   // (the Analog Desk skin's VU meter above each strip)
    const juce::Identifier faderProperty ("consoleFader"), bipolarProperty ("bipolar"),
                           redKnobProperty ("skinRedKnob"), mainFaderProperty ("skinMainFader"),
                           switchProperty ("skinSwitch"), redSwitchProperty ("skinRedSwitch"),
                           keyProperty ("skinKey"), scaleProperty ("skinScale"), noTextProperty ("skinNoText");

    float scaleOf (juce::Component& c)
    {
        return (float) (double) c.getProperties().getWithDefault (scaleProperty, 1.0);
    }

    juce::Font monoFont (float height, bool bold = true)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height, bold ? juce::Font::bold : juce::Font::plain));
    }

    /** Text printed on the panel (white, a little spaced, like silkscreen). */
    void print (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, float size, bool bold = true,
                juce::Colour colour = skin::print, juce::Justification j = juce::Justification::centred)
    {
        g.setColour (colour);
        g.setFont (font (size, bold).withExtraKerningFactor (0.08f));
        g.drawText (text, r, j, false);
    }

    juce::String dbText (double db)
    {
        if (db <= minusInfinityDb + 0.05)
            return juce::CharPointer_UTF8 ("-\xe2\x88\x9e");
        return (db > 0.05 ? "+" : "") + juce::String (db, 1);
    }

    juce::String outputPairName (const juce::StringArray& names, int first)
    {
        juce::String s = "Out " + juce::String (first + 1);
        if (first + 1 < names.size())
            s << "/" << (first + 2);
        if (names[first].isNotEmpty())
            s << "  " << names[first].upToFirstOccurrenceOf (" ", false, false);
        return s;
    }
}

//==============================================================================
ConsoleLook::ConsoleLook()
{
    using namespace colours;
    setColour (juce::ResizableWindow::backgroundColourId, background);
    setColour (juce::DocumentWindow::backgroundColourId, background);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::headerTextColourId, orange);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, orange);
    setColour (juce::PopupMenu::highlightedTextColourId, background);
    setColour (juce::TextButton::buttonColourId, control);
    setColour (juce::TextButton::buttonOnColourId, orange);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, background);
    setColour (juce::ComboBox::backgroundColourId, well);
    setColour (juce::ComboBox::outlineColourId, controlEdge);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::arrowColourId, dim);
    setColour (juce::Label::textColourId, juce::Colours::white);
    setColour (juce::Label::textWhenEditingColourId, juce::Colours::white);
    setColour (juce::TextEditor::backgroundColourId, background);
    setColour (juce::TextEditor::outlineColourId, controlEdge);
    setColour (juce::TextEditor::focusedOutlineColourId, orange);
    setColour (juce::TextEditor::textColourId, juce::Colours::white);
    setColour (juce::TextEditor::highlightColourId, orange.withAlpha (0.4f));
    setColour (juce::CaretComponent::caretColourId, orange);
    setColour (juce::ListBox::backgroundColourId, sidebar);
    setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ScrollBar::thumbColourId, controlEdge);
    setColour (juce::Slider::rotarySliderFillColourId, orange);
    setColour (juce::Slider::thumbColourId, orange);
    setColour (juce::AlertWindow::backgroundColourId, panel);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::TooltipWindow::backgroundColourId, edge);
    setColour (juce::TooltipWindow::textColourId, text);
}

void ConsoleLook::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                                    float start, float end, juce::Slider& slider)
{
    if (analog)
    {
        // A black rubber knob (red or white centre) on its washer, with the panel's printed scale round it
        auto b = juce::Rectangle<int> (x, y, width, height).toFloat();
        const float d = juce::jmin (b.getWidth(), b.getHeight()) - 8.0f;
        const auto knobBounds = juce::Rectangle<float> (d, d).withCentre (b.getCentre());
        g.setColour (skin::print.withAlpha (0.85f));
        for (int i = 0; i < 11; ++i)
        {
            const float t = start + (end - start) * (float) i / 10.0f;
            const float rr = d * 0.5f + 3.2f;
            const auto p = b.getCentre() + juce::Point<float> (std::sin (t), -std::cos (t)) * rr;
            const float dot = (i == 0 || i == 5 || i == 10) ? 1.3f : 0.85f;
            g.fillEllipse (p.x - dot, p.y - dot, dot * 2, dot * 2);
        }
        skin::drawKnob (g, knobBounds, pos, slider.getProperties()[redKnobProperty] ? skin::Knob::red : skin::Knob::white);
        return;
    }
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 1.5f;
    const auto centre = bounds.getCentre();
    const float thickness = juce::jmax (2.5f, radius * 0.22f);
    const float arcRadius = radius - thickness * 0.5f;
    const auto colour = slider.findColour (juce::Slider::rotarySliderFillColourId);
    const float angle = start + pos * (end - start);

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, start, end, true);
    g.setColour (colours::edge);
    g.strokePath (track, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const bool bipolar = slider.getProperties()[bipolarProperty];
    const float from = bipolar ? (start + end) * 0.5f : start;
    if (std::abs (angle - from) > 0.01f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        g.setColour (slider.isEnabled() ? colour : colour.withAlpha (0.3f));
        g.strokePath (value, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const float knob = radius - thickness - 1.5f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a6a72), centre.x, centre.y - knob,
                                             juce::Colour (0xff36424a), centre.x, centre.y + knob, false));
    g.fillEllipse (centre.x - knob, centre.y - knob, knob * 2.0f, knob * 2.0f);
    g.setColour (colours::edge);
    g.drawEllipse (centre.x - knob, centre.y - knob, knob * 2.0f, knob * 2.0f, 1.0f);

    juce::Path pointer;
    pointer.addRoundedRectangle (-1.0f, -knob + 1.5f, 2.0f, knob * 0.6f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.9f));
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
}

int ConsoleLook::getSliderThumbRadius (juce::Slider& slider)
{
    if (slider.getProperties()[faderProperty])
        return analog ? juce::roundToInt (21.0f * scaleOf (slider)) : 21;   // (half the cap's height: the cap travels the whole printed scale)
    return LookAndFeel_V4::getSliderThumbRadius (slider);
}

void ConsoleLook::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                    float minPos, float maxPos, juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (slider.getProperties()[faderProperty])
    {
        drawFader (g, juce::Rectangle<int> (x, y, width, height).toFloat(), sliderPos, slider);
        return;
    }

    if (style == juce::Slider::LinearBar)
    {
        // The interface's own preamp gain: a bar in a well, with its value written on it
        const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
        g.setColour (colours::well);
        g.fillRoundedRectangle (area, 3.0f);
        g.setColour (colours::orange.withAlpha (slider.isEnabled() ? 0.55f : 0.2f));
        g.fillRoundedRectangle (area.withRight (juce::jlimit (area.getX(), area.getRight(), sliderPos)), 3.0f);
        g.setColour (juce::Colours::white);
        g.setFont (font (10.0f, true));
        g.drawText ("PRE " + juce::String (juce::roundToInt (slider.getValue())) + " dB", area.reduced (5.0f, 0.0f),
                    juce::Justification::centredLeft, false);
        return;
    }

    LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minPos, maxPos, style, slider);
}

void ConsoleLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool over, bool down)
{
    if (analog && b.getProperties()[keyProperty])
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (down ? 0xff26282bu : 0xff3a3d40u), r.getX(), r.getY(),
                                                 juce::Colour (0xff1c1d1fu), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (over ? 0.16f : 0.09f));
        g.fillRoundedRectangle (r.withHeight (1.5f).reduced (2.0f, 0.0f), 1.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        return;
    }
    if (analog && b.getProperties()[switchProperty])
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.0f, 2.0f);
        skin::drawSwitch (g, r, ! b.getToggleState() ? skin::Switch::off
                                : (b.getProperties()[redSwitchProperty] ? skin::Switch::red : skin::Switch::white));
        if (over || down)
        {
            g.setColour (juce::Colours::white.withAlpha (down ? 0.12f : 0.06f));
            g.fillRoundedRectangle (r, 2.0f);
        }
        return;
    }
    LookAndFeel_V4::drawButtonBackground (g, b, bg, over, down);
}

void ConsoleLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool down)
{
    if (analog && b.getProperties()[keyProperty])
    {
        g.setColour (skin::print);
        g.setFont (font (10.0f, true).withExtraKerningFactor (0.06f));
        g.drawText (b.getButtonText().toUpperCase(), b.getLocalBounds(), juce::Justification::centred, false);
        return;
    }
    if (analog && b.getProperties()[noTextProperty])
        return;   // (its label is printed on the panel)
    if (analog && b.getProperties()[switchProperty])
    {
        const bool on = b.getToggleState();
        const bool red = b.getProperties()[redSwitchProperty];
        g.setColour (! on ? skin::printDim : (red ? juce::Colours::white : juce::Colour (0xff141416)));
        g.setFont (font (9.5f, true));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
        return;
    }
    LookAndFeel_V4::drawButtonText (g, b, over, down);
}

void ConsoleLook::drawFader (juce::Graphics& g, juce::Rectangle<float> area, float thumbY, juce::Slider& slider)
{
    const float k = analog ? scaleOf (slider) : 1.0f;   // (the Analog Desk skin scales with the window)
    const float slotX = area.getRight() - 26.0f * k;      // (the slot's centre line)
    const float top = (float) slider.getPositionOfValue (slider.getMaximum());
    const float bottom = (float) slider.getPositionOfValue (slider.getMinimum());

    // The printed scale: dB marks on the left, ticks either side of the slot
    struct Mark { double db; const char* label; bool major; };
    static const Mark marks[] = { { 10, "+10", true }, { 5, "+5", true }, { 0, "0", true }, { -5, "5", true },
                                  { -10, "10", true }, { -20, "20", true }, { -30, "30", true }, { -40, "40", true },
                                  { -60, "60", false }, { minusInfinityDb, nullptr, true } };
    for (const auto& m : marks)
    {
        const float my = (float) slider.getPositionOfValue (m.db);
        const bool unity = m.db == 0.0;
        g.setColour (unity ? juce::Colours::white : (analog ? skin::print : colours::faint));
        const float len = (unity ? 10.0f : (m.major ? 7.0f : 4.0f)) * k;
        const float th = (unity ? 1.5f : 1.0f) * k;
        g.fillRect (slotX - 15.0f * k - len, my - th / 2, len, th);
        g.fillRect (slotX + 16.0f * k, my - th / 2, (unity ? 8.0f : 5.0f) * k, th);
        g.setColour (unity ? juce::Colours::white : (analog ? skin::print : colours::dim));
        g.setFont (font (8.5f * k, unity || analog));
        const juce::String label = m.label != nullptr ? juce::String (m.label) : juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e"));
        g.drawText (label, juce::Rectangle<float> (area.getX(), my - 6.0f * k, slotX - 24.0f * k - area.getX(), 12.0f * k),
                    juce::Justification::centredRight, false);
    }

    // The slot cut into the panel
    const auto slot = juce::Rectangle<float> (slotX - 3.5f * k, top - 8.0f * k, 7.0f * k, bottom - top + 16.0f * k);
    g.setColour (juce::Colour (0xff06090bu));
    g.fillRoundedRectangle (slot, 3.5f * k);
    g.setColour ((analog ? juce::Colour (0xff3a3a3eu) : colours::controlEdge).withAlpha (0.8f));
    g.drawRoundedRectangle (slot, 3.5f * k, 0.75f);
    g.setColour (analog ? juce::Colour (0xff15161au) : colours::background);
    g.fillRoundedRectangle (slot.reduced (2.6f * k, 4.0f * k), 1.0f);

    const auto cap = juce::Rectangle<float> (slotX - 14.0f * k, thumbY - 21.0f * k, 28.0f * k, 42.0f * k);
    if (analog)
    {
        skin::drawFaderCap (g, cap, slider.getProperties()[mainFaderProperty]);   // (white, or red for Main)
        return;
    }

    // The cap: black plastic, ridged for grip, with the strip's colour across its middle
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (cap.translated (1.0f, 4.0f), 3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4a4au), cap.getX(), cap.getY(),
                                             juce::Colour (0xff0e0e0eu), cap.getX(), cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 3.0f);
    juce::ColourGradient sides (juce::Colours::black.withAlpha (0.5f), cap.getX(), 0.0f,
                                juce::Colours::black.withAlpha (0.5f), cap.getRight(), 0.0f, false);
    sides.addColour (0.15, juce::Colours::transparentBlack);
    sides.addColour (0.85, juce::Colours::transparentBlack);
    g.setGradientFill (sides);
    g.fillRoundedRectangle (cap, 3.0f);
    g.setColour (juce::Colour (0xff050505u));
    g.drawRoundedRectangle (cap, 3.0f, 1.0f);
    g.setColour (juce::Colour (0xff8a8a8au).withAlpha (0.7f));
    g.fillRoundedRectangle (cap.getX() + 2.0f, cap.getY() + 1.0f, cap.getWidth() - 4.0f, 2.0f, 1.0f);
    for (float ry : { 7.0f, 11.0f, 15.0f, 27.0f, 31.0f, 35.0f })
    {
        g.setColour (juce::Colour (0xff5a5a5au));
        g.fillRect (cap.getX() + 3.0f, cap.getY() + ry, cap.getWidth() - 6.0f, 1.0f);
        g.setColour (juce::Colours::black);
        g.fillRect (cap.getX() + 3.0f, cap.getY() + ry + 1.0f, cap.getWidth() - 6.0f, 1.0f);
    }
    g.setColour (slider.findColour (juce::Slider::thumbColourId));
    g.fillRect (cap.getX() + 1.5f, cap.getCentreY() - 1.5f, cap.getWidth() - 3.0f, 3.0f);
}

//==============================================================================
void ConsoleSlider::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled() || e.mods.isPopupMenu())
    {
        juce::Slider::mouseDown (e);
        return;
    }
    if (e.mods.isAltDown() && isDoubleClickReturnEnabled())
    {
        setValue (getDoubleClickReturnValue(), juce::sendNotificationSync);   // (Option-click: back to the default)
        return;
    }
    dragging = true;
    proportion = valueToProportionOfLength (getValue());
    lastX = e.position.x;
    lastY = e.position.y;
    e.source.enableUnboundedMouseMovement (true, false);   // (hides the pointer, and lets it travel past the screen's edge)
    if (onDragStart != nullptr)
        onDragStart();
}

void ConsoleSlider::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
    {
        juce::Slider::mouseDrag (e);
        return;
    }
    const auto style = getSliderStyle();
    const bool horizontal = style == LinearHorizontal || style == LinearBar;
    const float moved = horizontal ? e.position.x - lastX : lastY - e.position.y;   // (up / right is more)
    lastX = e.position.x;
    lastY = e.position.y;

    // A fader moves with the pointer (its whole travel); a knob takes 250 points for its whole turn
    const float travel = isRotary() ? 250.0f
                                    : juce::jmax (40.0f, (float) (horizontal ? getWidth() : getHeight())
                                                             - 2.0f * (float) getLookAndFeel().getSliderThumbRadius (*this));
    proportion = juce::jlimit (0.0, 1.0, proportion + (double) (moved / travel) * (e.mods.isShiftDown() ? 0.2 : 1.0));
    setValue (proportionOfLengthToValue (proportion), juce::sendNotificationSync);
}

void ConsoleSlider::mouseUp (const juce::MouseEvent& e)
{
    if (! dragging)
    {
        juce::Slider::mouseUp (e);
        return;
    }
    dragging = false;
    e.source.enableUnboundedMouseMovement (false);

    // The pointer comes back on the control: on a fader's cap, or a knob's centre
    juce::Point<float> at = getLocalBounds().getCentre().toFloat();
    if (isVertical())
        at.y = getPositionOfValue (getValue());
    else if (isHorizontal())
        at.x = getPositionOfValue (getValue());
    auto source = e.source;   // (a handle to the mouse; this copy can move it)
    source.setScreenPosition (localPointToGlobal (at));
    if (onDragEnd != nullptr)
        onDragEnd();
}

//==============================================================================
void SlotButton::set (const juce::String& pluginName, bool isLoaded, bool isBypassed)
{
    if (name == pluginName && loaded == isLoaded && bypassed == isBypassed)
        return;
    name = pluginName;
    loaded = isLoaded;
    bypassed = isBypassed;
    setTooltip (loaded ? name + (bypassed ? " (bypassed)" : "") + "\nClick: open  ·  Right-click: options"
                       : "Click to load a plugin, or drag one here from the browser");
    repaint();
}

void SlotButton::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat().reduced (0.5f);
    const bool pre = tag.isNotEmpty();

    if (auto* look = dynamic_cast<ConsoleLook*> (&getLookAndFeel()); look != nullptr && look->analog)
    {
        // A backlit display behind dark glass: the PRE plugin glows red, the inserts white
        g.setColour (juce::Colour (0xff030404u));
        g.fillRoundedRectangle (area, 2.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.8f), area.getX(), area.getY(),
                                                 juce::Colours::transparentBlack, area.getX(), area.getY() + 5.0f, false));
        g.fillRoundedRectangle (area, 2.0f);
        g.setColour (dragOver ? juce::Colour (0xffff4a37u) : juce::Colour (0xff222326u));
        g.drawRoundedRectangle (area, 2.0f, dragOver ? 1.5f : 0.8f);
        g.setColour (juce::Colours::white.withAlpha (0.03f));
        g.fillRect (area.withHeight (area.getHeight() * 0.5f).reduced (1.0f, 1.0f));

        const float h = area.getHeight();
        auto inner = area.reduced (h * 0.22f, 0.0f);
        const auto glowColour = pre ? juce::Colour (0xffff4637u) : juce::Colour (0xffebebf0u);
        const juce::String tagText = pre ? juce::String ("PRE") : tag;
        g.setFont (monoFont (h * 0.32f));
        g.setColour (loaded ? (pre ? juce::Colour (0xffaa3228u) : juce::Colour (0xff8c8c92u)) : juce::Colour (0xff3c4240u));
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), tagText.isEmpty() ? juce::String ("0") : tagText);
        g.drawText (tagText.isEmpty() ? juce::String() : tagText, inner.removeFromLeft (tw + 2.0f), juce::Justification::centredLeft, false);
        inner.removeFromLeft (h * 0.15f);
        if (! loaded)
        {
            g.setColour (juce::Colour (0xff3c4240u));
            g.setFont (monoFont (h * 0.42f, false));
            g.drawText ("- -", inner, juce::Justification::centredLeft, false);
            return;
        }
        g.setFont (monoFont (h * 0.47f));
        const auto c = bypassed ? glowColour.withAlpha (0.35f) : glowColour;
        if (! bypassed)
        {
            g.setColour (c.withAlpha (0.25f));   // (the glow)
            for (auto off : { juce::Point<float> (-0.8f, 0.0f), juce::Point<float> (0.8f, 0.0f), juce::Point<float> (0.0f, -0.8f), juce::Point<float> (0.0f, 0.8f) })
                g.drawText (name, inner.translated (off.x, off.y), juce::Justification::centredLeft, true);
        }
        g.setColour (c.brighter (0.15f));
        g.drawText (name, inner, juce::Justification::centredLeft, true);
        return;
    }

    const auto accent = colours::orange;

    g.setColour (pre && loaded ? juce::Colour (0xff3d3122) : colours::well);
    g.fillRoundedRectangle (area, 3.0f);
    g.setColour (dragOver ? accent : (pre && loaded ? accent : (pre ? colours::control : colours::edge)));
    g.drawRoundedRectangle (area, 3.0f, dragOver ? 1.5f : 1.0f);

    auto inner = area.reduced (5.0f, 2.0f);
    if (pre)
    {
        g.setColour (accent);
        g.setFont (font (8.5f, true));
        g.drawText (tag, inner.removeFromTop (inner.getHeight() * 0.45f), juce::Justification::centredLeft, false);
        g.setColour (loaded ? (bypassed ? colours::faint : juce::Colours::white) : colours::faint);
        g.setFont (font (11.0f, loaded));
        g.drawText (loaded ? name : juce::String ("- empty -"), inner, juce::Justification::centredLeft, true);
        return;
    }

    const auto led = inner.removeFromLeft (7.0f).withSizeKeepingCentre (6.0f, 6.0f);
    g.setColour (loaded ? (bypassed ? colours::control : colours::green) : colours::control);
    g.fillEllipse (led);
    inner.removeFromLeft (4.0f);
    g.setColour (loaded ? (bypassed ? colours::faint : colours::text) : colours::faint);
    g.setFont (font (10.5f, false));
    g.drawText (loaded ? name : juce::String ("+ add plugin"), inner, juce::Justification::centredLeft, true);
}

void SlotButton::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && onClick != nullptr)
        onClick (e);
}

bool SlotButton::isInterestedInDragSource (const SourceDetails& d)
{
    return d.description.toString().startsWith ("plugin:");
}

void SlotButton::itemDropped (const SourceDetails& d)
{
    dragOver = false;
    repaint();
    if (onDrop != nullptr)
        onDrop (d.description.toString().fromFirstOccurrenceOf (":", false, false).getIntValue());
}

//==============================================================================
void MeterView::update (Meter& m)
{
    source = &m;
    auto toDb = [] (float gain) { return juce::Decibels::gainToDecibels (gain, -100.0f); };
    const float l = toDb (m.left.exchange (0.0f)), r = toDb (m.right.exchange (0.0f));
    levelL = juce::jmax (l, levelL - 1.5f);   // (falls about 45 dB a second)
    levelR = juce::jmax (r, levelR - 1.5f);
    if (l >= holdL) { holdL = l; holdTicksL = 45; } else if (--holdTicksL <= 0) holdL = levelL;
    if (r >= holdR) { holdR = r; holdTicksR = 45; } else if (--holdTicksR <= 0) holdR = levelR;
    clip = m.clip.load();
    repaint();
}

void MeterView::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    const auto light = area.removeFromTop (6.0f).reduced (1.0f, 0.0f);
    g.setColour (clip ? colours::red : colours::edge);
    g.fillRoundedRectangle (light, 1.5f);
    area.removeFromTop (3.0f);

    auto proportion = [] (float db) { return juce::jlimit (0.0f, 1.0f, juce::jmap (db, -60.0f, 6.0f, 0.0f, 1.0f)); };
    const float barWidth = (area.getWidth() - 2.0f) * 0.5f;
    juce::ColourGradient gradient (colours::red, 0.0f, area.getY(), juce::Colour (0xff6fbf3a), 0.0f, area.getBottom(), false);
    gradient.addColour (1.0 - proportion (0.0f), colours::yellow);
    gradient.addColour (1.0 - proportion (-12.0f), colours::green);

    const float levels[] = { levelL, levelR }, holds[] = { holdL, holdR };
    for (int i = 0; i < 2; ++i)
    {
        const auto bar = juce::Rectangle<float> (area.getX() + (float) i * (barWidth + 2.0f), area.getY(), barWidth, area.getHeight());
        g.setColour (juce::Colour (0xff0d1114));
        g.fillRect (bar);
        g.setGradientFill (gradient);
        g.fillRect (bar.withTop (bar.getBottom() - bar.getHeight() * proportion (levels[i])));
        if (holds[i] > -59.0f)
            g.fillRect (bar.withTop (bar.getBottom() - bar.getHeight() * proportion (holds[i])).withHeight (1.5f));
    }
}

void MeterView::mouseDown (const juce::MouseEvent&)
{
    if (source != nullptr)
        source->clip.store (false);
    clip = false;
    repaint();
}

//==============================================================================
StripView::StripView (MainView& o, Channel& c, int index, int cue)
    : channel (c), stripIndex (index), cueIndex (cue), owner (o)
{
    const bool isInput = c.kind == Kind::input;

    name.setFont (font (12.0f, true));
    name.setEditable (false, true, false);
    name.setJustificationType (juce::Justification::centredLeft);
    name.setTooltip ("Double-click to rename");
    name.onTextChange = [this] { channel.name = name.getText(); };
    addAndMakeVisible (name);

    // The interface's own preamp, when its control service is running (PreSonus Universal Control)
    hwGain.setColour (juce::Slider::trackColourId, colours::orange);
    hwGain.setTooltip ("The interface's own mic preamp gain");
    hwGain.onValueChange = [this] { owner.engine.hardware.setGain (channel.input + 1, (float) hwGain.getValue()); };
    phantom.setClickingTogglesState (true);
    phantom.setColour (juce::TextButton::buttonOnColourId, colours::red);
    phantom.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    phantom.setTooltip ("48 V phantom power");
    phantom.onClick = [this] { owner.engine.hardware.setPhantom (channel.input + 1, phantom.getToggleState()); };
    addChildComponent (hwGain);
    addChildComponent (phantom);

    // -20 dB pad: the interface's own where it has one (PreSonus), otherwise in the console, before the plugins
    padButton.setClickingTogglesState (true);
    padButton.setColour (juce::TextButton::buttonOnColourId, colours::red);
    padButton.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    padButton.onClick = [this]
    {
        channel.pad = padButton.getToggleState();
        if (channel.padInHardware.load())
            owner.engine.hardware.setPad (channel.input + 1, padButton.getToggleState());
    };
    if (isInput)
        addAndMakeVisible (padButton);
    for (auto* b : { &phantom, &padButton, &mute, &solo, &polarity })
        b->getProperties().set (switchProperty, true);
    for (auto* b : { &phantom, &padButton, &mute })
        b->getProperties().set (redSwitchProperty, true);   // (48V, PAD and mute light red; the rest white)

    for (int i = 0; i < numSlots; ++i)
    {
        auto& s = slots[(size_t) i];
        if (i == 0 && isInput)       s.tag = juce::String (juce::CharPointer_UTF8 ("PRE  \xc2\xb7  INPUT STAGE"));
        else if (i == 0 && c.kind == Kind::fx) s.tag = "FX";
        s.onClick = [this, i, &s] (const juce::MouseEvent& e) { owner.slotClicked (channel, i, s, e); };
        s.onDrop = [this, i] (int known) { owner.dropPlugin (channel, i, known); };
        addAndMakeVisible (s);
    }

    const char* sendNames[] = { "Cue A send (before the fader)", "Cue B send (before the fader)", "FX send (after the fader)" };
    const juce::Colour sendColours[] = { colours::dim, colours::dim, colours::green };
    for (int i = 0; i < numSends; ++i)
    {
        auto& k = sends[(size_t) i];
        setupKnob (k, sendColours[i], minusInfinityDb, 6.0, minusInfinityDb, false);
        k.setSkewFactorFromMidPoint (-12.0);
        k.setTooltip (sendNames[i]);
        k.onValueChange = [this, i] { channel.sendDb[(size_t) i] = (float) sends[(size_t) i].getValue(); };
        if (isInput || (c.kind == Kind::daw && i != sendFx)) addAndMakeVisible (k);
    }

    sends[(size_t) sendFx].getProperties().set (redKnobProperty, true);
    setupKnob (fxReturn, colours::green, minusInfinityDb, 6.0, -6.0, false);
    fxReturn.getProperties().set (redKnobProperty, true);
    fxReturn.setSkewFactorFromMidPoint (-12.0);
    fxReturn.setTooltip ("How much of the FX bus (reverb) this headphone mix gets");
    fxReturn.onValueChange = [this] { channel.fxReturnDb = (float) fxReturn.getValue(); };
    if (c.kind == Kind::cue) addAndMakeVisible (fxReturn);

    setupKnob (trim, colours::orange, -24.0, 24.0, 0.0, true);
    trim.getProperties().set (redKnobProperty, true);
    hwGain.getProperties().set (redKnobProperty, true);

    setupKnob (hpfFreq, colours::dim, 20.0, 400.0, 80.0, false);
    hpfFreq.setSkewFactorFromMidPoint (100.0);
    hpfFreq.setTooltip ("High-pass filter frequency");
    hpfFreq.onValueChange = [this] { channel.hpfHz = (float) hpfFreq.getValue(); repaint(); };
    hpfButton.setClickingTogglesState (true);
    hpfButton.setTooltip ("High-pass filter (12 dB/octave), after the trim and before the plugins");
    hpfButton.onClick = [this] { channel.hpfOn = hpfButton.getToggleState(); };
    hpfButton.getProperties().set (switchProperty, true);
    addChildComponent (hpfFreq);
    addChildComponent (hpfButton);
    trim.setTooltip ("Input trim (dB), before the PRE slot: drives the preamp plugin harder or softer");
    trim.onValueChange = [this] { channel.trimDb = (float) trim.getValue(); repaint(); };
    setupKnob (pan, colours::green, -1.0, 1.0, 0.0, true);
    pan.setTooltip ("Pan");
    pan.onValueChange = [this] { channel.pan = (float) pan.getValue(); repaint(); };
    if (isInput)
    {
        addAndMakeVisible (trim);
        addAndMakeVisible (pan);
    }

    fader.getProperties().set (faderProperty, true);
    fader.getProperties().set (mainFaderProperty, c.kind == Kind::main);
    fader.setNormalisableRange (juce::NormalisableRange<double> (minusInfinityDb, 10.0,
        [] (double, double, double p) { return faderValue (p); },
        [] (double, double, double v) { return faderProportion (v); }));
    fader.setValue (0.0, juce::dontSendNotification);
    fader.setDoubleClickReturnValue (true, 0.0);
    fader.setSliderSnapsToMousePosition (false);
    fader.setColour (juce::Slider::thumbColourId, isInput || c.kind == Kind::fx || c.kind == Kind::daw ? c.colour : juce::Colours::white);
    fader.setTooltip ("Double-click: 0 dB");
    fader.onValueChange = [this] { channel.faderDb = (float) fader.getValue(); repaint(); };
    addAndMakeVisible (fader);
    addAndMakeVisible (meter);

    for (auto* b : { &mute, &solo, &polarity })
        b->setClickingTogglesState (true);
    solo.setColour (juce::TextButton::buttonOnColourId, colours::yellow);
    polarity.setColour (juce::TextButton::buttonOnColourId, colours::green);
    mute.setTooltip ("Mute");
    solo.setTooltip ("Solo (in the Main mix)");
    polarity.setTooltip ("Polarity (phase) invert");
    mute.onClick = [this] { channel.mute = mute.getToggleState(); };
    solo.onClick = [this] { channel.solo = solo.getToggleState(); };
    polarity.onClick = [this] { channel.polarity = polarity.getToggleState(); };
    addAndMakeVisible (mute);
    if (isInput)
    {
        addAndMakeVisible (solo);
        addAndMakeVisible (polarity);
    }

    output.setTooltip (isInput ? "Direct out: the processed signal (before the fader) to an output - to record it"
                               : "Where this mix plays");
    output.onChange = [this] { channel.output = output.getSelectedId() - 2; repaint(); };
    if (c.kind != Kind::fx && c.kind != Kind::daw) addAndMakeVisible (output);

    refresh();
}

void StripView::setupKnob (juce::Slider& k, juce::Colour colour, double min, double max, double def, bool bipolar)
{
    k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k.setRange (min, max, 0.1);
    k.setValue (def, juce::dontSendNotification);
    k.setDoubleClickReturnValue (true, def);
    k.setColour (juce::Slider::rotarySliderFillColourId, colour);
    k.getProperties().set (bipolarProperty, bipolar);
    k.setPopupDisplayEnabled (true, true, nullptr);
}

void StripView::refresh()
{
    name.setText (channel.name, juce::dontSendNotification);

    for (int i = 0; i < numSlots; ++i)
    {
        auto& slot = channel.slots[(size_t) i];
        slots[(size_t) i].set (slot.plugin != nullptr ? slot.plugin->getName() : juce::String(), slot.plugin != nullptr, slot.bypass.load());
    }
    for (int i = 0; i < numSends; ++i)
        sends[(size_t) i].setValue (channel.sendDb[(size_t) i].load(), juce::dontSendNotification);
    fxReturn.setValue (channel.fxReturnDb.load(), juce::dontSendNotification);
    trim.setValue (channel.trimDb.load(), juce::dontSendNotification);
    pan.setValue (channel.pan.load(), juce::dontSendNotification);
    fader.setValue (channel.faderDb.load(), juce::dontSendNotification);
    fader.setColour (juce::Slider::thumbColourId, channel.kind == Kind::input || channel.kind == Kind::fx || channel.kind == Kind::daw ? channel.colour : juce::Colours::white);
    mute.setToggleState (channel.mute.load(), juce::dontSendNotification);
    solo.setToggleState (channel.solo.load(), juce::dontSendNotification);
    polarity.setToggleState (channel.polarity.load(), juce::dontSendNotification);
    hpfButton.setToggleState (channel.hpfOn.load(), juce::dontSendNotification);
    hpfFreq.setValue (channel.hpfHz.load(), juce::dontSendNotification);

    // Outputs: every output for a direct out (a stereo strip uses it and the next), pairs for the mixes
    output.clear (juce::dontSendNotification);
    const auto outs = owner.engine.getOutputNames();
    if (channel.kind == Kind::input)
    {
        output.addItem ("Direct out: off", 1);
        for (int i = 0; i < outs.size(); ++i)
            output.addItem ("Direct " + juce::String (i + 1) + (channel.stereo && i + 1 < outs.size() ? "/" + juce::String (i + 2) : juce::String())
                                + "  " + outs[i], i + 2);
    }
    else
    {
        output.addItem ("No output", 1);
        for (int i = 0; i + 1 < outs.size(); i += 2)
            output.addItem (outputPairName (outs, i), i + 2);
    }
    output.setSelectedId (channel.output.load() + 2, juce::dontSendNotification);

    // The interface's preamp, if its maker's control service tells us about this input
    const auto pre = channel.kind == Kind::input && owner.engine.hardware.isConnected()
                         ? owner.engine.hardware.preamp (channel.input + 1) : riff::InterfaceControl::Preamp {};
    const bool hadHardware = hasHardware;
    hasHardware = pre.present;
    channel.padInHardware = pre.present && pre.hasPad;
    if (channel.padInHardware.load())
        channel.pad = pre.pad;   // (the interface says whether its pad is in)
    padButton.setToggleState (channel.pad.load(), juce::dontSendNotification);
    padButton.setTooltip (channel.padInHardware.load()
                              ? "-20 dB pad (the interface's own, before its preamp)"
                              : "-20 dB pad in the console (after the converter: if the preamp itself clips, turn its gain down)");
    if (owner.isAnalog())
    {
        if (hadHardware != hasHardware)
            resized();
    }
    else
    {
        hwGain.setVisible (hasHardware);
        phantom.setVisible (hasHardware);
    }
    if (hasHardware)
    {
        hwGain.setRange (pre.minDb, juce::jmax (pre.minDb + 1.0f, pre.maxDb), 1.0);
        if (! hwGain.isMouseButtonDown())
            hwGain.setValue (pre.gainDb, juce::dontSendNotification);
        phantom.setToggleState (pre.phantom, juce::dontSendNotification);
    }
    repaint();
}

void StripView::updateMeters()
{
    meter.update (channel.meter);
    if (owner.isAnalog())
    {
        // VU ballistics: about 300 ms to settle, reading the average rather than the peaks
        const float target = juce::jlimit (-40.0f, 6.0f, meter.levelDb() - 6.0f);
        const float before = vuDb;
        vuDb += (target - vuDb) * 0.22f;
        if (std::abs (vuDb - before) > 0.05f)
            repaint (vuArea());
    }
}

juce::Rectangle<int> StripView::vuArea() const
{
    return getLocalBounds().removeFromTop (juce::roundToInt ((float) getWidth() / 94.0f * 100.0f));
}

void StripView::layoutAnalog()
{
    // The mockup's own measurements: a module is 94 units wide (the meter bridge 0-100, the panel 106-946,
    // the armrest 946-1002); u is how big a unit is now.
    const float u = (float) getWidth() / 94.0f;
    auto R = [u] (float x, float y, float w, float h) { return juce::Rectangle<float> (x * u, y * u, w * u, h * u).toNearestInt(); };
    const float cx = 47.0f;
    const bool isInput = channel.kind == Kind::input;

    name.setBounds (R (7, 122, 80, 22));
    name.setFont (font (12.5f * u, true));
    name.setJustificationType (juce::Justification::centred);

    for (int i = 0; i < numSlots; ++i)
        slots[(size_t) i].setBounds (R (6, 156 + (float) i * 23, 82, 19));

    // the switch row: 48V, PAD, polarity, HPF (labels printed under them)
    juce::TextButton* row[] = { &phantom, &padButton, &polarity, &hpfButton };
    for (int i = 0; i < 4; ++i)
    {
        row[i]->setVisible (isInput);
        row[i]->setBounds (R (7 + (float) i * 21, 258, 17, 12));
        row[i]->getProperties().set (noTextProperty, true);
    }
    phantom.setEnabled (hasHardware);   // (48 V is the interface's: only PreSonus lets the console switch it)

    auto knobAt = [&] (juce::Slider& k, float cy, float size)
    {
        const float b = size + 8.0f;
        k.setBounds (R (cx - b / 2, cy - b / 2, b, b));
        k.getProperties().set (scaleProperty, u);
        k.setVisible (true);
    };
    for (juce::Component* c : { (juce::Component*) &trim, (juce::Component*) &hwGain, (juce::Component*) &pan, (juce::Component*) &fxReturn,
                                (juce::Component*) &sends[0], (juce::Component*) &sends[1], (juce::Component*) &sends[2] })
        c->setVisible (false);
    if (isInput)
    {
        knobAt (hasHardware ? (juce::Slider&) hwGain : (juce::Slider&) trim, 328, 52);   // (the interface's own gain, when it can be set)
        knobAt (hpfFreq, 390, 44);
        knobAt (sends[0], 446, 44);
        knobAt (sends[1], 502, 44);
        knobAt (sends[2], 558, 44);
        knobAt (pan, 614, 44);
    }
    else if (channel.kind == Kind::daw)
    {
        knobAt (sends[0], 328, 44);
        knobAt (sends[1], 384, 44);
    }
    else if (channel.kind == Kind::cue)
    {
        knobAt (fxReturn, 328, 44);
    }

    solo.setVisible (true);
    solo.setEnabled (isInput);
    solo.setBounds (R (14, 646, 28, 14));
    mute.setBounds (R (52, 646, 28, 14));
    for (auto* b : { &solo, &mute })
        b->getProperties().set (noTextProperty, true);

    fader.getProperties().set (scaleProperty, u);
    fader.setBounds (R (3, 677, 72, 268));   // (its slot at x 49: the cap travels 698-924)
}

void StripView::paintAnalog (juce::Graphics& g)
{
    const float u = (float) getWidth() / 94.0f;
    auto R = [u] (float x, float y, float w, float h) { return juce::Rectangle<float> (x * u, y * u, w * u, h * u); };
    const float cx = 47.0f;
    const bool isInput = channel.kind == Kind::input;

    // the meter bridge, with this channel's VU meter
    skin::drawBridge (g, R (0, 0, 94, 100));
    skin::drawVu (g, R (cx - 43, 11, 86, 68), vuDb);
    print (g, numberText(), R (0, 82, 94, 12), 7.5f * u, true, skin::printDim);

    // the module: black brushed metal and four screws
    const auto module = R (0, 106, 94, 840);
    skin::drawPanel (g, module);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.fillRect (module.withWidth (1.5f * u));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRect (module.withLeft (module.getRight() - 2.0f * u));
    for (auto p : { juce::Point<float> (8, 114), juce::Point<float> (86, 114), juce::Point<float> (8, 938), juce::Point<float> (86, 938) })
        skin::drawScrew (g, p * u);

    // the scribble strip (the name is typed over it)
    skin::drawTape (g, name.getBounds().toFloat());

    // printed labels
    if (isInput)
    {
        const char* switchLabels[] = { "48V", "PAD", "\xc3\x98", "HPF" };
        for (int i = 0; i < 4; ++i)
            print (g, juce::String (juce::CharPointer_UTF8 (switchLabels[i])), R (2 + (float) i * 21, 272, 27, 10), 6.8f * u);
        print (g, "-20dB", R (23, 281, 27, 8), 5.8f * u, false, skin::printDim);
        print (g, "GAIN", R (cx - 30, 328 - 26 - 13, 60, 10), 7.2f * u);
        const char* knobLabels[] = { "HPF", "CUE A", "CUE B", "FX", "PAN" };
        const float ys[] = { 390, 446, 502, 558, 614 };
        for (int i = 0; i < 5; ++i)
            print (g, knobLabels[i], R (cx - 30, ys[i] - 22 - 16, 60, 10), 7.2f * u);
        print (g, juce::String (juce::roundToInt (hpfFreq.getValue())) + " Hz", R (cx + 12, 390 - 22 - 16, 34, 10), 5.8f * u, false, skin::printDim,
               juce::Justification::centredLeft);
    }
    else if (channel.kind == Kind::daw)
    {
        print (g, "CUE A", R (cx - 30, 328 - 22 - 16, 60, 10), 7.2f * u);
        print (g, "CUE B", R (cx - 30, 384 - 22 - 16, 60, 10), 7.2f * u);
    }
    else if (channel.kind == Kind::cue)
    {
        print (g, "FX RTN", R (cx - 30, 328 - 22 - 16, 60, 10), 7.2f * u);
    }
    print (g, "SOLO", R (8, 661, 40, 10), 6.8f * u);
    print (g, "CUT", R (46, 661, 40, 10), 6.8f * u);

    // the fader's plate
    const auto plate = R (3, 678, 88, 262);
    skin::drawFaderPlate (g, plate);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.45f), plate.getX(), plate.getY(),
                                             juce::Colours::transparentBlack, plate.getX(), plate.getY() + 8.0f * u, false));
    g.fillRect (plate);

    // the armrest, and its engraved plate: the channel and its level
    skin::drawArmrest (g, R (0, 946, 94, 56));
    const auto tag = R (cx - 37, 959, 74, 30);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (tag.translated (0.5f * u, 1.5f * u), 2.0f * u);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc9c9ccu), tag.getX(), tag.getY(),
                                             juce::Colour (0xff86868au), tag.getX(), tag.getBottom(), false));
    g.fillRoundedRectangle (tag, 2.0f * u);
    print (g, numberText(), tag.withTrimmedBottom (tag.getHeight() * 0.48f), 8.0f * u, true, juce::Colour (0xff141416u));
    g.setColour (juce::Colour (0xff961410u));
    g.setFont (monoFont (8.0f * u));
    g.drawText (dbText (fader.getValue()) + " dB", tag.withTrimmedTop (tag.getHeight() * 0.48f), juce::Justification::centred, false);
}

void StripView::skinChanged()
{
    const bool a = owner.isAnalog();
    name.setColour (juce::Label::textColourId, a ? skin::ink : juce::Colours::white);
    hwGain.setSliderStyle (a ? juce::Slider::RotaryHorizontalVerticalDrag : juce::Slider::LinearBar);
    hwGain.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    if (! a)
    {
        name.setFont (font (12.0f, true));
        name.setJustificationType (juce::Justification::centredLeft);
        for (auto* b : { &phantom, &padButton, &polarity, &hpfButton, &solo, &mute })
            b->getProperties().set (noTextProperty, false);
        solo.setEnabled (true);
        phantom.setEnabled (true);
    }
    name.setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    resized();
    repaint();
}

juce::String StripView::numberText() const
{
    switch (channel.kind)
    {
        case Kind::input:
            return "IN " + juce::String (channel.input + 1) + (channel.stereo ? juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93")) + juce::String (channel.input + 2) : juce::String());
        case Kind::daw:  return "DAW";
        case Kind::fx:   return "FX BUS";
        case Kind::cue:  return "CUE " + juce::String::charToString ((juce::juce_wchar) ('A' + cueIndex));
        case Kind::main:
        default:         return "MAIN";
    }
}

juce::String StripView::sourceText() const
{
    switch (channel.kind)
    {
        case Kind::input:  return channel.stereo ? channel.sourceName + " (stereo)" : channel.sourceName;
        case Kind::daw:    return owner.engine.isMacLink() ? "From your DAW (DAW L/R)"
                                  : (owner.engine.isDawConnected() ? "DAW connected" : "Waiting for your DAW");
        case Kind::fx:     return "Returns to all mixes";
        case Kind::cue:    return "Headphone mix";
        case Kind::main:
        default:           return "Monitors";
    }
}

void StripView::paint (juce::Graphics& g)
{
    if (owner.isAnalog())
    {
        paintAnalog (g);
        return;
    }

    const bool bus = channel.kind != Kind::input;
    auto area = getLocalBounds().toFloat();
    g.setColour (bus ? colours::busStrip : colours::strip);
    g.fillRoundedRectangle (area, 4.0f);
    g.setColour (colours::edge);
    g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, 1.0f);

    // The colour tab
    g.setColour (channel.kind == Kind::input || channel.kind == Kind::fx || channel.kind == Kind::daw ? channel.colour : (channel.kind == Kind::main ? juce::Colours::white : colours::dim));
    g.fillRect (area.removeFromTop (5.0f).reduced (1.0f, 0.0f));

    g.setFont (font (9.5f, false));
    g.setColour (colours::dim);
    g.drawText (numberText(), juce::Rectangle<float> (7.0f, 7.0f, area.getWidth() - 14.0f, 12.0f), juce::Justification::centredLeft, false);
    g.drawText (sourceText(), juce::Rectangle<float> (7.0f, 37.0f, area.getWidth() - 14.0f, 12.0f), juce::Justification::centredLeft, true);

    // Knob labels
    g.setFont (font (8.5f, false));
    if (channel.kind == Kind::daw)
    {
        const char* labels[] = { "CUE A", "CUE B" };
        for (int i = 0; i < 2; ++i)
            g.drawText (labels[i], sends[(size_t) i].getBounds().translated (0, sends[(size_t) i].getHeight() - 2).withHeight (10),
                        juce::Justification::centred, false);
    }
    if (channel.kind == Kind::input)
    {
        const char* labels[] = { "CUE A", "CUE B", "FX" };
        for (int i = 0; i < numSends; ++i)
            g.drawText (labels[i], sends[(size_t) i].getBounds().translated (0, sends[(size_t) i].getHeight() - 2).withHeight (10),
                        juce::Justification::centred, false);
        g.drawText ("TRIM " + dbText (trim.getValue()), trim.getBounds().translated (0, trim.getHeight()).withHeight (10).expanded (6, 0),
                    juce::Justification::centred, false);
        const auto p = pan.getValue();
        g.drawText (std::abs (p) < 0.02 ? juce::String ("PAN C") : "PAN " + juce::String (p < 0 ? "L" : "R") + juce::String (juce::roundToInt (std::abs (p) * 100)),
                    pan.getBounds().translated (0, pan.getHeight()).withHeight (10).expanded (6, 0), juce::Justification::centred, false);
    }
    else if (channel.kind == Kind::cue)
    {
        g.drawText ("FX RETURN", fxReturn.getBounds().translated (0, fxReturn.getHeight() - 2).withHeight (10).expanded (10, 0),
                    juce::Justification::centred, false);
    }

    // The fader's panel: brushed metal, with the meter and the fader on it
    const auto panel = meter.getBounds().getUnion (fader.getBounds()).expanded (3, 3).toFloat();
    juce::ColourGradient metal (juce::Colour (0xff2a3338), panel.getX(), 0.0f, juce::Colour (0xff2a3338), panel.getRight(), 0.0f, false);
    metal.addColour (0.5, juce::Colour (0xff3a464c));
    g.setGradientFill (metal);
    g.fillRoundedRectangle (panel, 3.0f);
    g.setColour (colours::edge);
    g.drawRoundedRectangle (panel, 3.0f, 1.0f);

    g.setColour (juce::Colours::white);
    g.setFont (font (11.0f, true));
    g.drawText (dbText (fader.getValue()) + " dB", juce::Rectangle<int> (0, fader.getBottom() + 4, getWidth(), 14), juce::Justification::centred, false);
}

void StripView::resized()
{
    const bool analog = owner.isAnalog();
    for (juce::Component* c : { (juce::Component*) &hpfFreq, (juce::Component*) &hpfButton })
        c->setVisible (analog && channel.kind == Kind::input);
    meter.setVisible (! analog);
    output.setVisible (! analog && channel.kind != Kind::fx && channel.kind != Kind::daw);
    if (analog)
    {
        layoutAnalog();
        return;
    }
    hwGain.setVisible (hasHardware);
    trim.setVisible (channel.kind == Kind::input);
    pan.setVisible (channel.kind == Kind::input);
    fxReturn.setVisible (channel.kind == Kind::cue);
    for (int i = 0; i < numSends; ++i)
        sends[(size_t) i].setVisible (channel.kind == Kind::input || (channel.kind == Kind::daw && i != sendFx));
    for (juce::Component* c : { (juce::Component*) &trim, (juce::Component*) &pan, (juce::Component*) &fxReturn, (juce::Component*) &fader,
                                (juce::Component*) &sends[0], (juce::Component*) &sends[1], (juce::Component*) &sends[2] })
        c->getProperties().set (scaleProperty, 1.0);
    solo.setVisible (channel.kind == Kind::input);
    polarity.setVisible (channel.kind == Kind::input);
    phantom.setVisible (hasHardware);
    padButton.setButtonText ("PAD");
    auto area = getLocalBounds().reduced (6, 0);
    area.removeFromTop (5 + 14);          // tab, number
    name.setBounds (area.removeFromTop (18).expanded (3, 0));
    area.removeFromTop (14);              // source
    area.removeFromTop (2);

    auto hw = area.removeFromTop (20);
    phantom.setBounds (hw.removeFromRight (30));
    padButton.setBounds (hw.removeFromLeft (34));
    hw.removeFromLeft (3);
    hw.removeFromRight (3);
    hwGain.setBounds (hw);
    area.removeFromTop (4);

    slots[0].setBounds (area.removeFromTop (34));
    area.removeFromTop (3);
    for (int i = 1; i < numSlots; ++i)
    {
        slots[(size_t) i].setBounds (area.removeFromTop (21));
        area.removeFromTop (2);
    }
    area.removeFromTop (3);

    auto sendRow = area.removeFromTop (38);
    const int w = sendRow.getWidth() / numSends;
    for (int i = 0; i < numSends; ++i)
        sends[(size_t) i].setBounds (sendRow.removeFromLeft (w).removeFromTop (28).reduced (1, 0));
    fxReturn.setBounds (getLocalBounds().withY (sendRow.getY()).withHeight (28).withSizeKeepingCentre (30, 28));

    auto knobRow = area.removeFromTop (48);
    trim.setBounds (knobRow.removeFromLeft (knobRow.getWidth() / 2).removeFromTop (36).withSizeKeepingCentre (36, 36));
    pan.setBounds (knobRow.removeFromTop (36).withSizeKeepingCentre (36, 36));

    auto bottom = area.removeFromBottom (22);
    output.setBounds (bottom);
    area.removeFromBottom (4);
    auto buttons = area.removeFromBottom (24);
    const int bw = (buttons.getWidth() - 6) / 3;
    if (channel.kind == Kind::input)
    {
        mute.setBounds (buttons.removeFromLeft (bw));
        buttons.removeFromLeft (3);
        solo.setBounds (buttons.removeFromLeft (bw));
        buttons.removeFromLeft (3);
        polarity.setBounds (buttons);
    }
    else
    {
        mute.setBounds (buttons.withSizeKeepingCentre (bw + 10, 24));
    }
    area.removeFromBottom (22);           // (the dB read-out)

    area.reduce (3, 3);
    meter.setBounds (area.removeFromLeft (14));
    area.removeFromLeft (2);
    fader.setBounds (area);
}

void StripView::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && e.y < 52)
        showStripMenu();
}

void StripView::showStripMenu()
{
    owner.stripMenuFor (*this);
}

//==============================================================================
MasterView::MasterView (MainView& o, Engine& e) : owner (o), engine (e)
{
    auto knob = [this] (ConsoleSlider& k, double min, double max, double def, bool red, const juce::String& tip, std::function<void (float)> set)
    {
        k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        k.setRange (min, max, 0.1);
        k.setValue (def, juce::dontSendNotification);
        k.setDoubleClickReturnValue (true, def);
        k.getProperties().set (redKnobProperty, red);
        k.setTooltip (tip);
        k.onValueChange = [&k, set] { set ((float) k.getValue()); };
        addAndMakeVisible (k);
    };
    knob (monitor, -60.0, 6.0, 0.0, true, "Monitor level (the speakers)", [this] (float v) { engine.monitorDb = v; });
    knob (cueA, minusInfinityDb, 10.0, 0.0, false, "Cue A level (headphones 1)", [this] (float v) { engine.cue (0).faderDb = v; owner.refreshStrip (engine.cue (0)); });
    knob (cueB, minusInfinityDb, 10.0, 0.0, false, "Cue B level (headphones 2)", [this] (float v) { engine.cue (1).faderDb = v; owner.refreshStrip (engine.cue (1)); });
    knob (talk, -40.0, 6.0, -3.0, false, "Talkback level in the cues", [this] (float v) { engine.talkbackDb = v; });
    knob (dimLevel, -40.0, 0.0, -20.0, true, "How much Dim (and talkback) turns the speakers down", [this] (float v) { engine.dimDb = v; });
    knob (fxToCues, minusInfinityDb, 6.0, -6.0, true, "How much of the FX bus (reverb) both cues get",
          [this] (float v) { engine.cue (0).fxReturnDb = v; engine.cue (1).fxReturnDb = v; owner.refreshStrip (engine.cue (0)); owner.refreshStrip (engine.cue (1)); });
    for (auto* k : { &monitor, &cueA, &cueB, &fxToCues })
        k->setSkewFactorFromMidPoint (-12.0);

    auto sw = [this] (juce::TextButton& b, bool red, const juce::String& tip, std::function<void (bool)> set)
    {
        b.setClickingTogglesState (true);
        b.getProperties().set (switchProperty, true);
        b.getProperties().set (redSwitchProperty, red);
        b.getProperties().set (noTextProperty, true);
        b.setTooltip (tip);
        b.onClick = [&b, set] { set (b.getToggleState()); };
        addAndMakeVisible (b);
    };
    sw (mono, false, "Mono: check the mix in mono (the speakers only)", [this] (bool on) { engine.mono = on; });
    sw (cut, true, "Cut the Main mix", [this] (bool on) { engine.bus (Kind::main).mute = on; owner.refreshStrip (engine.bus (Kind::main)); });
    sw (daw, false, "Your DAW's playback in the mixes", [this] (bool on) { engine.dawStrip().mute = ! on; owner.refreshStrip (engine.dawStrip()); });
    sw (dim, true, "Dim the speakers", [this] (bool on) { engine.dim = on; });

    talkButton.onHold = [this] (bool held) { engine.talkback = held; };
    talkButton.setTooltip ("Hold to talk to the headphone mixes (choose the mic in Session > Talkback mic)");
    addAndMakeVisible (talkButton);

    fader.getProperties().set (faderProperty, true);
    fader.getProperties().set (mainFaderProperty, true);
    fader.setNormalisableRange (juce::NormalisableRange<double> (minusInfinityDb, 10.0,
        [] (double, double, double p) { return faderValue (p); },
        [] (double, double, double v) { return faderProportion (v); }));
    fader.setDoubleClickReturnValue (true, 0.0);
    fader.setSliderSnapsToMousePosition (false);
    fader.setTooltip ("Main. Double-click: 0 dB");
    fader.onValueChange = [this] { engine.bus (Kind::main).faderDb = (float) fader.getValue(); owner.refreshStrip (engine.bus (Kind::main)); repaint(); };
    addAndMakeVisible (fader);
    sync();
}

void MasterView::sync()
{
    auto set = [] (juce::Slider& k, double v) { if (! k.isMouseButtonDown()) k.setValue (v, juce::dontSendNotification); };
    set (monitor, engine.monitorDb.load());
    set (cueA, engine.cue (0).faderDb.load());
    set (cueB, engine.cue (1).faderDb.load());
    set (talk, engine.talkbackDb.load());
    set (dimLevel, engine.dimDb.load());
    set (fxToCues, engine.cue (0).fxReturnDb.load());
    set (fader, engine.bus (Kind::main).faderDb.load());
    mono.setToggleState (engine.mono.load(), juce::dontSendNotification);
    cut.setToggleState (engine.bus (Kind::main).mute.load(), juce::dontSendNotification);
    daw.setToggleState (! engine.dawStrip().mute.load(), juce::dontSendNotification);
    dim.setToggleState (engine.dim.load(), juce::dontSendNotification);
}

void MasterView::updateMeters (float leftDb, float rightDb)
{
    const float l = vuL, r = vuR;
    vuL += (juce::jlimit (-40.0f, 6.0f, leftDb - 6.0f) - vuL) * 0.22f;
    vuR += (juce::jlimit (-40.0f, 6.0f, rightDb - 6.0f) - vuR) * 0.22f;
    if (std::abs (vuL - l) > 0.05f || std::abs (vuR - r) > 0.05f)
        repaint (getLocalBounds().removeFromTop (juce::roundToInt ((float) getWidth() / 250.0f * 100.0f)));
}

void MasterView::resized()
{
    // The mockup's master section: 250 units wide, the same heights as a channel
    const float u = (float) getWidth() / 250.0f;
    auto R = [u] (float x, float y, float w, float h) { return juce::Rectangle<float> (x * u, y * u, w * u, h * u).toNearestInt(); };
    ConsoleSlider* knobs[] = { &monitor, &cueA, &cueB, &talk, &dimLevel, &fxToCues };
    for (int i = 0; i < 6; ++i)
    {
        const float kx = 250.0f * (0.2f + 0.3f * (float) (i % 3)), ky = 188.0f + (float) (i / 3) * 84.0f;
        knobs[i]->setBounds (R (kx - 29, ky - 29, 58, 58));
        knobs[i]->getProperties().set (scaleProperty, u);
    }
    talkButton.setBounds (R (30, 366, 60, 60));
    juce::TextButton* sws[] = { &mono, &cut, &daw, &dim };
    for (int i = 0; i < 4; ++i)
        sws[i]->setBounds (R (30 + (float) i * 52, 448, 36, 16));
    fader.getProperties().set (scaleProperty, u);
    fader.setBounds (R (81, 677, 72, 268));
}

void MasterView::paint (juce::Graphics& g)
{
    const float u = (float) getWidth() / 250.0f;
    auto R = [u] (float x, float y, float w, float h) { return juce::Rectangle<float> (x * u, y * u, w * u, h * u); };
    const float cx = 125.0f;

    skin::drawBridge (g, R (0, 0, 250, 100));
    skin::drawVu (g, R (cx - 58 - 57, 5, 114, 90), vuL);
    skin::drawVu (g, R (cx + 58 - 57, 5, 114, 90), vuR);

    const auto module = R (0, 106, 250, 840);
    skin::drawPanel (g, module);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.fillRect (module.withWidth (1.5f * u));
    for (auto p : { juce::Point<float> (9, 115), juce::Point<float> (241, 115), juce::Point<float> (9, 937), juce::Point<float> (241, 937) })
        skin::drawScrew (g, p * u);

    print (g, "MONITOR", R (0, 126, 250, 14), 9.0f * u);
    const char* labels[] = { "MAIN", "CUE A", "CUE B", "TALK", "DIM", "FX > CUES" };
    for (int i = 0; i < 6; ++i)
    {
        const float kx = 250.0f * (0.2f + 0.3f * (float) (i % 3)), ky = 188.0f + (float) (i / 3) * 84.0f;
        print (g, labels[i], R (kx - 40, ky - 25 - 15, 80, 10), 7.2f * u);
    }
    print (g, "TALKBACK", R (104, 382, 140, 14), 10.0f * u, true, skin::print, juce::Justification::centredLeft);
    print (g, "hold to talk to the cues", R (104, 398, 140, 12), 7.5f * u, false, skin::printDim, juce::Justification::centredLeft);
    const char* swLabels[] = { "MONO", "CUT", "DAW", "DIM" };
    for (int i = 0; i < 4; ++i)
        print (g, swLabels[i], R (24 + (float) i * 52, 466, 48, 10), 6.8f * u);

    print (g, "MAIN", R (0, 652, 250, 14), 10.0f * u);
    const auto plate = R (40, 678, 170, 262);
    skin::drawFaderPlate (g, plate);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.45f), plate.getX(), plate.getY(),
                                             juce::Colours::transparentBlack, plate.getX(), plate.getY() + 8.0f * u, false));
    g.fillRect (plate);

    skin::drawArmrest (g, R (0, 946, 250, 56));
    const auto tag = R (cx - 75, 959, 150, 30);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (tag.translated (0.5f * u, 1.5f * u), 2.0f * u);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc9c9ccu), tag.getX(), tag.getY(),
                                             juce::Colour (0xff86868au), tag.getX(), tag.getBottom(), false));
    g.fillRoundedRectangle (tag, 2.0f * u);
    const auto outs = engine.getOutputNames();
    const int first = engine.bus (Kind::main).output.load();
    const auto where = first >= 0 ? "OUT " + juce::String (first + 1) + "/" + juce::String (first + 2) : juce::String ("NO OUTPUT");
    print (g, juce::String (juce::CharPointer_UTF8 ("MAIN  \xc2\xb7  ")) + where, tag.withTrimmedBottom (tag.getHeight() * 0.48f), 8.0f * u, true, juce::Colour (0xff141416u));
    g.setColour (juce::Colour (0xff961410u));
    g.setFont (monoFont (8.0f * u));
    g.drawText (dbText (fader.getValue()) + " dB", tag.withTrimmedTop (tag.getHeight() * 0.48f), juce::Justification::centred, false);
}

void MasterView::TalkButton::paint (juce::Graphics& g)
{
    // the round red talkback button: a big rubber knob face that lights while held
    const auto b = getLocalBounds().toFloat();
    if (down)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff2a1au).withAlpha (0.55f), b.getCentreX(), b.getCentreY(),
                                                 juce::Colour (0xffff2a1au).withAlpha (0.0f), b.getRight() + b.getWidth() * 0.2f, b.getCentreY(), true));
        g.fillEllipse (b.expanded (b.getWidth() * 0.25f));
    }
    skin::drawKnob (g, b.reduced (b.getWidth() * 0.06f), 0.5f, skin::Knob::red);
    g.setColour (down ? juce::Colours::white : juce::Colour (0xffffe2dcu));
    g.setFont (font (b.getHeight() * 0.15f, true));
    g.drawText ("TALK", b, juce::Justification::centred, false);
}

//==============================================================================
PluginBrowser::PluginBrowser (Engine& e) : engine (e)
{
    search.setTextToShowWhenEmpty ("Search plugins...", colours::faint);
    search.setFont (font (12.0f));
    search.onTextChange = [this] { rebuild(); };
    addAndMakeVisible (search);

    list.setRowHeight (24);
    list.setColour (juce::ListBox::backgroundColourId, colours::sidebar);
    addAndMakeVisible (list);

    scan.onClick = [this] { if (onScan != nullptr) onScan(); };
    addAndMakeVisible (scan);

    engine.knownPlugins.addChangeListener (this);
    rebuild();
}

PluginBrowser::~PluginBrowser()
{
    engine.knownPlugins.removeChangeListener (this);
}

void PluginBrowser::rebuild()
{
    types = engine.knownPlugins.getTypes();
    rows.clear();
    const auto filter = search.getText().trim();
    for (int i = 0; i < types.size(); ++i)
    {
        const auto& d = types.getReference (i);
        if (d.isInstrument)
            continue;
        if (filter.isNotEmpty() && ! d.name.containsIgnoreCase (filter) && ! d.manufacturerName.containsIgnoreCase (filter))
            continue;
        rows.add (i);
    }
    std::sort (rows.begin(), rows.end(), [this] (int a, int b)
    {
        return types.getReference (a).name.compareIgnoreCase (types.getReference (b).name) < 0;
    });
    list.updateContent();
    list.repaint();
}

void PluginBrowser::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (! juce::isPositiveAndBelow (row, rows.size()))
        return;
    const auto& d = types.getReference (rows[row]);
    auto area = juce::Rectangle<int> (0, 0, width, height).reduced (2, 1).toFloat();
    g.setColour (selected ? colours::control : colours::panel);
    g.fillRoundedRectangle (area, 3.0f);

    auto inner = area.reduced (8.0f, 0.0f);
    auto badge = inner.removeFromRight (34.0f).withSizeKeepingCentre (34.0f, 13.0f);
    g.setColour (colours::controlEdge);
    g.drawRoundedRectangle (badge, 2.0f, 1.0f);
    g.setColour (colours::dim);
    g.setFont (font (8.5f, true));
    g.drawText (d.pluginFormatName.toUpperCase().substring (0, 4), badge, juce::Justification::centred, false);

    g.setColour (colours::text);
    g.setFont (font (11.5f));
    g.drawText (d.name, inner.removeFromTop (inner.getHeight()), juce::Justification::centredLeft, true);
}

juce::var PluginBrowser::getDragSourceDescription (const juce::SparseSet<int>& selected)
{
    if (selected.isEmpty() || ! juce::isPositiveAndBelow (selected[0], rows.size()))
        return {};
    return "plugin:" + juce::String (rows[selected[0]]);
}

void PluginBrowser::paint (juce::Graphics& g)
{
    g.fillAll (colours::sidebar);
    g.setColour (colours::edge);
    g.fillRect (getLocalBounds().removeFromRight (1));
    g.setColour (colours::dim);
    g.setFont (font (11.0f, true));
    g.drawText ("PLUGIN BROWSER", 12, 10, getWidth() - 24, 16, juce::Justification::centredLeft, false);

    g.setFont (font (10.5f));
    g.setColour (colours::dim);
    const auto hint = rows.isEmpty() ? juce::String ("No plugins yet: scan for your VST3 plugins.")
                                     : juce::String ("Drag a plugin onto a PRE slot to load it as the input stage of that channel.");
    g.drawFittedText (hint, juce::Rectangle<int> (12, getHeight() - 78, getWidth() - 24, 38), juce::Justification::topLeft, 3);
}

void PluginBrowser::resized()
{
    auto area = getLocalBounds().reduced (10, 0);
    area.removeFromTop (32);
    search.setBounds (area.removeFromTop (30));
    area.removeFromTop (8);
    scan.setBounds (area.removeFromBottom (30).withTrimmedBottom (6));
    area.removeFromBottom (48);
    list.setBounds (area);
}

//==============================================================================
PluginWindow::PluginWindow (juce::AudioProcessor& p, std::function<void()> onClose)
    : juce::DocumentWindow (p.getName(), colours::panel, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
      closed (std::move (onClose))
{
    setUsingNativeTitleBar (true);
    juce::AudioProcessorEditor* editor = p.hasEditor() ? p.createEditorAndMakeActive() : nullptr;
    if (editor == nullptr)
        editor = new juce::GenericAudioProcessorEditor (p);
    setResizable (editor->isResizable(), false);
    setContentOwned (editor, true);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);
}

PluginWindow::~PluginWindow()
{
    clearContentComponent();   // (the editor goes before its plugin)
}

void PluginWindow::closeButtonPressed()
{
    if (closed != nullptr)
        closed();
}

//==============================================================================
MainView::MainView (Engine& e, juce::ApplicationProperties& props)
    : engine (e), properties (props), browser (e)
{
    juce::LookAndFeel::setDefaultLookAndFeel (&look);
    setLookAndFeel (&look);

    browser.onScan = [this] { showPluginScanner(); };
    addAndMakeVisible (browser);

    viewport.setViewedComponent (&stripHolder, false);
    viewport.setScrollBarsShown (false, true);
    viewport.setScrollBarThickness (10);
    addAndMakeVisible (viewport);

    audioButton.onClick = [this] { showAudioSetup(); };
    pluginsButton.onClick = [this]
    {
        if (! isAnalog())
        {
            showPluginScanner();
            return;
        }
        juce::PopupMenu m;
        m.addItem ("Plugin browser", true, showBrowser, [this] { showBrowser = ! showBrowser; resized(); });
        m.addItem ("Scan for plugins...", [this] { showPluginScanner(); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&pluginsButton));
    };
    sessionButton.onClick = [this] { showSessionMenu(); };
    talkback.setColour (juce::TextButton::buttonColourId, colours::orange);
    talkback.setColour (juce::TextButton::textColourOffId, colours::background);
    talkback.setTooltip ("Hold to talk to the headphone mixes (choose the mic in Session > Talkback mic)");
    talkback.onStateChange = [this] { engine.talkback = talkback.isDown(); };
    skinButton.setTooltip ("Switch between the flat look and the Analog Desk skin");
    skinButton.onClick = [this] { setAnalog (! isAnalog()); };
    for (auto* b : { &audioButton, &pluginsButton, &sessionButton, &talkback, &skinButton })
        addAndMakeVisible (b);
    for (auto* b : { &audioButton, &pluginsButton, &sessionButton, &skinButton })
        b->getProperties().set (keyProperty, true);
    master = std::make_unique<MasterView> (*this, engine);
    addChildComponent (*master);
    look.analog = properties.getUserSettings()->getValue ("skin", "analog") == "analog";
    skinButton.setButtonText (look.analog ? "Skin: Analog Desk" : "Skin: Flat");

    engine.onLayoutChanged = [this] { rebuildStrips(); };
    engine.onPluginWillBeDeleted = [this] (juce::AudioProcessor* p) { windows.erase (p); };
    engine.hardware.onChange = [this] { refreshAll(); };
    engine.knownPlugins.addChangeListener (this);

    rebuildStrips();
    setSize (1440, 900);
    startTimerHz (30);
}

MainView::~MainView()
{
    stopTimer();
    engine.knownPlugins.removeChangeListener (this);
    engine.onLayoutChanged = nullptr;
    engine.onPluginWillBeDeleted = nullptr;
    engine.hardware.onChange = nullptr;
    windows.clear();
    inputViews.clear();
    busViews.clear();
    setLookAndFeel (nullptr);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

void MainView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    // (the plugin list changed: kept for next time)
    if (auto xml = engine.knownPlugins.createXml())
    {
        properties.getUserSettings()->setValue ("knownPlugins", xml.get());
        properties.saveIfNeeded();
    }
}

void MainView::rebuildStrips()
{
    inputViews.clear();
    busViews.clear();
    for (int i = 0; i < engine.numStrips(); ++i)
        if (engine.strip (i).visible)
            stripHolder.addAndMakeVisible (inputViews.add (new StripView (*this, engine.strip (i), i, -1)));

    if (engine.hasDawBridge())
        addAndMakeVisible (busViews.add (new StripView (*this, engine.dawStrip(), -1, -1)));
    addAndMakeVisible (busViews.add (new StripView (*this, engine.bus (Kind::fx), -1, -1)));
    addAndMakeVisible (busViews.add (new StripView (*this, engine.cue (0), -1, 0)));
    addAndMakeVisible (busViews.add (new StripView (*this, engine.cue (1), -1, 1)));
    addAndMakeVisible (busViews.add (new StripView (*this, engine.bus (Kind::main), -1, -1)));
    for (auto* v : inputViews) v->skinChanged();
    for (auto* v : busViews) v->skinChanged();
    resized();
    repaint();
}

void MainView::setAnalog (bool shouldBeAnalog)
{
    look.analog = shouldBeAnalog;
    properties.getUserSettings()->setValue ("skin", shouldBeAnalog ? "analog" : "flat");
    properties.saveIfNeeded();
    skinButton.setButtonText (shouldBeAnalog ? "Skin: Analog Desk" : "Skin: Flat");
    showBrowser = false;
    for (auto* v : inputViews) v->skinChanged();
    for (auto* v : busViews) v->skinChanged();
    resized();
    repaint();
}

void MainView::refreshStrip (Channel& c)
{
    for (auto* v : inputViews) if (&v->channel == &c) v->refresh();
    for (auto* v : busViews) if (&v->channel == &c) v->refresh();
}

void MainView::refreshAll()
{
    if (master != nullptr)
        master->sync();
    for (auto* v : inputViews) v->refresh();
    for (auto* v : busViews) v->refresh();
}

void MainView::timerCallback()
{
    for (auto* v : inputViews) v->updateMeters();
    for (auto* v : busViews) v->updateMeters();
    if (isAnalog() && master != nullptr && ! busViews.isEmpty())
    {
        const auto& m = busViews.getLast()->meterView();   // (Main)
        master->updateMeters (m.leftDb(), m.rightDb());
        if (slowTicks % 6 == 0)
            master->sync();
    }

    if (++slowTicks % (30 * 30) == 0)
        saveAutosave();   // (every 30 seconds too, so even a crash or a forced quit keeps your setup)

    if (slowTicks % 15 == 0)   // (twice a second: the read-outs)
    {
        rate = engine.getSampleRate();
        block = engine.getBlockSize();
        roundTrip = engine.getRoundTripMs();
        cpu = engine.deviceManager.getCpuUsage();
        deviceText = engine.getDeviceName();
        const int xruns = engine.getXRuns();
        const double pluginMs = rate > 0 ? engine.maxPluginLatencySamples() * 1000.0 / rate : 0.0;
        statusText = juce::String (engine.deviceManager.getCurrentAudioDevice() != nullptr ? "Engine running" : "No audio interface open")
                   + "     " + juce::String (engine.countPlugins()) + " plugins loaded"
                   + "     Plugin latency (worst strip): " + juce::String (pluginMs, 1) + " ms"
                   + "     Monitor path: Input > Trim > PRE > Inserts > Cue / Main"
                   + "     Hardware control: " + (engine.hardware.isConnected() ? "connected" : "not found")
                   + (engine.isMacLink() ? "     DAW device: Audio Tech Pro Console (with " + engine.getMacInterface() + ")"
                      : engine.hasDawBridge() ? juce::String ("     DAW (ASIO driver): ") + (engine.isDawConnected() ? "connected" : "not connected")
                                              : juce::String())
                   + "     Dropouts: " + (xruns >= 0 ? juce::String (xruns) : juce::String ("n/a"));
        for (auto* v : busViews)
            if (v->channel.kind == Kind::daw)
                v->repaint();
        repaint (0, 0, getWidth(), 58);
        if (! isAnalog())
            repaint (0, getHeight() - 28, getWidth(), 28);
    }
}

void MainView::paintAnalogBar (juce::Graphics& g)
{
    // As the mockup: a dark bar, the name spaced out, LED read-outs, then the keys
    g.fillAll (juce::Colour (0xff09090au));
    auto bar = getLocalBounds().removeFromTop (46).toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff292a2cu), 0.0f, 0.0f, juce::Colour (0xff171718u), 0.0f, 46.0f, false));
    g.fillRect (bar);
    g.setColour (juce::Colours::black);
    g.fillRect (bar.removeFromBottom (1.0f));

    g.setColour (skin::print);
    g.setFont (font (12.5f, true).withExtraKerningFactor (0.22f));
    g.drawText ("AUDIO TECH PRO", juce::Rectangle<float> (18, 0, 170, 46), juce::Justification::centredLeft, false);
    g.setColour (skin::printDim);
    g.setFont (font (10.0f, false).withExtraKerningFactor (0.3f));
    g.drawText ("CONSOLE", juce::Rectangle<float> (180, 0, 90, 46), juce::Justification::centredLeft, false);

    struct Led { const char* label; juce::String value; juce::Colour colour; };
    const Led leds[] = { { "RATE", rate > 0 ? juce::String (rate / 1000.0, 1) + "k" : "-", juce::Colour (0xffff4632u) },
                         { "BUFFER", juce::String (block), juce::Colour (0xffff4632u) },
                         { "ROUND TRIP", juce::String (roundTrip, 1) + "ms", juce::Colour (0xffffb032u) },
                         { "CPU", juce::String (juce::roundToInt (cpu * 100.0)) + "%", cpu > 0.8 ? juce::Colour (0xffff4632u) : juce::Colour (0xff6eff64u) } };
    float x = 270.0f;
    for (const auto& l : leds)
    {
        const auto box = juce::Rectangle<float> (x, 8.0f, 78.0f, 31.0f);
        g.setColour (juce::Colour (0xff040404u));
        g.fillRoundedRectangle (box, 3.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black, box.getX(), box.getY(), juce::Colours::transparentBlack, box.getX(), box.getY() + 6.0f, false));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (juce::Colour (0xff8c8e8au));
        g.setFont (font (6.5f, true).withExtraKerningFactor (0.12f));
        g.drawText (l.label, box.reduced (6.0f, 3.0f).removeFromTop (9.0f), juce::Justification::centredLeft, false);
        const auto valueArea = box.reduced (6.0f, 3.0f).removeFromBottom (17.0f);
        g.setFont (monoFont (13.0f));
        g.setColour (l.colour.withAlpha (0.3f));
        for (auto off : { -0.8f, 0.8f })
            g.drawText (l.value, valueArea.translated (off, 0.0f), juce::Justification::centredLeft, false);
        g.setColour (l.colour.brighter (0.25f));
        g.drawText (l.value, valueArea, juce::Justification::centredLeft, false);
        x += 86.0f;
    }
    g.setColour (juce::Colour (0xffa0a39eu));
    g.setFont (font (10.0f, true));
    g.drawText (deviceText, juce::Rectangle<float> (628.0f, 0.0f, 360.0f, 46.0f), juce::Justification::centredLeft, true);
}

void MainView::paint (juce::Graphics& g)
{
    if (isAnalog())
    {
        paintAnalogBar (g);
        return;
    }
    g.fillAll (colours::background);

    // Top bar
    auto bar = getLocalBounds().removeFromTop (58);
    g.setColour (colours::panel);
    g.fillRect (bar);
    g.setColour (colours::edge);
    g.fillRect (bar.removeFromBottom (1));

    // The logo: three faders
    const auto logo = juce::Rectangle<float> (16.0f, 15.0f, 28.0f, 28.0f);
    g.setColour (colours::edge);
    g.fillRoundedRectangle (logo, 6.0f);
    g.setColour (colours::orange);
    g.drawRoundedRectangle (logo.reduced (1.0f), 6.0f, 2.0f);
    g.fillRoundedRectangle (logo.getX() + 6.0f, logo.getY() + 7.0f, 3.0f, 13.0f, 1.5f);
    g.fillRoundedRectangle (logo.getX() + 17.0f, logo.getY() + 10.0f, 3.0f, 10.0f, 1.5f);
    g.setColour (colours::green);
    g.fillRoundedRectangle (logo.getX() + 11.5f, logo.getY() + 4.0f, 3.0f, 16.0f, 1.5f);

    g.setColour (juce::Colours::white);
    g.setFont (font (14.0f, true));
    g.drawText ("Audio Tech Pro Console", 54, 12, 260, 18, juce::Justification::centredLeft, false);
    g.setColour (colours::dim);
    g.setFont (font (11.0f));
    g.drawText (deviceText, 54, 30, 300, 16, juce::Justification::centredLeft, true);

    // Read-outs
    struct Readout { const char* label; juce::String value; juce::Colour colour; };
    const Readout readouts[] = { { "RATE", rate > 0 ? juce::String (rate / 1000.0, rate == 44100.0 ? 1 : 0) + " kHz" : "-", colours::green },
                                 { "BUFFER", juce::String (block) + " smp", colours::green },
                                 { "ROUND TRIP", juce::String (roundTrip, 1) + " ms", colours::orange },
                                 { "CPU", juce::String (juce::roundToInt (cpu * 100.0)) + "%", cpu > 0.8 ? colours::red : colours::green } };
    int x = 370;
    for (const auto& r : readouts)
    {
        const auto box = juce::Rectangle<int> (x, 10, 86, 38);
        g.setColour (colours::edge);
        g.fillRoundedRectangle (box.toFloat(), 4.0f);
        g.setColour (colours::dim);
        g.setFont (font (9.5f));
        g.drawText (r.label, box.reduced (9, 4).removeFromTop (12), juce::Justification::centredLeft, false);
        g.setColour (r.colour);
        g.setFont (font (13.0f, true));
        g.drawText (r.value, box.reduced (9, 4).removeFromBottom (16), juce::Justification::centredLeft, false);
        x += 92;
    }
    // (the CPU bar)
    const auto cpuBar = juce::Rectangle<float> ((float) x - 92.0f + 50.0f, 18.0f, 28.0f, 5.0f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (cpuBar, 2.5f);
    g.setColour (cpu > 0.8 ? colours::red : colours::green);
    g.fillRoundedRectangle (cpuBar.withWidth (cpuBar.getWidth() * (float) juce::jlimit (0.0, 1.0, cpu)), 2.5f);

    // Status bar
    auto status = getLocalBounds().removeFromBottom (28);
    g.setColour (colours::panel);
    g.fillRect (status);
    g.setColour (colours::edge);
    g.fillRect (status.removeFromTop (1));
    g.setColour (engine.deviceManager.getCurrentAudioDevice() != nullptr ? colours::green : colours::red);
    g.fillEllipse (16.0f, (float) status.getCentreY() - 3.5f, 7.0f, 7.0f);
    g.setColour (colours::dim);
    g.setFont (font (11.0f));
    g.drawText (statusText, status.withTrimmedLeft (30).withTrimmedRight (16), juce::Justification::centredLeft, true);
}

void MainView::resized()
{
    const bool analog = isAnalog();
    if (master == nullptr)
        return;
    master->setVisible (analog);
    talkback.setVisible (! analog);
    if (! busViews.isEmpty())
        busViews.getLast()->setVisible (! analog);   // (Main: the master section shows it in the skin)

    if (analog)
    {
        // As the mockup: inputs, then DAW / FX / cues, then the master section, all 1002 units high
        auto bar = getLocalBounds().removeFromTop (46).reduced (12, 8);
        for (auto* b : { &skinButton, &sessionButton, &pluginsButton, &audioButton })
        {
            const int w = b == &skinButton ? 150 : (b == &audioButton ? 108 : 84);
            b->setBounds (bar.removeFromRight (w));
            bar.removeFromRight (8);
        }
        const int top = 54;
        const float u = juce::jlimit (0.5f, 1.5f, (float) (getHeight() - top - 2) / 1002.0f);
        const int sw = juce::roundToInt (94.0f * u), mw = juce::roundToInt (250.0f * u), gap = juce::roundToInt (14.0f * u);
        const int h = juce::roundToInt (1002.0f * u);
        const int nb = busViews.size() - 1;
        int left = 16;
        browser.setVisible (showBrowser);
        if (showBrowser)
        {
            browser.setBounds (0, 46, 230, getHeight() - 46);
            left = 236;
        }
        // (left to right as on a desk; when the inputs don't all fit, they scroll and the rest stays put)
        const int inputsWidth = inputViews.size() * sw;
        const int restWidth = gap + nb * sw + gap + mw;
        int x = juce::jmin (getWidth() - 16 - mw, left + inputsWidth + restWidth - mw);
        master->setBounds (x, top, mw, h);
        x -= gap + nb * sw;
        for (int i = 0; i < nb; ++i)
            busViews[i]->setBounds (x + i * sw, top, sw, h);
        viewport.setScrollBarsShown (false, true);
        viewport.setBounds (left, top, juce::jmax (sw, x - gap - left), getHeight() - top);
        stripHolder.setSize (juce::jmax (viewport.getWidth(), inputsWidth), h);
        for (int i = 0; i < inputViews.size(); ++i)
            inputViews[i]->setBounds (i * sw, 0, sw, h);
        return;
    }
    browser.setVisible (true);

    auto area = getLocalBounds();
    auto bar = area.removeFromTop (58).reduced (12, 13);
    talkback.setBounds (bar.removeFromRight (90));
    bar.removeFromRight (6);
    sessionButton.setBounds (bar.removeFromRight (80));
    bar.removeFromRight (6);
    pluginsButton.setBounds (bar.removeFromRight (80));
    bar.removeFromRight (6);
    audioButton.setBounds (bar.removeFromRight (100));
    bar.removeFromRight (6);
    skinButton.setBounds (bar.removeFromRight (130));

    area.removeFromBottom (28);
    browser.setBounds (area.removeFromLeft (230));

    auto buses = area.removeFromRight (busViews.size() * (stripWidth + stripGap) + 10).reduced (5, 10);
    for (auto* v : busViews)
    {
        v->setBounds (buses.removeFromLeft (stripWidth));
        buses.removeFromLeft (stripGap);
    }

    viewport.setBounds (area);
    layoutStrips();
}

void MainView::layoutStrips()
{
    if (isAnalog())
        return;   // (resized() lays the skin out)
    const int h = juce::jmax (620, viewport.getHeight() - viewport.getScrollBarThickness());
    stripHolder.setSize (juce::jmax (viewport.getWidth(), inputViews.size() * (stripWidth + stripGap) + 20), h);
    int x = 10;
    for (auto* v : inputViews)
    {
        v->setBounds (x, 10, stripWidth, h - 20);
        x += stripWidth + stripGap;
    }
}

//==============================================================================
juce::PopupMenu MainView::pluginMenu (std::function<void (const juce::PluginDescription&)> chosen)
{
    juce::PopupMenu menu;
    std::map<juce::String, juce::PopupMenu> byMaker;
    auto types = engine.knownPlugins.getTypes();
    std::sort (types.begin(), types.end(), [] (const auto& a, const auto& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    for (const auto& d : types)
    {
        if (d.isInstrument)
            continue;
        byMaker[d.manufacturerName.isNotEmpty() ? d.manufacturerName : juce::String ("Other")]
            .addItem (d.name + "  (" + d.pluginFormatName + ")", [chosen, d] { chosen (d); });
    }
    for (auto& [maker, sub] : byMaker)
        menu.addSubMenu (maker, sub);
    if (byMaker.empty())
        menu.addItem ("No plugins found: scan for plugins...", [this] { showPluginScanner(); });
    return menu;
}

void MainView::slotClicked (Channel& c, int slot, SlotButton& button, const juce::MouseEvent& e)
{
    auto* plugin = c.slots[(size_t) slot].plugin.get();
    if (plugin != nullptr && ! e.mods.isPopupMenu())
    {
        openEditor (plugin);
        return;
    }

    auto load = [this, &c, slot] (const juce::PluginDescription& d) { loadPlugin (c, slot, d); };
    juce::PopupMenu menu;
    if (plugin == nullptr)
    {
        menu = pluginMenu (load);
    }
    else
    {
        menu.addSectionHeader (plugin->getName());
        menu.addItem ("Open editor", [this, plugin] { openEditor (plugin); });
        menu.addItem ("Bypass", true, c.slots[(size_t) slot].bypass.load(), [this, &c, slot]
        {
            c.slots[(size_t) slot].bypass = ! c.slots[(size_t) slot].bypass.load();
            refreshAll();
        });
        menu.addSubMenu ("Replace with", pluginMenu (load));
        menu.addSeparator();
        menu.addItem ("Remove", [this, &c, slot] { engine.setPlugin (c, slot, nullptr); refreshAll(); });
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&button));
}

void MainView::dropPlugin (Channel& c, int slot, int knownIndex)
{
    const auto types = engine.knownPlugins.getTypes();
    if (juce::isPositiveAndBelow (knownIndex, types.size()))
        loadPlugin (c, slot, types.getReference (knownIndex));
}

void MainView::loadPlugin (Channel& c, int slot, const juce::PluginDescription& d)
{
    juce::String error;
    auto plugin = engine.createPlugin (d, error);
    if (plugin == nullptr)
    {
        warn ("Couldn't load " + d.name, error.isNotEmpty() ? error : juce::String ("The plugin didn't open."));
        return;
    }
    auto* raw = plugin.get();
    engine.setPlugin (c, slot, std::move (plugin));
    refreshAll();
    openEditor (raw);
}

void MainView::openEditor (juce::AudioPluginInstance* p)
{
    if (p == nullptr)
        return;
    if (auto it = windows.find (p); it != windows.end())
    {
        it->second->toFront (true);
        return;
    }
    windows[p] = std::make_unique<PluginWindow> (*p, [safe = juce::Component::SafePointer<MainView> (this), p]
    {
        juce::MessageManager::callAsync ([safe, p] { if (safe != nullptr) safe->windows.erase (p); });
    });
}

void MainView::stripMenuFor (StripView& view)
{
    auto& c = view.channel;
    juce::PopupMenu menu;
    menu.addSectionHeader (c.name);
    menu.addItem ("Rename...", [this, &c]
    {
        auto* w = new juce::AlertWindow ("Rename", "", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", c.name);
        w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, &c] (int result)
        {
            if (result == 1)
            {
                c.name = w->getTextEditorContents ("name");
                refreshAll();
            }
        }), true);
    });

    if (c.kind == Kind::input)
    {
        const int index = view.stripIndex;
        const bool canPair = index + 1 < engine.numStrips();
        menu.addItem ("Stereo (link with the next input)", canPair, c.stereo, [this, index, &c] { engine.setStereo (index, ! c.stereo); });
        menu.addItem ("Use as the talkback mic", true, engine.talkbackInput.load() == c.input, [this, &c] { engine.talkbackInput = c.input; });

        juce::PopupMenu colourMenu;
        const std::pair<const char*, juce::uint32> choices[] = { { "Orange", 0xfff5a742 }, { "Pink", 0xffe77fb3 }, { "Blue", 0xff5ab4e8 },
                                                                 { "Purple", 0xffa88bf0 }, { "Green", 0xff9bd34a }, { "Yellow", 0xfff2d14b },
                                                                 { "Grey", 0xff8c9aa1 } };
        for (const auto& [label, argb] : choices)
            colourMenu.addItem (label, true, c.colour == juce::Colour (argb), [this, &c, value = argb] { c.colour = juce::Colour (value); refreshAll(); });
        menu.addSubMenu ("Colour", colourMenu);
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&view));
}

//==============================================================================
void MainView::showAudioSetup()
{
    auto* selector = new juce::AudioDeviceSelectorComponent (engine.deviceManager, 0, 256, 0, 256, false, false, false, false);
    selector->setSize (560, 480);
    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (selector);
    options.dialogTitle = "Audio Setup";
    options.dialogBackgroundColour = colours::panel;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.launchAsync();
}

void MainView::showPluginScanner()
{
    auto deadMansPedal = properties.getUserSettings()->getFile().getSiblingFile ("Console plugin scan.crash");
    auto* list = new juce::PluginListComponent (engine.formats, engine.knownPlugins, deadMansPedal,
                                                properties.getUserSettings(), true);
    list->setSize (760, 520);
    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (list);
    options.dialogTitle = "Plugins (Options > Scan for new or updated plugins)";
    options.dialogBackgroundColour = colours::panel;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.launchAsync();
}

void MainView::showSessionMenu()
{
    juce::PopupMenu menu;
    menu.addItem ("New session", [this] { newSession(); });
    menu.addItem ("Open session...", [this] { openSession(); });
    menu.addItem ("Save session", [this] { saveSession (false); });
    menu.addItem ("Save session as...", [this] { saveSession (true); });
    menu.addSeparator();

    juce::PopupMenu tb;
    tb.addItem ("None", true, engine.talkbackInput.load() < 0, [this] { engine.talkbackInput = -1; });
    for (int i = 0; i < engine.numStrips(); ++i)
    {
        const int input = engine.strip (i).input;
        tb.addItem ("IN " + juce::String (input + 1) + "  " + engine.strip (i).sourceName, true,
                    engine.talkbackInput.load() == input, [this, input] { engine.talkbackInput = input; });
    }
    menu.addSubMenu ("Talkback mic", tb);
    menu.addSeparator();
    menu.addItem ("Audio setup...", [this] { showAudioSetup(); });
    menu.addItem ("Plugins...", [this] { showPluginScanner(); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&sessionButton));
}

void MainView::newSession()
{
    windows.clear();
    engine.resetToDefaults();
    sessionFile = juce::File();
    refreshAll();
}

void MainView::openSession()
{
    chooser = std::make_unique<juce::FileChooser> ("Open a console session",
                                                   sessionFile.existsAsFile() ? sessionFile : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                   "*.atpconsole");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
    {
        if (const auto file = fc.getResult(); file.existsAsFile())
            loadSessionFile (file);
    });
}

void MainView::loadSessionFile (const juce::File& file)
{
    const auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("ATPCONSOLE"))
    {
        warn ("Couldn't open the session", file.getFileName() + " isn't a console session.");
        return;
    }
    windows.clear();
    juce::StringArray problems;
    engine.loadSession (*xml, problems);
    sessionFile = file;
    refreshAll();
    if (! problems.isEmpty())
        warn ("Some plugins didn't load", problems.joinIntoString ("\n"));
}

void MainView::saveSession (bool saveAs)
{
    auto write = [this] (const juce::File& file)
    {
        if (auto xml = engine.saveSession(); xml != nullptr && xml->writeTo (file))
            sessionFile = file;
        else
            warn ("Couldn't save the session", file.getFullPathName());
    };
    if (! saveAs && sessionFile != juce::File())
    {
        write (sessionFile);
        return;
    }
    chooser = std::make_unique<juce::FileChooser> ("Save the console session",
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Console Session.atpconsole"),
                                                   "*.atpconsole");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [write] (const juce::FileChooser& fc)
    {
        if (auto file = fc.getResult(); file != juce::File())
            write (file.withFileExtension ("atpconsole"));
    });
}

juce::File MainView::autosaveFile() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Audio Tech Pro Console").getChildFile ("Last Session.atpconsole");
}

void MainView::saveAutosave()
{
    const auto file = autosaveFile();
    file.getParentDirectory().createDirectory();
    if (auto xml = engine.saveSession())
        xml->writeTo (file);
}

void MainView::warn (const juce::String& title, const juce::String& message)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon)
                                      .withTitle (title).withMessage (message).withButton ("OK"),
                                  [] (int) {});
}

} // namespace atpconsole::ui
