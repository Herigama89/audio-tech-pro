#pragma once

#include <JuceHeader.h>

/**
    The "Analog Desk" skin: black brushed panels, matte rubber knobs (red or white centres), white
    ridged fader caps, lit red and white switches, white VU meters and a padded armrest.

    Its pictures are pre-rendered (tools/console-skin/make_assets.py, at 2x) and built into the app.
*/
namespace atpconsole::ui::skin
{
    enum class Knob { red, white };
    enum class Switch { off, red, white };

    /** A knob at `proportion` (0..1 of its travel), filling `bounds` (the knob's own circle). */
    void drawKnob (juce::Graphics&, juce::Rectangle<float> bounds, float proportion, Knob);

    /** A fader cap whose cap face is `cap` (28 x 42 points), with its shadow. */
    void drawFaderCap (juce::Graphics&, juce::Rectangle<float> cap, bool red);

    void drawSwitch (juce::Graphics&, juce::Rectangle<float>, Switch);

    /** A VU meter (face, needle and chrome bezel) in `area`, showing `levelDb` (about -20..+3). */
    void drawVu (juce::Graphics&, juce::Rectangle<float> area, float levelDb);

    void drawPanel (juce::Graphics&, juce::Rectangle<float>);
    void drawFaderPlate (juce::Graphics&, juce::Rectangle<float>);
    void drawBridge (juce::Graphics&, juce::Rectangle<float>);
    void drawArmrest (juce::Graphics&, juce::Rectangle<float>);
    void drawScrew (juce::Graphics&, juce::Point<float> centre);

    /** The tape under a channel's name. */
    void drawTape (juce::Graphics&, juce::Rectangle<float>);

    const juce::Colour print { 0xffeeece6 }, printDim { 0xffbebcb6 }, ink { 0xff1d2a6b };
}
