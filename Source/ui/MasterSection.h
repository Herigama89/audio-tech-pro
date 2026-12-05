#pragma once

#include <JuceHeader.h>
#include "../engine/AudioEngine.h"
#include "../engine/Loudness.h"

namespace riff
{
class MasterBusCompressorPanel;

/**
    The mixer's master section (the Slate skin): beside the master strip, a column with keys to show or hide each of
    its parts - the Stereo Scope, the Bus Compressor, a MultiMeter (spectrum, correlation, peak and RMS) and Loudness
    (momentary, short-term and integrated LUFS, peak, range, a history) - that scrolls when they don't all fit, and
    Master Vol at the foot: a big ring knob that is the master fader (it moves with it).
*/
class MasterSection final : public juce::Component,
                            private juce::Timer,
                            private juce::ValueTree::Listener
{
public:
    MasterSection (AudioEngine& engine, juce::UndoManager& um, MasterBusCompressorPanel& busComp);
    ~MasterSection() override;

    void setProject (juce::ValueTree project);

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int sectionWidth = 256;

    /** The parts, as the keys name them. */
    enum Part { scope = 0, comp, meter, loudness, partCount };
    bool shows (Part p) const;
    void setShown (Part p, bool on);

private:
    void timerCallback() override;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void layoutContent();
    void visibilityChanged() override;

    AudioEngine& engine;
    juce::UndoManager& undoManager;
    MasterBusCompressorPanel& busComp;
    juce::ValueTree project;

    struct Keys;
    struct ScopeView;
    struct MeterView;
    struct LoudnessView;
    struct VolumeKnob;
    std::unique_ptr<Keys> keys;
    std::unique_ptr<ScopeView> scopeView;
    std::unique_ptr<MeterView> meterView;
    std::unique_ptr<LoudnessView> loudnessView;
    std::unique_ptr<VolumeKnob> volume;

    juce::Viewport viewport;
    juce::Component content;
    juce::Label hint;
    juce::Label titles[partCount];

    std::vector<float> readL = std::vector<float> (65536), readR = std::vector<float> (65536);
    bool tapOn = false;
    std::unique_ptr<juce::VBlankAttachment> screenFrames;   // (updated with every frame the screen shows)
    double lastFrameMs = 0.0;
    void frame();
};
}
