// Renders the app's main views to PNG files without a display, so the look can
// be checked on a build machine. Build with -DRIFF_BUILD_SNAPSHOTS=ON, then:
//     Snapshots <output folder>

#include "../Source/ui/ManualPanel.h"
#include "../Source/ui/Skin.h"
#include "../Source/ui/NemixPanel.h"
#include "../Source/ui/StudioPanel.h"
#include "../Source/model/StudioState.h"
#include "../Source/engine/studio/Studio.h"
#include "../Source/engine/nemix/Nemix.h"
#include "../Source/model/NemixState.h"
#include "../Source/engine/nemix/NemixPresets.h"
#include "../Source/engine/nemix/SampleLibrary.h"
#include "../Source/ui/ThemePack.h"
#include "../Source/ui/LiveLoopsGrid.h"
#include "../Source/ui/ToolIcons.h"
#include "../Source/ui/PluginPicker.h"
#include "../Source/ui/MultiMeter.h"
#include "../Source/ui/TrackHeaders.h"
#include "../Source/ui/ThemePanel.h"
#include "../Source/ui/AutomixPanel.h"
#include "../Source/ui/InsertBar.h"
#include "../Source/ui/Looks.h"
#include "../Source/ui/ProjectDashboard.h"
#include "../Source/ui/UnusedAudioPanel.h"
#include "../Source/model/StarterTemplates.h"
#include "../Source/model/UnusedAudio.h"
#include <JuceHeader.h>
#include "MainComponent.h"
#include "ui/ThemePanel.h"
#if __has_include (<valgrind/callgrind.h>)
 #include <valgrind/callgrind.h>
#else
 #define CALLGRIND_START_INSTRUMENTATION
 #define CALLGRIND_STOP_INSTRUMENTATION
#endif
#include "engine/TimeStretch.h"
#include "model/Project.h"
#include "engine/MasterBusCompressor.h"
#include "ui/KeyCommands.h"
#include "ui/Commands.h"
#include "ui/AudioSuitePanel.h"
#include "engine/BuiltInEffects.h"
#include "ui/GeneratorPanel.h"
#include "ui/InstrumentWindows.h"
#include "ui/AssistantPanel.h"
#include "ui/ScreenRecordPanel.h"
#include "ui/CombineInterfacesPanel.h"
#include "ui/ConsoleStripWindow.h"
#include "model/NoteTools.h"
#include "ui/AudioEditorPanel.h"
#include "ui/PitchEditor.h"
#include <deque>
#include "engine/AudioFileCache.h"
#include "engine/InstrumentRack.h"
#include "engine/ProjectPlayer.h"
#include "engine/AudioEngine.h"
#include "ui/ConsoleLook.h"

extern void (*juceRepaintProbe) (juce::Component&, juce::Rectangle<int>);
namespace riff
{

/** Something with a mix's balance for the analyzers' pictures: noise falling 4.5 dB an octave (as a mix does,
    on average) from 30 Hz up, with a bass line, a kick, a voice-like tone and its harmonics. Stereo, 48 kHz. */
static juce::AudioBuffer<float> mixLike (int seconds = 4)
{
    constexpr int order = 16, size = 1 << order;
    const auto length = 48000 * seconds;
    juce::AudioBuffer<float> mix (2, length);
    juce::dsp::FFT fft (order);
    for (int ch = 0; ch < 2; ++ch)
    {
        juce::Random r (11 + ch);
        for (int at = 0; at < length; at += size)
        {
            std::vector<std::complex<float>> bins ((size_t) size), time ((size_t) size);
            for (int k = 1; k < size / 2; ++k)
            {
                const auto hz = (double) k * 48000.0 / size;
                const auto amp = (float) (std::pow (hz / 1000.0, -0.75) * (hz < 30.0 ? std::pow (hz / 30.0, 2.0) : 1.0));
                bins[(size_t) k] = std::polar (amp, r.nextFloat() * juce::MathConstants<float>::twoPi);
                bins[(size_t) (size - k)] = std::conj (bins[(size_t) k]);
            }
            fft.perform (bins.data(), time.data(), true);
            double sum = 0.0;
            for (const auto& v : time)
                sum += (double) v.real() * v.real();
            const auto gain = 0.2f / (float) std::sqrt (sum / size + 1.0e-30);   // about -14 dB RMS: a loud master
            for (int i = 0; i < size && at + i < length; ++i)
                mix.setSample (ch, at + i, time[(size_t) i].real() * gain);
        }
    }
    for (int i = 0; i < length; ++i)
    {
        const auto t = (double) i / 48000.0;
        const auto beat = std::fmod (t, 0.5);
        const auto kick = (float) (0.35 * std::exp (-beat * 18.0) * std::sin (juce::MathConstants<double>::twoPi * (50.0 + 60.0 * std::exp (-beat * 30.0)) * beat));
        const auto bass = (float) (0.3 * std::sin (juce::MathConstants<double>::twoPi * 82.4 * t));
        float voice = 0.0f;
        for (int h = 1; h <= 10; ++h)
            voice += (float) (0.03 / h * std::sin (juce::MathConstants<double>::twoPi * 220.0 * h * t + h));
        mix.addSample (0, i, kick + bass + voice);
        mix.addSample (1, i, kick + bass + 0.8f * voice);
    }
    return mix;
}

class SnapshotTool
{
public:
    explicit SnapshotTool (juce::File outputFolder) : out (std::move (outputFolder)) {}

    /** Just the stock effects' windows (quick: snapshots fx <folder> [types...]). */
    /** Nemix's window: each page, with a sound loaded and a chord held (so the modulation shows). */
    int nemixOnly (const juce::String& presetName)
    {
        out.createDirectory();
        juce::UndoManager um;
        auto project = model::createProject();
        auto track = model::addTrack (project, "Nemix", nullptr, -1, model::instrumentKind);
        track.setProperty (ids::instrument, "nemix", nullptr);
        auto synth = std::make_shared<Nemix>();
        NemixPanel panel (track, um, [synth] { return synth; });
        panel.loadPresetNamed (presetName.isNotEmpty() ? presetName : juce::String ("Dubstep Growl Yoy"));
        if (const auto* inst = riff::nemix::samples::find (juce::roundToInt (riff::nemixstate::valueOf (riff::nemixstate::of (track), riff::nemix::ix().smpInst)))) juce::ignoreUnused (inst);
        riff::nemix::samples::waitUntilLoaded (juce::roundToInt (riff::nemixstate::valueOf (riff::nemixstate::of (track), riff::nemix::ix().smpInst)));
        for (const auto& [index, value] : nemixstate::soundOf (nemixstate::of (track)))
            synth->setParameter (index, value);
        synth->prepare (48000.0, 512);
        juce::MidiBuffer chord;
        for (auto n : { 48, 55, 60 }) chord.addEvent (juce::MidiMessage::noteOn (1, n, 0.9f), 0);
        std::vector<float> l (512), r (512);
        for (int b = 0; b < 40; ++b)
            synth->render (l.data(), r.data(), 512, b == 0 ? chord : juce::MidiBuffer());
        panel.setVisible (true);
        const char* names[] { "sound", "matrix", "fx", "arp", "browse" };
        for (int pg = 0; pg < 5; ++pg)
        {
            panel.showPage (pg);
            save (panel, juce::String ("nemix-") + names[pg] + ".png");
        }
        return 0;
    }

    /** Every stock effect: its family, whether its window has a live meter, an analyzer, readings; what it reports on music. */
    int auditEffects()
    {
        static const auto music = mixLike();
        std::cout << "type|name|category|live|analyzer|meters|maxDisplay|meterCount|response" << std::endl;
        for (const auto& info : builtInEffects())
        {
            const auto* d = effectdesign::designFor (info.type);
            auto fx = BuiltInEffect::create (info.type);
            float maxDisplay = 0.0f;
            int meterCount = 0;
            if (fx != nullptr)
            {
                fx->prepare (48000.0, 512);
                for (size_t p = 0; p < info.params.size(); ++p)
                    fx->setParameter ((int) p, info.params[p].defaultValue);
                fx->setPosition (0, true, 120.0);
                std::vector<float> a (512), b (512);
                for (int block = 0; block < juce::jmin (200, music.getNumSamples() / 512); ++block)
                {
                    std::copy_n (music.getReadPointer (0, block * 512), 512, a.data());
                    std::copy_n (music.getReadPointer (music.getNumChannels() > 1 ? 1 : 0, block * 512), 512, b.data());
                    fx->process (a.data(), b.data(), 512);
                    maxDisplay = juce::jmax (maxDisplay, std::abs (fx->displayValue()));
                }
                std::vector<float> m (BuiltInEffect::meterCapacity);
                meterCount = fx->readMeters (m.data(), (int) m.size());
            }
            std::cout << info.type << "|" << info.name << "|" << info.category << "|" << (d && d->live) << "|" << (d && d->analyzer) << "|"
                      << (d && d->meters) << "|" << maxDisplay << "|" << meterCount << "|" << (info.response != nullptr) << std::endl;
        }
        return 0;
    }

    int effectsOnly (const juce::StringArray& types)
    {
        out.createDirectory();
        {
            // (the app's theme, as it starts: RIFF_SNAP_SKIN=glasslight for the light one)
            theme::Settings t;
            if (juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_SKIN", {}) == "glasslight")
                t.skin = theme::Skin::glassLight;
            theme::set (t);
        }
        juce::UndoManager um;
        auto project = model::createProject();
        auto track = model::addTrack (project, "FX", nullptr);
        auto chain = model::chainFor (project, track[ids::id].toString());
        for (const auto& spec : types)
        {
            // ("type:id=value,id=value" sets parameters; the picture is named after the whole spec)
            const auto type = spec.upToFirstOccurrenceOf (":", false, false);
            if (type == "strip")
            {
                // The channel strip window: "strip:property=value,..." sets the track's strip
                for (const auto& pair : juce::StringArray::fromTokens (spec.fromFirstOccurrenceOf (":", false, false), ",", ""))
                    if (pair.contains ("="))
                        track.setProperty (juce::Identifier (pair.upToFirstOccurrenceOf ("=", false, false)), pair.fromFirstOccurrenceOf ("=", false, false).getFloatValue(), nullptr);
                ConsoleStripWindow strip (track, um, [] (float* dest, int count)
                {
                    juce::Random random (1);
                    float lp = 0.0f;
                    const int n = juce::jmin (count, 4096);
                    for (int i = 0; i < n; ++i)
                    {
                        lp += 0.08f * (random.nextFloat() * 2.0f - 1.0f - lp);
                        dest[i] = 0.25f * lp;
                        for (int h = 1; h <= 8; ++h)
                            dest[i] += 0.2f / (float) h * std::sin (juce::MathConstants<float>::twoPi * 110.0f * (float) h * (float) i / 48000.0f);
                    }
                    return n;
                }, [] { return 48000.0; }, [] { return std::array<float, 5> { 0.5f, 0.45f, 7.5f, 4.0f, 3.5f }; });
                // (its MultiMeter, fed something music-like)
                static AudioEngine meterEngine;
                strip.setMeter (std::make_unique<MultiMeterPanel> (meterEngine, [phase = 0.0, random = juce::Random (5)] (float* l, float* r, int max) mutable
                {
                    const int n = juce::jmin (max, 1600);
                    for (int i = 0; i < n; ++i)
                    {
                        phase += 0.0143;
                        const auto noise = random.nextFloat() * 2.0f - 1.0f;
                        l[i] = (float) (0.3 * std::sin (phase) + 0.1 * std::sin (phase * 3.01)) + 0.08f * noise;
                        r[i] = (float) (0.28 * std::sin (phase + 0.3) + 0.1 * std::sin (phase * 2.0)) + 0.08f * noise;
                    }
                    return n;
                }));
                strip.setSize (strip.getWidth(), strip.preferredHeight());
                for (int i = 0; i < 40; ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
                save (strip, "fx-" + spec.replaceCharacters (":=,", "_-_").substring (0, 120) + ".png");
                continue;
            }
            auto insert = model::addBuiltinInsert (chain, type, -1, nullptr);
            for (const auto& pair : juce::StringArray::fromTokens (spec.fromFirstOccurrenceOf (":", false, false), ",", ""))
                if (pair.contains ("="))
                    insert.setProperty (juce::Identifier (pair.upToFirstOccurrenceOf ("=", false, false)), pair.fromFirstOccurrenceOf ("=", false, false).getFloatValue(), nullptr);
            if (type == "channelEq")
            {
                insert.setProperty ("hpFreq", 50.0f, nullptr);
                insert.setProperty ("lsGain", -2.0f, nullptr);
                insert.setProperty ("p1Freq", 330.0f, nullptr);
                insert.setProperty ("p1Gain", 3.0f, nullptr);
                insert.setProperty ("p1Q", 1.8f, nullptr);
                insert.setProperty ("p2Freq", 2060.0f, nullptr);
                insert.setProperty ("p2Gain", 2.0f, nullptr);
                insert.setProperty ("p2Q", 2.0f, nullptr);
                insert.setProperty ("p3Freq", 7100.0f, nullptr);
                insert.setProperty ("p3Gain", 2.0f, nullptr);
            }
            // (the effect itself, fed a few seconds of something music-like, for the windows that show readings)
            auto running = std::shared_ptr<BuiltInEffect> (BuiltInEffect::create (type).release());
            if (running != nullptr)
            {
                const auto& params = running->getInfo().params;
                running->prepare (48000.0, 512);
                for (size_t p = 0; p < params.size(); ++p)
                    running->setParameter ((int) p, (float) (double) insert.getProperty (juce::Identifier (params[p].id), params[p].defaultValue));
                running->setPosition (0, true, 120.0);
                static const auto music = mixLike();
                std::vector<float> a (512), b (512);
                for (int block = 0; block < music.getNumSamples() / 512; ++block)
                {
                    std::copy_n (music.getReadPointer (0, block * 512), 512, a.begin());
                    std::copy_n (music.getReadPointer (1, block * 512), 512, b.begin());
                    running->process (a.data(), b.data(), 512);
                    if (type == "multiMeter" && block % 8 == 7)   // (the window reads it as it plays)
                    {
                        std::array<float, BuiltInEffect::meterCapacity> m {};
                        juce::Thread::sleep (10);
                        running->readMeters (m.data(), (int) m.size());
                    }
                }
            }
            if (const auto skin = juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_SKIN", {}); skin.isNotEmpty())
                insert.setProperty ("skin", skin.getIntValue(), nullptr);
            EffectPanel panel (insert, um);
            panel.setMeterSource ([running] (float* dest, int capacity) { return running != nullptr ? running->readMeters (dest, capacity) : 0; });
            panel.setLiveValue ([type]
            {
                const auto forced = juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_LIVE", {});
                return forced.isNotEmpty() ? forced.getFloatValue() : (type == "pitchCorrection" ? 22.0f : 8.5f);
            });
            panel.setAnalyzerSource ([] (float* dest, int count)
            {
                // (a stand-in for music: a few harmonics over a falling noise floor)
                juce::Random random (1);
                float lp = 0.0f;
                for (int i = 0; i < count; ++i)
                {
                    lp += 0.08f * (random.nextFloat() * 2.0f - 1.0f - lp);
                    dest[i] = 0.25f * lp;
                    for (int h = 1; h <= 8; ++h)
                        dest[i] += 0.2f / (float) h * std::sin (juce::MathConstants<float>::twoPi * 110.0f * (float) h * (float) i / 48000.0f);
                }
                return 48000.0;
            });
            panel.setSize (panel.getWidth(), panel.getHeight());
            panel.resized();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
            save (panel, "fx-" + spec.replaceCharacters (":=,", "_-_").substring (0, 120) + ".png");
        }
        return 0;
    }

    /** For profiling: a big project's full paints and a resize, between callgrind's start and stop marks. */
    int paintProfile()
    {
        out.createDirectory();
        audioFolder = out.getChildFile ("demo-audio");
        audioFolder.createDirectory();
        MainComponent main (false);
        main.setSize (2560, 1440);
        main.setVisible (true);
        buildDemoProject (main);
        main.showMixer();
        const auto file = makeAudio ("perf", 20.0, 220.0f, 1.0f, 99);
        const char* plugins[] { "channelEq", "compressor", "studioReverb", "tapeDelay" };
        for (int t = 0; t < 32; ++t)
        {
            auto track = model::addTrack (main.project, "P" + juce::String (t), &main.undoManager);
            model::addRegion (track, file, 0.0, 20.0, &main.undoManager);
            for (auto* type : plugins)
                model::addBuiltinInsert (model::chainFor (main.project, track[ids::id].toString()), type, -1, &main.undoManager);
        }
        pump (main, 500);
        juce::Image canvasImage (juce::Image::ARGB, main.getWidth(), main.getHeight(), true);
        { juce::Graphics g (canvasImage); main.paintEntireComponent (g, true); }
        if (juce::SystemStats::getEnvironmentVariable ("RIFF_PROFILE_METERS", "0") == "1")
        {
            // Narrow mixer, every strip's meter moving: the frames only
            main.mixer.narrowButton.setToggleState (true, juce::sendNotification);
            main.mixer.resized();
            { juce::Graphics g (canvasImage); main.paintEntireComponent (g, true); }
            juce::Random rnd (3);
            CALLGRIND_START_INSTRUMENTATION;
            for (int frame = 0; frame < 3; ++frame)
            {
                for (auto* st : main.mixer.strips) { st->pushLevels (rnd.nextFloat(), rnd.nextFloat()); st->pushGainReduction (rnd.nextFloat() * 8.0f); }
                juce::Graphics g (canvasImage);
                for (auto* st : main.mixer.strips)
                    for (juce::Component* c : { (juce::Component*) &st->meter, (juce::Component*) &st->grColumn })
                    {
                        const auto r = main.getLocalArea (c, c->getLocalBounds()).getSmallestIntegerContainer();
                        juce::Graphics::ScopedSaveState ss (g);
                        if (g.reduceClipRegion (r.getIntersection (main.getLocalBounds()))) main.paintEntireComponent (g, true);
                    }
            }
            CALLGRIND_STOP_INSTRUMENTATION;
            return 0;
        }
        CALLGRIND_START_INSTRUMENTATION;
        for (int i = 0; i < 2; ++i)
        {
            juce::Graphics g (canvasImage);
            main.paintEntireComponent (g, true);
        }
        main.setSize (main.getWidth() - 120, main.getHeight());
        { juce::Graphics g (canvasImage); main.paintEntireComponent (g, true); }
        CALLGRIND_STOP_INSTRUMENTATION;
        return 0;
    }

    /** The main window at several widths (nothing should overlap), the mixer open. */
    int layoutOnly()
    {
        out.createDirectory();
        for (const auto width : { 1024, 1180, 1280, 1440, 1920 })
        {
            MainComponent main (false);
            main.setSize (width, 860);
            main.setVisible (true);
            auto project = model::createProject();
            for (int i = 0; i < 12; ++i)
                model::addTrack (project, "Track " + juce::String (i + 1), nullptr);
            main.setProject (project, {});
            main.showMixer();
            pump (main, 400);
            save (main, "layout-" + juce::String (width) + ".png");
        }

        // Smooth level meters, a summing stack (open, then closed), meters moving
        {
            auto settings = theme::current();
            settings.levelMeters = 1;
            settings.stripVu = true;
            settings.stripMeterKind = 1;
            theme::set (settings);
            MainComponent main (false);
            main.setSize (1440, 860);
            main.setVisible (true);
            auto project = model::createProject();
            juce::Array<juce::ValueTree> drums;
            for (int i = 0; i < 6; ++i)
            {
                auto t = model::addTrack (project, i < 3 ? "Drum " + juce::String (i + 1) : "Track " + juce::String (i + 1), nullptr);
                if (i < 3)
                    drums.add (t);
            }
            auto stack = model::createTrackStack (project, drums, true, nullptr);
            main.setProject (project, {});
            main.showMixer();
            pump (main, 300);
            juce::Random rnd (4);
            for (int k = 0; k < 20; ++k)
                for (auto* st : main.mixer.strips)
                {
                    st->pushLevels (0.2f + 0.7f * rnd.nextFloat(), 0.2f + 0.7f * rnd.nextFloat());
                    st->pushGainReduction (2.0f + 3.0f * (float) (st->getComponentID().getTrailingIntValue() % 4));
                }
            pump (main, 200);
            save (main, "layout-smooth-stack-open.png");
            main.project.getChildWithProperty (ids::id, stack[ids::id]).setProperty (ids::collapsed, true, nullptr);
            pump (main, 400);
            save (main, "layout-smooth-stack-closed.png");
            settings.levelMeters = 0;
            settings.stripVu = false;
            settings.stripMeterKind = 0;
            theme::set (settings);
        }
        {
            juce::PropertiesFile::Options o;
            o.applicationName = "SnapshotThemes";
            o.folderName = out.getFullPathName();
            juce::PropertiesFile store (out.getChildFile ("themes.settings"), o);
            ThemePanel panel (theme::current(), [] (const theme::Settings&) {}, &store);
            panel.setVisible (true);
            save (panel, "theme-panel.png");
        }
        return 0;
    }

    /** The Stretch tool driven by the mouse: a drag of a region's end, then an Option-drag of its start with the Pointer. */
    int stretchOnly()
    {
        out.createDirectory();
        // a 4-second drum-like loop: a click every half second on a low hum
        const auto wav = out.getChildFile ("loop.wav");
        {
            juce::AudioBuffer<float> b (2, 48000 * 4);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const auto t = (float) (i % 24000) / 48000.0f;
                const auto v = 0.6f * std::exp (-t * 40.0f) * std::sin (juce::MathConstants<float>::twoPi * 180.0f * t)
                               + 0.1f * std::sin (juce::MathConstants<float>::twoPi * 110.0f * (float) i / 48000.0f);
                b.setSample (0, i, v);
                b.setSample (1, i, v);
            }
            wav.deleteFile();
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (wav);
            juce::WavAudioFormat format;
            auto w = format.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (48000.0).withNumChannels (2).withBitsPerSample (24));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }

        MainComponent main (false);
        main.setSize (1440, 920);
        main.setVisible (true);
        auto project = model::createProject();
        main.setProject (project, out.getChildFile ("Stretch Test" + model::fileExtension));
        main.canvas.importFiles ({ wav.getFullPathName() }, -1, 0.0);
        main.player.rebuildNow();
        main.fileCache.waitUntilIdle (20000);
        pump (main, 300);

        auto region = main.project.getChild (0).getChild (0);
        auto& tl = main.timeline;
        tl.pixelsPerSecond = 100.0;
        tl.scrollSeconds = 0.0;
        main.canvas.repaint();
        pump (main, 200);

        auto& canvas = main.canvas;
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        auto event = [&] (juce::Point<float> at, juce::Point<float> down, juce::ModifierKeys mods, bool dragged)
        {
            return juce::MouseEvent (source, at, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &canvas, &canvas, juce::Time::getCurrentTime(),
                                     down, juce::Time::getCurrentTime(), 1, dragged);
        };
        const auto y = (float) tl.trackTop (0) + (float) tl.heightOf (0) * 0.6f;
        auto drag = [&] (float fromX, float toX, juce::ModifierKeys mods, const juce::String& shot)
        {
            const juce::Point<float> down (fromX, y);
            canvas.mouseDown (event (down, down, mods.withFlags (juce::ModifierKeys::leftButtonModifier), false));
            for (int k = 1; k <= 10; ++k)
                canvas.mouseDrag (event ({ fromX + (toX - fromX) * (float) k / 10.0f, y }, down, mods.withFlags (juce::ModifierKeys::leftButtonModifier), true));
            pump (main, 100);
            save (main, shot);
            canvas.mouseUp (event ({ toX, y }, down, mods, true));
            if (main.stretching)
                save (main, shot.replace (".png", "-rendering.png"));
            for (int i = 0; i < 400 && main.stretching; ++i)
                pump (main, 50);
            pump (main, 300);
        };
        auto report = [&] (const char* what)
        {
            std::cout << what << ": start " << (double) region[ids::start] << " length " << (double) region[ids::length]
                      << " offset " << (double) region[ids::offset] << " stretch " << model::stretchOf (region)
                      << " file " << juce::File (region[ids::file].toString()).getFileName()
                      << " (" << main.fileCache.getLengthSeconds (juce::File (region[ids::file].toString())) << " s)" << std::endl;
        };
        report ("before");

        // The Stretch tool: the end dragged from 4 s to 6 s (x1.5)
        tl.tool = TimelineState::Tool::stretch;
        drag (tl.timeToX (3.9), tl.timeToX (5.9), {}, "stretch-dragging.png");
        report ("stretch tool, end to 6 s");
        pump (main, 2500);
        save (main, "stretch-after.png");

        // The Pointer with Option: the start edge dragged from 0 to 1 s (x5/6 of that: 5 s long, ending at 6 s)
        tl.tool = TimelineState::Tool::pointer;
        drag (tl.timeToX (0.0) + 3.0f, tl.timeToX (1.0) + 3.0f, juce::ModifierKeys (juce::ModifierKeys::altModifier), "stretch-option-dragging.png");
        report ("option-drag start to 1 s");
        save (main, "stretch-after-option.png");

        // Undo: back to the first stretch; and the menu's reset
        main.undoManager.undo();
        report ("undo");
        main.stretchRegions ({ region }, 0.0, false, {});
        report ("reset");
        // the tape mode, from the menu: pitch follows (x1.5 slower: about 7 semitones down)
        main.stretchRegions ({ region }, 1.5, false, model::stretchTape);
        for (int i = 0; i < 400 && main.stretching; ++i)
            pump (main, 50);
        report ("tape x1.5");

        // How long a minute of stereo takes to stretch
        {
            juce::AudioBuffer<float> minute (2, 48000 * 60);
            juce::Random random (1);
            for (int i = 0; i < minute.getNumSamples(); ++i)
            {
                const auto t = (float) (i % 24000) / 48000.0f;
                const auto v = 0.6f * std::exp (-t * 40.0f) * std::sin (juce::MathConstants<float>::twoPi * 180.0f * t) + 0.05f * (random.nextFloat() - 0.5f);
                minute.setSample (0, i, v);
                minute.setSample (1, i, v * 0.7f);
            }
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto stretched = stretch::process (minute, 1.25, 48000.0);
            std::cout << "a minute of stereo stretched x1.25 in " << (int) (juce::Time::getMillisecondCounterHiRes() - t0) << " ms" << std::endl;
        }
        return 0;
    }

    /** Imports an audio file the way the Import command does, timing each step (to find hangs). */
    int importTest (const juce::File& file)
    {
        MainComponent main (false);
        main.setSize (1440, 920);
        main.setProject (model::createProject(), {});
        auto stamp = [start = juce::Time::getMillisecondCounterHiRes()] (const char* what)
        {
            std::cout << what << " at " << (int) (juce::Time::getMillisecondCounterHiRes() - start) << " ms" << std::endl;
        };

        stamp ("start");
        main.canvas.importFiles ({ file.getFullPathName() }, main.selectedTrackIndex(), 0.0);
        stamp ("imported (region on screen)");
        main.player.rebuildNow();   // asks for the audio
        main.fileCache.waitUntilIdle (120000);
        stamp ("audio loaded and playable");
        pump (main, 500);
        main.createComponentSnapshot (main.getLocalBounds());
        stamp ("painted");
        main.showMixer();
        pump (main, 500);
        main.canvas.importFiles ({ file.getFullPathName() }, -1, 2.0);
        stamp ("imported with the mixer open");
        pump (main, 1500);
        main.createComponentSnapshot (main.getLocalBounds());
        stamp ("painted again");
        return 0;
    }

    /** Just the mixer (with the bus compressor shown, tape on the first track and the master): for quick looks. */
    int meterOnly()
    {
        out.createDirectory();
        MainComponent main (false);
        main.setSize (1440, 920);
        {
            theme::Settings t;
            if (juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_SKIN", {}) == "glasslight")
                t.skin = theme::Skin::glassLight;
            main.applyTheme (t);
        }
        pump (main, 50);
        theme::ScopedArea inMeter (theme::Area::meter);   // (painted in the MultiMeter's own theme, as in its window)
        MultiMeterPanel meter (main.engine);
        const auto mix = mixLike();
        for (int block = 0; block < 90; ++block)
        {
            meter.take (mix.getReadPointer (0, block * 1600), mix.getReadPointer (1, block * 1600), 1600);
            pump (main, 20);
        }
        save (meter, "multimeter.png");
        return 0;
    }

    /** The Loop Browser, with a folder of samples (their names say what they are; the rest is heard). */
    int libraryOnly()
    {
        out.createDirectory();
        audioFolder = out.getChildFile ("Loops");
        audioFolder.createDirectory();
        int seed = 1;
        for (const auto* name : { "Roots Groove Kit 01 92bpm", "Rimshot Skank Loop 90bpm", "Dub Bass Walk 90bpm Amin", "Sub Bass Long C",
                                  "Organ Bubble Chords 95bpm Gmaj", "Piano Skank Offbeat 88bpm Dmin", "Clean Guitar Chop 90bpm Emin",
                                  "Warm Pad Swell Fmaj", "Vocal Chop Hey A", "Kick Deep 03", "Shaker 16ths 120bpm", "Riser White Noise 128bpm",
                                  "Synth Bass Pluck 100bpm F#min", "Rhodes Neo Soul 85bpm Bbmaj", "Conga Groove 96bpm", "Brass Stab Ebmaj" })
            makeAudio (name, juce::String (name).contains ("bpm") ? 8.0 : 1.2, 110.0f + 20.0f * (float) seed, 0.5f, seed++);
        MainComponent main (false);
        main.setSize (1440, 920);
        main.setVisible (true);
        {
            theme::Settings t;
            if (juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_SKIN", {}) == "glasslight")
                t.skin = theme::Skin::glassLight;
            main.applyTheme (t);
        }
        main.appProperties.getUserSettings()->setValue ("loopFolder", audioFolder.getFullPathName());
        main.appProperties.getUserSettings()->setValue ("libCategory", -1);
        main.appProperties.getUserSettings()->setValue ("libKind", 2);
        main.appProperties.getUserSettings()->setValue ("libKey", 1);
        main.toggleLibrary (LibraryPanel::Page::loops);
        pump (main, 4000);
        main.libraryPanel->list.selectRow (8);
        pump (main, 1500);
        save (main, "library.png");
        return 0;
    }

    int automixOnly()
    {
        out.createDirectory();
        MainComponent main (false);
        main.setSize (1440, 920);
        {
            theme::Settings t;
            if (juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_SKIN", {}) == "glasslight")
                t.skin = theme::Skin::glassLight;
            main.applyTheme (t);
        }
        main.project.setProperty ("automixReference", "/Users/me/Music/Reference Master.wav", nullptr);
        main.project.setProperty ("automixMatch", true, nullptr);
        AutomixPanel panel (main.project);
        std::vector<automix::Result> results;
        results.push_back ({ "a", "Kick", automix::Role::kick, -4.0, -6.0 });
        results.push_back ({ "b", "Lead Vox", automix::Role::leadVocal, -8.0, -7.5 });
        results.push_back ({ "c", "808", automix::Role::bass, -2.0, -8.0 });
        panel.showResults (results, "Hip-Hop");
        panel.showReference ({ "Match EQ: the reference's tone (lows +1.8 dB, mids -0.9 dB, highs +2.6 dB)",
                               "Bus compression (Classic VCA, 2:1): about 2.8 dB on the loud parts, for the reference's density",
                               "Wider stereo (Direction Mixer spread 1.21), as wide as the reference",
                               "Adaptive Limiter: +9.4 dB to the reference's loudness (-8.1 LUFS), peaks held at -0.8 dB" }, {});
        pump (main, 50);
        save (panel, "automix-reference.png");
        return 0;
    }

    /** Where the time goes as a song grows (for the lag with many channels and plug-ins). */
    /** What the window redraws on its own, mixer open, nothing playing: every repaint asked for in 3 s, by component. */
    int idleOnly()
    {
        out.createDirectory();
        audioFolder = out.getChildFile ("demo-audio");
        audioFolder.createDirectory();
        MainComponent main (false);
        main.setSize (2560, 1440);
        main.setVisible (true);
        buildDemoProject (main);
        const auto file = makeAudio ("idle", 20.0, 220.0f, 1.0f, 99);
        for (int t = 0; t < 24; ++t)
        {
            auto track = model::addTrack (main.project, "T" + juce::String (t), nullptr);
            model::addRegion (track, file, 0.0, 20.0, nullptr);
            for (auto* type : { "channelEq", "compressor" })
                model::addBuiltinInsert (model::chainFor (main.project, track[ids::id].toString()), type, -1, nullptr);
        }
        const bool editorOnly = std::getenv ("RIFF_IDLE_EDITOR") != nullptr;
        if (! editorOnly)
            main.showMixer();
        pump (main, 100);
        static std::map<juce::String, std::pair<int, juce::int64>> counts;
        juceRepaintProbe = [] (juce::Component& c, juce::Rectangle<int> r)
        {
            auto name = juce::String (typeid (c).name());
            if (auto* p = c.getParentComponent()) name << " in " << typeid (*p).name();
            auto& [n, area] = counts[name];
            ++n;
            area += (juce::int64) r.getWidth() * r.getHeight();
        };
        // As if playing: every strip's level and gain reduction moving, 30 times a second
        struct Mover : juce::Timer
        {
            MainComponent& m; juce::Random rnd;
            explicit Mover (MainComponent& mm) : m (mm) { startTimerHz (30); }
            double t = 1.0;
            void timerCallback() override
            {
                const juce::Component::SafePointer<juce::Component> keep;
                if (std::getenv ("RIFF_IDLE_EDITOR") != nullptr)
                {
                    // the editor while playing: the playhead on, the in/out meters and the clock moving
                    t += 1.0 / 30.0;
                    m.movePlayhead (true, t);
                    m.inputMeter.push (rnd.nextFloat(), rnd.nextFloat());
                    m.outputMeter.push (rnd.nextFloat(), rnd.nextFloat());
                    m.positionLabel.setText (juce::String (t, 3), juce::dontSendNotification);
                    m.clockLabel.setText (juce::String (t * 2.0, 3), juce::dontSendNotification);
                    return;
                }
                const repaintbatch::Scope batch;
                for (auto* st : m.mixer.strips) { st->pushLevels (rnd.nextFloat(), rnd.nextFloat()); st->pushGainReduction (rnd.nextFloat() * 8.0f); }
            }
        };
        if (std::getenv ("RIFF_IDLE_PLAY") != nullptr && std::getenv ("RIFF_IDLE_NARROW") != nullptr)
        {
            main.mixer.narrowButton.setToggleState (true, juce::sendNotification);
            main.mixer.resized();
            pump (main, 20);
        }
        // What would keep the Mac's layers off (something drawn over a meter or the playhead's area)
        {
            int covered = 0, total = 0;
            std::vector<juce::Component*> all;
            std::function<void (juce::Component&)> walk = [&] (juce::Component& p) { for (auto* ch : p.getChildren()) { if (dynamic_cast<LevelMeter*> (ch) != nullptr) all.push_back (ch); walk (*ch); } };
            walk (main.mixer);
            for (auto* c : all)
                    {
                        ++total;
                        if (layers::coveredByOthers (*c))
                        {
                            if (covered++ < 3)
                                for (auto* p = c->getParentComponent(); p != nullptr; p = p->getParentComponent())
                                    for (int i = p->getNumChildComponents(); --i >= 0;)
                                    {
                                        auto* o = p->getChildComponent (i);
                                        if (o->isVisible() && main.getLocalArea (p, o->getBoundsInParent()).intersects (main.getLocalArea (c, c->getLocalBounds())) && o != c && ! o->isParentOf (c))
                                            std::cout << "    over it: " << typeid (*o).name() << " " << o->getBounds().toString() << std::endl;
                                    }
                        }
                    }
            std::cout << "LAYERS meters covered " << covered << "/" << total << ", canvas covered " << (int) layers::coveredByOthers (main.canvas) << std::endl;
        }
        std::unique_ptr<Mover> mover;
        if (std::getenv ("RIFF_IDLE_PLAY") != nullptr)
            mover = std::make_unique<Mover> (main);
        static std::vector<std::pair<juce::Component*, juce::Rectangle<int>>> lastRects;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (3000);
        // One frame's areas, painted as the window would: what a frame costs
        lastRects.clear();
        juceRepaintProbe = [] (juce::Component& c, juce::Rectangle<int> r) { lastRects.emplace_back (&c, r); };
        if (mover != nullptr) mover->timerCallback();
        juceRepaintProbe = nullptr;
        mover.reset();
        {
            juce::Image canvasImage (juce::Image::ARGB, main.getWidth(), main.getHeight(), true);
            { juce::Graphics g (canvasImage); main.paintEntireComponent (g, true); }
            juce::RectangleList<int> region;
            for (auto& [c, r] : lastRects)
                if (c->getParentComponent() == nullptr || c->getProperties().contains ("repaintBatchRoot") || dynamic_cast<LevelMeter*> (c) != nullptr
                    || std::getenv ("RIFF_IDLE_EDITOR") != nullptr)
                    region.add (main.getLocalArea (c, r.toFloat()).getSmallestIntegerContainer());
            double total = 0.0;
            for (const auto& r : region)
            {
                const auto a = juce::Time::getMillisecondCounterHiRes();
                juce::Graphics g (canvasImage);
                if (g.reduceClipRegion (r)) main.paintEntireComponent (g, true);
                total += juce::Time::getMillisecondCounterHiRes() - a;
                std::cout << "  FRAME AREA " << r.toString() << std::endl;
            }
            std::cout << "FRAME " << region.getNumRectangles() << " areas, " << juce::String (total, 2) << " ms to paint" << std::endl;
        }
        std::cout << "IDLE " << juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) << " ms" << std::endl;
        if (std::getenv ("RIFF_IDLE_SCROLL") != nullptr)
        {
            // Scrolling the editor: what each step repaints, and what painting it costs
            juce::Image shot (juce::Image::ARGB, main.getWidth(), main.getHeight(), true);
            profile::take (1.0);
            for (const bool vertical : { false, true })
            {
                double total = 0.0;
                juce::int64 px = 0;
                for (int step = 0; step < 30; ++step)
                {
                    lastRects.clear();
                    juceRepaintProbe = [] (juce::Component& c, juce::Rectangle<int> r) { lastRects.emplace_back (&c, r); };
                    if (vertical) main.timeline.scrollY = (step % 2) * 40 + 10;
                    else main.timeline.scrollSeconds += 0.2;
                    main.timeline.viewMoved();
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
                    juceRepaintProbe = nullptr;
                    juce::RectangleList<int> region;
                    for (auto& [c, r] : lastRects)
                        region.add (main.getLocalArea (c, r.toFloat()).getSmallestIntegerContainer());
                    const auto a = juce::Time::getMillisecondCounterHiRes();
                    juce::Graphics g (shot);
                    if (g.reduceClipRegion (region)) main.paintEntireComponent (g, true);
                    total += juce::Time::getMillisecondCounterHiRes() - a;
                    px += (juce::int64) region.getBounds().getWidth() * region.getBounds().getHeight();
                }
                std::cout << (vertical ? "SCROLL V" : "SCROLL H") << " " << juce::String (total / 30.0, 2) << " ms a step, " << (px / 30 / 1000) << " kpx" << std::endl;
                std::map<juce::String, int> who;
                for (auto& [c, r] : lastRects) who[juce::String (typeid (*c).name()) + " " + r.toString()]++;
                for (auto& [n, k] : who) std::cout << "    " << k << "x " << n << std::endl;
                for (auto& [name, e] : profile::take (1.0))
                    std::cout << "    PROFILE " << name << " " << juce::String (e.ms / 30.0, 2) << " ms a step, " << e.calls << " calls" << std::endl;
            }
            {
                juce::Graphics g (shot);
                main.paintEntireComponent (g, true);
                juce::PNGImageFormat png;
                juce::FileOutputStream os (out.getChildFile ("editor-scrolled.png"));
                os.setPosition (0); os.truncate();
                png.writeImageToStream (shot, os);
            }
            {
                // the same, drawn directly (no tiles): to compare
                main.canvas.repaint();
                juce::Image direct (juce::Image::ARGB, main.getWidth(), main.getHeight(), true);
                juce::Graphics g (direct);
                main.paintEntireComponent (g, true);
                juce::PNGImageFormat png;
                juce::FileOutputStream os (out.getChildFile ("editor-direct.png"));
                os.setPosition (0); os.truncate();
                png.writeImageToStream (direct, os);
            }
            for (auto& [name, e] : profile::take (1.0))
                std::cout << "  PROFILE " << name << " " << juce::String (e.ms, 1) << " ms " << e.calls << " calls" << std::endl;
        }
        std::vector<std::pair<juce::String, std::pair<int, juce::int64>>> sorted (counts.begin(), counts.end());
        std::sort (sorted.begin(), sorted.end(), [] (auto& a, auto& b) { return a.second.second > b.second.second; });
        for (auto& [name, v] : sorted)
            std::cout << "  " << v.first << " repaints, " << (v.second / 1000) << " kpx  " << name << std::endl;
        return 0;
    }

    int perfOnly()
    {
        out.createDirectory();
        audioFolder = out.getChildFile ("demo-audio");
        audioFolder.createDirectory();
        MainComponent main (false);
        main.setSize (2560, 1440);
        main.setVisible (true);
        buildDemoProject (main);
        main.showMixer();
        pump (main, 100);
        const auto file = makeAudio ("perf", 20.0, 220.0f, 1.0f, 99);
        auto ms = [] (auto&& f) { const auto t0 = juce::Time::getMillisecondCounterHiRes(); f(); return juce::Time::getMillisecondCounterHiRes() - t0; };
        auto drain = [] { for (int i = 0; i < 20; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (1); };
        juce::Image canvasImage (juce::Image::ARGB, main.getWidth(), main.getHeight(), true);
        const char* plugins[] { "channelEq", "compressor", "studioReverb", "tapeDelay" };
        const auto rounds = juce::jmax (1, juce::SystemStats::getEnvironmentVariable ("RIFF_PERF_ROUNDS", "6").getIntValue());
        for (int round = 0; round < rounds; ++round)
        {
            double addTrack = 0, addPlugins = 0;
            for (int t = 0; t < 8; ++t)
            {
                juce::ValueTree track;
                addTrack += ms ([&] { main.undoManager.beginNewTransaction(); track = model::addTrack (main.project, "P" + juce::String (round * 8 + t), &main.undoManager);
                                      model::addRegion (track, file, 0.0, 20.0, &main.undoManager); drain(); });
                for (auto* type : plugins)
                    addPlugins += ms ([&] { model::addBuiltinInsert (model::chainFor (main.project, track[ids::id].toString()), type, -1, &main.undoManager); drain(); });
            }
            const auto n = model::numTracks (main.project);
            auto anyTrack = main.project.getChild (2);
            const auto fader = ms ([&] { for (int i = 0; i < 20; ++i) { anyTrack.setProperty (ids::volume, 0.5 + 0.01 * i, &main.undoManager); drain(); } }) / 20.0;
            const auto rebuild = ms ([&] { main.player.rebuildNow(); });
            const auto mixerTick = ms ([&] { for (int i = 0; i < 10; ++i) main.mixer.timerCallback(); }) / 10.0;
            const auto mainTick = ms ([&] { for (int i = 0; i < 10; ++i) main.timerCallback(); }) / 10.0;
            const bool cgFull = std::getenv ("RIFF_CG_FULL") != nullptr;
            if (cgFull) { juce::Graphics g (canvasImage); main.paintEntireComponent (g, true); }   // (warm: pictures made)
            if (cgFull) CALLGRIND_START_INSTRUMENTATION;
            const auto paint = ms ([&] { juce::Graphics g (canvasImage); main.paintEntireComponent (g, true); });
            if (cgFull) CALLGRIND_STOP_INSTRUMENTATION;
            // One frame of moving meters: every strip's meter (and its gain reduction) redrawn, as the window would
            auto meterFrame = [&]
            {
                juce::Random rnd (n);
                for (auto* st : main.mixer.strips) { st->pushLevels (rnd.nextFloat(), rnd.nextFloat()); st->pushGainReduction (rnd.nextFloat() * 8.0f); }
                return ms ([&] { juce::Graphics g (canvasImage);
                    for (auto* st : main.mixer.strips)
                        for (juce::Component* c : { (juce::Component*) &st->meter, (juce::Component*) &st->grColumn })
                        {
                            const auto r = main.getLocalArea (c, c->getLocalBounds()).getSmallestIntegerContainer();
                            juce::Graphics::ScopedSaveState ss (g);
                            if (g.reduceClipRegion (r.getIntersection (main.getLocalBounds()))) main.paintEntireComponent (g, true);
                        } });
            };
            // The same frame as the mixer now draws it: one area round all the moving meters
            auto batchedFrame = [&]
            {
                juce::Rectangle<int> all;
                for (auto* st : main.mixer.strips)
                    for (juce::Component* c : { (juce::Component*) &st->meter, (juce::Component*) &st->grColumn })
                        all = all.getUnion (main.getLocalArea (c, c->getLocalBounds()).getSmallestIntegerContainer());
                return ms ([&] { juce::Graphics g (canvasImage); juce::Graphics::ScopedSaveState ss (g);
                                 if (g.reduceClipRegion (all.getIntersection (main.getLocalBounds()))) main.paintEntireComponent (g, true); });
            };
            const auto frameWide = meterFrame();
            const auto batchedWide = batchedFrame();
            main.mixer.narrowButton.setToggleState (true, juce::sendNotification);
            main.mixer.resized();
            { juce::Graphics g (canvasImage); main.paintEntireComponent (g, true); }
            if (! cgFull) CALLGRIND_START_INSTRUMENTATION;
            auto frameNarrow = meterFrame();
            if (! cgFull) CALLGRIND_STOP_INSTRUMENTATION;
            const auto batchedNarrow = batchedFrame();
            std::cout << "           batched meter frame: wide " << juce::String (batchedWide, 2) << " ms   narrow " << juce::String (batchedNarrow, 2) << " ms" << std::endl;
            if (std::getenv ("RIFF_PERF_DETAIL") != nullptr && ! main.mixer.strips.isEmpty())
            {
                // Where a meter's repaint goes: each ancestor's own paint and every component painted in that rect
                auto* st = main.mixer.strips[3];
                const auto r = main.getLocalArea (&st->meter, st->meter.getLocalBounds()).getSmallestIntegerContainer();
                std::function<void (juce::Component&, juce::Graphics&, int)> walk = [&] (juce::Component& c, juce::Graphics& g, int depth)
                {
                    if (! c.isVisible()) return;
                    const auto local = c.getLocalArea (&main, r);
                    if (! c.getLocalBounds().intersects (local)) return;
                    juce::Graphics::ScopedSaveState ss (g);
                    g.reduceClipRegion (local);
                    const auto t0 = juce::Time::getMillisecondCounterHiRes();
                    for (int i = 0; i < 20; ++i) c.paint (g);
                    const auto t = (juce::Time::getMillisecondCounterHiRes() - t0) / 20.0;
                    std::cout << "   DETAIL " << juce::String::repeatedString (" ", depth) << typeid (c).name() << " " << c.getComponentID()
                              << " opaque=" << c.isOpaque() << " own paint " << juce::String (t, 3) << " ms" << std::endl;
                    for (auto* child : c.getChildren())
                    {
                        juce::Graphics::ScopedSaveState s2 (g);
                        g.setOrigin (child->getPosition());
                        walk (*child, g, depth + 1);
                    }
                };
                juce::Graphics g (canvasImage);
                walk (main, g, 0);
                for (auto* comp : { (juce::Component*) &main, (juce::Component*) &main.mixer, (juce::Component*) st })
                {
                    const auto local = comp->getLocalArea (&main, r);
                    const auto t0 = juce::Time::getMillisecondCounterHiRes();
                    for (int i = 0; i < 20; ++i)
                    {
                        juce::Graphics g2 (canvasImage);
                        g2.reduceClipRegion (local);
                        comp->paintEntireComponent (g2, true);
                    }
                    std::cout << "   ENTIRE " << typeid (*comp).name() << " " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 20.0, 3) << " ms" << std::endl;
                    const auto t1 = juce::Time::getMillisecondCounterHiRes();
                    for (int i = 0; i < 20; ++i) { juce::Graphics g2 (canvasImage); g2.reduceClipRegion (local); comp->paintOverChildren (g2); }
                    std::cout << "   OVER " << typeid (*comp).name() << " " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t1) / 20.0, 3) << " ms" << std::endl;
                }
            }
            for (int rep = juce::SystemStats::getEnvironmentVariable ("RIFF_PERF_NARROW_REPEAT", "0").getIntValue(); --rep >= 0;)
                frameNarrow = meterFrame();
            main.mixer.narrowButton.setToggleState (false, juce::sendNotification);
            main.mixer.resized();
            // Resizing: the window a little narrower and back, the mixer pane taller and back (each laid out and painted)
            const auto resize = ms ([&]
            {
                for (int w : { main.getWidth() - 120, main.getWidth() })
                {
                    main.setSize (w, main.getHeight());
                    juce::Graphics g (canvasImage);
                    main.paintEntireComponent (g, true);
                }
            }) / 2.0;
            const auto paneResize = ms ([&]
            {
                for (int h : { 700, 600 })
                {
                    main.mixerPaneHeight = h;
                    main.resized();
                    juce::Graphics g (canvasImage);
                    main.paintEntireComponent (g, true);
                }
            }) / 2.0;
            // The editor: scrolling the tracks area (each step painted)
            const auto scroll = ms ([&]
            {
                for (int i = 0; i < 10; ++i)
                {
                    main.timeline.scrollSeconds = i * 0.7;
                    main.canvas.repaint();
                    juce::Graphics g (canvasImage);
                    const auto r = main.getLocalArea (&main.canvas, main.canvas.getLocalBounds());
                    juce::Graphics::ScopedSaveState ss (g);
                    if (g.reduceClipRegion (r)) main.paintEntireComponent (g, true);
                }
            }) / 10.0;
            main.timeline.scrollSeconds = 0.0;
            std::printf ("           window resize %6.1f ms   mixer pane resize %6.1f ms   tracks scroll step %6.1f ms\n", resize, paneResize, scroll);
            std::printf ("           meter frame (every strip moving): wide %6.2f ms   narrow %6.2f ms\n", frameWide, frameNarrow);
            std::printf ("tracks %3d  add track %7.1f ms  add plugin %7.1f ms  fader move %7.1f ms  graph rebuild %7.1f ms  mixer tick %6.2f ms  main tick %6.2f ms  full paint %7.1f ms\n",
                         n, addTrack / 8.0, addPlugins / 32.0, fader, rebuild, mixerTick, mainTick, paint);
            std::fflush (stdout);
        }
        return 0;
    }

    /** Input FX on a strip, its window, Console mode and the Analog Console (Liquid Glass). */
    /** The studio instruments' windows: each kind's face, and its MIX tab. */
    int studioOnly()
    {
        out.createDirectory();
        if (juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_SKIN", {}) == "glasslight")
        {
            theme::Settings t;
            t.skin = theme::Skin::glassLight;
            theme::set (t);
        }
        MainComponent main (false);
        main.setSize (1440, 920);
        for (const auto& kind : studio::kinds())
        {
            auto track = model::addTrack (main.project, studio::displayName (kind), nullptr, -1, model::instrumentKind);
            track.setProperty (ids::instrument, studiostate::prefix + kind, nullptr);
            auto tree = studiostate::getOrCreate (track, nullptr);
            juce::ignoreUnused (tree);
            main.player.rebuildNow();
            const auto id = track[ids::id].toString();
            StudioPanel::Host host;
            host.instrument = [&main, id] { return main.rack.getStudio (id); };
            StudioWindow window (main.project, track, main.undoManager, host);
            auto& panel = window.getPanel();
            pump (main, 300);
            save (window, "studio-" + kind + ".png");
            panel.showPage (1);
            pump (main, 200);
            save (window, "studio-" + kind + "-mix.png");
            if (kind == "beatpad")
            {
                panel.showPage (0);
                // its step page
                juce::ignoreUnused (panel);
            }
        }
        return 0;
    }

    /** The Windows window: the menus along its top (as the Mac's menu bar), over the arrange and mixer. */
    /** The New Project window (Create and Recent) and Delete Unused Audio, made from demo files. */
    int newProjectOnly()
    {
        out.createDirectory();
        MainComponent main (false);
        theme::Settings t;
        t.skin = juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_LIGHT", {}).isNotEmpty() ? theme::Skin::glassLight : theme::Skin::glassDark;
        main.applyTheme (t);
        const auto suffix = juce::String (t.skin == theme::Skin::glassLight ? "-light" : "-dark");

        auto dir = out.getChildFile ("demo-projects");
        dir.deleteRecursively();
        dir.createDirectory();
        juce::Array<juce::File> recent;
        struct R { const char* name; const char* starter; double rate; int bits; double tempo; int key; bool minor; };
        for (const auto& r : { R { "Summer Single v3", "beat", 48000, 32, 96, 9, true }, R { "Podcast Ep 14", "podcast", 48000, 24, 120, 0, false },
                               R { "Beat Tape 07", "electronic", 44100, 24, 140, 6, true }, R { "Choir Live", "band", 96000, 32, 72, 2, false },
                               R { "Mix Revision Final", "mixing", 48000, 64, 124, 7, false } })
        {
            auto p = starters::build (r.starter, r.name);
            p.setProperty (ids::projectSampleRate, r.rate, nullptr);
            p.setProperty (ids::projectBitDepth, r.bits, nullptr);
            p.setProperty (ids::tempo, r.tempo, nullptr);
            p.setProperty (ids::keyRoot, r.key, nullptr);
            p.setProperty (ids::keyMinor, r.minor, nullptr);
            const auto f = dir.getChildFile (juce::String (r.name) + model::fileExtension);
            juce::String error;
            model::save (p, f, error);
            recent.add (f);
        }
        ProjectDashboard::Settings s;
        s.folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Audio Tech Pro").getChildFile ("Projects");
        s.name = "Untitled 1";
        ProjectDashboard dash (s, { "Built-in Output", "Studio Interface 18i20" }, recent, dir.getChildFile ("Templates"), true, {});
        dash.setSize (1120, 700);
        pump (main, 100);
        save (dash, "new-project" + suffix + ".png");
        dash.showRecent (true);
        save (dash, "new-project-recent" + suffix + ".png");

        // Delete Unused Audio: a project using two of the files, an alternative using another
        audioFolder = dir.getChildFile ("Audio Files");
        audioFolder.createDirectory();
        auto used1 = makeAudio ("Vocal Lead#01", 3.0, 220.0f, 0.6f, 1);
        auto used2 = makeAudio ("Gtr DI#02", 3.0, 110.0f, 0.5f, 2);
        makeAudio ("Vocal Lead#03", 2.0, 230.0f, 0.7f, 3);
        makeAudio ("Vocal Lead#04", 6.0, 240.0f, 0.5f, 4);
        makeAudio ("Gtr DI#01", 5.0, 120.0f, 0.4f, 5);
        auto kept = makeAudio ("Room Tone", 4.0, 60.0f, 0.2f, 6);
        makeAudio ("Imported Loop 05", 1.5, 330.0f, 0.9f, 7);
        for (const auto& [sub, name] : { std::pair { "Freeze Files", "Pad Freeze" }, std::pair { "Stretched", "Bass x1.0500" } })
        {
            const auto from = makeAudio (name, 4.0, 90.0f, 0.5f, 8);
            audioFolder.getChildFile (sub).createDirectory();
            from.moveFileTo (audioFolder.getChildFile (sub).getChildFile (from.getFileName()));
        }
        auto project = model::createProject ("Summer Single v3");
        auto track = model::addTrack (project, "Vocal", nullptr);
        model::addRegion (track, used1, 0.0, 3.0, nullptr);
        model::addRegion (model::addTrack (project, "Guitar", nullptr), used2, 0.0, 3.0, nullptr);
        auto alternative = project.createCopy();
        model::addRegion (model::addTrack (alternative, "Room", nullptr), kept, 0.0, 4.0, nullptr);
        auto items = unusedaudio::find (project, audioFolder, { { "the alternative \"Mix B\"", alternative } }, main.engine.getFormatManager());
        UnusedAudioPanel panel (std::move (items), "Summer Single v3", audioFolder, main.engine.getFormatManager(), true, {});
        pump (main, 100);
        save (panel, "unused-audio" + suffix + ".png");
        return 0;
    }

    int windowsMenuOnly()
    {
        out.createDirectory();
        audioFolder = out.getChildFile ("demo-audio");
        audioFolder.createDirectory();
        MainComponent main (false);
        buildDemoProject (main);
        theme::Settings t;
        t.skin = juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_LIGHT", {}).isNotEmpty() ? theme::Skin::glassLight : theme::Skin::glassDark;
        main.applyTheme (t);
        struct Window final : juce::Component
        {
            juce::MenuBarComponent bar;
            juce::Component* content = nullptr;
            void resized() override { bar.setBounds (0, 0, getWidth(), 28); if (content) content->setBounds (0, 28, getWidth(), getHeight() - 28); }
        } window;
        window.bar.setModel (&main);
        window.content = &main;
        window.addAndMakeVisible (window.bar);
        window.addAndMakeVisible (main);
        window.setSize (1440, 948);
        main.showMixer();
        pump (main, 400);
        save (window, "windows-menu.png");
        return 0;
    }

    int consolesOnly()
    {
        out.createDirectory();
        audioFolder = out.getChildFile ("demo-audio");
        audioFolder.createDirectory();
        MainComponent main (false);
        main.setSize (1440, 920);
        buildDemoProject (main);
        theme::Settings t;
        t.skin = juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_LIGHT", {}).isNotEmpty() ? theme::Skin::glassLight : theme::Skin::glassDark;
        if (const auto k = juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_KNOBS", {}); k.isNotEmpty())
            t.knobStyle = k.getIntValue();
        if (const auto f = juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_FADER", {}); f.isNotEmpty())
            t.faderStyle = f.getIntValue();
        if (juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_SKIN", {}) == "slate")
            t = theme::slateSettings();
        main.applyTheme (t);
        // Input FX on the first track (the 737, then the 76), inserts on a few others
        juce::Array<juce::ValueTree> tracks;
        for (const auto& c : main.project)
            if (c.hasType (ids::TRACK))
                tracks.add (c);
        if (tracks.size() > 2)
        {
            auto input = model::chainFor (main.project, model::inputOwner (tracks[0][ids::id].toString()));
            model::addBuiltinInsert (input, "classicTube", 0, nullptr);
            model::addBuiltinInsert (input, "classicFet", 1, nullptr);
            tracks[0].setProperty (ids::inputFxUltra, true, nullptr);
            model::addBuiltinInsert (model::chainFor (main.project, tracks[0][ids::id].toString()), "classicOpto", 0, nullptr);
            model::addBuiltinInsert (model::chainFor (main.project, tracks[1][ids::id].toString()), "consoleEq", 0, nullptr);
            model::addBuiltinInsert (model::chainFor (main.project, tracks[1][ids::id].toString()), "classicPunch", 1, nullptr);
            tracks[1].setProperty (ids::consoleHF, 4.0, nullptr);
            tracks[1].setProperty (ids::consoleDynamics, 5.0, nullptr);
        }
        // a multi-output channel from the instrument track (its outputs 3-4)
        for (const auto& t : tracks)
            if (model::isInstrumentTrack (t))
            {
                model::addMultiOutput (main.project, t, 1, t[ids::name].toString() + " Out 3-4", nullptr);
                break;
            }
        main.player.rebuildNow();
        main.showMixer();
        main.mixer.relayoutStrips();
        pump (main, 400);
        save (main, "consoles-mixer.png");
        if (tracks.isEmpty())
            return 1;
        {
            InputFxPanel panel (main.consoleHost, main.project, tracks[0]);
            panel.setSize (1000, 560);
            pump (main, 300);
            save (panel, "consoles-inputfx.png");
        }
        {
            ConsoleView view (main.consoleHost, main.project);
            view.setSize (1600, 1100);
            pump (main, 400);
            save (view, "consoles-console.png");
        }
        {
            AnalogConsole analog (main.consoleHost, main.project);
            analog.setSize (1600, 1560);
            pump (main, 400);
            save (analog, "consoles-analog.png");
        }
        {
            // narrow, the first channel in the left zone, two channels selected
            main.project.setProperty ("analogNarrow", true, nullptr);
            main.mixer.setZone ({ tracks[0] }, "left");
            main.consoleHost.selectTrack (tracks[1][ids::id].toString(), {});
            main.consoleHost.selectTrack (tracks[2][ids::id].toString(), juce::ModifierKeys (juce::ModifierKeys::commandModifier));
            AnalogConsole analog (main.consoleHost, main.project);
            analog.setSize (1300, 1200);
            pump (main, 400);
            save (analog, "consoles-analog-narrow.png");
        }
        return 0;
    }

    int mixerOnly()
    {
        out.createDirectory();
        audioFolder = out.getChildFile ("demo-audio");
        audioFolder.createDirectory();
        MainComponent main (false);
        main.setSize (1440, juce::jmax (920, juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_HEIGHT", "920").getIntValue()));
        buildDemoProject (main);
        main.project.setProperty ("mixerBusComp", true, nullptr);
        main.project.setProperty ("busCompOn", true, nullptr);
        main.project.setProperty ("busCompColor", true, nullptr);
        main.project.setProperty ("masterTapeOn", true, nullptr);
        if (auto t0 = main.project.getChild (0); t0.isValid())
        {
            t0.setProperty ("tapeOn", true, nullptr);
            t0.setProperty ("tapeDrive", 60.0, nullptr);
        }
        if (auto t1 = main.project.getChild (1); t1.isValid())
        {
            t1.setProperty ("preOn", true, nullptr);
            t1.setProperty ("preGain", 18.0, nullptr);
        }
        if (const auto side = juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_ZONES", {}); side.isNotEmpty())
            main.project.setProperty ("mixerBusZone", side, nullptr);
        main.player.rebuildNow();
        main.showMixer();
        if (const auto only = juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_SKIN", {}); only.isNotEmpty())
        {
            // Just one skin: its mixer, then its arrange window (neon, glass, glasslight)
            theme::Settings t;
            if (only == "neon") { t.skin = theme::Skin::neon; t.levelMeters = 1; t.gridStyle = 3; }
            if (only == "glasslight") t.skin = theme::Skin::glassLight;
            if (only == "slate") t = theme::slateSettings();
            main.applyTheme (t);
            main.mixer.relayoutStrips();
            pump (main, 300);
            save (main, only + "-mixer.png");
            main.closeMixer();
            pump (main, 200);
            save (main, only + "-arrange.png");
            return 0;
        }
        // The interface's preamps, from a real captured state (Tests/data/ucnet), with 48 V on input 1 and 32 dB of gain
        if (juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_PREAMP", {}).isNotEmpty())
        {
            juce::MemoryBlock rx;
            juce::File (juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_PREAMP", {})).loadFileAsData (rx);
            ucnet::Decoder d;
            for (const auto& m : d.feed (rx.getData(), rx.getSize()))
                if (m.code == "ZM")
                {
                    auto tree = ucnet::parseState (m);
                    if (auto* ch1 = tree["children"]["line"]["children"]["ch1"]["values"].getDynamicObject())
                    {
                        ch1->setProperty ("48v", 1.0);
                        ch1->setProperty ("preampgain", 32.0 / 75.0);
                    }
                    main.interfaceControl.preview (tree);
                }
            pump (main, 100);
        }
        main.mixer.relayoutStrips();
        for (int i = 0; i < 20; ++i)
        {
            main.mixer.setMasterLevels (0.7f, 0.6f);
            pump (main, 15);
        }
        // (levels on the meters, as while playing)
        float level = 0.9f;
        for (auto* st : main.mixer.strips)
        {
            st->pushLevels (level, level * 0.7f);
            for (int k = 0; k < 6; ++k)
                st->pushLevels (level * 0.3f, level * 0.2f);   // falling back: the held peaks show above
            st->pushGainReduction (level * 12.0f);
            level *= 0.7f;
        }
        pump (main, 30);
        save (main, "mixer-only.png");
        main.mixer.narrowButton.setToggleState (true, juce::sendNotification);
        main.mixer.resized();
        for (auto* st : main.mixer.strips) st->pushLevels (0.6f, 0.4f);
        pump (main, 30);
        save (main, "mixer-narrow.png");
        return 0;
    }

    int run()
    {
        out.createDirectory();
        audioFolder = out.getChildFile ("demo-audio");
        audioFolder.createDirectory();

        MainComponent main (false);
        main.setSize (1440, 920);
        buildDemoProject (main);
        main.player.rebuildNow();
        main.fileCache.waitUntilIdle (60000);   // audio decodes in the background
        main.player.rebuildNow();

        // Play a second of the song so the meters and the compressor's needle move.
        main.engine.setPlayheadSeconds (8.0);
        main.engine.play();
        juce::AudioBuffer<float> buffer (2, 512);
        for (int i = 0; i < 90; ++i)
        {
            main.engine.render (nullptr, 0, buffer.getArrayOfWritePointers(), 2, 512);
            if (i % 9 == 0)
                pump (main, 20);
        }

        // Waveforms start loading the first time they're painted, on a background thread.
        main.createComponentSnapshot (main.getLocalBounds());
        pump (main, 2500);
        pump (main, 200);
        save (main, "arrange.png");
        layout (main, "arrange", { { "File menu", &main.fileButton }, { "Undo and Redo", &main.undoButton }, { "Add tracks", &main.addTrackButton },
                                   { "Audio settings", &main.settingsButton }, { "Go to start", &main.rewindButton }, { "Stop", &main.stopButton },
                                   { "Play", &main.playButton }, { "Record", &main.recordButton }, { "Cycle (loop)", &main.cycleButton },
                                   { "Count-in", &main.countInButton }, { "Metronome", &main.clickButton }, { "Punch in/out", &main.punchButton },
                                   { "Bypass all (compare)", &main.compareButton }, { "Position (bars and beats)", &main.positionLabel },
                                   { "Tempo", &main.tempoLabel }, { "Time signature and key", &main.signatureLabel },
                                   { "Mixer", &main.mixerButton }, { "Editor (piano roll)", &main.editorButton }, { "Library", &main.libraryButton },
                                   { "Smart Controls", &main.smartButton }, { "Quick Help", &main.helpButton }, { "Loops", &main.loopsButton },
                                   { "Generate (drummer, bass, keys)", &main.generateButton }, { "Screen recording", &main.screenButton },
                                   { "Claude assistant", &main.claudeButton }, { "Tool menu", &main.toolBox }, { "Snap", &main.snapBox },
                                   { "Track headers", &main.headers }, { "Tracks area (regions)", &main.canvas },
                                   { "Input and output meters", &main.inputMeter }, { "Master volume", &main.masterSlider } });

        if (juce::SystemStats::getEnvironmentVariable ("RIFF_BENCH", {}).isNotEmpty())
            return bench (main);

        main.showMixer();
        pump (main, 200);
        save (main, "mixer.png");
        layout (main, "mixer", { { "A channel strip", findById (main.mixer, "strip0") }, { "Mixer button", &main.mixerButton } });
        main.mixer.narrowButton.setToggleState (true, juce::sendNotificationSync);
        pump (main, 100);
        save (main, "mixer-narrow.png");
        main.mixer.narrowButton.setToggleState (false, juce::sendNotificationSync);
        main.showMixer();
        pump (main, 50);
        main.mixer.narrowButton.setToggleState (false, juce::sendNotificationSync);
        pump (main, 50);
        if (auto* firstStrip = findById (main.mixer, "strip0"))
            save (*firstStrip, "strip.png", 3.0f);

        // Console mode, as it looks on a computer with UA's bus compressor installed.
        {
            juce::PluginDescription d;
            d.name = "UADx SSL G Bus Compressor";
            d.manufacturerName = "Universal Audio";
            d.pluginFormatName = "AudioUnit";
            auto& console = main.mixer.getConsolePanel();
            console.setCandidates ({ d });
            console.showFaceForTesting = true;   // (as when the plugin's chosen: with Built-in, the built-in knobs show)
            juce::PluginDescription strip;
            strip.name = "UADx SSL 4000 E Channel Strip";
            strip.manufacturerName = "Universal Audio";
            strip.pluginFormatName = "AudioUnit";
            main.mixer.setStripCandidates ({ strip });
            main.mixer.resized();
            // Names and ranges as UA's plugin reports them
            console.showPreview ({ 0.62f, 1.0f, 0.4f, 0.75f, 0.0f, 0.5f, 0.35f }, 4.0f, 0.7f, true,
                                 { juce::StringArray { "Thresh", "-15.0", "15.0" }, juce::StringArray { "Mix", "0%", "100%" },
                                   juce::StringArray { "Attack", "0.1", "30" }, juce::StringArray { "Release", "0.1", "Auto" },
                                   juce::StringArray { "SC Filter", "Off", "500" }, juce::StringArray { "Ratio", "2:1", "10:1" },
                                   juce::StringArray { "Make Up", "0.0", "15.0" } });
            pump (main, 200);
            save (main, "mixer-console.png");
            save (console, "console-panel.png", 2.0f);
            console.setCandidates ({});
            console.showFaceForTesting = false;
            main.mixer.setStripCandidates ({});
            main.mixer.resized();
        }

        main.closeMixer();
        for (const auto& track : main.project)
            for (const auto& region : track)
                if (model::isMidiRegion (region))
                {
                    main.openPianoRoll (region);
                    break;
                }
        pump (main, 200);
        save (main, "pianoroll.png");
        {
            auto& r = main.pianoRoll;
            std::vector<std::pair<juce::String, juce::Component*>> parts { { "View: Piano Roll, Score, Step Editor", &r.viewBox }, { "Step input", &r.stepButton },
                { "Quantize", &r.quantizeButton }, { "Quantize grid", &r.gridBox }, { "Quantize strength", &r.strengthBox }, { "Lane under the notes", &r.laneBox },
                { "Scale quantize", &r.scaleButton }, { "MIDI Transform", &r.transformButton }, { "Stamp (chords)", &r.stampBox }, { "Snap", &r.snapBox },
                { "Scale highlight", &r.scaleHighlightButton }, { "Ghost notes", &r.ghostButton }, { "Tools menu", &r.toolsButton } };
            for (int t = 0; t < r.toolButtons.size(); ++t)
                parts.push_back ({ "Tool: " + r.toolButtons[t]->getName(), r.toolButtons[t] });
            layout (main, "pianoroll", parts);
        }
        {
            // FL Studio-style tools: the scale shaded, the other regions as ghosts, a muted note, the Paint tool
            auto& roll = main.pianoRoll;
            roll.scaleHighlightButton.setToggleState (true, juce::sendNotification);
            roll.ghostButton.setToggleState (true, juce::sendNotification);
            for (const auto& n : roll.region)
                if (n.hasType (ids::NOTE))
                {
                    notetools::setMuted ({ n }, true, nullptr);
                    break;
                }
            roll.setTool (PianoRoll::Tool::paint);
            pump (main, 150);
            save (roll, "pianoroll-tools.png");
            {
                // The tool icons up close, and the tool menu that T opens
                save (roll, "pianoroll-toolbar.png", 2.0f);
                notetoolicons::Chooser chooser ((int) PianoRoll::Tool::paint, [] (int) {}, [] {});
                save (chooser, "pianoroll-toolmenu.png", 2.0f);
            }
            out.getChildFile ("pianoroll-keys.txt").replaceWithText (roll.shortcutsText());
            {
                // The FL keys reach the tools: Option-F flams the notes (one undoable step)
                const auto before = roll.region.getNumChildren();
                roll.keyPressed (juce::KeyPress ('f', juce::ModifierKeys::altModifier, 0));
                std::cout << "Alt+F flam: " << before << " -> " << roll.region.getNumChildren() << " children" << std::endl;
                main.undoManager.undo();
            }
            for (const auto& n : roll.region)
                if (n.hasType (ids::NOTE))
                    notetools::setMuted ({ n }, false, nullptr);
            roll.setTool (PianoRoll::Tool::draw);
            roll.scaleHighlightButton.setToggleState (false, juce::sendNotification);
            roll.ghostButton.setToggleState (false, juce::sendNotification);
        }
        main.pianoRoll.viewBox.setSelectedId (2);
        pump (main, 150);
        save (main.pianoRoll, "score.png");
        main.pianoRoll.viewBox.setSelectedId (3);
        pump (main, 150);
        save (main.pianoRoll, "step-editor.png");
        main.pianoRoll.viewBox.setSelectedId (1);
        {
            auto drummer = generator::player::addPlayerTrack (main.project, "drums", 0.0, 4, nullptr);
            main.openPianoRoll (drummer.getChild (0));
            pump (main, 200);
            save (main.pianoRoll, "drummer.png");
            main.closePianoRoll();
            main.project.removeChild (drummer, nullptr);
        }
        main.closePianoRoll();

        {
            auto track = main.project.getChild (1);
            track.setProperty (ids::consoleHF, 4.0, nullptr);
            track.setProperty (ids::consoleLMF, -5.0, nullptr);
            track.setProperty (ids::consoleLMFFreq, 300.0, nullptr);
            track.setProperty (ids::consoleHPF, 80.0, nullptr);
            track.setProperty (ids::consoleDynamics, 4.0, nullptr);
            // The analyzer fed a made-up mix: falling noise and a few tones.
            auto phase = std::make_shared<double> (0.0);
            auto noise = std::make_shared<juce::Random> (3);
            auto lp = std::make_shared<float> (0.0f);
            ConsoleStripWindow panel (track, main.undoManager, [phase, noise, lp] (float* dest, int max)
            {
                const int n = juce::jmin (max, 1600);
                for (int i = 0; i < n; ++i)
                {
                    *lp += 0.08f * (noise->nextFloat() * 2.0f - 1.0f - *lp);
                    *phase += 1.0;
                    dest[i] = 0.5f * *lp + 0.05f * (noise->nextFloat() - 0.5f)
                              + 0.25f * (float) std::sin (*phase * 2.0 * juce::MathConstants<double>::pi * 110.0 / 48000.0)
                              + 0.08f * (float) std::sin (*phase * 2.0 * juce::MathConstants<double>::pi * 2500.0 / 48000.0);
                }
                return n;
            }, [] { return 48000.0; }, [] { return std::array<float, 5> { 0.55f, 0.42f, 7.5f, 4.0f, 3.5f }; });
            for (int i = 0; i < 20; ++i)
                pump (main, 40);
            save (panel, "strip-window.png");

            AudioEditorPanel editor (track.getChild (0), main.undoManager, main.engine.getFormatManager(), juce::File::getSpecialLocation (juce::File::tempDirectory));
            pump (main, 400);
            save (editor, "audio-editor.png");
            editor.flexTimeButton.setToggleState (true, juce::sendNotificationSync);
            if (editor.markers.size() > 2)
            {
                editor.dragMarker = 1;
                editor.dragTo = editor.markerLimits (1).second - 0.02;
            }
            pump (main, 50);
            save (editor, "audio-editor-flex-time.png");
            editor.dragMarker = -1;

            {
                // The pitch editor on a sung-like line (vibrato, drifting notes, a slide), one note moved and straightened
                const auto wavFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("riff-pitch-voice.wav");
                {
                    constexpr double rate = 48000.0;
                    juce::AudioBuffer<float> voice (1, (int) (4.0 * rate));
                    voice.clear();
                    struct N { double from, to, midi, vib, drift; };
                    const N line[] { { 0.10, 0.60, 57.2, 0.25, 0.0 }, { 0.70, 1.20, 60.0, 0.35, -0.3 }, { 1.30, 2.10, 64.3, 0.5, 0.0 },
                                     { 2.20, 2.60, 62.0, 0.2, 0.2 }, { 2.70, 3.60, 59.8, 0.6, -0.2 } };
                    double phase = 0.0;
                    for (int i = 0; i < voice.getNumSamples(); ++i)
                    {
                        const auto t = i / rate;
                        for (const auto& n : line)
                            if (t >= n.from && t < n.to)
                            {
                                const auto k = (t - n.from) / (n.to - n.from);
                                const auto midi = n.midi + n.drift * k + n.vib * std::sin (juce::MathConstants<double>::twoPi * 5.2 * t) * std::min (1.0, k * 3.0);
                                phase += juce::MathConstants<double>::twoPi * 440.0 * std::pow (2.0, (midi - 69.0) / 12.0) / rate;
                                const auto env = std::min (1.0, (t - n.from) / 0.03) * std::min (1.0, (n.to - t) / 0.05) * (0.6 + 0.4 * std::sin (3.1 * k));
                                voice.setSample (0, i, (float) (env * (0.3 * std::sin (phase) + 0.15 * std::sin (2.0 * phase) + 0.07 * std::sin (3.0 * phase))));
                            }
                    }
                    wavFile.deleteFile();
                    std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::FileOutputStream> (wavFile);
                    juce::WavAudioFormat wav;
                    auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (1).withBitsPerSample (24));
                    writer->writeFromAudioSampleBuffer (voice, 0, voice.getNumSamples());
                }
                auto vocal = model::addTrack (main.project, "Vocal", nullptr);
                auto take = model::addRegion (vocal, wavFile, 0.0, 4.0, nullptr);
                PitchEditor pitch (take, main.undoManager, main.engine.getFormatManager(), juce::File::getSpecialLocation (juce::File::tempDirectory));
                pitch.setSize (1200, 560);
                pitch.analyseNow();
                std::cout << "pitch editor notes: " << pitch.analysis.notes.size() << std::endl;
                if (pitch.analysis.notes.size() >= 3)
                {
                    pitch.edits[2].drift = 1.0;
                    pitch.edits[0].shift = std::round (pitch.analysis.notes[0].centre) - pitch.analysis.notes[0].centre;
                    pitch.selected = { 1 };
                    pitch.edits[1].shift = 2.0;
                    pitch.edits[1].gain = -4.0;
                    pitch.commit ("Snapshot");
                    pitch.refreshInspector();
                    pitch.hoverNote = 1;   // (its hot spots shown)
                }
                pump (main, 50);
                save (pitch, "pitch-editor.png");

                // Docked under the tracks (Logic's Audio Track Editor), the transport above, a change made live
                main.openAudioEditor (take);
                main.audioPane->showFlexPitch (true);
                if (auto* docked = main.audioPane->pitchEditor.get())
                {
                    docked->analyseNow();
                    if (docked->analysis.notes.size() >= 4)
                    {
                        docked->edits[3].shift = -1.0;
                        docked->commit ("Snapshot live");
                        std::cout << "live pitch file: " << juce::File (take[ids::file].toString()).getFileName()
                                  << " in memory: " << (int) (docked->live != nullptr) << std::endl;
                    }
                }
                main.engine.setPlayheadSeconds (1.5);
                pump (main, 120);
                save (main, "pitch-editor-docked.png");
                main.closeAudioEditor();
                main.project.removeChild (vocal, nullptr);
            }

            // The stock effects' windows: an EQ with its curve, the compressor's circuits, a synced delay
            {
                auto fxTrack = model::addTrack (main.project, "FX", nullptr);
                auto chain = model::chainFor (main.project, fxTrack[ids::id].toString());
                auto eq = model::addBuiltinInsert (chain, "channelEq", -1, nullptr);
                eq.setProperty ("hpFreq", 60.0f, nullptr);
                eq.setProperty ("p1Gain", -4.0f, nullptr);
                eq.setProperty ("p2Freq", 2500.0f, nullptr);
                eq.setProperty ("p2Gain", 5.0f, nullptr);
                eq.setProperty ("p2Q", 1.6f, nullptr);
                eq.setProperty ("hsGain", 3.0f, nullptr);
                for (const auto* type : { "channelEq", "studioComp", "stereoDelay", "tubeEq", "studioReverb", "phaser", "overdrive", "autoFilter", "noiseGate", "stepFilter", "guitarAmp", "pitchCorrection", "vocoder", "delayDesigner", "linearEq", "subBass" })
                {
                    auto insert = juce::String (type) == "channelEq" ? eq : model::addBuiltinInsert (chain, type, -1, nullptr);
                    EffectPanel panel (insert, main.undoManager);
                    panel.resized();
                    save (panel, juce::String ("fx-") + type + ".png");
                }
                main.project.removeChild (fxTrack, nullptr);
            }

            main.timeline.selectOnly (track[ids::id].toString());
            main.toggleSmartControls();
            pump (main, 200);
            save (main, "smart-controls.png");
            main.toggleSmartControls();
        }

        {
            KeyCommandsPanel panel (*main.commandManager.getKeyMappings(), "Logic Pro", {});
            panel.setSize (620, 640);
            pump (main, 100);
            save (panel, "keycommands.png");
            panel.search.setText ("split", true);
            pump (main, 50);
            save (panel, "keycommands-search.png");
        }

        // The MIDI generator: its window, and a Hip-Hop take in a fresh project.
        {
            GeneratorPanel panel (main.generatorSettings, true, {});
            pump (main, 100);
            save (panel, "generator.png");

            main.engine.stop();
            main.setProject (model::createProject(), {});
            pump (main, 200);
            GeneratorPanel::Request request;
            request.settings.genre = 0;
            request.settings.root = 9;
            request.settings.seed = 11;
            main.generateMidi (request);
            main.player.rebuildNow();
            main.engine.setPlayheadSeconds (0.0);
            main.engine.play();
            juce::AudioBuffer<float> buffer (2, 512);
            float peak = 0.0f;
            for (int i = 0; i < 200; ++i)
            {
                main.engine.render (nullptr, 0, buffer.getArrayOfWritePointers(), 2, 512);
                peak = juce::jmax (peak, buffer.getMagnitude (0, 512));
            }
            std::cout << "generated playback peak " << peak << std::endl;
            main.engine.stop();
            pump (main, 300);
            save (main, "generated.png");

            for (const auto& track : main.project)
                if (track[ids::name].toString().endsWith ("Drums"))
                    for (const auto& region : track)
                        if (model::isMidiRegion (region))
                            main.openPianoRoll (region);
            pump (main, 200);
            save (main, "generated-drums.png");
            main.closePianoRoll();

            for (const auto& track : main.project)
                if (track[ids::name].toString().endsWith ("Melody"))
                    for (const auto& region : track)
                        if (model::isMidiRegion (region))
                            main.openPianoRoll (region);
            pump (main, 200);
            save (main, "generated-melody.png");
            main.closePianoRoll();

            // Resized tracks, and one selection shared with the mixer.
            main.project.getChild (0).setProperty (ids::height, 140, nullptr);
            main.project.getChild (1).setProperty (ids::height, 40, nullptr);
            main.selectTrackFromMixer (main.project.getChild (2)[ids::id].toString());
            main.showMixer();
            pump (main, 300);
            save (main, "tracks-resized-mixer.png");
            main.closeMixer();
            pump (main, 200);
            save (main, "tracks-resized.png");

            // Several selected, the Inspector, a hidden track, a new colour.
            main.timeline.selectOnly (main.project.getChild (0)[ids::id].toString());
            main.timeline.extendTrackSelection (main.project.getChild (2)[ids::id].toString());
            main.timeline.changed();
            main.project.getChild (3).setProperty (ids::colour, model::trackPalette()[13].toString(), nullptr);
            main.project.getChild (1).setProperty (ids::hidden, true, nullptr);
            main.timeline.changed();
            main.timeline.selectedRegionId = main.project.getChild (2).getChild (0)[ids::id].toString();
            main.timeline.changed();
            main.toggleInspector();
            pump (main, 300);
            save (main, "inspector-multiselect.png");
            main.inspector.boxesWanted = 0;   // dragged all the way up: the strips take the height
            main.inspector.resized();
            pump (main, 100);
            save (main, "inspector-wide.png");
            main.inspector.boxesWanted = -1;
            main.project.getChild (1).setProperty (ids::hidden, false, nullptr);

            // An audio track with no region selected: Audio Defaults, the Toolbar row and Quick Help.
            {
                auto audio = model::addTrack (main.project, "Vocal", nullptr);
                audio.setProperty (ids::flexMode, "polyphonic", nullptr);
                main.timeline.selectOnly (audio[ids::id].toString());
                main.timeline.selectedRegionId = {};
                main.timeline.changed();
                main.commandManager.invokeDirectly (commands::toggleToolbar, false);
                main.commandManager.invokeDirectly (commands::toggleQuickHelp, false);
                main.quickHelpBox.setText ("Snap\nWhere regions land when you move them (Smart follows the zoom).", juce::dontSendNotification);
                pump (main, 200);
                main.quickHelpBox.setText ("Snap\nWhere regions land when you move them (Smart follows the zoom).", juce::dontSendNotification);
                save (main, "inspector-audio-defaults.png");
                main.commandManager.invokeDirectly (commands::toggleQuickHelp, false);
                main.commandManager.invokeDirectly (commands::toggleToolbar, false);
                main.project.removeChild (audio, nullptr);
                main.timeline.changed();
            }
            main.toggleInspector();

            // Several regions selected, one muted, the Scissors tool and No Overlap.
            main.timeline.selectRegions ({ main.project.getChild (0).getChild (0)[ids::id].toString(),
                                           main.project.getChild (2).getChild (0)[ids::id].toString() });
            main.project.getChild (3).getChild (0).setProperty (ids::mute, true, nullptr);
            main.setTool (TimelineState::Tool::scissors);
            main.dragBox.setSelectedId (2);
            main.timeline.changed();
            pump (main, 200);
            model::addMarker (main.project, 0.0, "Intro", nullptr);
            model::addMarker (main.project, 4 * 4 * model::secondsPerBeat (main.project), "Verse", nullptr);
            model::addMarker (main.project, 8 * 4 * model::secondsPerBeat (main.project), "Hook", nullptr);
            main.project.setProperty (ids::keyRoot, 9, nullptr);
            main.project.setProperty (ids::keyMinor, true, nullptr);
            main.refreshProjectControls();
            pump (main, 100);
            save (main, "regions-edit.png");
            main.setTool (TimelineState::Tool::pointer);
            {
                TrackColourPalette palette ({});
                save (palette, "colour-palette.png", 2.0f);
            }
        }

        // The Claude panel, with a scripted conversation (no network): real tools on the generated song.
        {
            struct Scripted final : ai::Transport
            {
                std::deque<juce::String> replies;
                juce::StringArray sent;
                void post (const juce::String& body, std::function<void (int, const juce::String&)> done) override
                {
                    sent.add (body);
                    const auto reply = replies.empty() ? juce::String (R"J({"content":[{"type":"text","text":"(end)"}],"stop_reason":"end_turn"})J") : replies.front();
                    if (! replies.empty())
                        replies.pop_front();
                    done (200, reply);
                }
            } fake;

            fake.replies = {
                R"J({"content":[{"type":"text","text":"I'll set up a reverb bus and send the chords and melody to it, then measure the mix."},
                    {"type":"tool_use","id":"a1","name":"add_tracks","input":{"tracks":[{"kind":"bus","name":"Reverb"}]}}],"stop_reason":"tool_use"})J",
                R"J({"content":[{"type":"tool_use","id":"a2","name":"add_effect","input":{"track":"Reverb","effect":"reverb","params":{"mix":1,"size":0.7}}},
                    {"type":"tool_use","id":"a3","name":"add_send","input":{"track":"Chords","bus":"Reverb","level_db":-10}},
                    {"type":"tool_use","id":"a4","name":"add_send","input":{"track":"Melody","bus":"Reverb","level_db":-14}}],"stop_reason":"tool_use"})J",
                R"J({"content":[{"type":"tool_use","id":"a5","name":"analyze_mix","input":{}}],"stop_reason":"tool_use"})J",
                R"J({"content":[{"type":"text","text":"Done. The reverb bus is on track 5, with the chords sent at -10 dB and the melody at -14 dB.\n\nThe mix: the master peaks around -9 dBFS, so there's healthy headroom. The bass carries most of the low end, as it should. The chords are a little loud against the melody; try pulling track 3 down 2 dB, or I can do it for you."}],"stop_reason":"end_turn"})J"
            };

            main.removeChildComponent (main.assistantPanel.get());
            main.assistantPanel.reset();
            main.assistant = std::make_unique<ai::Assistant> (fake, *main.assistantTools);
            main.assistant->model = "claude-sonnet-5-5";
            main.assistantPanel = std::make_unique<AssistantPanel> (*main.assistant);
            main.assistantPanel->hasApiKey = [] { return true; };
            main.addChildComponent (*main.assistantPanel);
            main.assistant->onChange = [&main] { main.assistantPanel->refresh(); };

            main.toggleAssistant();
            main.assistant->send ("Add a reverb bus for the chords and melody, then check my mix");
            for (int i = 0; i < 100 && main.assistant->isBusy(); ++i)
                pump (main, 50);
            pump (main, 300);

            // What analyze_mix told Claude
            const auto last = juce::JSON::parse (fake.sent[fake.sent.size() - 1]);
            const auto messages = last["messages"];
            std::cout << "analyze_mix: " << messages[messages.size() - 1]["content"][0]["content"].toString() << std::endl;
            std::cout << "busy after: " << (int) main.assistant->isBusy() << ", tracks: " << model::numTracks (main.project) << std::endl;

            save (main, "assistant.png");
            save (*main.assistantPanel, "assistant-panel.png", 2.0f);

            main.assistant->clear();
            main.toggleAssistant();
            main.removeChildComponent (main.assistantPanel.get());
            main.assistantPanel.reset();
            main.assistant.reset();   // (the fake transport goes out of scope)
        }

        {
            ScreenRecordSettings s;
            s.folder = ScreenRecordSettings::defaultFolder();
            s.withMic = true;
            ScreenRecordPanel panel (s, { "Mic/Inst 1", "Mic/Inst 2", "Line 3", "Line 4" }, {}, {});
            pump (main, 50);
            save (panel, "screen-record.png");

            // The Screen key while recording (as the timer shows it).
            main.screenButton.setName ("1:07");
            main.screenButton.setToggleState (true, juce::dontSendNotification);
            pump (main, 50);
            save (main, "screen-recording-toolbar.png");
            main.screenButton.setName ("Screen");
            main.screenButton.setToggleState (false, juce::dontSendNotification);
        }

        {
            juce::Array<aggregate::Interface> fake;
            fake.add ({ "quantum", "Quantum HD 2", 20, 24, true });
            fake.add ({ "ssl", "SSL 2 MKII", 2, 2, true });
            fake.add ({ "builtin", "MacBook Pro Speakers", 0, 2, false });
            aggregate::Setup s;
            s.uids = { "quantum", "ssl" };
            s.clockUid = "quantum";
            CombineInterfacesPanel panel (s, true, [fake] { return fake; }, {}, {});
            pump (main, 50);
            save (panel, "combine-interfaces.png");
        }

        {
            // Live Loops: fill two scenes from the song's tracks and start one cell.
            juce::Array<juce::ValueTree> filled;
            for (const auto& track : main.project)
                if (track.hasType (ids::TRACK) && track.getNumChildren() > 0 && filled.size() < 5)
                    filled.add (track);
            for (int i = 0; i < filled.size(); ++i)
            {
                model::setLiveCell (main.project, filled[i][ids::id].toString(), 0, filled[i].getChild (0), nullptr);
                if (i % 2 == 0)
                    model::setLiveCell (main.project, filled[i][ids::id].toString(), 1, filled[i].getChild (0), nullptr);
            }
            LiveLoopsGrid grid (main.undoManager, main.engine, main.player);
            grid.setProject (main.project);
            grid.setSize (LiveLoopsGrid::numScenes * 110 + 140, 300);
            if (! filled.isEmpty())
            {
                const auto id = filled[0][ids::id].toString();
                main.player.setLiveCell (id, { model::liveCell (main.project, id, 0)[ids::id].toString(), 0.0, 0.0 });
            }
            main.engine.setPlayheadSeconds (1.3);
            pump (main, 50);
            save (grid, "live-loops.png");
            main.player.clearLiveCells();
            main.project.removeChild (main.project.getChildWithName (ids::LIVELOOPS), nullptr);
        }

        {
            std::vector<PluginPicker::Entry> entries;
            for (const auto* n : { "EQ", "Compressor", "Reverb", "Delay", "Limiter" })
                entries.push_back ({ n, "Audio Tech Pro", {}, {} });
            entries.push_back ({ "Pro-Q 3", "FabFilter", "AU", {} });
            entries.push_back ({ "Pro-C 2", "FabFilter", "AU", {} });
            entries.push_back ({ "1176 Classic Limiter", "Universal Audio", "AU", {} });
            entries.push_back ({ "LA-2A Gray", "Universal Audio", "AU", {} });
            entries.push_back ({ "Valhalla VintageVerb", "Valhalla DSP", "CLAP", {} });
            PluginPicker::Settings settings;
            settings.favorites.add ("AU|FabFilter|Pro-Q 3");
            PluginPicker picker (entries, {}, {}, settings);
            pump (main, 30);
            save (picker, "plugin-picker.png");
            picker.setView (PluginPicker::View::category);
            pump (main, 30);
            save (picker, "plugin-picker-category.png");
            picker.setView (PluginPicker::View::maker);
            picker.search.setText ("comp", true);
            pump (main, 30);
            save (picker, "plugin-picker-search.png");
        }

        {
            // The tool icons, as in the menus.
            struct Sheet final : juce::Component
            {
                void paint (juce::Graphics& g) override
                {
                    g.fillAll (theme::panel);
                    int x = 8;
                    for (const auto tool : toolicons::all)
                    {
                        toolicons::draw (g, tool, juce::Rectangle<float> ((float) x, 8.0f, 28.0f, 28.0f), theme::text);
                        g.setColour (theme::text);
                        g.setFont (juce::FontOptions (10.0f));
                        g.drawText (toolicons::name (tool), x - 10, 40, 48, 12, juce::Justification::centred);
                        x += 52;
                    }
                }
            } sheet;
            sheet.setSize (52 * 11 + 8, 58);
            save (sheet, "tool-icons.png", 2.0f);
        }

        {
            // The Performance window (a made-up reading).
            {
                PerformanceReading r;
                r.cpu = 0.42f; r.peak = 0.71f; r.overloads = 2; r.disk = 0.08f;
                r.device = "Quantum HD 2, 48.0 kHz, 128 samples (2.7 ms)";
                r.tracks = { { "Lead Vox", 0.12f }, { "Drums", 0.09f }, { "Keys", 0.05f }, { "Bass", 0.02f } };
                PerformancePanel panel ([r] { return r; }, {});
                main.performanceMeter.setReading (0.42f, 0.08f);
                pump (main, 30);
                save (panel, "performance.png");
            }

            // AudioSuite with a built-in effect, and the Theme window with meter colours and presets.
            {
                AudioSuitePanel suite;
                main.audioSuiteSettings = juce::ValueTree (ids::INSERT);
                main.audioSuiteSettings.setProperty (ids::effect, builtInEffects().front().type, nullptr);
                std::shared_ptr<BuiltInEffect> fx (BuiltInEffect::create (builtInEffects().front().type).release());
                suite.setEffect (fx, fx->getName(), new EffectPanel (main.audioSuiteSettings, main.undoManager));
                suite.selectionText = [] { return juce::String ("2 regions selected"); };
                pump (main, 50);
                save (suite, "audiosuite.png");

                ThemePanel themed (theme::current(), {}, main.appProperties.getUserSettings());
                pump (main, 30);
                save (themed, "theme-panel-presets.png");
            }

            // The flat skin, and the Theme window.
            theme::Settings flat;
            flat.skin = theme::Skin::flat;
            main.applyTheme (flat);
            main.showMixer();
            pump (main, 200);
            save (main, "flat-mixer.png");
            main.closeMixer();
            pump (main, 100);
            save (main, "flat-arrange.png");
            ThemePanel panel (flat, {});
            pump (main, 30);
            save (panel, "theme-panel.png");

            {
                // The channel EQ window in the flat skin.
                auto t0 = main.project.getChild (0);
                ConsoleStripWindow eq (t0, main.undoManager, [] (float*, int) { return 0; }, [] { return 48000.0; },
                                        [] { return std::array<float, 5> { 0.5f, 0.32f, 4.5f, 0.0f, 0.0f }; });
                pump (main, 30);
                save (eq, "flat-strip-window.png");
            }

            theme::Settings warm { theme::Skin::flat, -175.0f, 1.2f, 0.0f, 0.1f, 0.0f, 30.0f, 1.0f, 1.0f };
            main.applyTheme (warm);
            main.showMixer();
            pump (main, 200);
            save (main, "flat-warm.png");
            main.closeMixer();

            // Studio White: the photo faders, knobs and LED meters; with EQ/Dyn and the bus compressor shown.
            theme::Settings white;
            white.skin = theme::Skin::white;
            main.applyTheme (white);
            main.project.setProperty ("mixerBusComp", true, nullptr);
            main.showMixer();
            main.mixer.relayoutStrips();
            for (int i = 0; i < 20; ++i)
            {
                main.mixer.setMasterLevels (0.7f, 0.6f);
                pump (main, 15);
            }
            save (main, "white-mixer.png");
            main.project.setProperty ("mixerConsole", true, nullptr);
            main.mixer.relayoutStrips();
            pump (main, 200);
            save (main, "white-mixer-console.png");
            main.project.setProperty ("mixerConsole", false, nullptr);
            main.project.setProperty ("mixerBusComp", false, nullptr);
            main.closeMixer();
            pump (main, 100);
            save (main, "white-arrange.png");
            {
                auto t0 = main.project.getChild (0);
                ConsoleStripWindow eq (t0, main.undoManager, [] (float*, int) { return 0; }, [] { return 48000.0; });
                pump (main, 30);
                save (eq, "white-strip-window.png");
            }

            // Xenon: the glass knobs, caps, lit slots, teal meters and panel texture; gradient waveforms in glass regions.
            theme::Settings xenon;
            xenon.skin = theme::Skin::xenon;
            main.applyTheme (xenon);
            main.project.setProperty ("mixerBusComp", true, nullptr);
            main.showMixer();
            main.mixer.relayoutStrips();
            for (int i = 0; i < 20; ++i)
            {
                main.mixer.setMasterLevels (0.7f, 0.6f);
                pump (main, 15);
            }
            save (main, "xenon-mixer.png");
            save (main.mixer.getBusCompPanel(), "xenon-buscomp.png", 2.0f);
            main.mixer.getConsolePanel().showFaceForTesting = true;
            main.mixer.resized();
            pump (main, 100);
            save (main.mixer.getConsolePanel(), "xenon-buscomp-face.png");
            main.mixer.getConsolePanel().showFaceForTesting = false;
            main.mixer.resized();
            main.project.setProperty ("mixerConsole", true, nullptr);
            main.mixer.relayoutStrips();
            pump (main, 200);
            save (main, "xenon-mixer-console.png");
            main.project.setProperty ("mixerConsole", false, nullptr);
            main.project.setProperty ("mixerBusComp", false, nullptr);
            main.closeMixer();
            pump (main, 100);
            save (main, "xenon-arrange.png");
            {
                auto t0 = main.project.getChild (0);
                ConsoleStripWindow eq (t0, main.undoManager, [] (float*, int) { return 0; }, [] { return 48000.0; });
                pump (main, 30);
                save (eq, "xenon-strip-window.png");
            }
            {
                ThemePanel tp (xenon, [] (const theme::Settings&) {});
                pump (main, 30);
                save (tp, "xenon-theme-panel.png");
            }

            // Xenon with Studio White's faders (Themes > Faders)
            xenon.faderStyle = 1;
            main.applyTheme (xenon);
            main.showMixer();
            pump (main, 150);
            save (main, "xenon-white-faders.png");
            main.closeMixer();
            main.applyTheme ({});
            pump (main, 50);
        }

        // Themes > Faders / Knobs / Keys / Meter: the photo pieces, mixed with skins.
        {
            // The keys and knobs up close, on and off.
            struct Board final : juce::Component
            {
                void paint (juce::Graphics& g) override
                {
                    g.fillAll (theme::stripFace);
                    const juce::Colour colours[] { theme::mute, theme::solo, juce::Colour (0xffe2463f), theme::accent };
                    for (int style = 1; style <= 3; ++style)
                    {
                        theme::Settings t = theme::current();
                        t.buttonStyle = style;
                        theme::set (t);
                        for (int i = 0; i < 4; ++i)
                            for (int on = 0; on < 2; ++on)
                            {
                                const auto r = juce::Rectangle<float> (10.0f + (float) (i * 2 + on) * 52.0f, 10.0f + (float) (style - 1) * 40.0f, 44.0f, 30.0f);
                                looks::drawButton (g, r, on == 1, colours[i], false, false);
                                g.setColour (looks::buttonTextColour (on == 1, colours[i]));
                                g.drawText ("MSRI"[i] == 'M' ? "M" : i == 1 ? "S" : i == 2 ? "R" : "I", r, juce::Justification::centred);
                            }
                    }
                    for (int k = 1; k <= 6; ++k)
                    {
                        theme::Settings t = theme::current();
                        t.knobStyle = k;
                        theme::set (t);
                        looks::drawKnob (g, juce::Rectangle<float> (10.0f + (float) (k - 1) * 70.0f, 140.0f, 60.0f, 60.0f), 0.3f,
                                         juce::degreesToRadians (-140.0f), juce::degreesToRadians (140.0f), false, true);
                    }
                    for (int m = 1; m <= 2; ++m)
                    {
                        theme::Settings t = theme::current();
                        t.meterStyle = m;
                        theme::set (t);
                        looks::drawMeter (g, juce::Rectangle<float> (10.0f + (float) (m - 1) * 250.0f, 215.0f, 240.0f, 135.0f), 6.0f);
                    }
                    theme::set ({});
                }
            } board;
            board.setSize (500, 360);
            save (board, "looks-board.png", 2.0f);
        }
        {
            struct Mix { const char* name; theme::Skin skin; int fader, knob, button, meter; };
            for (const auto& m : { Mix { "looks-xenon-black", theme::Skin::xenon, 5, 1, 1, 1 },
                                   Mix { "looks-flat-silver", theme::Skin::flat, 7, 3, 3, 2 },
                                   Mix { "looks-studio-red", theme::Skin::studio, 6, 2, 2, 1 },
                                   Mix { "looks-white-red", theme::Skin::white, 4, 4, 1, 2 } })
            {
                theme::Settings t;
                t.skin = m.skin;
                t.faderStyle = m.fader;
                t.knobStyle = m.knob;
                t.buttonStyle = m.button;
                t.meterStyle = m.meter;
                main.applyTheme (t);
                main.project.setProperty ("mixerBusComp", true, nullptr);
                // (some keys lit, to see them on)
                if (auto t0 = main.project.getChild (0); t0.isValid())
                {
                    t0.setProperty (ids::solo, true, nullptr);
                    t0.setProperty (ids::armed, true, nullptr);
                }
                if (auto t1 = main.project.getChild (1); t1.isValid())
                    t1.setProperty (ids::mute, true, nullptr);
                main.showMixer();
                main.mixer.relayoutStrips();
                for (int i = 0; i < 20; ++i)
                {
                    main.mixer.setMasterLevels (0.7f, 0.6f);
                    pump (main, 15);
                }
                save (main, juce::String (m.name) + "-mixer.png");
                if (auto* firstStrip = findById (main.mixer, "strip0"))
                    save (*firstStrip, juce::String (m.name) + "-strip.png", 2.0f);
                save (main.mixer.getBusCompPanel(), juce::String (m.name) + "-buscomp.png", 2.0f);
                main.mixer.getConsolePanel().showFaceForTesting = true;
                main.mixer.resized();
                pump (main, 60);
                save (main.mixer.getConsolePanel(), juce::String (m.name) + "-buscomp-face.png");
                main.mixer.getConsolePanel().showFaceForTesting = false;
                main.project.setProperty ("mixerBusComp", false, nullptr);
                main.closeMixer();
                pump (main, 80);
                save (main, juce::String (m.name) + "-arrange.png");
                if (auto t0 = main.project.getChild (0); t0.isValid())
                {
                    t0.setProperty (ids::solo, false, nullptr);
                    t0.setProperty (ids::armed, false, nullptr);
                }
                if (auto t1 = main.project.getChild (1); t1.isValid())
                    t1.setProperty (ids::mute, false, nullptr);
            }
            main.applyTheme ({});
            pump (main, 50);
        }

        // The editor with a theme of its own: Studio White tracks over a Xenon mixer.
        {
            theme::Settings editor;
            editor.skin = theme::Skin::white;
            theme::Settings t;
            t.skin = theme::Skin::xenon;
            t.editorTheme = editor.toString();
            main.applyTheme (t);
            main.showMixer();
            pump (main, 150);
            save (main, "editor-own-theme.png");
            main.closeMixer();
            main.applyTheme ({});
            pump (main, 50);
        }

        // REAPER themes (RIFF_REAPER_THEMES: a folder of .ReaperThemeZip files), each loaded as the user would.
        if (const auto dir = juce::File (juce::SystemStats::getEnvironmentVariable ("RIFF_REAPER_THEMES", {})); dir.isDirectory())
        {
            for (const auto& zip : dir.findChildFiles (juce::File::findFiles, false, "*.ReaperThemeZip"))
            {
                juce::String error;
                const auto folder = themepack::install (zip, error);
                if (folder == juce::File())
                {
                    std::cout << "REAPER theme " << zip.getFileName() << ": " << error << std::endl;
                    continue;
                }
                theme::Settings t;
                t.skin = theme::Skin::reaper;
                t.themePack = folder.getFullPathName();
                main.applyTheme (t);
                const auto name = juce::File::createLegalFileName (folder.getFileName()).replaceCharacter (' ', '-');
                main.project.setProperty ("mixerBusComp", true, nullptr);
                main.showMixer();
                main.mixer.relayoutStrips();
                for (int i = 0; i < 20; ++i)
                {
                    main.mixer.setMasterLevels (0.7f, 0.6f);
                    pump (main, 15);
                }
                save (main, "reaper-" + name + "-mixer.png");
                if (auto* firstStrip = findById (main.mixer, "strip0"))
                    save (*firstStrip, "reaper-" + name + "-strip.png", 2.0f);
                main.project.setProperty ("mixerBusComp", false, nullptr);
                main.closeMixer();
                pump (main, 100);
                save (main, "reaper-" + name + "-arrange.png");
                {
                    ThemePanel tp (t, [] (const theme::Settings&) {});
                    pump (main, 30);
                    save (tp, "reaper-theme-panel.png");
                }
            }
            main.applyTheme ({});
            pump (main, 50);
        }

        {
            // This batch: Pro Tools and Ableton style skins; inserts in the Edit window; R / I / MM and comments in the mixer;
            // the bus compressor's chooser; clip gain on a selected audio region.
            TrackHeader::showInserts = true;
            TrackHeader::showIO = true;
            main.resized();
            for (auto* c : main.headers.getChildren())
                c->resized();
            main.headers.resized();
            for (const auto& region : main.project.getChild (0))
                if (region.hasType (ids::REGION))
                {
                    main.timeline.selectOnlyRegion (region[ids::id].toString());
                    break;
                }
            main.timeline.changed();
            for (auto [skin, name] : { std::pair { theme::Skin::protools, "protools" }, std::pair { theme::Skin::ableton, "ableton" },
                                       std::pair { theme::Skin::neon, "neon" } })
            {
                theme::Settings t;
                t.skin = skin;
                if (skin == theme::Skin::neon) { t.levelMeters = 1; t.gridStyle = 3; }
                main.applyTheme (t);
                pump (main, 150);
                save (main, juce::String (name) + "-arrange.png");
                main.mixer.setShowComments (true);
                main.showMixer();
                main.mixer.relayoutStrips();
                pump (main, 200);
                save (main, juce::String (name) + "-mixer.png");
                {
                    // Selecting channels and clicking the comment boxes never starts typing in them
                    if (main.mixer.onSelectTrack)
                        for (const auto& t : main.project)
                            if (t.hasType (ids::TRACK))
                                main.mixer.onSelectTrack (t[ids::id].toString(), {});
                    pump (main, 50);
                    for (auto* box : main.mixer.commentBoxes)
                    {
                        box->grabKeyboardFocus();
                        if (! box->isReadOnly())
                            std::cout << "comment focus check: FAIL (editable without a double-click)" << std::endl;
                    }
                    pump (main, 50);
                    auto* focused = juce::Component::getCurrentlyFocusedComponent();
                    std::cout << "comment focus check: " << (dynamic_cast<juce::TextEditor*> (focused) != nullptr ? "FAIL (a comment box took the keys)" : "ok") << std::endl;
                }
                main.mixer.setShowComments (false);
                main.closeMixer();
            }
            TrackHeader::showInserts = false;
            TrackHeader::showIO = false;
            main.resized();
            main.headers.resized();
            main.applyTheme ({});
            pump (main, 50);

            // The MultiMeter, fed a second of a stereo mix
            MultiMeterPanel meter (main.engine);
            const auto mix = mixLike();
            for (int block = 0; block < 90; ++block)
            {
                meter.take (mix.getReadPointer (0, block * 1600), mix.getReadPointer (1, block * 1600), 1600);
                pump (main, 20);
            }
            save (meter, "multimeter.png");
            meter.showGoniometer (true);
            pump (main, 30);
            save (meter, "multimeter-goniometer.png");
            meter.showGoniometer (false);
            {
                theme::Settings x;
                x.skin = theme::Skin::xenon;
                main.applyTheme (x);
                meter.resized();
                for (int block = 0; block < 10; ++block)
                {
                    meter.take (mix.getReadPointer (0, block * 1600), mix.getReadPointer (1, block * 1600), 1600);
                    pump (main, 20);
                }
                save (meter, "multimeter-xenon.png");
                main.applyTheme ({});
            }
            {
                // The Dark VU theme (from the mixer picture): its caps, knobs, keys, green meters and a VU on each strip
                theme::Settings dark;
                dark.skin = theme::Skin::flat;
                dark.saturation = 0.15f;
                dark.lightness = -0.12f;
                dark.accentHue = 157.0f;
                dark.meterLow = 0xff2bc98fu;
                dark.meterMid = 0xffd8c24au;
                dark.meterPeak = 0xffe0473au;
                dark.faderStyle = 8;
                dark.knobStyle = 7;
                dark.buttonStyle = 4;
                dark.meterStyle = 3;
                dark.stripVu = true;
                main.applyTheme (dark);
                main.showMixer();
                main.mixer.relayoutStrips();
                for (int i = 0; i < 12; ++i)
                {
                    for (auto* strip : main.mixer.strips)
                        strip->pushLevels (0.12f + 0.02f * (float) (i % 3), 0.1f);
                    pump (main, 30);
                }
                save (main, "dark-vu-mixer.png");
                main.mixer.getConsolePanel().showFaceForTesting = true;
                main.mixer.getConsolePanel().setBounds (0, 0, 600, 300);
                save (main.mixer.getConsolePanel(), "dark-vu-buscomp.png");
                main.mixer.getConsolePanel().showFaceForTesting = false;
                main.closeMixer();
                main.applyTheme ({});
                main.mixer.relayoutStrips();
            }
            {
                // Tracks filled with their colours, shaded bars, your own text colour; then tinted with a dotted grid
                theme::Settings filled;
                filled.trackColouring = 2;
                filled.gridStyle = 1;
                filled.textColour = 0xffffd27a;
                main.applyTheme (filled);
                pump (main, 100);
                save (main, "tracks-filled.png");
                main.showMixer();
                pump (main, 150);
                save (main, "mixer-filled.png");
                main.closeMixer();
                theme::Settings tinted;
                tinted.trackColouring = 1;
                tinted.gridStyle = 3;
                main.applyTheme (tinted);
                pump (main, 100);
                save (main, "tracks-tinted-dotted.png");
                main.applyTheme ({});
            }
            {
                // Parts with themes of their own: the MultiMeter Studio White and the toolbar Xenon, the rest as it is
                theme::Settings white, xenon, mixed;
                white.skin = theme::Skin::white;
                xenon.skin = theme::Skin::xenon;
                mixed.meterTheme = white.toString();
                mixed.toolbarTheme = xenon.toString();
                main.applyTheme (mixed);
                theme::AreaScope::tag (meter, theme::Area::meter);
                main.recolourArea (meter, theme::Area::meter);
                meter.resized();
                for (int block = 0; block < 10; ++block)
                {
                    meter.take (mix.getReadPointer (0, block * 1600), mix.getReadPointer (1, block * 1600), 1600);
                    pump (main, 20);
                }
                save (meter, "multimeter-own-theme.png");
                main.closeMixer();
                pump (main, 50);
                save (main, "toolbar-own-theme.png");
                main.applyTheme ({});
            }
        }
        {
            // Automix, after a run
            AutomixPanel panel (main.project);
            std::vector<automix::Result> results;
            int i = 0;
            for (const auto& t : main.project)
                if (t.hasType (ids::TRACK))
                {
                    automix::Track info;
                    info.name = t[ids::name].toString();
                    results.push_back ({ t[ids::id].toString(), info.name, automix::guessRole (info), 0.0, -3.0 - 2.5 * (double) (i++ % 4) });
                }
            panel.showResults (results, "Hip-Hop");
            pump (main, 30);
            save (panel, "automix.png");

            // A plugin window's Pin / Bypass / Side Chain keys
            auto track = main.project.getChild (1);
            auto chain = model::chainFor (main.project, track[ids::id].toString());
            auto insert = model::insertsOf (chain).isEmpty() ? model::addBuiltinInsert (chain, "compressor", 0, nullptr) : model::insertsOf (chain).getFirst();
            insert.setProperty (ids::sidechain, main.project.getChild (0)[ids::id].toString(), nullptr);
            InsertBar bar (insert, main.project, main.undoManager, true);
            bar.setSize (InsertBar::preferredWidth, 24);
            pump (main, 30);
            save (bar, "insert-bar.png", 2.0f);
            insert.removeProperty (ids::sidechain, nullptr);
        }

        {
            // A Pro Tools session opened (its MIDI tracks; its audio files aren't here)
            main.showImportReport = false;
            main.openImportedProject (juce::File (RIFF_SOURCE_DIR).getChildFile ("Tests/data/protools/TestPTX.ptx"));
            pump (main, 300);
            save (main, "import-protools.png");
        }

        {
            AssistantSettingsPanel settings ("sk-ant-example", "claude-sonnet-5-5", {});
            pump (main, 50);
            save (settings, "assistant-settings.png");
        }

        main.engine.stop();
        return 0;
    }

    /** How long the skins take to draw: the whole mixer, and a meter's update on each strip (what plays at 30 a second). */
    int bench (MainComponent& main)
    {
        main.project.setProperty ("mixerBusComp", true, nullptr);
        main.showMixer();
        pump (main, 200);
        struct Case { const char* name; theme::Settings s; };
        std::vector<Case> cases;
        for (auto [name, skin] : { std::pair { "glassDark", theme::Skin::glassDark }, std::pair { "glassLight", theme::Skin::glassLight } })
        {
            theme::Settings s;
            s.skin = skin;
            cases.push_back ({ name, s });
        }
        for (const auto& c : cases)
        {
            for (bool console : { false, true })
            {
                main.applyTheme (c.s);
                main.project.setProperty ("mixerConsole", console, nullptr);
                main.mixer.relayoutStrips();
                pump (main, 100);
                juce::Image image (juce::Image::ARGB, main.mixer.getWidth(), main.mixer.getHeight(), true);
                auto t0 = juce::Time::getMillisecondCounterHiRes();
                for (int i = 0; i < 10; ++i)
                {
                    juce::Graphics g (image);
                    main.mixer.paintEntireComponent (g, false);
                }
                const auto full = (juce::Time::getMillisecondCounterHiRes() - t0) / 10.0;

                // A meter's repaint on every strip: the strip drawn behind it, then the meter.
                t0 = juce::Time::getMillisecondCounterHiRes();
                int meters = 0;
                for (int i = 0; i < 30; ++i)
                    for (auto* strip : main.mixer.strips)
                    {
                        juce::Graphics g (image);
                        g.reduceClipRegion (strip->meter.getBoundsInParent());
                        if (strip->meter.isOpaque())
                            strip->meter.paintEntireComponent (g, false);   // (what an opaque meter's repaint costs)
                        else
                            strip->paintEntireComponent (g, false);
                        ++meters;
                    }
                const auto perSecond = (juce::Time::getMillisecondCounterHiRes() - t0) / 30.0;
                if (std::getenv ("RIFF_BENCH_PARTS") != nullptr)
                {
                    std::function<void (juce::Component&, int)> parts = [&] (juce::Component& comp, int depth)
                    {
                        for (auto* child : comp.getChildren())
                        {
                            if (! child->isVisible() || child->getWidth() <= 0) continue;
                            juce::Image im (juce::Image::ARGB, child->getWidth(), child->getHeight(), true);
                            const auto t = juce::Time::getMillisecondCounterHiRes();
                            for (int i = 0; i < 5; ++i) { juce::Graphics g (im); child->paintEntireComponent (g, false); }
                            const auto ms = (juce::Time::getMillisecondCounterHiRes() - t) / 5.0;
                            if (ms > 0.8)
                            {
                                std::cout << "  PART " << juce::String::repeatedString ("  ", depth) << typeid (*child).name() << " " << child->getComponentID()
                                          << " " << juce::String (ms, 2) << " ms buffered=" << (child->getCachedComponentImage() != nullptr) << std::endl;
                                if (depth < 2) parts (*child, depth + 1);
                            }
                        }
                    };
                    const auto t = juce::Time::getMillisecondCounterHiRes();
                    for (int i = 0; i < 5; ++i) { juce::Graphics g (image); main.mixer.paint (g); }
                    std::cout << "  PART mixer own paint " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t) / 5.0, 2) << std::endl;
                    parts (main.mixer, 0);
                }
                std::cout << "BENCH " << c.name << (console ? " console" : " compact") << ": full mixer " << juce::String (full, 1)
                          << " ms, meters for one frame " << juce::String (perSecond, 2) << " ms (" << main.mixer.strips.size() << " strips)" << std::endl;
            }
        }

        // The edit window: the whole window, the control bar alone (it repaints as the clock runs), and the tracks.
        main.closeMixer();
        pump (main, 100);
        for (const auto& c : cases)
        {
            main.applyTheme (c.s);
            pump (main, 100);
            auto time = [&main] (juce::Component& comp, juce::Rectangle<int> clip, int runs)
            {
                juce::Image image (juce::Image::ARGB, juce::jmax (1, comp.getWidth()), juce::jmax (1, comp.getHeight()), true);
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                for (int i = 0; i < runs; ++i)
                {
                    juce::Graphics g (image);
                    g.reduceClipRegion (clip);
                    comp.paintEntireComponent (g, false);
                }
                return (juce::Time::getMillisecondCounterHiRes() - t0) / runs;
            };
            const auto window = time (main, main.getLocalBounds(), 5);
            const auto clockArea = main.clockLabel.getBounds().getUnion (main.positionLabel.getBounds());
            const auto clock = time (main, clockArea, 20);
            const auto canvas = time (main.canvas, main.canvas.getLocalBounds(), 5);
            const auto playhead = time (main.canvas, main.canvas.getLocalBounds().withWidth (4).withX (main.canvas.getWidth() / 2), 20);
            std::cout << "BENCH " << c.name << " edit: window " << juce::String (window, 1) << " ms, clock repaint " << juce::String (clock, 2)
                      << " ms, tracks " << juce::String (canvas, 1) << " ms, playhead strip " << juce::String (playhead, 2) << " ms" << std::endl;
        }
        return 0;
    }

private:
    juce::File out, audioFolder;

    static juce::Component* findById (juce::Component& parent, const juce::String& id)
    {
        for (auto* child : parent.getChildren())
        {
            if (child->getComponentID() == id)
                return child;
            if (auto* found = findById (*child, id))
                return found;
        }
        return nullptr;
    }

    static void pump (MainComponent& main, int ms)
    {
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
        while (juce::Time::getMillisecondCounter() < end)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            main.timerCallback();
        }
    }

    /** Where named parts sit in a screenshot (for the manual's numbered call-outs): name.layout.json beside it. */
    void layout (juce::Component& root, const juce::String& name, const std::vector<std::pair<juce::String, juce::Component*>>& parts)
    {
        juce::Array<juce::var> list;
        for (const auto& [label, c] : parts)
        {
            if (c == nullptr || c->getWidth() <= 0 || c->getHeight() <= 0) continue;
            bool visible = true;
            for (auto* p = c; p != nullptr && p != &root; p = p->getParentComponent())
                visible = visible && p->isVisible();
            if (! visible) continue;
            const auto r = root.getLocalArea (c, c->getLocalBounds());
            auto o = std::make_unique<juce::DynamicObject>();
            o->setProperty ("label", label);
            o->setProperty ("x", r.getX()); o->setProperty ("y", r.getY()); o->setProperty ("w", r.getWidth()); o->setProperty ("h", r.getHeight());
            list.add (juce::var (o.release()));
        }
        out.getChildFile (name + ".layout.json").replaceWithText (juce::JSON::toString (list));
    }

    void save (juce::Component& c, const juce::String& name, float scale = 1.0f)
    {
        if (const auto env = juce::SystemStats::getEnvironmentVariable ("RIFF_SNAP_SCALE", {}); env.isNotEmpty())
            scale = env.getFloatValue();
        const auto image = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
        auto file = out.getChildFile (name);
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (image, stream);
        std::cout << "wrote " << file.getFullPathName() << " (" << image.getWidth() << "x" << image.getHeight() << ")\n";
    }

    /** A made-up performance: bursts of filtered noise and tones with an envelope. */
    juce::File makeAudio (const juce::String& name, double seconds, float pitchHz, float density, int seed)
    {
        const auto file = audioFolder.getChildFile (name + ".wav");
        if (file.existsAsFile())
            return file;

        constexpr double rate = 48000.0;
        const auto length = (int) (seconds * rate);
        juce::AudioBuffer<float> b (1, length);
        juce::Random random (seed);
        float lp = 0.0f;

        for (int i = 0; i < length; ++i)
        {
            const auto t = i / rate;
            const auto beat = std::fmod (t * density, 1.0);
            const auto env = (float) std::exp (-beat * 6.0) * (0.55f + 0.45f * (float) std::sin (t * 0.7 + seed));
            lp += 0.15f * (random.nextFloat() * 2.0f - 1.0f - lp);
            const auto tone = (float) std::sin (juce::MathConstants<double>::twoPi * pitchHz * t);
            b.setSample (0, i, env * (0.6f * tone + 0.8f * lp));
        }

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (rate)
                                                                                     .withNumChannels (1)
                                                                                     .withBitsPerSample (16));
        writer->writeFromAudioSampleBuffer (b, 0, length);
        return file;
    }

    void buildDemoProject (MainComponent& main)
    {
        auto project = model::createProject ("Analog Soul");
        project.setProperty (ids::tempo, 110.0, nullptr);
        auto* um = &main.undoManager;

        struct Spec { const char* name; float pitch; float density; double start; double length; };
        const Spec specs[] = {
            { "Lead Vox",  220.0f, 0.9f,  4.4,  22.0 },
            { "Snare",     180.0f, 1.83f, 0.0,  30.0 },
            { "Drums",      60.0f, 3.66f, 0.0,  30.0 },
            { "Bass",       55.0f, 1.83f, 0.0,  30.0 },
            { "Guitars L", 330.0f, 0.9f,  2.2,  26.0 },
            { "Guitars R", 330.0f, 0.9f,  2.2,  26.0 },
        };

        int seed = 1;
        for (const auto& s : specs)
        {
            auto track = model::addTrack (project, s.name, um);
            const auto file = makeAudio (juce::String (s.name).removeCharacters (" "), s.length, s.pitch, s.density, seed++);
            auto region = model::addRegion (track, file, s.start, s.length * 0.45, um);
            auto second = model::addRegion (track, file, s.start + s.length * 0.5, s.length * 0.5, um);
            if (seed == 3)   // the guitars: a fade in and a fade out
            {
                model::setFade (region, true, 2.0, um);
                model::setFade (second, false, 3.0, um);
                second.setProperty (ids::gain, 0.7, um);
            }
            juce::ignoreUnused (region);
        }

        // An instrument with a MIDI region.
        auto keys = model::addTrack (project, "Keys", um, -1, model::instrumentKind);
        auto midi = model::addMidiRegion (keys, 4.36, 8.72, um);
        model::setLoop (midi, true, um);
        model::addTempoChange (project, 32.0, 96.0, um);
        for (int i = 0; i < 6 && i < model::numTracks (project); ++i)
            project.getChild (i).setProperty (ids::icon, std::array<int, 6> { 1, 4, 4, 3, 2, 2 }[(size_t) i], nullptr);   // a slower last section, on the tempo track
        const int chord[] = { 60, 64, 67, 71, 62, 65, 69, 72 };
        for (int bar = 0; bar < 4; ++bar)
            for (int n = 0; n < 4; ++n)
                model::addNote (midi, chord[(bar % 2) * 4 + n], bar * 2.18, 1.9, 90 + n * 5, um);

        // A reverb bus with sends.
        auto bus = model::addTrack (project, "Reverb", um, -1, model::busKind);
        auto busChain = model::chainFor (project, bus[ids::id].toString());
        auto reverb = model::addBuiltinInsert (busChain, "reverb", 0, um);
        juce::ignoreUnused (reverb);

        for (int i = 0; i < 2; ++i)
        {
            auto track = project.getChild (i);
            auto chain = model::chainFor (project, track[ids::id].toString());
            model::addBuiltinInsert (chain, "eq", 0, um);
            model::addBuiltinInsert (chain, "compressor", 1, um);
            model::addSend (chain, bus[ids::id].toString(), 0.4, um);
        }

        // Volume automation on the vocal.
        auto vox = project.getChild (0);
        vox.setProperty (ids::showAutomation, true, nullptr);
        auto lane = model::laneFor (project, vox[ids::id].toString(), model::volumeParam, true);
        model::addPoint (lane, 4.0, 0.6, um);
        model::addPoint (lane, 9.0, 0.9, um);
        model::addPoint (lane, 14.0, 0.75, um);
        model::addPoint (lane, 20.0, 1.0, um);

        // A limiter on the master, and the Master Bus Compressor working.
        auto masterChain = model::chainFor (project, model::masterOwner);
        model::addBuiltinInsert (masterChain, "limiter", 0, um);
        project.setProperty (ids::busCompOn, true, nullptr);
        project.setProperty (ids::busCompThreshold, -18.0, nullptr);

        project.setProperty (ids::cycleEnabled, true, nullptr);
        project.setProperty (ids::cycleStart, 4.36, nullptr);
        project.setProperty (ids::cycleEnd, 13.09, nullptr);

        main.setProject (project, {});
        main.timeline.pixelsPerSecond = 38.0;
        main.timeline.selectedTrackId = project.getChild (0)[ids::id].toString();
        main.timeline.changed();
        main.undoManager.clearUndoHistory();
    }
};

} // namespace riff

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    riff::ConsoleLook look;
    juce::LookAndFeel::setDefaultLookAndFeel (&look);
    const auto folder = (argc > 1 && juce::String (argv[1]) != "--import") ? juce::File (juce::String (argv[1]))
                                 : juce::File::getCurrentWorkingDirectory().getChildFile ("snapshots");
    if (argc > 2 && juce::String (argv[1]) == "fx")
    {
        juce::StringArray types;
        for (int a = 3; a < argc; ++a)
            types.add (argv[a]);
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).effectsOnly (types);
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "nmxconvert")
    {
        // The sound library's audio: each line "out|maxSeconds|startSample|gainDb|in@gainDb+in@gainDb...":
        // the inputs mixed (mono goes to both sides), trimmed where it has died away, capped, faded, 44.1 kHz, Ogg Vorbis
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        juce::OggVorbisAudioFormat ogg;
        int done = 0, failed = 0;
        for (const auto& line : juce::StringArray::fromLines (juce::File (juce::String (argv[2])).loadFileAsString()))
        {
            const auto parts = juce::StringArray::fromTokens (line, "|", "");
            if (parts.size() < 5) continue;
            const juce::File out (parts[0]);
            const auto maxSeconds = parts[1].getDoubleValue();
            const auto start = parts[2].getLargeIntValue();
            const auto gain = juce::Decibels::decibelsToGain (parts[3].getFloatValue());
            juce::AudioBuffer<float> mix;
            double rate = 0.0;
            bool ok = true;
            for (const auto& input : juce::StringArray::fromTokens (parts[4], "+", ""))
            {
                const auto path = input.upToLastOccurrenceOf ("@", false, false);
                const auto g = juce::Decibels::decibelsToGain (input.fromLastOccurrenceOf ("@", false, false).getFloatValue());
                std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (juce::File (path)));
                if (reader == nullptr) { ok = false; std::cout << "cannot read " << path << std::endl; break; }
                const auto from = juce::jlimit ((juce::int64) 0, reader->lengthInSamples, start);
                const auto length = (int) std::min (reader->lengthInSamples - from, (juce::int64) (reader->sampleRate * (maxSeconds + 0.5)));
                juce::AudioBuffer<float> b ((int) std::min (2u, reader->numChannels), std::max (1, length));
                reader->read (&b, 0, length, from, true, true);
                if (rate == 0.0) rate = reader->sampleRate;
                if (mix.getNumSamples() == 0) mix.setSize (2, b.getNumSamples(), false, true, false), mix.clear();
                if (b.getNumSamples() > mix.getNumSamples()) mix.setSize (2, b.getNumSamples(), true, true, false);
                for (int c = 0; c < 2; ++c)
                    mix.addFrom (c, 0, b, std::min (c, b.getNumChannels() - 1), 0, b.getNumSamples(), g * gain);
            }
            if (! ok || mix.getNumSamples() == 0 || rate <= 0.0) { ++failed; continue; }
            // mono if both sides are the same
            bool mono = true;
            for (int i = 0; i < mix.getNumSamples() && mono; ++i)
                mono = std::abs (mix.getSample (0, i) - mix.getSample (1, i)) < 1.0e-5f;
            // to 44.1 kHz
            if (std::abs (rate - 44100.0) > 1.0)
            {
                const auto ratio = rate / 44100.0;
                juce::AudioBuffer<float> r (2, (int) (mix.getNumSamples() / ratio));
                for (int c = 0; c < 2; ++c)
                {
                    juce::LagrangeInterpolator li;
                    li.process (ratio, mix.getReadPointer (c), r.getWritePointer (c), r.getNumSamples());
                }
                mix = std::move (r);
                rate = 44100.0;
            }
            // where it has died away (60 dB under its peak, for good), capped
            const auto peak = std::max (mix.getMagnitude (0, 0, mix.getNumSamples()), 1.0e-6f);
            int end = mix.getNumSamples();
            const auto floor = peak * 0.001f;
            while (end > 0 && std::abs (mix.getSample (0, end - 1)) < floor && std::abs (mix.getSample (1, end - 1)) < floor) --end;
            end = std::min (end + (int) (0.05 * rate), mix.getNumSamples());
            const auto capped = (int) (maxSeconds * rate);
            const auto fade = end > capped ? (int) (0.4 * rate) : (int) (0.02 * rate);
            end = std::min (end, capped);
            mix.setSize (2, std::max (1, end), true);
            mix.applyGainRamp (0, std::max (0, end - fade), std::min (fade, end), 1.0f, 0.0f);
            out.getParentDirectory().createDirectory();
            out.deleteFile();
            auto stream = std::make_unique<juce::FileOutputStream> (out);
            std::unique_ptr<juce::AudioFormatWriter> writer (ogg.createWriterFor (stream.get(), 44100.0, mono ? 1u : 2u, 16, {}, mono ? 4 : 5));
            if (writer == nullptr) { ++failed; continue; }
            stream.release();
            writer->writeFromAudioSampleBuffer (mix, 0, mix.getNumSamples());
            ++done;
        }
        std::cout << "converted " << done << ", failed " << failed << std::endl;
        return failed > 0 ? 1 : 0;
    }
    if (argc > 2 && juce::String (argv[1]) == "docsdump")
    {
        // The facts the manual is made from: every command (with its keys), every stock effect, Nemix's sounds
        const auto keyText = [] (const juce::KeyPress& k)
        {
            juce::StringArray parts;
            const auto m = k.getModifiers();
            if (m.isCtrlDown() && m.isCommandDown()) {}
            if (m.isCommandDown()) parts.add ("Cmd/Ctrl");
           #if ! JUCE_MAC
           #endif
            if (m.isAltDown()) parts.add ("Option/Alt");
            if (m.isShiftDown()) parts.add ("Shift");
            parts.add (juce::KeyPress (k.getKeyCode()).getTextDescription().toUpperCase());
            return parts.joinIntoString ("+");
        };
        auto root = std::make_unique<juce::DynamicObject>();
        juce::Array<juce::var> commandList;
        for (const auto& c : riff::commands::all())
        {
            auto o = std::make_unique<juce::DynamicObject>();
            o->setProperty ("name", juce::String (c.name));
            o->setProperty ("menu", juce::String (c.category));
            o->setProperty ("description", juce::String (c.description));
            juce::Array<juce::var> keys;
            for (const auto& k : riff::commands::keysFor (riff::commands::presetNames()[0], c.id))
                keys.add (keyText (k));
            o->setProperty ("keys", keys);
            commandList.add (juce::var (o.release()));
        }
        root->setProperty ("commands", commandList);
        juce::Array<juce::var> effects;
        for (const auto& e : riff::builtInEffects())
        {
            auto o = std::make_unique<juce::DynamicObject>();
            o->setProperty ("type", e.type);
            o->setProperty ("name", e.name);
            o->setProperty ("category", e.category);
            juce::Array<juce::var> ps;
            for (const auto& p : e.params)
            {
                if (p.id.startsWith ("learn") || p.id.startsWith ("tpl") || p.id.startsWith ("cur")) continue;
                auto q = std::make_unique<juce::DynamicObject>();
                q->setProperty ("id", p.id);
                q->setProperty ("name", p.name);
                q->setProperty ("unit", p.suffix.trim());
                q->setProperty ("min", p.min);
                q->setProperty ("max", p.max);
                q->setProperty ("default", p.defaultValue);
                juce::Array<juce::var> choices;
                for (const auto& c : p.choices) choices.add (c);
                q->setProperty ("choices", choices);
                ps.add (juce::var (q.release()));
            }
            o->setProperty ("params", ps);
            effects.add (juce::var (o.release()));
        }
        root->setProperty ("effects", effects);
        juce::Array<juce::var> presets;
        for (const auto& p : riff::nemix::factoryPresets())
        {
            auto o = std::make_unique<juce::DynamicObject>();
            o->setProperty ("name", p.name);
            o->setProperty ("category", p.category);
            o->setProperty ("genres", p.genres.joinIntoString (", "));
            o->setProperty ("recorded", p.needsLibrary);
            presets.add (juce::var (o.release()));
        }
        root->setProperty ("nemixPresets", presets);
        juce::Array<juce::var> library;
        for (const auto& e : riff::nemix::samples::catalogue())
            library.add (e.name + "|" + e.category);
        root->setProperty ("library", library);
        juce::Array<juce::var> tables;
        for (const auto& t : riff::nemix::tableNames()) tables.add (t);
        root->setProperty ("wavetables", tables);
        juce::File (juce::String (argv[2])).replaceWithText (juce::JSON::toString (juce::var (root.release())));
        std::cout << "wrote " << argv[2] << std::endl;
        return 0;
    }
    if (argc > 3 && juce::String (argv[1]) == "nemixdemo")
    {
        // A short demo of a sound: chords for keys and pads, a line for basses, a beat for kits (120 BPM, 4 bars)
        const juce::String name (argv[2]);
        const riff::nemix::Preset* preset = nullptr;
        for (const auto& p : riff::nemix::factoryPresets())
            if (p.name == name) preset = &p;
        if (preset == nullptr) { std::cout << "no preset " << name << std::endl; return 1; }
        riff::Nemix synth;
        for (const auto& [i, v] : preset->sound) synth.setParameter (i, v);
        if (preset->needsLibrary)
            riff::nemix::samples::waitUntilLoaded (juce::roundToInt (synth.getParameter (riff::nemix::indexOf ("smpInst"))));
        constexpr double rate = 44100.0;
        synth.prepare (rate, 512);
        struct Note { double at, length; int key; float velocity; };
        std::vector<Note> notes;
        const auto beat = 0.5;
        const auto& c = preset->category;
        if (c == "Drums")
        {
            for (int bar = 0; bar < 4; ++bar)
                for (int s = 0; s < 8; ++s)
                {
                    const auto t = (bar * 8 + s) * beat * 0.5;
                    notes.push_back ({ t, 0.1, s == 7 && bar == 3 ? 46 : 42, s % 2 == 0 ? 0.8f : 0.55f });
                    if (s == 0 || s == 3 || s == 5) notes.push_back ({ t, 0.1, 36, 0.9f });
                    if (s == 2 || s == 6) notes.push_back ({ t, 0.1, 38, 0.85f });
                }
            notes.push_back ({ 0.0, 0.1, 49, 0.9f });
        }
        else if (c == "Bass")
        {
            const int roots[] { 36, 33, 29, 31 };
            for (int bar = 0; bar < 4; ++bar)
                for (int s = 0; s < 4; ++s)
                    notes.push_back ({ (bar * 4 + s) * beat, beat * 0.8, roots[bar] + (s == 3 ? 7 : 0), s == 0 ? 0.9f : 0.7f });
        }
        else
        {
            const int chords[4][3] { { 60, 64, 67 }, { 57, 60, 64 }, { 53, 57, 60 }, { 55, 59, 62 } };
            const auto melodic = c == "Strings" || c == "Brass" || c == "Winds";
            for (int bar = 0; bar < 4; ++bar)
            {
                if (melodic)
                    for (int s = 0; s < 3; ++s) notes.push_back ({ bar * 4 * beat + s * beat * 1.33, beat * 1.2, chords[bar][s] + (c == "Brass" || c == "Winds" ? 0 : 0), 0.8f });
                else
                    for (const auto k : chords[bar]) notes.push_back ({ bar * 4 * beat, beat * 3.6, k, 0.8f });
            }
        }
        const auto seconds = 4 * 4 * beat + 2.5;
        juce::AudioBuffer<float> out (2, (int) (seconds * rate));
        out.clear();
        std::vector<float> l (512), r (512);
        for (int pos = 0; pos < out.getNumSamples(); pos += 512)
        {
            const auto n = std::min (512, out.getNumSamples() - pos);
            juce::MidiBuffer midi;
            for (const auto& note : notes)
            {
                const auto on = (int) (note.at * rate) - pos, off = (int) ((note.at + note.length) * rate) - pos;
                if (on >= 0 && on < n) midi.addEvent (juce::MidiMessage::noteOn (1, note.key, note.velocity), on);
                if (off >= 0 && off < n) midi.addEvent (juce::MidiMessage::noteOff (1, note.key), off);
            }
            synth.setPosition (pos, true, 120.0);
            synth.render (l.data(), r.data(), n, midi);
            out.copyFrom (0, pos, l.data(), n);
            out.copyFrom (1, pos, r.data(), n);
        }
        const auto file = juce::File (juce::String (argv[3]));
        file.deleteFile();
        auto stream = std::make_unique<juce::FileOutputStream> (file);
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), rate, 2, 16, {}, 0));
        stream.release();
        writer->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
        std::cout << "wrote " << file.getFullPathName() << " peak " << out.getMagnitude (0, out.getNumSamples()) << std::endl;
        return 0;
    }
    if (argc > 1 && juce::String (argv[1]) == "nemixperf")
    {
        // How long Nemix takes: heavy sounds, a four-note chord, ten seconds of audio
        for (const auto* name : { "Supersaw Lead", "Dubstep Growl Yoy", "Warm Analog Pad", "808 Classic", "Future Bass Supersaw Chords" })
        {
            riff::Nemix synth;
            for (const auto& p : riff::nemix::factoryPresets())
                if (p.name == name)
                    for (const auto& [i, v] : p.sound) synth.setParameter (i, v);
            synth.prepare (48000.0, 512);
            juce::MidiBuffer chord;
            for (auto n : { 48, 55, 60, 64 }) chord.addEvent (juce::MidiMessage::noteOn (1, n, 0.9f), 0);
            std::vector<float> l (512), r (512);
            const auto start = juce::Time::getMillisecondCounterHiRes();
            const auto blocks = (int) (10.0 * 48000.0 / 512);
            for (int b = 0; b < blocks; ++b)
                synth.render (l.data(), r.data(), 512, b == 0 ? chord : juce::MidiBuffer());
            const auto ms = juce::Time::getMillisecondCounterHiRes() - start;
            std::cout << name << ": " << ms / 100.0 << " % of one core (4 notes)" << std::endl;
        }
        return 0;
    }
    if (argc > 1 && juce::String (argv[1]) == "audiojitter")
    {
        // How steady the audio thread's load is: a heavy song (Nemix tracks with chords, effects, two buses), each
        // device block's processing time against the time it plays for, as a device would call it (in real time).
        const int numTracks = argc > 2 ? juce::String (argv[2]).getIntValue() : 16;
        const int block = argc > 3 ? juce::String (argv[3]).getIntValue() : 128;
        const int ahead = argc > 4 ? juce::String (argv[4]).getIntValue() : 0;
        const double rate = 48000.0, seconds = juce::SystemStats::getEnvironmentVariable ("RIFF_JITTER_SECONDS", "12").getDoubleValue();
        riff::AudioEngine engine;
        riff::AudioFileCache cache { engine.getFormatManager() };
        riff::InstrumentRack rack;
        riff::ProjectPlayer player { engine, cache, &rack };
        auto project = riff::model::createProject();
        project.setProperty (riff::ids::tempo, 120.0, nullptr);
        const char* sounds[] { "Supersaw Lead", "Warm Analog Pad", "Future Bass Supersaw Chords", "808 Classic", "Grand Piano",
                               "Finger Bass", "Rock Kit Room", "Dubstep Growl Yoy" };
        auto reverbBus = riff::model::addTrack (project, "Reverb", nullptr, -1, riff::model::busKind);
        riff::model::addBuiltinInsert (riff::model::chainFor (project, reverbBus[riff::ids::id].toString()), "studioReverb", -1, nullptr);
        auto delayBus = riff::model::addTrack (project, "Delay", nullptr, -1, riff::model::busKind);
        riff::model::addBuiltinInsert (riff::model::chainFor (project, delayBus[riff::ids::id].toString()), "stereoDelay", -1, nullptr);
        for (int t = 0; t < numTracks; ++t)
        {
            auto track = riff::model::addTrack (project, "T" + juce::String (t), nullptr, -1, riff::model::instrumentKind);
            track.setProperty (riff::ids::instrument, "nemix", nullptr);
            const juce::String name (sounds[t % 8]);
            for (const auto& pr : riff::nemix::factoryPresets())
                if (pr.name == name)
                    riff::nemixstate::load (riff::nemixstate::getOrCreate (track, nullptr), pr.sound, pr.name, nullptr);
            auto region = riff::model::addMidiRegion (track, 0.0, seconds + 2.0, nullptr);
            // chords every half bar, staggered per track so voices start at different blocks
            for (double beat = 0.0; beat < (seconds + 2.0) * 2.0; beat += 2.0)
                for (int k = 0; k < 3; ++k)
                    riff::model::addNote (region, 48 + (t % 4) * 5 + k * 4, beat + 0.03 * (t % 7), 1.8, 100, nullptr);
            const auto chain = riff::model::chainFor (project, track[riff::ids::id].toString());
            riff::model::addBuiltinInsert (chain, "channelEq", -1, nullptr);
            riff::model::addBuiltinInsert (chain, "studioComp", -1, nullptr);
            riff::model::addSend (chain, reverbBus[riff::ids::id].toString(), 0.3, nullptr);
            if (t % 3 == 0) riff::model::addSend (chain, delayBus[riff::ids::id].toString(), 0.2, nullptr);
        }
        for (int i = 0; i < 64; ++i) riff::nemix::samples::waitUntilLoaded (i, 20000);
        engine.setProcessAhead (ahead);
        if (const auto w = juce::SystemStats::getEnvironmentVariable ("RIFF_WORKERS", {}); w.isNotEmpty()) engine.setRenderThreads (w.getIntValue());
        engine.prepare (rate, block);
        player.setProject (project);
        player.rebuildNow();
        engine.play();

        const int blocks = (int) (seconds * rate / block);
        std::vector<double> took ((size_t) blocks);
        juce::AudioBuffer<float> out (2, block);
        const double period = block / rate;
        auto due = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        std::atomic<bool> doneFlag { false };
        // The device: a realtime thread calling every `period`
        struct Device final : juce::Thread
        {
            std::function<void()> body;
            Device() : juce::Thread ("device") {}
            void run() override { body(); }
        } device;
        int lastOverloads = 0;
        const bool dumpGaps = juce::SystemStats::getEnvironmentVariable ("RIFF_JITTER_GAPS", {}).isNotEmpty();
        device.body = [&]
        {
            for (int b = 0; b < blocks; ++b)
            {
                due += period;
                const auto t0 = juce::Time::getHighResolutionTicks();
                engine.render (nullptr, 0, out.getArrayOfWritePointers(), 2, block);
                took[(size_t) b] = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) / period;
                if (const auto o = engine.takeLoad().overloads; o != lastOverloads)
                {
                    lastOverloads = o;
                    if (dumpGaps) std::cout << "gap at block " << b << " (" << juce::String (b * period, 3) << " s)" << std::endl;
                }
                for (;;)
                {
                    const auto wait = due - juce::Time::getMillisecondCounterHiRes() / 1000.0;
                    if (wait <= 0.0) break;
                    if (wait > 0.0012) juce::Thread::sleep (1); else juce::Thread::sleep (0);
                }
            }
            doneFlag = true;
        };
        device.startRealtimeThread (juce::Thread::RealtimeOptions{}.withApproximateAudioProcessingTime (block, rate));
        while (! doneFlag) juce::Thread::sleep (50);
        device.stopThread (1000);

        if (juce::SystemStats::getEnvironmentVariable ("RIFF_JITTER_DUMP", {}).isNotEmpty())
            for (int b = 0; b < blocks; ++b)
                if (took[(size_t) b] > 0.35) std::cout << "block " << b << " (" << juce::String (b * period, 3) << " s, beat " << juce::String (b * period * 2.0, 2) << "): " << juce::String (took[(size_t) b] * 100, 1) << "%" << std::endl;
        // Skip the first second (sounds loading, voices starting)
        std::vector<double> v (took.begin() + juce::jmin ((int) took.size(), (int) (rate / block)), took.end());
        std::sort (v.begin(), v.end());
        double mean = 0; for (auto x : v) mean += x; mean /= juce::jmax ((size_t) 1, v.size());
        const auto pct = [&] (double p) { return v.empty() ? 0.0 : v[(size_t) juce::jlimit (0, (int) v.size() - 1, (int) (p * (double) v.size()))]; };
        int over = 0; for (auto x : v) if (x > 1.0) ++over;
        std::cout << "tracks " << numTracks << ", block " << block << ", ahead " << ahead << ", workers " << engine.getRenderThreads()
                  << ": mean " << juce::String (mean * 100, 1) << "%, p50 " << juce::String (pct (0.5) * 100, 1)
                  << "%, p90 " << juce::String (pct (0.9) * 100, 1) << "%, p99 " << juce::String (pct (0.99) * 100, 1)
                  << "%, max " << juce::String ((v.empty() ? 0.0 : v.back()) * 100, 1) << "%, overloads " << over << " of " << v.size()
                  << ", engine-counted overloads " << engine.takeLoad().overloads << std::endl;
        engine.stop();
        return 0;
    }
    if (argc > 2 && juce::String (argv[1]) == "manual")
    {
        // The manual window: a few chapters, and a search
        const auto dir = juce::File (juce::String (argv[2]));
        dir.createDirectory();
        int result = 0;
        {
            riff::ManualPanel panel;
            panel.setSize (1180, 820);
            const auto shot = [&] (const juce::String& name)
            {
                const auto image = panel.createComponentSnapshot (panel.getLocalBounds());
                auto file = dir.getChildFile (name);
                file.deleteFile();
                juce::FileOutputStream stream (file);
                juce::PNGImageFormat().writeImageToStream (image, stream);
                std::cout << "wrote " << file.getFullPathName() << "\n";
            };
            std::cout << riff::manual::chapters().size() << " chapters in " << riff::manual::folder().getFullPathName() << "\n";
            if (riff::manual::chapters().empty()) result = 1;
            shot ("manual-start.png");
            for (const auto* title : { "The Main Window", "The Mixer", "Nemix", "Dynamics Effects", "Key Commands" })
            {
                panel.showChapter (title);
                shot ("manual-" + riff::manual::Chapter { {}, title }.title.toLowerCase().replaceCharacter (' ', '-') + ".png");
            }
            panel.showChapter ("take folder");
            shot ("manual-search.png");
        }
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return result;
    }
    if (argc > 2 && juce::String (argv[1]) == "nemix")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).nemixOnly (argc > 3 ? juce::String (argv[3]) : juce::String());
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "audit")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).auditEffects();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "perf")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).perfOnly();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "meter")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).meterOnly();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "paintprof")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).paintProfile();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "layout")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).layoutOnly();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "stretch")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).stretchOnly();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "idle")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).idleOnly();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "library")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).libraryOnly();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "automix")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).automixOnly();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "studio")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).studioOnly();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "vu")
    {
        // Every shared meter, each at three readings: vu.png
        const int cw = 300, ch = 170, pad = 24, top = 44;
        const char* rows[] { "Classic (drawn) - gain reduction", "Black compression meter - gain reduction",
                             "Cream VU - gain reduction", "Amber VU - gain reduction", "Amber VU - level (strip VU)",
                             "Strip compression meter - gain reduction" };
        const float readings[3][2] { { 0.0f, -20.0f }, { 6.0f, -7.0f }, { 14.0f, 0.0f } };
        const int W = pad + 3 * (cw + pad), H = 6 * (ch + top) + pad;
        juce::Image img (juce::Image::ARGB, W, H, true);
        {
            juce::Graphics g (img);
            g.fillAll (juce::Colour (0xff1a1c20));
            for (int r = 0; r < 6; ++r)
            {
                const int y = r * (ch + top) + pad;
                g.setColour (juce::Colours::white);
                g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
                g.drawText (juce::String (r + 1) + ".  " + rows[r], pad, y, W - 2 * pad, 24, juce::Justification::centredLeft);
                for (int c = 0; c < 3; ++c)
                {
                    const juce::Rectangle<float> area ((float) (pad + c * (cw + pad)), (float) (y + 30), (float) cw, (float) ch - 14);
                    if (r <= 3)
                    {
                        riff::looks::setMeterStyleOverride (r);   // 0 classic (none: drawn), 1 black, 2 cream, 3 amber
                        riff::GainReductionMeter m;
                        m.setBounds (area.toNearestInt().withPosition (0, 0));
                        for (int k = 0; k < 60; ++k) m.push (readings[c][0]);
                        juce::Graphics::ScopedSaveState s (g);
                        g.setOrigin (area.getPosition().toInt());
                        m.paintEntireComponent (g, false);
                    }
                    else if (r == 4)
                        riff::looks::drawLevelVu (g, area, readings[c][1], false);
                    else
                        riff::looks::drawStripCompMeter (g, area.withSizeKeepingCentre (cw, cw * 0.45f), readings[c][0]);
                    g.setColour (juce::Colours::white.withAlpha (0.6f));
                    g.setFont (juce::FontOptions (12.0f));
                    g.drawText (r == 4 ? juce::String (readings[c][1], 0) + " VU" : juce::String (readings[c][0], 0) + " dB reduction",
                                area.toNearestInt().withTop ((int) area.getBottom()).withHeight (14), juce::Justification::centred);
                }
            }
            riff::looks::setMeterStyleOverride (-2);
        }
        const juce::File dir { juce::String (argv[2]) };
        dir.createDirectory();
        auto f = dir.getChildFile ("vu.png");
        f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (img, out);
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return 0;
    }
    if (argc > 2 && juce::String (argv[1]) == "newproject")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).newProjectOnly();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "winmenu")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).windowsMenuOnly();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "consoles")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).consolesOnly();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    if (argc > 2 && juce::String (argv[1]) == "mixer")
    {
        const auto r = riff::SnapshotTool (juce::File (juce::String (argv[2]))).mixerOnly();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return r;
    }
    const auto result = (argc > 2 && juce::String (argv[1]) == "--import")
                       ? riff::SnapshotTool (juce::File::getCurrentWorkingDirectory()).importTest (juce::File (juce::String (argv[2])))
                       : riff::SnapshotTool (folder).run();
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    return result;
}
