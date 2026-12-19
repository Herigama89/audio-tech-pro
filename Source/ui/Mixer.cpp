#include "Profile.h"
#include "Mixer.h"
#include "MasterSection.h"
#include "../engine/studio/Studio.h"
#include "Eco.h"
#include "InsertBar.h"
#include "Skin.h"
#include "RoutingMenu.h"
#include "Looks.h"
#include "ControlMenu.h"
#include "Theme.h"
#include "../model/Project.h"
#include "../engine/BuiltInEffects.h"
#include "../engine/MasterBusCompressor.h"
#include "../engine/ConsoleChannel.h"

namespace riff
{

namespace
{
    constexpr double minDb = -60.0;
    double gainToDb (double g) { return g <= 0.0 ? minDb : juce::jmax (minDb, juce::Decibels::gainToDecibels (g)); }
    double dbToGain (double db) { return db <= minDb + 0.01 ? 0.0 : juce::Decibels::decibelsToGain (db); }

    /** Text on the strip's slots: white on the dark slots, dark ink on Studio White's light ones. */
    juce::Colour slotInk (bool used) { return theme::whiteSkin() ? (used ? theme::stripInk : theme::stripInkDim) : (used ? juce::Colours::white : juce::Colour (0xffd6d9dc)); }

    juce::String insertName (const juce::ValueTree& insert)
    {
        if (insert[ids::kind].toString() == model::pluginKind)
        {
            juce::PluginDescription d;
            if (auto xml = juce::parseXML (insert[ids::pluginDescription].toString()); xml != nullptr && d.loadFromXml (*xml))
                return d.name;
            return "Plugin";
        }

        if (const auto* info = findBuiltInEffect (insert[ids::effect].toString()))
            return info->name;

        return "?";
    }
}

//==============================================================================
// ChannelStrip
//==============================================================================
ChannelStrip::ChannelStrip (MixerPanel& o, juce::ValueTree p, juce::ValueTree t)
    : owner (o), project (p), track (t)
{
    // (The strip's face - art, texture, printing - is drawn once into a picture and kept: see paint(). Its meter,
    // knobs and keys redraw on their own, without touching it.)
    setOpaque (true);   // (its face covers it all: what's behind needn't be drawn first)

    if (isMaster())
    {
        look::key (multiMeterKey, look::Key::console);
        multiMeterKey.setTooltip ("MultiMeter: the master's levels, loudness (LUFS), stereo image and spectrum");
        multiMeterKey.setWantsKeyboardFocus (false);
        multiMeterKey.onClick = [this] { if (owner.onOpenMultiMeter) owner.onOpenMultiMeter(); };
        addAndMakeVisible (multiMeterKey);
        look::key (bounceKey, look::Key::console);
        bounceKey.setTooltip ("Bounce: the song (or the cycle) to a file");
        bounceKey.setWantsKeyboardFocus (false);
        bounceKey.onClick = [this] { if (owner.onBounce) owner.onBounce(); };
        addAndMakeVisible (bounceKey);
    }
    if (track.isValid())
        addMouseListener (&selectOnClick, true);

    if (! isMaster())
    {
        // EQ and Dynamics knobs on the artwork
        using S = console::StripControl;
        setupConsoleKnob (hfKnob,  ids::consoleHF,  S::hf,  -ConsoleChannel::maxGainDb, ConsoleChannel::maxGainDb, "HF 8 kHz", " dB");
        setupConsoleKnob (hmfKnob, ids::consoleHMF, S::hmf, -ConsoleChannel::maxGainDb, ConsoleChannel::maxGainDb, "HMF 2.5 kHz", " dB");
        setupConsoleKnob (lmfKnob, ids::consoleLMF, S::lmf, -ConsoleChannel::maxGainDb, ConsoleChannel::maxGainDb, "LMF 400 Hz", " dB");
        setupConsoleKnob (lfKnob,  ids::consoleLF,  S::lf,  -ConsoleChannel::maxGainDb, ConsoleChannel::maxGainDb, "LF 100 Hz", " dB");
        setupConsoleKnob (dynKnob, ids::consoleDynamics, S::dynamics, 0.0, ConsoleChannel::maxDynamics, "Dynamics", "");

        consoleInButton.setTooltip ("EQ in");
        consoleInButton.onClick = [this] { toggleStripSwitch (console::StripControl::eqIn, ids::consoleIn, "EQ in"); };
        dynInButton.setTooltip ("Dynamics in");
        dynInButton.onClick = [this] { toggleStripSwitch (console::StripControl::dynIn, ids::consoleDynIn, "Dynamics in"); };
        consoleInButton.addMouseListener (this, false);
        dynInButton.addMouseListener (this, false);
        addAndMakeVisible (consoleInButton);
        addAndMakeVisible (dynInButton);

        // The strip's IN key: the whole channel strip (built-in or plugin) in or out; a plugin stays loaded.
        stripInButton.setTooltip ("Channel strip IN: switch the whole strip (EQ, dynamics, or your strip plugin) in or out");
        stripInButton.onClick = [this]
        {
            auto& um = owner.getUndoManager();
            um.beginNewTransaction ("Channel strip in");
            track.setProperty (ids::stripIn, ! (bool) track.getProperty (ids::stripIn, true), &um);
        };
        addAndMakeVisible (stripInButton);
        stripPowerKey.setTooltip ("Channel strip in or out (its EQ and dynamics, or your strip plugin) - lit when in");
        stripPowerKey.onClick = stripInButton.onClick;
        addChildComponent (stripPowerKey);
        foldKey.setTooltip ("Open or close this stack: its channels shown here (and in the tracks area), or folded away");
        foldKey.onClick = [this]
        {
            track.setProperty (ids::collapsed, ! (bool) track[ids::collapsed], nullptr);   // (a view, as in the tracks area: no undo step)
        };
        addChildComponent (foldKey);

        // A VCA (or folder stack) strip is just a fader with mute and solo.
        if (isVca())
            for (auto* c : std::initializer_list<juce::Component*> { &hfKnob, &hmfKnob, &lmfKnob, &lfKnob, &dynKnob, &consoleInButton, &dynInButton, &stripInButton, &stripPowerKey })
                c->setVisible (false);

        muteButton.setTooltip ("Mute");
        soloButton.setTooltip ("Solo");
        // Mute and solo act on every selected track when this one is among them (as in Logic).
        auto toggle = [this] (const juce::Identifier& flag, const juce::String& undoName)
        {
            auto& um = owner.getUndoManager();
            um.beginNewTransaction (undoName);
            const auto value = ! (bool) track[flag];
            for (auto other : routing::linkedTracks (project, track, selected ? owner.getSelectedTrackIds() : juce::StringArray(),
                                                     flag == ids::mute ? "Mute" : "Solo"))
                other.setProperty (flag, value, &um);
        };
        muteButton.onClick = [toggle] { toggle (ids::mute, "Mute"); };
        soloButton.onClick = [toggle] { toggle (ids::solo, "Solo"); };
        addAndMakeVisible (muteButton);
        addAndMakeVisible (soloButton);

        armKey.setTooltip ("Record enable (the same as the track's R in the tracks area)");
        monitorKey.setTooltip ("Input monitoring: hear the input through this channel (the same as the track's I)");
        armKey.onClick = [this]
        {
            auto& um = owner.getUndoManager();
            um.beginNewTransaction ("Record enable");
            const auto value = ! (bool) track[ids::armed];
            for (auto other : routing::linkedTracks (project, track, selected ? owner.getSelectedTrackIds() : juce::StringArray(), "Record"))
                if (! model::isBusTrack (other) && ! model::isVcaTrack (other))
                    other.setProperty (ids::armed, value, &um);
        };
        monitorKey.onClick = [this]
        {
            auto& um = owner.getUndoManager();
            um.beginNewTransaction ("Input monitoring");
            const auto value = ! (bool) track[ids::monitor];
            for (auto other : routing::actingTracks (project, track, selected ? owner.getSelectedTrackIds() : juce::StringArray()))
                if (! model::isBusTrack (other) && ! model::isVcaTrack (other))
                    other.setProperty (ids::monitor, value, &um);
        };
        for (auto* k : { &armKey, &monitorKey })
        {
            k->setWantsKeyboardFocus (false);
            addChildComponent (k);
            k->setVisible (canRecord());
        }

        // The two displays under Dynamics: its amount, and pan (drag sideways)
        dynLabel.setJustificationType (juce::Justification::centred);
        dynLabel.setColour (juce::Label::textColourId, theme::stripInk);

        // The knobs, keys and lamps are the picture's (printed on the strip art).
        for (auto* k : std::initializer_list<juce::Component*> { &hfKnob, &hmfKnob, &lmfKnob, &lfKnob, &dynKnob, &panKnob })
            look::onLight (*k);
        for (auto* k : { &hfKnob, &hmfKnob, &lmfKnob, &lfKnob })
            k->useSkin (skin::knobBlack(), juce::Colours::white);
        dynKnob.useSkin (skin::knobWhite(), juce::Colour (0xff141516));
        // (Console caps knobs: each section's cap colour, the pan knob for pan)
        hfKnob.setCap (juce::Colour (0xffc8312a));
        hmfKnob.setCap (juce::Colour (0xff3e9b3c));
        lmfKnob.setCap (juce::Colour (0xff2c5fbf));
        lfKnob.setCap (juce::Colour (0xff4a3020));
        dynKnob.setCap (juce::Colour (0xffe8e8e6));
        panKnob.getProperties().set ("atpPan", true);
        for (auto* k : { &muteButton, &soloButton, &stripInButton })
            k->onArt = true;
        consoleInButton.onArt = dynInButton.onArt = true;
        dynLabel.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (dynLabel);
        dynLabel.setVisible (! isVca());

        panKnob.setRange (-1.0, 1.0, 0.01);
        panKnob.textFromValueFunction = [] (double value)
        {
            const auto amount = juce::roundToInt (std::abs (value) * 64.0);
            return amount == 0 ? juce::String ("C") : (value < 0 ? "L" : "R") + juce::String (amount);
        };
        panKnob.setDoubleClickReturnValue (true, 0.0);
        panKnob.setTooltip ("Pan: drag left or right; double-click to centre");
        panKnob.onDragStart = [this]
        {
            owner.getUndoManager().beginNewTransaction ("Pan");
            // The other selected channels' pans move by the same amount (as in Logic).
            panStart.clear();
            panDragStart = panKnob.getValue();
            for (const auto& other : acting())
                if (other != track)
                    panStart[other[ids::id].toString()] = (double) other.getProperty (ids::pan, 0.0);
            if (auto* w = AutomationWriter::current())
                w->begin (track[ids::id].toString(), model::panParam, panKnob.getValue());
        };
        panKnob.onDragEnd = [this]
        {
            panStart.clear();
            if (auto* w = AutomationWriter::current())
                w->end (track[ids::id].toString(), model::panParam);
        };
        panKnob.onValueChange = [this]
        {
            const auto delta = panKnob.getValue() - panDragStart;
            for (const auto& [id, start] : panStart)
                if (auto other = model::findById (project, id); other.isValid())
                    other.setProperty (ids::pan, juce::jlimit (-1.0, 1.0, start + delta), &owner.getUndoManager());
            if (auto* w = AutomationWriter::current(); w != nullptr && w->move (track[ids::id].toString(), model::panParam, panKnob.getValue()))
                return;   // written as automation
            track.setProperty (ids::pan, panKnob.getValue(), &owner.getUndoManager());
        };
        panKnob.onRightClick = [this] (const juce::MouseEvent&)
        {
            showControlMenu (panKnob, model::panParam, "Pan", [this]
            {
                owner.getUndoManager().beginNewTransaction ("Pan");
                for (auto t2 : acting())
                    t2.setProperty (ids::pan, 0.0, &owner.getUndoManager());
            });
        };
        addAndMakeVisible (panKnob);
        panKnob.setVisible (! isVca());

        // Compact mode's EQ tag: lit while the strip's EQ / Dynamics (or strip plugin) is working; click to open it.
        look::key (consoleTag, look::Key::console);
        consoleTag.setColour (juce::TextButton::buttonOnColourId, theme::knobArc);
        consoleTag.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        consoleTag.setTooltip ("The channel strip's EQ and Dynamics: lit when they're working. Click to open them; "
                               "right-click to bypass the strip or change it.");
        consoleTag.setWantsKeyboardFocus (false);
        consoleTag.addMouseListener (this, false);   // (its right-click: the channel strip's menu, with Bypass)
        consoleTag.onClick = [this]
        {
            if (juce::ModifierKeys::getCurrentModifiers().isPopupMenu())
                return;
            if (auto insert = stripInsert(); insert.isValid())
            {
                if (owner.onOpenInsert)
                    owner.onOpenInsert (insert);
            }
            else if (owner.onOpenStripWindow)
                owner.onOpenStripWindow (track);
        };
        addChildComponent (consoleTag);
        eqThumb.track = track;
        eqThumb.onClick = [this] { if (consoleTag.onClick) consoleTag.onClick(); };
        eqThumb.setTooltip ("The channel's EQ: click to open the channel strip");
        consoleTag.setVisible (! isVca());
    }

    // Input and Output slots, as in Logic: where the channel's sound comes from and goes to.
    for (auto* b : { &inputSlot, &outputSlot })
    {
        look::key (*b, look::Key::slot);
        b->getProperties().set ("atpSkin", "slot");
        b->setWantsKeyboardFocus (false);
        b->setColour (juce::TextButton::buttonColourId, theme::stripSlotOn);
        b->setColour (juce::TextButton::textColourOffId, juce::Colour (0xffbfe0ff));
        addAndMakeVisible (b);
    }
    inputSlot.setTooltip ("Input: what this channel records or plays (an interface input, or the instrument)");
    outputSlot.setTooltip ("Output: where this channel goes (the Stereo Out, a bus, or the interface's other outputs: Output 3-4 and so on)");
    inputSlot.onClick = [this] { showInputMenu(); };
    if (! isMaster() && ! isVca())
    {
        bypassKey.setTrack (track);
        bypassKey.onToggle = [this]
        {
            // the selected channels together (as the mixer's other keys)
            auto& um = owner.getUndoManager();
            um.beginNewTransaction ("Bypass inserts");
            const auto value = bypassKey.bypassed();   // (bypassed now: bring them back)
            for (auto t : acting())
                t.setProperty (ids::consoleInsertIn, value, &um);
        };
        addAndMakeVisible (bypassKey);
    }
    look::key (outputsKey, look::Key::slot);
    outputsKey.setWantsKeyboardFocus (false);
    outputsKey.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff19d3d0));
    outputsKey.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff002a2a));
    outputsKey.setTooltip ("Multi-output: give this instrument's other outputs (kick, snare, toms...) their own channels");
    outputsKey.onClick = [this] { if (owner.onOutputsMenu) owner.onOutputsMenu (track, outputsKey); };
    addChildComponent (outputsKey);

    formatButton.setTooltip ("Channel format: mono (one circle) or stereo (two). Click to switch.");
    formatButton.setWantsKeyboardFocus (false);
    formatButton.onClick = [this] { toggleFormat(); };
    addChildComponent (formatButton);
    formatButton.setVisible (! isMaster() && ! isVca());

    look::key (settingSlot, look::Key::console);
    settingSlot.setWantsKeyboardFocus (false);
    settingSlot.setTooltip ("Setting: copy, paste or reset this channel strip; save it as a patch or load one");
    settingSlot.onClick = [this] { if (owner.onSettingMenu) owner.onSettingMenu (track, settingSlot); };
    addAndMakeVisible (settingSlot);
    settingSlot.setVisible (! isMaster() && ! isVca());
    outputSlot.onClick = [this] { showOutputMenu(); };
    inputSlot.setVisible (! isMaster() && ! isVca());
    outputSlot.setVisible (! isVca());

    // The interface's preamp: 48 V and the gain (right-click: high-pass, pad, Auto Gain)
    look::key (phantomKey, look::Key::console);
    phantomKey.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd8352d));
    phantomKey.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    phantomKey.setWantsKeyboardFocus (false);
    phantomKey.setTooltip ("48 V phantom power for this input's preamp, on the interface itself");
    phantomKey.onClick = [this]
    {
        if (auto* ic = owner.getInterfaceControl())
        {
            const auto on = ! ic->preamp (preampChannels().getFirst()).phantom;
            for (const auto ch : preampChannels())
                ic->setPhantom (ch, on);
        }
    };
    addChildComponent (phantomKey);
    preampGain.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + " dB"; };
    preampGain.setTooltip ("The interface's preamp gain for this input: drag up or down. Right-click for the high-pass filter, "
                           "the pad and Auto Gain.");
    preampGain.onValueChange = [this]
    {
        if (auto* ic = owner.getInterfaceControl())
            for (const auto ch : preampChannels())
                ic->setGain (ch, (float) preampGain.getValue());
    };
    preampGain.onRightClick = [this] (const juce::MouseEvent&) { showPreampMenu(); };
    addChildComponent (preampGain);

    // The analog preamp: PRE in or out, Gain dragged (more gain, more colour)
    look::key (preKey, look::Key::console);
    preKey.setClickingTogglesState (false);
    preKey.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffc0392b));
    preKey.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    preKey.setWantsKeyboardFocus (false);
    preKey.setTooltip ("Preamp: a class-A, transformer console preamp on this channel. Its Gain turns the channel up, and the "
                       "harder it's driven the more it colours - thicker lows, warm harmonics, a softer top. Pull the fader down to taste.");
    preKey.onClick = [this]
    {
        owner.getUndoManager().beginNewTransaction ("Preamp");
        const auto on = ! (bool) track.getProperty ("preOn", false);
        for (auto t2 : acting())
            t2.setProperty ("preOn", on, &owner.getUndoManager());
    };
    addAndMakeVisible (preKey);
    preKey.setVisible (hasAnalogPre());
    preGain.setRange (0.0, 30.0, 0.5);
    preGain.knobAndValue = true;
    preGain.capColour = juce::Colour (0xffc8312a);
    preGain.textFromValueFunction = [] (double v) { return "+" + juce::String (juce::roundToInt (v)); };
    preGain.setDoubleClickReturnValue (true, 0.0);
    preGain.setTooltip ("Preamp gain, 0 to +30 dB: more gain, more saturation. Drag up or down; double-click for 0 dB.");
    preGain.onDragStart = [this] { owner.getUndoManager().beginNewTransaction ("Preamp gain"); };
    preGain.onValueChange = [this]
    {
        for (auto t2 : acting())
        {
            t2.setProperty ("preGain", preGain.getValue(), &owner.getUndoManager());
            if (! (bool) t2.getProperty ("preOn", false) && preGain.getValue() > 0.0)
                t2.setProperty ("preOn", true, &owner.getUndoManager());   // (turning it up switches it in)
        }
    };
    addAndMakeVisible (preGain);
    preGain.setVisible (hasAnalogPre());

    // The tape machine: TAPE in or out, Drive dragged; right-click for the speed
    look::key (tapeKey, look::Key::console);
    tapeKey.setClickingTogglesState (false);
    tapeKey.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd9822b));
    tapeKey.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    tapeKey.setWantsKeyboardFocus (false);
    tapeKey.setTooltip ("Tape: runs this channel through an analog tape machine (saturation, the low-end bump, the softened top). "
                        "Right-click for the tape speed.");
    tapeKey.addMouseListener (this, false);
    tapeKey.onClick = [this]
    {
        if (juce::ModifierKeys::getCurrentModifiers().isPopupMenu())
            return;
        owner.getUndoManager().beginNewTransaction ("Tape");
        const auto on = ! (bool) tapeTree().getProperty (tapeId ("On"), false);
        if (isMaster())
            project.setProperty (tapeId ("On"), on, &owner.getUndoManager());
        else
            for (auto t2 : acting())
                t2.setProperty ("tapeOn", on, &owner.getUndoManager());
    };
    addAndMakeVisible (tapeKey);
    tapeKey.setVisible (! isVca());
    tapeDrive.setRange (0.0, 100.0, 1.0);
    tapeDrive.knobAndValue = true;
    tapeDrive.capColour = juce::Colour (0xffd9a51f);
    tapeDrive.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)); };
    tapeDrive.setDoubleClickReturnValue (true, 35.0);
    tapeDrive.setTooltip ("Tape drive: how hard the channel hits the tape. Drag up or down; double-click for 35%.");
    tapeDrive.onDragStart = [this] { owner.getUndoManager().beginNewTransaction ("Tape drive"); };
    tapeDrive.onValueChange = [this]
    {
        if (isMaster())
            project.setProperty (tapeId ("Drive"), tapeDrive.getValue(), &owner.getUndoManager());
        else
            for (auto t2 : acting())
                t2.setProperty ("tapeDrive", tapeDrive.getValue(), &owner.getUndoManager());
    };
    tapeDrive.onRightClick = [this] (const juce::MouseEvent&) { showTapeMenu(); };
    addAndMakeVisible (tapeDrive);
    tapeDrive.setVisible (! isVca());

    // TRANS and WIDTH: the key in or out, the amount dragged
    for (auto* key : { &transKey, &widthKey })
    {
        look::key (*key, look::Key::console);
        key->setClickingTogglesState (false);
        key->setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        key->setWantsKeyboardFocus (false);
        addAndMakeVisible (key);
        key->setVisible (hasShape());
    }
    transKey.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff17a9a4));
    widthKey.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff7d52c8));
    transKey.setTooltip ("Transient shaper in or out: the TRANS knob gives every hit more snap (up) or softer fronts and more sustain (down)");
    widthKey.setTooltip ("Stereo width in or out: the WIDTH knob from mono (0%) through as it is (100%) to wider (200%)");
    const auto toggleShape = [this] (const char* property, const juce::String& what)
    {
        owner.getUndoManager().beginNewTransaction (what);
        const auto on = ! (bool) track.getProperty (property, true);
        for (auto t2 : acting())
            t2.setProperty (property, on, &owner.getUndoManager());
    };
    transKey.onClick = [toggleShape] { toggleShape ("transOn", "Transient shaper"); };
    widthKey.onClick = [toggleShape] { toggleShape ("widthOn", "Stereo width"); };
    transAmount.setRange (-100.0, 100.0, 1.0);
    transAmount.knobAndValue = true;
    transAmount.capColour = juce::Colour (0xff19c6c0);
    transAmount.textFromValueFunction = [] (double v) { const auto n = juce::roundToInt (v); return (n > 0 ? "+" : "") + juce::String (n); };
    transAmount.setDoubleClickReturnValue (true, 0.0);
    transAmount.setTooltip ("Transient shaper, -100 to +100: up for more attack on every hit, down for softer fronts. Double-click for 0.");
    transAmount.onDragStart = [this] { owner.getUndoManager().beginNewTransaction ("Transient shaper"); };
    transAmount.onValueChange = [this] { for (auto t2 : acting()) t2.setProperty ("trans", transAmount.getValue(), &owner.getUndoManager()); };
    widthAmount.setRange (0.0, 200.0, 1.0);
    widthAmount.knobAndValue = true;
    widthAmount.capColour = juce::Colour (0xff8a5bd6);
    widthAmount.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)); };
    widthAmount.setDoubleClickReturnValue (true, 100.0);
    widthAmount.setTooltip ("Stereo width, 0 (mono) to 200% (wider). Double-click for 100%.");
    widthAmount.onDragStart = [this] { owner.getUndoManager().beginNewTransaction ("Stereo width"); };
    widthAmount.onValueChange = [this] { for (auto t2 : acting()) t2.setProperty (ids::panWidth, widthAmount.getValue() / 100.0, &owner.getUndoManager()); };
    for (auto* knob : { &transAmount, &widthAmount })
    {
        addAndMakeVisible (knob);
        knob->setVisible (hasShape());
    }

    for (int i = 0; i < maxInputFxRows; ++i)
    {
        auto* b = inputFxKeys.add (new juce::TextButton());
        look::key (*b, look::Key::slot);
        b->getProperties().set ("atpSkin", "slot");
        b->setWantsKeyboardFocus (false);
        b->addMouseListener (this, false);
        addChildComponent (b);
    }

    for (int i = 0; i < maxInserts; ++i)
    {
        auto* b = slots.add (new juce::TextButton());
        look::key (*b, look::Key::slot);
        b->getProperties().set ("atpSkin", "slot");
        b->setWantsKeyboardFocus (false);
        b->setTooltip ("Click to add an effect, or open this one. Right-click for bypass and remove.");
        b->addMouseListener (this, false);
        addAndMakeVisible (b);
        b->setVisible (! isVca());
    }
    for (int i = 0; i < maxInserts; ++i)
    {
        auto* d = slotPower.add (new PowerDot());
        d->setTooltip ("Bypass this plug-in (click again to switch it back on)");
        d->onClick = [this, i]
        {
            auto insert = insertAt (i);
            if (! insert.isValid())
                return;
            auto& um = owner.getUndoManager();
            um.beginNewTransaction ((bool) insert[ids::bypass] ? "Activate plug-in" : "Bypass plug-in");
            insert.setProperty (ids::bypass, ! (bool) insert[ids::bypass], &um);
        };
        addChildComponent (d);
    }

    for (int i = 0; i < maxSends; ++i)
    {
        auto* b = sendButtons.add (new juce::TextButton());
        look::key (*b, look::Key::slot);
        b->getProperties().set ("atpSkin", "send");
        b->setWantsKeyboardFocus (false);
        b->setTooltip ("Send to an aux bus (e.g. a shared reverb). Click to choose the bus.");
        b->onClick = [this, i] { showSendMenu (i); };
        addAndMakeVisible (b);
        b->setVisible (hasSends());
        auto* d = sendPower.add (new PowerDot());
        d->setTooltip ("Switch this send off (click again to switch it back on)");
        d->onClick = [this, i]
        {
            auto send = sendAt (i);
            if (! send.isValid())
                return;
            auto& um = owner.getUndoManager();
            um.beginNewTransaction ((bool) send[ids::bypass] ? "Activate send" : "Bypass send");
            send.setProperty (ids::bypass, ! (bool) send[ids::bypass], &um);
        };
        addChildComponent (d);

        // Logic's send knob: a ring that lights up to the level, beside the bus's name.
        auto* s = sendLevels.add (new strip::PointerKnob (theme::neon));
        look::onLight (*s);
        s->useSkin (skin::knobBlack(), juce::Colours::white);
        s->setCap (juce::Colour (0xffd9a51f));
        s->setRange (minDb, 6.0, 0.1);
        s->setSkewFactorFromMidPoint (-12.0);
        s->setDoubleClickReturnValue (true, -20.0);
        s->setPopupDisplayEnabled (true, true, nullptr);
        s->setTooltip ("Send level: drag up or down; Option-click (or double-click) for -20 dB, the default. Right-click for more.");
        s->textFromValueFunction = [] (double db) { return db <= minDb + 0.01 ? juce::String ("-inf dB") : juce::String (db, 1) + " dB"; };
        s->onDragStart = [this, i, s]
        {
            owner.getUndoManager().beginNewTransaction ("Send level");
            // The same send on the other selected channels follows (by the same amount).
            sendStart.clear();
            sendDragStart = s->getValue();
            for (const auto& other : acting())
                if (other != track)
                {
                    const auto sends = model::sendsOf (model::findChain (project, other[ids::id].toString()));
                    if (juce::isPositiveAndBelow (i, sends.size()))
                        sendStart[other[ids::id].toString()] = gainToDb ((double) sends[i].getProperty (ids::level, 0.0));
                }
        };
        s->onDragEnd = [this] { sendStart.clear(); };
        s->onValueChange = [this, i, s]
        {
            auto& um = owner.getUndoManager();
            if (auto send = sendAt (i); send.isValid())
                send.setProperty (ids::level, dbToGain (s->getValue()), &um);
            const auto delta = s->getValue() - sendDragStart;
            for (const auto& [id, startDb] : sendStart)
            {
                const auto sends = model::sendsOf (model::findChain (project, id));
                if (juce::isPositiveAndBelow (i, sends.size()))
                    sends[i].setProperty (ids::level, dbToGain (juce::jlimit (minDb, 6.0, startDb + delta)), &um);
            }
        };
        s->onRightClick = [this, i, s] (const juce::MouseEvent&)
        {
            showControlMenu (*s, {}, "Send " + juce::String (i + 1) + " level", [this, i]
            {
                owner.getUndoManager().beginNewTransaction ("Send level");
                for (const auto& t : acting())
                {
                    const auto sends = model::sendsOf (model::findChain (project, t[ids::id].toString()));
                    if (juce::isPositiveAndBelow (i, sends.size()))
                        sends[i].setProperty (ids::level, juce::Decibels::decibelsToGain (-20.0), &owner.getUndoManager());
                }
            }, "send:" + juce::String (i));
        };
        addAndMakeVisible (s);
        s->setVisible (hasSends());
    }

    fader.setRange (minDb, 6.0, 0.1);
    fader.setSkewFactorFromMidPoint (-12.0);
    fader.setDoubleClickReturnValue (true, 0.0);
    fader.setPopupDisplayEnabled (true, true, nullptr);
    fader.textFromValueFunction = [] (double db) { return db <= minDb + 0.01 ? juce::String ("-inf dB") : juce::String (db, 1) + " dB"; };
    fader.onDragStart = [this]
    {
        owner.getUndoManager().beginNewTransaction (isMaster() ? "Master volume" : "Volume");

        // The other selected faders, and the ones in this track's group, follow this one (as in Logic).
        groupStart.clear();
        dragStartDb = fader.getValue();
        if (! isMaster())
            for (const auto& other : routing::linkedTracks (project, track, selected ? owner.getSelectedTrackIds() : juce::StringArray(), "Volume"))
                if (other != track)
                    groupStart[other[ids::id].toString()] = gainToDb ((double) other.getProperty (ids::volume, 1.0));

        if (auto* w = AutomationWriter::current(); w != nullptr && ! isMaster())
            w->begin (track[ids::id].toString(), model::volumeParam, dbToGain (fader.getValue()));
    };
    fader.onRightClick = [this] (const juce::MouseEvent&)
    {
        if (isMaster())
        {
            juce::PopupMenu menu;
            menu.addSectionHeader ("Master volume");
            menu.addItem ("Set to Default", [this]
            {
                owner.getUndoManager().beginNewTransaction ("Master volume");
                project.setProperty (ids::masterGain, 1.0, &owner.getUndoManager());
            });
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&fader).withMousePosition());
            return;
        }
        showControlMenu (fader, model::volumeParam, "Volume", [this]
        {
            owner.getUndoManager().beginNewTransaction ("Volume");
            for (auto t2 : routing::linkedTracks (project, track, selected ? owner.getSelectedTrackIds() : juce::StringArray(), "Volume"))
                t2.setProperty (ids::volume, 1.0, &owner.getUndoManager());
        });
    };
    fader.onDragEnd = [this]
    {
        groupStart.clear();
        if (auto* w = AutomationWriter::current(); w != nullptr && ! isMaster())
            w->end (track[ids::id].toString(), model::volumeParam);
    };
    fader.onValueChange = [this]
    {
        const auto gain = dbToGain (fader.getValue());
        if (isMaster())
        {
            project.setProperty (ids::masterGain, gain, &owner.getUndoManager());
            return;
        }

        // Touch, Latch or Write while playing: the move becomes automation.
        if (auto* w = AutomationWriter::current(); w != nullptr && w->move (track[ids::id].toString(), model::volumeParam, gain))
        {
            const auto db = fader.getValue();
            dbLabel.setText (db <= minDb + 0.01 ? juce::String ("-inf") : juce::String (db, 1), juce::dontSendNotification);
            return;
        }

        track.setProperty (ids::volume, gain, &owner.getUndoManager());

        const auto delta = fader.getValue() - dragStartDb;
        for (const auto& [id, startDb] : groupStart)
            // (a fader all the way down stays down while the others move, unless this one started down too:
            //  then they all come up together)
            if (auto other = model::findById (project, id); other.isValid() && (startDb > minDb + 0.01 || dragStartDb <= minDb + 0.01))
                other.setProperty (ids::volume, dbToGain (juce::jlimit (minDb, 6.0, startDb + delta)), &owner.getUndoManager());
    };
    addAndMakeVisible (fader);
    addAndMakeVisible (meter);
    addChildComponent (bridgeMeter);
    addAndMakeVisible (grColumn);
    addChildComponent (eqThumb);   // (Slate)
    fader.getProperties().set ("masterCap", isMaster());   // (Audio Terminal: the master's cap has a red line)
    // Audio Terminal: the console sections' knobs, each the track's own setting (the built-in channel EQ and compressor)
    if (track.isValid() && ! isVca())
    {
        const auto db = [] (double v) { return (v > 0.05 ? "+" : "") + juce::String (v, 1) + " dB"; };
        const auto hz = [] (double v) { return v >= 1000.0 ? juce::String (v / 1000.0, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; };
        const auto silver = juce::Colour (0xffcfd4da), black = juce::Colour (0xff1c1f23);
        setupTerminalKnob (tGain, "GAIN", silver, {}, ids::consoleInput, -20.0, 20.0, 0.0, 0.0, db);
        setupTerminalKnob (tHpf, "HPF", black, {}, ids::consoleHPF, 0.0, 400.0, 0.0, 80.0,
                           [hz] (double v) { return v < 1.0 ? juce::String ("Off") : hz (v); });
        setupTerminalKnob (tThresh, "COMP", silver, {}, ids::consoleDynamics, 0.0, 10.0, 0.0, 0.0,
                           [] (double v) { return v < 0.05 ? juce::String ("Off") : juce::String (v, 1); });
        setupTerminalKnob (tRatio, "RATIO", silver, {}, ids::consoleCompRatio, 0.0, 20.0, 0.0, 4.0,
                           [] (double v) { return v < 1.0 ? juce::String ("Auto") : juce::String (v, 1) + ":1"; });
        setupTerminalKnob (tRelease, "RELEASE", black, {}, ids::consoleCompRelease, 0.05, 4.0, 0.15, 0.4,
                           [] (double v) { return juce::String (juce::roundToInt (v * 1000.0)) + " ms"; });
        setupTerminalKnob (tGate, "GATE", black, {}, ids::consoleGateThreshold, -80.0, 0.0, -80.0, 0.0,
                           [] (double v) { return v <= -79.9 ? juce::String ("Off") : juce::String (v, 1) + " dB"; });
        const auto coral = juce::Colour (0xffff3b30), teal = juce::Colour (0xffb4b4ba), steel = juce::Colour (0xffff3b30), lavender = juce::Colour (0xffb4b4ba);   // (red and gray, by band)
        setupTerminalKnob (tHf, "HF", silver, coral, ids::consoleHF, -15.0, 15.0, 0.0, 0.0, db);
        setupTerminalKnob (tHfFreq, "HF kHz", black, coral, ids::consoleHFFreq, 1500.0, 16000.0, 8000.0, 6000.0, hz);
        setupTerminalKnob (tHmf, "HMF", silver, teal, ids::consoleHMF, -15.0, 15.0, 0.0, 0.0, db);
        setupTerminalKnob (tHmfFreq, "HMF kHz", black, teal, ids::consoleHMFFreq, 600.0, 7000.0, 2500.0, 2200.0, hz);
        setupTerminalKnob (tLmf, "LMF", silver, steel, ids::consoleLMF, -15.0, 15.0, 0.0, 0.0, db);
        setupTerminalKnob (tLmfFreq, "LMF Hz", black, steel, ids::consoleLMFFreq, 200.0, 2500.0, 400.0, 600.0, hz);
        setupTerminalKnob (tLf, "LF", silver, lavender, ids::consoleLF, -15.0, 15.0, 0.0, 0.0, db);
        setupTerminalKnob (tLfFreq, "LF Hz", black, lavender, ids::consoleLFFreq, 30.0, 450.0, 100.0, 110.0, hz);
        // (pan and width: the strip's own pan and width controls do the work)
        tWidth.label = "WIDTH";
        tWidth.cap = black;
        tWidth.setRange (0.0, 200.0, 1.0);
        tWidth.setDoubleClickReturnValue (true, 100.0);
        tWidth.textFromValueFunction = [] (double v) { return "Width  " + juce::String (juce::roundToInt (v)) + "%"; };
        tWidth.onValueChange = [this] { widthAmount.setValue (tWidth.getValue(), juce::sendNotificationSync); };
        tWidth.onDragStart = [this] { owner.getUndoManager().beginNewTransaction ("Width"); };
        addChildComponent (tWidth);
        tPan.label = "PAN";
        tPan.cap = juce::Colour (0xfff4f6f8);
        tPan.setRange (-1.0, 1.0, 0.01);
        tPan.setDoubleClickReturnValue (true, 0.0);
        tPan.textFromValueFunction = [] (double v) { return std::abs (v) < 0.005 ? juce::String ("Pan  C") : "Pan  " + juce::String (v < 0 ? "L" : "R") + juce::String (juce::roundToInt (std::abs (v) * 100.0)); };
        tPan.onValueChange = [this] { panKnob.setValue (tPan.getValue(), juce::sendNotificationSync); };
        tPan.onDragStart = [this] { panKnob.onDragStart ? panKnob.onDragStart() : void(); };
        tPan.onDragEnd = [this] { if (panKnob.onDragEnd) panKnob.onDragEnd(); };
        addChildComponent (tPan);
    }
    addSendKey.setTooltip ("Add a send");
    addSendKey.onClick = [this] { showSendMenu (juce::jmin (sendRows() - 1, juce::jmax (0, sendRows() - 1))); };
    addChildComponent (addSendKey);

    meter.usePhotoLeds (isMaster());   // the master's meter: the photo's blue LEDs (Studio White)
    meter.useNativeLayers (true);       // (its lit bars: layers the graphics card moves, on a Mac)

    if (! isMaster() && ! isVca())
    {
        look::key (automationButton, look::Key::slot);
        automationButton.setWantsKeyboardFocus (false);
        automationButton.setTooltip ("Automation mode: Off, Read, Touch (writes while you hold a control), "
                                     "Latch (writes from your first touch until you stop), Write (writes everything from the start)");
        automationButton.onClick = [this] { showAutomationModeMenu(); };
        addAndMakeVisible (automationButton);
        updateAutomationButton();
    }

    dbLabel.setJustificationType (juce::Justification::centred);
    dbLabel.setFont (juce::FontOptions (11.0f));
    dbLabel.setColour (juce::Label::textColourId, theme::lcdText);
    dbLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (dbLabel);

    refresh();
}

void ChannelStrip::setupConsoleKnob (juce::Slider& knob, const juce::Identifier& property, console::StripControl control,
                                     double min, double max, const juce::String& name, const juce::String& suffix)
{
    knob.getProperties().set ("min", min);
    knob.getProperties().set ("max", max);
    knob.setRange (min, max, 0.1);
    knob.setDoubleClickReturnValue (true, 0.0);
    knob.setPopupDisplayEnabled (true, true, nullptr);
    knob.setTooltip (name);

    // Built in: the track's own setting. Console mode: the plugin's parameter.
    knob.textFromValueFunction = [this, control, name, suffix] (double v)
    {
        if (pluginMode)
            if (auto* p = stripParameter (control))
                return (p->getName (32) + "  " + p->getText ((float) v, 24) + " " + p->getLabel()).trim();
        return name + "  " + (v > 0.05 && suffix.isNotEmpty() ? "+" : "") + juce::String (v, 1) + suffix;
    };
    knob.onDragStart = [this, &knob, property, control, name]
    {
        // The other selected channels move with it, each from where it was (as the faders do).
        consoleStart.clear();
        consoleDragStart = knob.getValue();
        for (const auto& t : acting())
        {
            const auto id = t[ids::id].toString();
            if (t == track)
                continue;
            if (pluginMode)
            {
                if (auto* other = owner.findStrip (id))
                    if (auto* p = other->stripParameterFor (control))
                    {
                        consoleStart[id] = p->getValue();
                        p->beginChangeGesture();
                    }
            }
            else
                consoleStart[id] = (double) t.getProperty (property, 0.0);
        }

        if (pluginMode)
        {
            if (auto* p = stripParameter (control))
                p->beginChangeGesture();
        }
        else
        {
            owner.getUndoManager().beginNewTransaction (name);
        }
    };
    knob.onDragEnd = [this, control]
    {
        if (pluginMode)
        {
            if (auto* p = stripParameter (control))
                p->endChangeGesture();
            for (const auto& [id, start] : consoleStart)
                if (auto* other = owner.findStrip (id))
                    if (auto* p = other->stripParameterFor (control))
                        p->endChangeGesture();
        }
        consoleStart.clear();
    };
    knob.onValueChange = [this, &knob, property, control, min, max]
    {
        const auto delta = knob.getValue() - consoleDragStart;
        if (pluginMode)
        {
            if (auto* p = stripParameter (control))
                p->setValueNotifyingHost ((float) knob.getValue());
            for (const auto& [id, start] : consoleStart)
                if (auto* other = owner.findStrip (id))
                    if (auto* p = other->stripParameterFor (control))
                        p->setValueNotifyingHost ((float) juce::jlimit (0.0, 1.0, start + delta));
        }
        else
        {
            track.setProperty (property, knob.getValue(), &owner.getUndoManager());
            for (const auto& [id, start] : consoleStart)
                if (auto t = model::findById (project, id); t.isValid())
                    t.setProperty (property, juce::jlimit (min, max, start + delta), &owner.getUndoManager());
        }
    };
    if (auto* drag = dynamic_cast<strip::DragSlider*> (&knob))
        drag->onRightClick = [this, &knob, property, name, control] (const juce::MouseEvent&)
        {
            controlmenu::Target t;
            t.project = project;
            t.owner = track[ids::id].toString();
            t.name = name;
            t.learnParam = "-";
            t.um = &owner.getUndoManager();
            if (! pluginMode)
                t.reset = [this, property, name]
                {
                    owner.getUndoManager().beginNewTransaction (name);
                    for (auto t2 : acting())
                        t2.setProperty (property, 0.0, &owner.getUndoManager());
                };
            t.extra = [this] (juce::PopupMenu& m)
            {
                m.addSeparator();
                m.addItem ("Channel Strip Options...", [this] { showConsoleMenu(); });
            };
            juce::ignoreUnused (control);
            controlmenu::show (knob, t);
        };
    addAndMakeVisible (knob);
}

//==============================================================================
// Console mode
//==============================================================================
juce::ValueTree ChannelStrip::stripInsert() const
{
    return isMaster() ? juce::ValueTree() : model::stripPlugin (project, track[ids::id].toString());
}

juce::AudioPluginInstance* ChannelStrip::stripInstance() const
{
    const auto insert = stripInsert();
    return insert.isValid() ? owner.getEffects().getPlugin (insert[ids::id].toString()) : nullptr;
}

int ChannelStrip::stripParameterIndex (console::StripControl c) const
{
    auto* p = stripInstance();
    if (p == nullptr)
        return -1;
    const auto slot = (size_t) juce::jlimit (0, (int) indexCache.size() - 1, (int) c);
    if (indexCacheFor != p)
    {
        indexCacheFor = p;
        indexCache.fill (-2);   // (-2: not worked out yet)
    }
    if (indexCache[slot] != -2)
        return indexCache[slot];

    const auto& params = p->getParameters();
    const auto insert = stripInsert();
    const juce::Identifier key ("map" + juce::String ((int) c));

    int index = -1;
    if (insert.hasProperty (key))
    {
        const int chosen = insert[key];
        index = juce::isPositiveAndBelow (chosen, params.size()) ? chosen : -1;
    }
    else
        index = console::matchStripParameter (c, parameterNames.of (p));
    indexCache[slot] = index;
    return index;
}

juce::AudioProcessorParameter* ChannelStrip::stripParameter (console::StripControl c) const
{
    const auto index = stripParameterIndex (c);
    auto* p = stripInstance();
    return (p != nullptr && index >= 0) ? p->getParameters()[index] : nullptr;
}

juce::Slider* ChannelStrip::knobFor (console::StripControl c)
{
    // (the two switches are lamp keys, not knobs)
    switch (c)
    {
        case console::StripControl::hf:       return &hfKnob;
        case console::StripControl::hmf:      return &hmfKnob;
        case console::StripControl::lmf:      return &lmfKnob;
        case console::StripControl::lf:       return &lfKnob;
        case console::StripControl::dynamics: return &dynKnob;
        case console::StripControl::eqIn:
        case console::StripControl::dynIn:
        case console::StripControl::numControls: break;
    }
    return nullptr;
}

void ChannelStrip::applyMode()
{
    // Knobs work in the plugin's 0..1 range in console mode, in dB otherwise.
    for (int c = 0; c <= (int) console::StripControl::dynamics; ++c)
    {
        auto* knob = knobFor ((console::StripControl) c);
        if (knob == nullptr)
            continue;

        if (pluginMode)
        {
            auto* p = stripParameter ((console::StripControl) c);
            knob->setRange (0.0, 1.0, 0.0);
            knob->setDoubleClickReturnValue (p != nullptr, p != nullptr ? p->getDefaultValue() : 0.5);
            knob->setEnabled (p != nullptr || stripInstance() == nullptr);
            knob->setTooltip (p != nullptr ? p->getName (64) + "  (right-click for the console menu)"
                                           : juce::String ("Not assigned: right-click to choose a parameter"));
        }
        else
        {
            knob->setRange (knob->getProperties()["min"], knob->getProperties()["max"], 0.1);
            knob->setDoubleClickReturnValue (true, 0.0);
            knob->setEnabled (true);
        }
    }
}

void ChannelStrip::syncFromPlugin()
{
    // (only what's on screen: the knobs are hidden when the strip is compact)
    if (! pluginMode || ! showsConsole() || ! isShowing() || stripInstance() == nullptr)
        return;

    for (int c = 0; c <= (int) console::StripControl::dynamics; ++c)
        if (auto* knob = knobFor ((console::StripControl) c))
            if (auto* p = stripParameter ((console::StripControl) c))
                if (! knob->isMouseButtonDown() && std::abs (knob->getValue() - p->getValue()) > 1.0e-4)
                    knob->setValue (p->getValue(), juce::dontSendNotification);

    auto lamp = [this] (console::StripControl c, juce::Button& b)
    {
        if (auto* p = stripParameter (c))
        {
            const bool on = p->getValue() >= 0.5f;
            b.setToggleState (console::isBypassParameter (parameterNames.nameOf (stripInstance(), stripParameterIndex (c))) ? ! on : on, juce::dontSendNotification);
        }
        else
        {
            b.setToggleState (! (bool) stripInsert()[ids::bypass], juce::dontSendNotification);
        }
    };
    lamp (console::StripControl::eqIn, consoleInButton);
    lamp (console::StripControl::dynIn, dynInButton);

    // (its text asked for only when it moved: some plugins are slow to give it)
    if (auto* p = stripParameter (console::StripControl::dynamics))
        if (const auto v = p->getValue(); std::abs (v - shownDynamics) > 1.0e-5f || dynLabel.getText().isEmpty())
        {
            shownDynamics = v;
            dynLabel.setText (p->getCurrentValueAsText().upToFirstOccurrenceOf (" ", false, false).substring (0, 6), juce::dontSendNotification);
        }
}

void ChannelStrip::toggleStripSwitch (console::StripControl c, const juce::Identifier& builtInProperty, const juce::String& undoName)
{
    auto& um = owner.getUndoManager();

    if (! pluginMode)
    {
        um.beginNewTransaction (undoName);
        track.setProperty (builtInProperty, ! (bool) track.getProperty (builtInProperty, true), &um);
        return;
    }

    if (auto* p = stripParameter (c))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->getValue() >= 0.5f ? 0.0f : 1.0f);
        p->endChangeGesture();
    }
    else if (c == console::StripControl::eqIn)
    {
        // No switch on the plugin: take the whole plugin in or out.
        auto insert = stripInsert();
        um.beginNewTransaction (undoName);
        insert.setProperty (ids::bypass, ! (bool) insert[ids::bypass], &um);
    }

    syncFromPlugin();
}

void ChannelStrip::showConsoleMenu()
{
    if (isMaster())
        return;

    auto& um = owner.getUndoManager();
    juce::ValueTree insert = stripInsert();
    const auto trackId = track[ids::id].toString();
    auto proj = project;
    auto t = track;
    juce::PopupMenu menu;

    if (insert.isValid())
        menu.addItem ("Open plugin window", [this, insert] { if (owner.onOpenInsert) owner.onOpenInsert (insert); });
    else
        menu.addItem ("Open channel strip window (all controls)...", [this] { if (owner.onOpenStripWindow) owner.onOpenStripWindow (track); });

    // This strip (and the other selected ones): built-in, or any channel strip plugin (UA, bx_console, SSL, API, Waves...)
    const auto& candidates = owner.getStripCandidates();
    const auto targets = acting();
    juce::PopupMenu use;
    use.addItem ("Built-in console strip", true, ! insert.isValid(), [this, &um, proj, targets]() mutable
    {
        // The plugin's settings are kept with the track, and come back when you choose it again.
        if (owner.onStorePluginStates)
            owner.onStorePluginStates();
        um.beginNewTransaction ("Built-in console strip");
        for (auto t2 : targets)
        {
            const auto id = t2[ids::id].toString();
            if (const auto old = model::stripPlugin (proj, id); old.isValid())
                if (auto xml = old.createXml())
                    t2.setProperty (ids::parkedStrip, xml->toString (juce::XmlElement::TextFormat().singleLine()), &um);
            t2.setProperty (ids::builtInStrip, true, &um);
            model::setStripPlugin (proj, id, {}, &um);
        }
    });
    const auto currentXml = insert[ids::pluginDescription].toString();
    const auto choose = [&um, proj, targets] (const juce::String& xml)
    {
        return [&um, proj, targets, xml]() mutable
        {
            um.beginNewTransaction ("Console strip plugin");
            for (auto t2 : targets)
            {
                t2.removeProperty (ids::builtInStrip, &um);
                auto added = model::setStripPlugin (proj, t2[ids::id].toString(), xml, &um);
                // Its settings from before you switched to Built-in.
                if (const auto parked = juce::ValueTree::fromXml (t2[ids::parkedStrip].toString()); parked.isValid() && added.isValid()
                    && parked[ids::pluginDescription].toString() == xml)
                    for (int i = 0; i < parked.getNumProperties(); ++i)
                        if (const auto name = parked.getPropertyName (i); name != ids::id)
                            added.setProperty (name, parked[name], &um);
            }
        };
    };
    const auto xmlOf = [] (const juce::PluginDescription& d)
    {
        auto e = d.createXml();
        return e != nullptr ? e->toString (juce::XmlElement::TextFormat().singleLine()) : juce::String();
    };
    const auto label = [] (const juce::PluginDescription& d)
    {
        return d.name + "  (" + (d.pluginFormatName == "AudioUnit" ? juce::String ("AU") : d.pluginFormatName) + ")";
    };

    // The channel strips found, by maker
    if (! candidates.isEmpty())
    {
        use.addSectionHeader ("Channel strips");
        std::map<juce::String, juce::PopupMenu> byMaker;
        for (const auto& d : candidates)
        {
            const auto xml = xmlOf (d);
            byMaker[d.manufacturerName.isNotEmpty() ? d.manufacturerName : juce::String ("Other")].addItem (label (d), true, currentXml == xml, choose (xml));
        }
        if (byMaker.size() == 1)
            for (const auto& d : candidates)
                use.addItem (label (d), true, currentXml == xmlOf (d), choose (xmlOf (d)));
        else
        {
            juce::String currentMaker;
            for (const auto& d : candidates)
                if (xmlOf (d) == currentXml)
                    currentMaker = d.manufacturerName.isNotEmpty() ? d.manufacturerName : juce::String ("Other");
            for (auto& [maker, sub] : byMaker)
                use.addSubMenu (maker, sub, true, nullptr, maker == currentMaker);
        }
    }
    // ...or any plugin at all
    if (owner.allPluginTypes)
    {
        std::map<juce::String, juce::PopupMenu> byMaker;
        for (const auto& d : owner.allPluginTypes())
            if (! d.isInstrument)
            {
                const auto xml = xmlOf (d);
                byMaker[d.manufacturerName.isNotEmpty() ? d.manufacturerName : juce::String ("Other")].addItem (label (d), true, currentXml == xml, choose (xml));
            }
        juce::PopupMenu all;
        for (auto& [maker, sub] : byMaker)
            all.addSubMenu (maker, sub);
        use.addSeparator();
        use.addSubMenu ("All Plugins", all, ! byMaker.empty());
    }
    menu.addSubMenu (targets.size() > 1 ? "These " + juce::String (targets.size()) + " strips use" : juce::String ("This strip uses"), use);

    // Bypass: the strip (plugin or built-in) out of the signal, on every selected channel
    {
        const bool in = (bool) track.getProperty (ids::stripIn, true);
        menu.addItem ("Bypass Channel Strip", true, ! in, [this, &um, in]
        {
            um.beginNewTransaction (in ? "Bypass Channel Strip" : "Activate Channel Strip");
            for (auto t2 : acting())
                t2.setProperty (ids::stripIn, ! in, &um);
        });
    }

    if (auto* p = stripInstance())
    {
        juce::PopupMenu knobs;
        const auto& params = p->getParameters();
        for (int c = 0; c < (int) console::StripControl::numControls; ++c)
        {
            const auto control = (console::StripControl) c;
            const auto chosen = stripParameterIndex (control);
            juce::PopupMenu list;
            const juce::Identifier key ("map" + juce::String (c));
            list.addItem ("Nothing", true, chosen < 0, [&um, insert, key]() mutable
            {
                um.beginNewTransaction ("Assign knob");
                insert.setProperty (key, -1, &um);
            });
            for (int i = 0; i < params.size(); ++i)
                list.addItem (params[i]->getName (64), true, i == chosen, [&um, insert, key, i]() mutable
                {
                    um.beginNewTransaction ("Assign knob");
                    insert.setProperty (key, i, &um);
                });
            knobs.addSubMenu (console::stripControlName (control), list);
        }
        knobs.addSeparator();
        knobs.addItem ("Match by name again", [&um, insert]() mutable
        {
            um.beginNewTransaction ("Reset knob assignments");
            for (int c = 0; c < (int) console::StripControl::numControls; ++c)
                insert.removeProperty (juce::Identifier ("map" + juce::String (c)), &um);
        });
        menu.addSubMenu ("Knob assignments", knobs);
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

void ChannelStrip::SelectOnClick::mouseDown (const juce::MouseEvent& e)
{
    if (strip.owner.onSelectTrack && ! strip.isMaster() && ! e.mods.isPopupMenu())
        strip.owner.onSelectTrack (strip.track[ids::id].toString(), e.mods);
}

void ChannelStrip::setSelected (bool shouldBeSelected)
{
    if (selected != shouldBeSelected)
    {
        selected = shouldBeSelected;
        repaint();
    }
}

void ChannelStrip::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && e.eventComponent == &tapeKey)
    {
        showTapeMenu();
        return;
    }
    // The name plate: which zone of the mixer the channel sits in
    if (e.mods.isPopupMenu() && ! isMaster() && e.eventComponent == this && e.y >= getHeight() - nameHeight - 4)
    {
        showZoneMenu();
        return;
    }
    // Right-click anywhere in the console section (knobs, lamps, the metal around them).
    if (! e.mods.isPopupMenu() || isMaster())
        return;
    if (e.eventComponent == &meter || e.eventComponent == &grColumn)
        return;   // the meter's own menu (peak hold, release)
    if (auto* drag = dynamic_cast<strip::DragSlider*> (e.eventComponent); drag != nullptr && drag->onRightClick)
        return;   // faders and knobs have their own menu

    // The EQ tag (EQ/Dyn hidden): the channel strip's menu (Bypass, built-in or plugin...).
    if (e.eventComponent == &consoleTag)
    {
        showConsoleMenu();
        return;
    }

    const auto inConsole = e.eventComponent == this ? e.y < topSection()
                                                    : e.eventComponent->getY() < topSection() && e.eventComponent->getParentComponent() == this;
    if (inConsole && showsConsole())
    {
        showConsoleMenu();
        return;
    }

    // Below it (the fader, the name): output, group, VCA, stacks and freeze.
    if (e.eventComponent == this || e.eventComponent == &fader)
    {
        juce::PopupMenu menu;
        menu.addSectionHeader (track[ids::name].toString());
        routing::addRoutingItems (menu, project, track, owner.getUndoManager());
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
    }
}

void ChannelStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    // Double-click the name plate: rename the track there
    if (! isMaster() && e.eventComponent == this && e.y >= getHeight() - nameHeight - 4)
    {
        startRename();
        return;
    }
    // Double-click the console section's panel: the whole strip in its own window.
    if (isMaster() || isVca() || e.eventComponent != this || e.y >= topSection())
        return;
    if (auto insert = stripInsert(); insert.isValid())
    {
        if (owner.onOpenInsert)
            owner.onOpenInsert (insert);
    }
    else if (owner.onOpenStripWindow)
        owner.onOpenStripWindow (track);
}

juce::Rectangle<int> ChannelStrip::fromArt (float x, float y, float w, float h) const
{
    return juce::Rectangle<float> (x, y, w, h).transformedBy (juce::AffineTransform::scale (artScale)).getSmallestIntegerContainer();
}

//==============================================================================
int ChannelStrip::insertRows() const { return owner.insertRows(); }
int ChannelStrip::sendRows() const   { return owner.sendRows(); }

juce::Array<juce::ValueTree> ChannelStrip::acting() const
{
    if (isMaster())
        return {};
    return routing::actingTracks (project, track, selected ? owner.getSelectedTrackIds() : juce::StringArray());
}

bool ChannelStrip::isStereo() const
{
    return model::isStereoChannel (track);
}

void ChannelStrip::toggleFormat()
{
    auto& um = owner.getUndoManager();
    um.beginNewTransaction ("Channel format");
    const bool toStereo = ! isStereo();
    for (auto t : acting())
        model::setStereoChannel (t, toStereo, &um);
}

void ChannelStrip::FormatButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    // Logic's icon: one ring for a mono channel, two overlapping rings for stereo.
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colours::black.withAlpha (down ? 0.45f : over ? 0.25f : 0.35f));
    g.fillRoundedRectangle (r, 2.5f);
    g.setColour (juce::Colour (0xffd8dde3));
    const auto d = juce::jmin (r.getWidth(), r.getHeight()) * 0.52f;
    const auto c = r.getCentre();
    if (stereo)
    {
        g.drawEllipse (juce::Rectangle<float> (d, d).withCentre (c.translated (-d * 0.28f, 0.0f)), 1.2f);
        g.drawEllipse (juce::Rectangle<float> (d, d).withCentre (c.translated (d * 0.28f, 0.0f)), 1.2f);
    }
    else
        g.drawEllipse (juce::Rectangle<float> (d, d).withCentre (c), 1.2f);
}

void ChannelStrip::showControlMenu (juce::Slider& control, const juce::String& param, const juce::String& name,
                                    std::function<void()> reset, const juce::String& learn)
{
    controlmenu::Target t;
    t.project = project;
    t.owner = track[ids::id].toString();
    t.param = param;
    t.name = name;
    t.learnParam = learn;
    t.um = &owner.getUndoManager();
    t.reset = std::move (reset);
    if (param == model::volumeParam)
        t.value = [this] { return dbToGain (fader.getValue()); };
    else if (param == model::panParam)
        t.value = [this] { return panKnob.getValue(); };
    if (param == model::volumeParam)
        t.extra = [this] (juce::PopupMenu& m)
        {
            // The channel's routing, as on a right-click below the console section.
            juce::PopupMenu routingMenu;
            routing::addRoutingItems (routingMenu, project, track, owner.getUndoManager());
            m.addSeparator();
            m.addSubMenu ("Routing, Groups and Stacks", routingMenu);
        };
    controlmenu::show (control, t);
}

juce::String ChannelStrip::getOwnerId() const
{
    return isMaster() ? model::masterOwner : track[ids::id].toString();
}

bool ChannelStrip::hasSends() const
{
    return ! isMaster() && ! model::isBusTrack (track) && ! isVca();
}

juce::ValueTree ChannelStrip::insertAt (int slot) const
{
    return model::insertAtSlot (model::findChain (project, getOwnerId()), slot);
}

juce::ValueTree ChannelStrip::sendAt (int index) const
{
    const auto sends = model::sendsOf (model::findChain (project, getOwnerId()));
    return juce::isPositiveAndBelow (index, sends.size()) ? sends[index] : juce::ValueTree();
}

void ChannelStrip::showSendMenu (int index)
{
    auto& um = owner.getUndoManager();
    auto send = sendAt (index);
    const auto current = send[ids::target].toString();
    const auto ownerId = getOwnerId();
    auto proj = project;

    // Point the send at a bus (creating the send if this slot is empty).
    // Every selected channel gets the same send (as in Logic); a bus never sends to itself.
    juce::StringArray owners;
    for (const auto& t : acting())
        if (! model::isBusTrack (t))
            owners.add (t[ids::id].toString());
    owners.addIfNotAlreadyThere (ownerId);
    auto setTarget = [&um, proj, owners, index] (const juce::String& busId) mutable
    {
        um.beginNewTransaction ("Send");
        for (const auto& id : owners)
        {
            const auto sends = model::sendsOf (model::findChain (proj, id));
            if (juce::isPositiveAndBelow (index, sends.size()))
                sends[index].setProperty (ids::target, busId, &um);
            else
                model::addSend (model::chainFor (proj, id), busId, juce::Decibels::decibelsToGain (-20.0), &um);   // (a new send starts at -20 dB)
        }
    };

    juce::PopupMenu menu;
    menu.addSectionHeader ("Send to");

    for (const auto& t : project)
        if (t.hasType (ids::TRACK) && model::isBusTrack (t))
        {
            const auto busId = t[ids::id].toString();
            menu.addItem (t[ids::name].toString(), true, busId == current, [setTarget, busId]() mutable { setTarget (busId); });
        }

    menu.addItem ("New aux bus", [&um, proj, setTarget]() mutable
    {
        um.beginNewTransaction ("New aux bus");
        int buses = 0;
        for (const auto& t : proj)
            buses += (t.hasType (ids::TRACK) && model::isBusTrack (t)) ? 1 : 0;
        const auto bus = model::addTrack (proj, "Bus " + juce::String (buses + 1), &um, -1, model::busKind);
        setTarget (bus[ids::id].toString());
    });

    if (send.isValid())
    {
        menu.addSeparator();
        menu.addItem ("Pre-fader", true, (bool) send[ids::pre], [&um, send]() mutable
        {
            um.beginNewTransaction ("Pre-fader send");
            send.setProperty (ids::pre, ! (bool) send[ids::pre], &um);
        });
        menu.addItem ("Remove send", [&um, send]() mutable
        {
            um.beginNewTransaction ("Remove send");
            if (auto parent = send.getParent(); parent.isValid())
                parent.removeChild (send, &um);
        });
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (menuTarget != nullptr ? menuTarget : sendButtons[index]));
}

void ChannelStrip::refresh()
{
    forgetParameterIndices();   // (a knob may have been given another parameter)
    refreshTerminalKnobs();
    if (eqThumb.isVisible())
        eqThumb.repaint();
    updateTape();
    updatePreamp();
    if (track.isValid())
    {
        // A stack's main channel: its fold key, open or closed
        const bool stack = track[ids::stack].toString().isNotEmpty();
        const bool open = ! (bool) track[ids::collapsed];
        if (foldKey.isVisible() != stack || foldKey.open != open)
        {
            foldKey.open = open;
            foldKey.setVisible (stack);
            foldKey.repaint();
            repaint();   // (the number moves over for it)
        }
    }
    // Console mode or the built-in strip?
    if (! isMaster())
    {
        const bool plugin = usesPlugin();
        if (plugin != pluginMode)
        {
            pluginMode = plugin;
            applyMode();
        }
        else if (pluginMode)
        {
            applyMode();   // the plugin may have just loaded
        }
    }

    if (! isMaster() && pluginMode)
    {
        for (int c = 0; c <= (int) console::StripControl::dynamics; ++c)
            if (auto* knob = knobFor ((console::StripControl) c))
            {
                auto* p = stripParameter ((console::StripControl) c);
                knob->setValue (p != nullptr ? p->getValue() : 0.5, juce::dontSendNotification);
            }
        syncFromPlugin();
        if (stripInstance() == nullptr)
            dynLabel.setText ("...", juce::dontSendNotification);
    }
    else if (! isMaster())
    {
        hfKnob.setValue (track.getProperty (ids::consoleHF, 0.0), juce::dontSendNotification);
        hmfKnob.setValue (track.getProperty (ids::consoleHMF, 0.0), juce::dontSendNotification);
        lmfKnob.setValue (track.getProperty (ids::consoleLMF, 0.0), juce::dontSendNotification);
        lfKnob.setValue (track.getProperty (ids::consoleLF, 0.0), juce::dontSendNotification);
        dynKnob.setValue (track.getProperty (ids::consoleDynamics, 0.0), juce::dontSendNotification);
        consoleInButton.setToggleState ((bool) track.getProperty (ids::consoleIn, true), juce::dontSendNotification);
        dynInButton.setToggleState ((bool) track.getProperty (ids::consoleDynIn, true), juce::dontSendNotification);
        dynLabel.setText (juce::String ((double) track.getProperty (ids::consoleDynamics, 0.0), 1), juce::dontSendNotification);
    }

    updateConsoleTag();

    // Input and Output slots
    if (isMaster())
        outputSlot.setButtonText ("Out 1-2");
    else if (! isVca())
    {
        if (model::isBusTrack (track))
            inputSlot.setButtonText ((bool) track.getProperty ("busHardwareInput", false)
                                         ? model::inputName (track, owner.inputNames ? owner.inputNames() : juce::StringArray())
                                         : track[ids::name].toString());
        else if (model::isMultiOutputTrack (track))
        {
            // its instrument's output, as the instrument names it ("Kick (3-4)"), else by number
            const auto source = model::findById (project, track[ids::multiFrom].toString());
            const auto pair = juce::jmax (1, (int) track.getProperty (ids::multiPair, 1));
            const auto names = source.isValid() && owner.outputNamesOf ? owner.outputNamesOf (source) : juce::StringArray();
            inputSlot.setButtonText (pair < names.size() ? names[pair] : "Out " + juce::String (pair * 2 + 1) + "-" + juce::String (pair * 2 + 2));
        }
        else if (model::isInstrumentTrack (track))
        {
            const auto kind = track[ids::instrument].toString();
            juce::String name = kind.startsWith ("studio:") ? studio::displayName (kind.fromFirstOccurrenceOf ("studio:", false, false))
                              : kind == "drums" ? "Drum Kit" : kind == "sampler" ? "Sampler" : kind == "nemix" ? "Nemix" : "Synth";
            if (kind == "plugin")
            {
                juce::PluginDescription d;
                if (auto xml = juce::parseXML (track[ids::pluginDescription].toString()); xml != nullptr && d.loadFromXml (*xml))
                    name = d.name;
            }
            inputSlot.setButtonText (name);
        }
        else if (const auto source = model::findById (project, track[ids::inputTrack].toString()); source.isValid())
            inputSlot.setButtonText (source[ids::name].toString());   // another track's output
        else
            inputSlot.setButtonText (model::inputName (track, owner.inputNames ? owner.inputNames() : juce::StringArray()));
        const auto out = model::findById (project, track[ids::output].toString());
        if (const auto [first, count] = model::hardwareOutput (track[ids::output].toString()); first >= 0)
            outputSlot.setButtonText ("Out " + juce::String (first + 1) + (count == 2 ? "-" + juce::String (first + 2) : juce::String()));
        else
            outputSlot.setButtonText (out.isValid() ? out[ids::name].toString() : juce::String ("St Out"));
    }

    const auto gain = isMaster() ? (double) project.getProperty (ids::masterGain, 0.8)
                                 : (double) track.getProperty (ids::volume, 1.0);
    fader.setValue (gainToDb (gain), juce::dontSendNotification);
    fader.setTint (isMaster() ? masterTint : model::trackColour (track));   // (the cap in the track's colour)
    const auto db = gainToDb (gain);
    dbLabel.setText (db <= minDb + 0.01 ? juce::String ("-inf") : juce::String (db, 1), juce::dontSendNotification);

    if (! isMaster())
    {
        panKnob.setValue (track.getProperty (ids::pan, 0.0), juce::dontSendNotification);
        muteButton.setToggleState ((bool) track[ids::mute], juce::dontSendNotification);
        stripInButton.setToggleState ((bool) track.getProperty (ids::stripIn, true), juce::dontSendNotification);
        stripPowerKey.setToggleState ((bool) track.getProperty (ids::stripIn, true), juce::dontSendNotification);
        soloButton.setToggleState ((bool) track[ids::solo], juce::dontSendNotification);
        armKey.setToggleState ((bool) track[ids::armed], juce::dontSendNotification);
        monitorKey.setToggleState ((bool) track[ids::monitor], juce::dontSendNotification);
    }

    // Sends and insert slots: as many as the mixer shows now (more appear as they fill up).
    for (int i = 0; i < maxSends; ++i)
    {
        const bool shown = hasSends() && i < sendRows();
        sendButtons[i]->setVisible (shown);
        sendLevels[i]->setVisible (shown);
        if (! shown)
            sendPower[i]->setVisible (false);
    }
    for (int i = 0; i < maxInserts; ++i)
    {
        slots[i]->setVisible (! isVca() && i < insertRows());
        if (! slots[i]->isVisible())
            slotPower[i]->setVisible (false);
        slots[i]->setAlpha (bypassKey.bypassed() ? 0.4f : 1.0f);   // (the channel's inserts bypassed: dimmed)
    }

    if (! isMaster() && ! isVca())
    {
        formatButton.stereo = isStereo();
        formatButton.repaint();
    }

    for (int i = 0; i < sendRows() && hasSends(); ++i)
    {
        const auto send = sendAt (i);
        const auto bus = model::findById (project, send[ids::target].toString());
        const bool sendOff = (bool) send[ids::bypass];
        sendButtons[i]->getProperties().set ("powerInset", bus.isValid() ? 12 : 0);
        sendButtons[i]->setButtonText (bus.isValid() ? (bus[ids::name].toString() + ((bool) send[ids::pre] ? " (pre)" : ""))
                                                     : juce::String ("Send"));
        sendPower[i]->setVisible (bus.isValid() && sendButtons[i]->isVisible());
        sendPower[i]->setOn (! sendOff);
        sendButtons[i]->setAlpha (sendOff ? 0.55f : 1.0f);
        sendButtons[i]->setColour (juce::TextButton::textColourOffId, slotInk (bus.isValid()));
        sendButtons[i]->setColour (juce::TextButton::buttonColourId, bus.isValid() ? theme::stripSlotOn : theme::stripSlot);
        sendLevels[i]->setEnabled (bus.isValid());
        sendLevels[i]->setValue (gainToDb (send.getProperty (ids::level, 0.0)), juce::dontSendNotification);
    }

    for (int i = 0; i < insertRows(); ++i)
    {
        const auto insert = insertAt (i);
        auto* b = slots[i];

        if (insert.isValid())
        {
            const bool off = insert[ids::bypass];
            const bool printed = insert[ids::print];
            b->getProperties().set ("powerInset", 12);
            b->setButtonText ((printed ? juce::String ("REC ") : juce::String()) + insertName (insert));
            slotPower[i]->setVisible (b->isVisible());
            slotPower[i]->setOn (! off);
            b->setTooltip (insertName (insert) + (off ? " (bypassed)" : "")
                           + (printed ? ". Printed: it's recorded into the audio (and left out on playback)" : "")
                           + ". Click to open; right-click for bypass, print, replace and remove.");
            b->setColour (juce::TextButton::buttonColourId, off ? theme::stripSlot : printed ? juce::Colour (0xff7a2422) : theme::stripSlotOn);
            b->setColour (juce::TextButton::textColourOffId, off ? juce::Colour (0xff8d9196) : printed ? juce::Colour (0xffffd9d6) : slotInk (true));
        }
        else
        {
            b->setButtonText ({});
            b->getProperties().set ("powerInset", 0);
            slotPower[i]->setVisible (false);
            b->setColour (juce::TextButton::buttonColourId, theme::stripSlot);
            b->setColour (juce::TextButton::textColourOffId, slotInk (false));
        }
    }

    refreshInputFx();

    // Input and Output slots follow the skin too.
    for (auto* b : { &inputSlot, &outputSlot })
    {
        b->setColour (juce::TextButton::buttonColourId, theme::stripSlotOn);
        b->setColour (juce::TextButton::textColourOffId, theme::whiteSkin() ? theme::stripInk : juce::Colour (0xffbfe0ff));
    }

    repaint();
}

void ChannelStrip::mouseDrag (const juce::MouseEvent& e)
{
    // Dragging a slot's plugin: to another slot, up and down, or onto another channel.
    const auto index = slots.indexOf (dynamic_cast<juce::TextButton*> (e.eventComponent));
    if (index < 0 || e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 6)
        return;
    const auto insert = insertAt (index);
    if (! insert.isValid())
        return;
    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this); container != nullptr && ! container->isDragAndDropActive())
    {
        auto* slot = slots[index];
        juce::ScaledImage image (slot->createComponentSnapshot (slot->getLocalBounds()));
        container->startDragging (juce::String (insertDragPrefix) + insert[ids::id].toString(), slot, image, true);
    }
}

int ChannelStrip::slotAt (juce::Point<int> position) const
{
    for (int i = 0; i < slots.size(); ++i)
        if (slots[i]->isVisible() && slots[i]->getBounds().expanded (0, 1).contains (position))
            return i;
    return -1;
}

bool ChannelStrip::isInterestedInDragSource (const SourceDetails& details)
{
    return ! isVca() && details.description.toString().startsWith (insertDragPrefix);
}

void ChannelStrip::itemDragMove (const SourceDetails& details)
{
    const auto slot = slotAt (details.localPosition);
    if (slot != dropSlot)
    {
        dropSlot = slot;
        repaint();
    }
}

void ChannelStrip::itemDragExit (const SourceDetails&)
{
    dropSlot = -1;
    repaint();
}

void ChannelStrip::itemDropped (const SourceDetails& details)
{
    const auto slot = slotAt (details.localPosition);
    dropSlot = -1;
    repaint();
    if (slot < 0 || ! owner.onMoveInsert)
        return;
    const auto id = details.description.toString().fromFirstOccurrenceOf (insertDragPrefix, false, false);
    for (const auto& chain : model::mixerOf (project))
        for (const auto& insert : chain)
            if (insert.hasType (ids::INSERT) && insert[ids::id].toString() == id)
            {
                owner.onMoveInsert (insert, getOwnerId(), slot, juce::ModifierKeys::getCurrentModifiers().isAltDown());
                return;
            }
}

void ChannelStrip::paintOverChildren (juce::Graphics& g)
{
    RIFF_PROFILE ("Mixer strip (over)");
    // A multi-output instrument and its channels: a teal line along the top joining them (as one group)
    if (! isMaster() && (model::isMultiOutputTrack (track) || (model::isInstrumentTrack (track) && ! model::multiOutputsOf (project, track).isEmpty())))
    {
        g.setColour (juce::Colour (0xff19d3d0));
        g.fillRect (0, 0, getWidth(), 2);
    }
    // The input clipped at the preamp: a red frame round its gain
    if (preampClipped && preampGain.isVisible())
    {
        g.setColour (juce::Colours::red);
        g.drawRoundedRectangle (preampGain.getBounds().toFloat().reduced (0.5f), 2.0f, 1.5f);
    }
    if (! juce::isPositiveAndBelow (dropSlot, slots.size()))
        return;
    const auto r = slots[dropSlot]->getBounds().toFloat().expanded (1.0f);
    g.setColour (theme::accent);
    g.drawRoundedRectangle (r, 3.0f, 2.0f);
    g.fillRect (r.withHeight (2.0f).translated (0.0f, -2.0f));   // it goes in above what's there
}

bool ChannelStrip::hasInputFx() const
{
    return ! isMaster() && ! isVca() && track.isValid() && ! model::isInstrumentTrack (track) && ! model::isBusTrack (track);
}

void ChannelStrip::refreshInputFx()
{
    const auto shown = hasInputFx();
    const auto inserts = [this]
    {
        auto list = model::insertsOf (model::findChain (project, model::inputOwner (track[ids::id].toString())));
        std::stable_sort (list.begin(), list.end(), [] (const auto& a, const auto& b) { return model::insertSlot (a) < model::insertSlot (b); });
        return list;
    }();
    const auto on = (bool) track.getProperty (ids::inputFxOn, true);
    const juce::Colour blue (0xff6e7cff);
    for (int i = 0; i < inputFxKeys.size(); ++i)
    {
        auto* b = inputFxKeys[i];
        b->setVisible (shown && i < inputFxRows && (inserts.isEmpty() ? i == 0 : i <= inserts.size() + 1));
        if (! b->isVisible())
            continue;
        if (inserts.isEmpty())
        {
            // one empty slot: click to put a plug-in on the input
            b->setButtonText ("Input FX");
            b->setTooltip ("Input FX: plug-ins on the input, before it's recorded (as a preamp). Click to add one.");
            b->setColour (juce::TextButton::buttonColourId, theme::stripSlot);
            b->setColour (juce::TextButton::textColourOffId, slotInk (false).withAlpha (0.8f));
        }
        else if (i == 0)
        {
            const auto ms = owner.inputFxRoundTrip ? owner.inputFxRoundTrip (track) : 0.0;
            b->setButtonText ((on ? "IN " : "IN off ") + juce::String (ms, ms < 10.0 ? 2 : 1) + "ms");
            b->setTooltip ("Input FX: open its window (monitoring, what's recorded, the round trip). Right-click to switch it off or on.");
            b->setColour (juce::TextButton::buttonColourId, on ? theme::stripSlotOn : theme::stripSlot);
            b->setColour (juce::TextButton::textColourOffId, on ? juce::Colour (0xff3ddc84) : slotInk (false));
        }
        else if (i - 1 < inserts.size())
        {
            const auto insert = inserts[i - 1];
            const auto plugin = insert[ids::kind].toString() == model::pluginKind;
            const auto off = ! on || (bool) insert[ids::bypass];
            b->setButtonText (insertName (insert));
            b->setTooltip (insertName (insert) + " on the input. Click to open; right-click for bypass and remove.");
            b->setColour (juce::TextButton::buttonColourId, off ? theme::stripSlot : theme::stripSlotOn);
            b->setColour (juce::TextButton::textColourOffId, off ? juce::Colour (0xff8d9196) : plugin ? blue.brighter (0.4f) : slotInk (true));
        }
        else
        {
            b->setButtonText ({});
            b->setTooltip ("Add another plug-in to the input");
            b->setColour (juce::TextButton::buttonColourId, theme::stripSlot);
            b->setColour (juce::TextButton::textColourOffId, slotInk (false));
        }
    }
}

void ChannelStrip::inputFxClicked (int row, bool menu)
{
    const auto owner_ = model::inputOwner (track[ids::id].toString());
    auto list = model::insertsOf (model::findChain (project, owner_));
    std::stable_sort (list.begin(), list.end(), [] (const auto& a, const auto& b) { return model::insertSlot (a) < model::insertSlot (b); });
    auto* button = inputFxKeys[row];
    int next = 0;
    for (const auto& insert : list)
        next = juce::jmax (next, model::insertSlot (insert) + 1);
    auto& um = owner.getUndoManager();
    if (list.isEmpty() || row > list.size())
    {
        if (owner.onChooseEffect)
            owner.onChooseEffect (owner_, next, {}, *button);
        return;
    }
    if (row == 0)
    {
        if (! menu)
        {
            if (owner.onOpenInputFx)
                owner.onOpenInputFx (track);
            return;
        }
        juce::PopupMenu m;
        m.addItem ("Open Input FX...", [this] { if (owner.onOpenInputFx) owner.onOpenInputFx (track); });
        m.addItem ("Input FX On", true, (bool) track.getProperty (ids::inputFxOn, true), [this, &um]
        {
            um.beginNewTransaction ("Input FX on/off");
            track.setProperty (ids::inputFxOn, ! (bool) track.getProperty (ids::inputFxOn, true), &um);
        });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (button));
        return;
    }
    auto insert = list[row - 1];
    if (! menu)
    {
        if (owner.onOpenInsert)
            owner.onOpenInsert (insert);
        return;
    }
    juce::PopupMenu m;
    m.addItem ("Open", [this, insert] { if (owner.onOpenInsert) owner.onOpenInsert (insert); });
    m.addItem ("Bypass", true, (bool) insert[ids::bypass], [insert, &um]() mutable
    {
        um.beginNewTransaction ("Bypass");
        insert.setProperty (ids::bypass, ! (bool) insert[ids::bypass], &um);
    });
    m.addItem ("Replace...", [this, owner_, insert, button] { if (owner.onChooseEffect) owner.onChooseEffect (owner_, model::insertSlot (insert), insert, *button); });
    m.addItem ("Remove", [insert, &um]
    {
        um.beginNewTransaction ("Remove input FX");
        model::removeInsert (insert, &um);
    });
    m.addSeparator();
    m.addItem ("Open Input FX...", [this] { if (owner.onOpenInputFx) owner.onOpenInputFx (track); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (button));
}

void ChannelStrip::mouseUp (const juce::MouseEvent& e)
{
    // Audio Terminal: a section's heading folds it (or opens it) on every channel
    if (slateLayout() && e.eventComponent == this && e.mouseWasClicked() && ! e.mods.isPopupMenu())
        for (const auto& sec : sections)
            if (sec.box.withHeight (13).contains (e.getPosition()))
            {
                auto list = juce::StringArray::fromTokens (project.getProperty ("terminalFolded").toString(), ",", "");
                if (list.contains (sec.name)) list.removeString (sec.name); else list.add (sec.name);
                project.setProperty ("terminalFolded", list.joinIntoString (","), nullptr);
                owner.relayoutStrips();
                return;
            }
    if (const auto row = inputFxKeys.indexOf (dynamic_cast<juce::TextButton*> (e.eventComponent)); row >= 0)
    {
        if (e.mouseWasClicked())
            inputFxClicked (row, e.mods.isPopupMenu());
        return;
    }
    const auto index = slots.indexOf (dynamic_cast<juce::TextButton*> (e.eventComponent));
    if (index < 0 || ! e.mouseWasClicked())
        return;

    auto* button = slots[index];
    auto insert = insertAt (index);
    const auto ownerId = getOwnerId();

    if (! e.mods.isPopupMenu())
    {
        if (insert.isValid() && e.mods.isAltDown() && owner.onCopyInsertToSelected)
            owner.onCopyInsertToSelected (insert);
        else if (insert.isValid() && owner.onOpenInsert)
            owner.onOpenInsert (insert);
        else if (owner.onChooseEffect)
            owner.onChooseEffect (ownerId, index, {}, *button);
        return;
    }

    if (! insert.isValid())
    {
        if (owner.onChooseEffect)
            owner.onChooseEffect (ownerId, index, {}, *button);
        return;
    }
    showInsertMenu (index, *button);
}

void ChannelStrip::showInsertMenu (int index, juce::Component& target)
{
    auto insert = insertAt (index);
    const auto ownerId = getOwnerId();
    auto* button = &target;
    if (! insert.isValid())
    {
        if (owner.onChooseEffect)
            owner.onChooseEffect (ownerId, index, {}, target);
        return;
    }
    auto& um = owner.getUndoManager();
    juce::PopupMenu menu;
    menu.addItem ("Open", [this, insert] { if (owner.onOpenInsert) owner.onOpenInsert (insert); });
    // Bypass and Remove act on this slot of every selected channel.
    juce::Array<juce::ValueTree> same { insert };
    if (! isMaster())
        for (const auto& t : acting())
            if (auto other = model::insertAtSlot (model::findChain (project, t[ids::id].toString()), index); other.isValid())
                same.addIfNotAlreadyThere (other);
    menu.addItem ("Bypass", true, (bool) insert[ids::bypass], [same, &um, value = ! (bool) insert[ids::bypass]]() mutable
    {
        um.beginNewTransaction ("Bypass");
        for (auto& i : same)
            i.setProperty (ids::bypass, value, &um);
    });
    if (! isMaster() && ! model::isBusTrack (track) && ! model::isInstrumentTrack (track))
        menu.addItem ("Print While Recording (record it into the audio)", true, (bool) insert[ids::print],
                      [same, &um, value = ! (bool) insert[ids::print]]() mutable
        {
            um.beginNewTransaction (value ? "Print While Recording" : "Don't Print");
            for (auto& i : same)
                i.setProperty (ids::print, value, &um);
        });
    menu.addItem ("Replace...", [this, ownerId, index, insert, button]
    {
        if (owner.onChooseEffect)
            owner.onChooseEffect (ownerId, index, insert, *button);
    });
    menu.addItem ("Copy to Selected Channels (Option-click)", [this, insert] { if (owner.onCopyInsertToSelected) owner.onCopyInsertToSelected (insert); });
    {
        juce::PopupMenu side;
        InsertBar::addSidechainItems (side, insert, project, um);
        const auto source = model::findById (project, insert[ids::sidechain].toString());
        menu.addSubMenu ("Side Chain" + (source.isValid() ? ": " + source[ids::name].toString() : juce::String()), side);
    }
    menu.addSeparator();
    {
        // up and down a slot (as dragging it there), copy and paste its settings
        auto proj = project;
        const auto chainOwner = ownerId;
        menu.addItem ("Move Up", index > 0, false, [proj, insert, chainOwner, index, &um]
        {
            um.beginNewTransaction ("Move effect");
            model::moveInsert (proj, insert, chainOwner, index - 1, false, &um);
        });
        menu.addItem ("Move Down", true, false, [proj, insert, chainOwner, index, &um]
        {
            um.beginNewTransaction ("Move effect");
            model::moveInsert (proj, insert, chainOwner, index + 1, false, &um);
        });
        menu.addItem ("Copy", [insert] { insertClipboard() = insert.createCopy(); });
        menu.addItem ("Paste", insertClipboard().isValid(), false, [proj, chainOwner, index, &um]
        {
            const auto copied = insertClipboard();
            if (! copied.isValid())
                return;
            um.beginNewTransaction ("Paste effect");
            auto chain = model::chainFor (proj, chainOwner);
            model::placeInsert (chain, index, [copied] (juce::ValueTree c, int at)
            {
                auto fresh = copied.createCopy();
                fresh.setProperty (ids::id, juce::Uuid().toString(), nullptr);
                c.addChild (fresh, at, nullptr);
                return fresh;
            }, &um);
        });
    }
    menu.addSeparator();
    menu.addItem (same.size() > 1 ? "Remove (" + juce::String (same.size()) + " channels)" : juce::String ("Remove"), [same, &um]
    {
        um.beginNewTransaction ("Remove effect");
        for (const auto& i : same)
            model::removeInsert (i, &um);
    });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (button));
}

juce::Rectangle<int> ChannelStrip::faderArea() const
{
    if (slateLayout())
        return { 0, slateFaderTop, getWidth(), getHeight() - nameHeight - 22 - (isMaster() ? 22 : 0) - slateFaderTop };
    // Below the sends, above the level display and the name plate.
    const auto top = topSection() + 6 + 2 * ioRow + preampRow() + inputFxHeight() + insertRows() * insertRowHeight + 6 + sendRows() * sendRowHeight + ioRow + tapeRow + 4 + automationRow
                   + (theme::stripVu() && ! isVca() ? vuBand : 0);
    // (the master: a row more under it, for Bnce)
    return { 0, top, getWidth(), getHeight() - nameHeight - 22 - (isMaster() ? 22 : 0) - top };
}

void ChannelStrip::paint (juce::Graphics& g)
{
    RIFF_PROFILE ("Mixer strip");
    // The face, from its picture: made again only when something printed on it changes (or its size, the theme,
    // the screen's scale). A meter moving redraws just its own corner of the picture - in narrow mode too.
    // Only a meter (or the gain-reduction LEDs) being redrawn: they cover themselves completely - nothing to do here
    {
        const auto clip = g.getClipBounds();
        // (a pixel of slack: in Narrow the strip is drawn scaled, and the area to redraw is rounded outwards)
        // (two pixels: in Narrow one pixel of the screen is more than one of the strip's)
        if (meter.isVisible() && meter.isOpaque() && meterRect.expanded (2).contains (clip))
            return;
        if (grColumn.isVisible() && grRect.expanded (2).contains (clip))
            return;
    }
    const auto scale = juce::jlimit (0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto key = faceKey (scale);
    if (key != lastFaceKey || ! face.isValid())
    {
        // (no see-through: the face covers the whole strip, so the picture is copied, not blended)
        face = juce::Image (juce::Image::RGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)),
                            juce::jmax (1, juce::roundToInt ((float) getHeight() * scale)), true);
        juce::Graphics fg (face);
        fg.addTransform (juce::AffineTransform::scale (scale));
        paintFace (fg);
        lastFaceKey = key;
    }
    {
        juce::Graphics::ScopedSaveState state (g);
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.setOpacity (1.0f);
        g.drawImageTransformed (face, juce::AffineTransform::scale (1.0f / scale));
    }

    // Themes > Strip VU meters: the amber VU at the top (it moves: not part of the picture)
    if (! vuArea.isEmpty())
    {
        if (theme::stripMeterKind() == 1)
            looks::drawStripCompMeter (g, vuArea.toFloat(), grNeedle);
        else
            looks::drawLevelVu (g, vuArea.toFloat(), vuNeedle);
    }
}

juce::String ChannelStrip::faceKey (float scale) const
{
    // Everything paintFace() prints that can change
    juce::String k;
    k << getWidth() << "x" << getHeight() << "@" << juce::String (scale, 3)
      << "|" << (int) theme::imageSkin() << (int) theme::xenonSkin() << (int) theme::trackColouring()
      << theme::stripFace.toString() << theme::stripFaceLow.toString() << theme::stripInk.toString() << theme::stripInkDim.toString()
      << theme::stripEdge.toString() << theme::knobArc.toString() << theme::lcd.toString()
      << "|" << (int) selected << (int) showsConsole() << (int) pluginMode << (int) (stripInstance() != nullptr)
      << "|" << fader.getY() << "," << fader.getHeight() << "," << dbLabel.getBounds().toString() << "," << panKnob.getBounds().toString()
      << "|" << const_cast<strip::DisplaySlider&> (panKnob).getTextFromValue (panKnob.getValue())
      << "|" << slateInsertsY << "," << slateSendsY << (int) theme::slateSkin() << "," << inputSlot.getY() << "," << outputSlot.getY();
    for (const auto& sec : sections)
        k << "|" << sec.name << sec.box.toString() << (int) sec.folded;
    if (track.isValid())
        k << "|" << track[ids::name].toString() << model::trackColour (track).toString() << track.getParent().indexOf (track)
          << track[ids::stack].toString() << (isVca() ? model::vcaMembers (project, track).size() : 0);
    return k;
}

void ChannelStrip::paintFace (juce::Graphics& g)
{
    // Labels follow the theme when it changes
    if (dbLabel.findColour (juce::Label::textColourId) != theme::lcdText)
        dbLabel.setColour (juce::Label::textColourId, theme::lcdText);
    if (dynLabel.findColour (juce::Label::textColourId) != theme::stripInk)
        dynLabel.setColour (juce::Label::textColourId, theme::stripInk);

    const auto bounds = getLocalBounds();
    const auto w = (float) getWidth();
    const bool channel = ! isMaster() && ! isVca();

    // The strip, from the picture: its top (knob scales, keys, Dynamics), then its plain face below.
    if (theme::imageSkin())
        skin::tileDown (g, skin::stripFace(), bounds.toFloat());
    else if (theme::slateSkin())
    {
        // Audio Terminal's console: a brushed-metal strip (lighter in the middle, darker at its edges), lit along
        // its top, on the dark ground with a shadow under it
        g.fillAll (theme::console);
        looks::drawMetalPanel (g, bounds.toFloat().reduced (1.5f, 2.0f), 5.0f);
    }
    else if (theme::glassSkin())
    {
        // Liquid Glass: a rounded glass card on the mixer's dark (or frosted) ground, lit along its top edge
        g.fillAll (theme::console);
        const auto card = bounds.toFloat().reduced (2.0f, 3.0f);
        const auto light = theme::glassLight();
        g.setColour (juce::Colours::black.withAlpha (light ? 0.08f : 0.35f));
        g.fillRoundedRectangle (card.translated (0.0f, 2.0f), 12.0f);
        g.setGradientFill (juce::ColourGradient (theme::stripFace.brighter (light ? 0.0f : 0.12f), 0.0f, card.getY(),
                                                 theme::stripFaceLow, 0.0f, card.getBottom(), false));
        g.fillRoundedRectangle (card, 12.0f);
        g.setColour ((light ? juce::Colour (0xff8a93a3) : juce::Colours::white).withAlpha (light ? 0.3f : 0.12f));
        g.drawRoundedRectangle (card.reduced (0.5f), 12.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (light ? 0.9f : 0.28f));
        g.drawLine (card.getX() + 12.0f, card.getY() + 1.0f, card.getRight() - 12.0f, card.getY() + 1.0f, 1.0f);
    }
    else
    {
        // The flat skin: a plain panel, lit a touch at the top, with a dark gap between strips
        auto face = [height = getHeight()] (juce::Graphics& fg, juce::Rectangle<int> area)
        {
            fg.setGradientFill (juce::ColourGradient (theme::stripFace.brighter (0.06f), 0.0f, 0.0f, theme::stripFaceLow, 0.0f, (float) height, false));
            fg.fillRect (area);
        };
        if (theme::xenonSkin())
        {
            // the face with the picture's dark grain, made once for this size (every strip shares it)
            const auto tex = skin::xenonPanel();
            skin::drawCached (g, "stripFace" + theme::stripFace.toString() + theme::stripFaceLow.toString(), bounds,
                              [face, tex, bounds] (juce::Graphics& ig)
            {
                face (ig, bounds.withZeroOrigin());
                skin::tileTexture (ig, tex, bounds.withZeroOrigin(), 0.35f);
            }, true);
        }
        else
            face (g, bounds);
        g.setColour (theme::stripEdge);
        g.fillRect (getWidth() - 1, 0, 1, getHeight());
    }
    const bool console = showsConsole();
    if (channel && console && theme::imageSkin())
        g.setOpacity (1.0f), g.drawImage (skin::stripTop(), juce::Rectangle<float> (0.0f, 0.0f, w, (float) topHeight + 1.0f));

    // Themes > Tracks: the strip in its track's colour (tinted, or strongly), as in Cubase and FL Studio
    if (channel && theme::trackColouring() > 0)
    {
        g.setColour (model::trackColour (track).withAlpha (theme::trackColouring() == 2 ? 0.42f : 0.2f));
        g.fillRect (bounds.withTrimmedRight (1));
    }


    // Without the console section: the channel number, and the pan value beside its knob.
    if (! console)
    {
        g.setColour (theme::stripInk);
        if (channel || isVca())
        {
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            // (fitted in left of the power key, so a long number never runs under it)
            const auto left = foldKey.isVisible() ? foldKey.getRight() + 1 : 5;
            const auto room = stripPowerKey.isVisible() ? juce::jmax (10, stripPowerKey.getX() - 2 - left) : 34;
            g.drawFittedText (isVca() ? juce::String ("VCA") : juce::String (track.getParent().indexOf (track) + 1),
                              juce::Rectangle<int> (left, slateLayout() ? 7 : 3, room, slateLayout() ? 15 : 16), juce::Justification::centredLeft, 1, 0.6f);
        }
        else
        {
            // (left of the MultiMeter key, so they never overlap)
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            g.drawFittedText ("MAIN", juce::Rectangle<int> (4, slateLayout() ? 7 : 4, juce::jmax (10, multiMeterKey.getX() - 6), 16), juce::Justification::centredLeft, 1, 0.7f);
            if (! slateLayout())
            {
                g.setColour (theme::stripInkDim);
                g.setFont (juce::FontOptions (11.0f));
                g.drawText ("Stereo Out", juce::Rectangle<int> (0, 20, getWidth(), 14), juce::Justification::centred, false);
            }
        }
        if (channel && ! slateLayout())
        {
            g.setColour (theme::stripInk);
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            g.drawText (panKnob.getTextFromValue (panKnob.getValue()), panKnob.getBounds().translated (panKnob.getWidth() + 2, 0).withWidth (30),
                        juce::Justification::centredLeft, false);
            g.setColour (theme::stripInkDim);
            g.setFont (juce::FontOptions (10.0f));
            g.drawText ("Pan", panKnob.getBounds().translated (panKnob.getWidth() + 2, -9).withWidth (30), juce::Justification::centredLeft, false);
        }
        if (slateLayout())
        {
            // Slate: the track's colour along the top, and the Inserts and Sends headings (a thin rule after each)
            g.setColour (isMaster() ? theme::solo : model::trackColour (track));
            g.fillRect (0, 0, getWidth() - 1, 3);
            // Audio Terminal: the meter bridge's dark bay
            {
                const auto bay = juce::Rectangle<float> (5.0f, 26.0f, (float) getWidth() - 10.0f, (float) bridgeHeight);
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0f1113), 0.0f, bay.getY(), juce::Colour (0xff16191c), 0.0f, bay.getBottom(), false));
                g.fillRoundedRectangle (bay, 4.0f);
                g.setColour (juce::Colours::black);
                g.drawRoundedRectangle (bay.reduced (0.5f), 4.0f, 1.0f);
                g.setColour (juce::Colour (0xff2a2e33));
                g.drawHorizontalLine ((int) bay.getY() + 1, bay.getX() + 4.0f, bay.getRight() - 4.0f);
            }
            // Audio Terminal: each section a recessed box with its heading (an arrow: open or folded); IN and OUT beside the I/O
            for (const auto& sec : sections)
            {
                const auto box = sec.box.toFloat();
                g.setColour (juce::Colours::black.withAlpha (0.14f));
                g.fillRoundedRectangle (box, 4.0f);
                g.setColour (juce::Colours::black.withAlpha (0.35f));
                g.drawHorizontalLine (sec.box.getY(), box.getX() + 3.0f, box.getRight() - 3.0f);
                g.setColour (juce::Colours::white.withAlpha (0.08f));
                g.drawHorizontalLine (sec.box.getBottom(), box.getX() + 3.0f, box.getRight() - 3.0f);
                juce::Path arrow;
                const auto c = juce::Point<float> (box.getX() + 7.0f, box.getY() + 7.0f);
                if (sec.folded)
                    arrow.addTriangle (c.x - 2.0f, c.y - 3.0f, c.x - 2.0f, c.y + 3.0f, c.x + 2.5f, c.y);
                else
                    arrow.addTriangle (c.x - 3.0f, c.y - 2.0f, c.x + 3.0f, c.y - 2.0f, c.x, c.y + 2.5f);
                g.setColour (juce::Colour (0xffe9edf1));
                g.fillPath (arrow);
                g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
                g.drawText (sec.name, juce::Rectangle<float> (box.getX() + 13.0f, box.getY() + 1.0f, box.getWidth() - 16.0f, 12.0f),
                            juce::Justification::centredLeft, false);
                if (sec.name == "I/O" && ! sec.folded)
                {
                    g.setColour (juce::Colour (0xffc7ced5));
                    g.setFont (juce::FontOptions (7.0f, juce::Font::bold));
                    if (inputSlot.getHeight() > 0)
                        g.drawText ("IN", juce::Rectangle<int> (sec.box.getX() + 3, inputSlot.getY(), 20, inputSlot.getHeight()), juce::Justification::centredLeft, false);
                    g.drawText ("OUT", juce::Rectangle<int> (sec.box.getX() + 3, outputSlot.getY(), 20, outputSlot.getHeight()), juce::Justification::centredLeft, false);
                }
            }
        }
        else
        {
            // A line under the section
            g.setColour (juce::Colours::black.withAlpha (0.3f));
            g.fillRect (4, compactTopHeight - 2, getWidth() - 8, 1);
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.fillRect (4, compactTopHeight - 1, getWidth() - 8, 1);
        }
    }

    const auto text = theme::stripInk, dim = theme::stripInkDim;
    {
        juce::Graphics::ScopedSaveState state (g);
        g.addTransform (juce::AffineTransform::scale (artScale));

        if (! console)
        {
        }
        else if (! channel)
        {
            const bool folder = isVca() && track[ids::stack].toString() == "folder";
            g.setColour (text);
            g.setFont (juce::FontOptions (40.0f, juce::Font::bold));
            g.drawText (isMaster() ? "MAIN" : folder ? "STACK" : "VCA", juce::Rectangle<float> (0.0f, 90.0f, strip::artWidth, 50.0f), juce::Justification::centred, false);
            g.setColour (dim);
            g.setFont (juce::FontOptions (28.0f));
            juce::String sub = "Stereo Out";
            if (isVca())
            {
                const auto n = model::vcaMembers (project, track).size();
                sub = juce::String (n) + (n == 1 ? " track" : " tracks");
            }
            g.drawText (sub, juce::Rectangle<float> (0.0f, 140.0f, strip::artWidth, 40.0f), juce::Justification::centred, false);
        }
        else
        {
            // Printed on the face, as in the picture: the channel number, the band names and frequencies.
            g.setColour (text);
            g.setFont (juce::FontOptions (44.0f));
            g.drawText (juce::String (track.getParent().indexOf (track) + 1), juce::Rectangle<float> (4.0f, 16.0f, 60.0f, 50.0f),
                        juce::Justification::centredLeft, false);

            struct Spot { juce::Slider* knob; const char* band; const char* freq; };
            const Spot spots[] = { { &hfKnob, "HF", "8k" }, { &hmfKnob, "HMF", "2.5k" }, { &lmfKnob, "LMF", "400" }, { &lfKnob, "LF", "100" } };
            for (const auto& spot : spots)
            {
                const auto c = spot.knob->getBounds().toFloat().transformedBy (juce::AffineTransform::scale (1.0f / artScale)).getCentre();
                g.setColour (text);
                g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
                g.drawText (spot.band, juce::Rectangle<float> (120.0f, c.y - 30.0f, 76.0f, 30.0f), juce::Justification::centredLeft, false);
                g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
                g.drawText (spot.freq, juce::Rectangle<float> (120.0f, c.y + 2.0f, 76.0f, 28.0f), juce::Justification::centredLeft, false);
            }

            // Console mode: which strip this is; and the DYN lamp's name.
            g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
            g.setColour (pluginMode ? theme::knobArc.darker (0.4f) : text);
            g.drawText (pluginMode ? (stripInstance() != nullptr ? "PLUG" : "...") : juce::String ("EQ"),
                        juce::Rectangle<float> (112.0f, 28.0f, 32.0f, 36.0f), juce::Justification::centred, false);
            g.setColour (text);
            g.drawText ("DYN", juce::Rectangle<float> (88.0f, 434.0f, 54.0f, 34.0f), juce::Justification::centredRight, false);
        }
    }

    // Fader scale beside the slot
    {
        const auto area = faderArea();
        g.setFont (juce::FontOptions (10.0f));
        float lastY = -100.0f;
        for (const auto db : { 6, 0, -5, -10, -15, -20, -30, -40, -60 })
        {
            const auto y = (float) fader.getY() + fader.yForValue (db);
            if (y < (float) area.getY() || y > (float) area.getBottom() || y - lastY < 12.0f)
                continue;   // only the numbers there's room for (none on top of each other)
            lastY = y;
            g.setColour (text.withAlpha (0.85f));
            g.fillRect ((float) fader.getRight() - 6.0f, y - 0.5f, 5.0f, 1.0f);
            g.drawText (db == 0 ? juce::String ("0") : juce::String (db),
                        juce::Rectangle<float> ((float) fader.getRight() - 1.0f, y - 6.0f, 22.0f, 12.0f), juce::Justification::centredLeft, false);
        }
    }

    // The level box, from the picture
    if (theme::imageSkin())
    {
        g.setOpacity (1.0f);
        g.drawImage (skin::dbBox(), dbLabel.getBounds().toFloat());
    }
    else
    {
        g.setColour (theme::lcd);
        g.fillRoundedRectangle (dbLabel.getBounds().toFloat(), 2.5f);
    }

    // The name, printed at the foot of the strip (a thin line of the track's colour under it)
    const auto plate = bounds.toFloat().withTop ((float) (getHeight() - nameHeight)).reduced (3.0f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillRect (plate.getX(), plate.getY(), plate.getWidth(), 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.fillRect (plate.getX(), plate.getY() + 1.0f, plate.getWidth(), 1.0f);
    const auto base = isMaster() ? theme::knobArc : model::trackColour (track);
    g.setColour (base.withAlpha (selected ? 1.0f : 0.8f));
    g.fillRect (plate.getX() + 4.0f, plate.getBottom() - 2.5f, plate.getWidth() - 8.0f, 2.0f);

    const auto name = isMaster() ? juce::String ("Master") : track[ids::name].toString();
    g.setColour (text);
    g.setFont (juce::FontOptions (15.0f));
    g.drawFittedText (name, plate.withTrimmedBottom (3.0f).reduced (2.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);

    // The selected track: a steel-blue frame round the strip
    if (selected)
    {
        g.setColour (theme::knobArc.withAlpha (0.3f));
        g.drawRect (bounds.toFloat().reduced (1.0f), 4.0f);
        g.setColour (theme::knobArc);
        g.drawRect (bounds.toFloat().reduced (1.5f), 1.6f);
    }
}

juce::Rectangle<int> ChannelStrip::grArea() const
{
    return { meterRect.getX() - 6, meterRect.getY(), 4, meterRect.getHeight() };
}

void ChannelStrip::setMeterHost (juce::Component* host)
{
    if (host == meterHost)
        return;
    meterHost = host;
    placeMeters();
}

void ChannelStrip::placeMeters()
{
    for (auto [c, r] : { std::pair<juce::Component*, juce::Rectangle<int>> { &meter, meterRect }, { &grColumn, grRect } })
    {
        if (meterHost == nullptr || getParentComponent() != meterHost)
        {
            if (c->getParentComponent() != this)
                addAndMakeVisible (c);
            c->setBounds (r);
            continue;
        }
        if (c->getParentComponent() != meterHost)
            meterHost->addAndMakeVisible (c);
        c->setBounds (meterHost->getLocalArea (this, r.toFloat()).getSmallestIntegerContainer());
        c->setVisible (isVisible());
        c->toFront (false);
    }
}

void ChannelStrip::moved() { placeMeters(); }

void ChannelStrip::visibilityChanged()
{
    if (meterHost != nullptr)
        placeMeters();
}

void ChannelStrip::pushGainReduction (float db)
{
    // The black compression meter at the top (Themes > Strip meters): a needle's quick swing and slower return
    if (! vuArea.isEmpty() && theme::stripMeterKind() == 1)
    {
        const auto target = juce::jlimit (0.0f, 20.0f, db);
        const auto next = grNeedle + (target - grNeedle) * LevelMeter::eased (target > grNeedle ? 0.5f : 0.15f);
        if (std::abs (next - grNeedle) > 0.05f)
        {
            grNeedle = next;
            repaintbatch::request (*this, vuArea);
        }
    }

    // Instant up, about 300 ms down.
    const auto next = db >= grShown ? db : grShown * std::pow (0.82f, LevelMeter::frameTicks);
    if (std::abs (next - grShown) > 0.05f || (next < 0.05f && grShown > 0.0f))
    {
        grShown = next < 0.05f ? 0.0f : next;
        grColumn.setLit ((int) std::ceil (juce::jlimit (0.0f, 20.0f, grShown) / 20.0f * (float) grColumn.leds()));
    }
}

float MixerPanel::whenHeard (const juce::String& owner, float reported, double leadSeconds)
{
    auto& r = reportedReductions[owner];
    if (leadSeconds <= 0.0)
    {
        r.waiting.clear();
        return r.shown = reported;
    }
    const auto now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    r.waiting.emplace_back (now + leadSeconds, reported);
    // (what's due now: the most of it - between frames the meter keeps what it showed)
    bool due = false;
    float most = 0.0f;
    while (! r.waiting.empty() && r.waiting.front().first <= now)
    {
        most = juce::jmax (most, r.waiting.front().second);
        r.waiting.pop_front();
        due = true;
    }
    while (r.waiting.size() > 600)
        r.waiting.pop_front();
    if (due)
        r.shown = most;
    return r.shown;
}

bool ChannelStrip::multiOutputs() const
{
    return ! isMaster() && model::isInstrumentTrack (track) && owner.outputNamesOf && owner.outputNamesOf (track).size() > 1;
}

void ChannelStrip::showOutputPairMenu()
{
    const auto source = model::findById (project, track[ids::multiFrom].toString());
    if (! source.isValid())
        return;
    const auto names = owner.outputNamesOf ? owner.outputNamesOf (source) : juce::StringArray();
    const int current = track.getProperty (ids::multiPair, 1);
    juce::PopupMenu menu;
    menu.addSectionHeader (source[ids::name].toString() + ": outputs");
    for (int pair = 1; pair < juce::jmax (names.size(), current + 1); ++pair)
    {
        const auto label = pair < names.size() ? names[pair] : "Out " + juce::String (pair * 2 + 1) + "-" + juce::String (pair * 2 + 2);
        menu.addItem (label, true, pair == current, [t = track, pair, &um = owner.getUndoManager()]() mutable
        {
            um.beginNewTransaction ("Multi-output");
            t.setProperty (ids::multiPair, pair, &um);
        });
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (menuTarget != nullptr ? menuTarget : &inputSlot));
}

void ChannelStrip::showInputMenu()
{
    if (isMaster() || isVca())
        return;
    if (model::isMultiOutputTrack (track))
    {
        showOutputPairMenu();
        return;
    }
    if (model::isInstrumentTrack (track))
    {
        if (owner.onInstrumentMenu)
            owner.onInstrumentMenu (track, inputSlot);
        return;
    }

    juce::PopupMenu menu;
    if (model::isBusTrack (track))
    {
        // As Pro Tools' aux inputs: what the tracks send it, and/or one of the interface's inputs
        auto& um = owner.getUndoManager();
        const auto hwNames = owner.inputNames ? owner.inputNames() : juce::StringArray();
        const bool hw = track.getProperty ("busHardwareInput", false);
        const int ch = track.getProperty (ids::input, 0);
        const bool st = track.getProperty (ids::inputStereo, true);
        auto setHw = [targets = acting(), &um] (bool on, int channel, bool isStereo) mutable
        {
            um.beginNewTransaction ("Bus Input");
            for (auto& t : targets)
                if (model::isBusTrack (t))
                {
                    t.setProperty ("busHardwareInput", on, &um);
                    if (on)
                    {
                        t.setProperty (ids::input, channel, &um);
                        t.setProperty (ids::inputStereo, isStereo, &um);
                    }
                }
        };
        menu.addSectionHeader ("Interface Input");
        menu.addItem ("None (only what's sent to it)", true, ! hw, [setHw]() mutable { setHw (false, 0, true); });
        juce::PopupMenu mono, both;
        for (int i = 0; i < hwNames.size(); ++i)
            mono.addItem (hwNames[i], true, hw && ! st && ch == i, [setHw, i]() mutable { setHw (true, i, false); });
        for (int i = 0; i + 1 < hwNames.size(); i += 2)
            both.addItem (hwNames[i] + " + " + hwNames[i + 1], true, hw && st && ch == i, [setHw, i]() mutable { setHw (true, i, true); });
        menu.addSubMenu ("Mono", mono, ! hwNames.isEmpty());
        menu.addSubMenu ("Stereo", both, hwNames.size() >= 2);
        menu.addSeparator();
        menu.addSectionHeader ("Tracks sending to " + track[ids::name].toString());
        bool any = false;
        for (const auto& t : project)
            if (t.hasType (ids::TRACK))
            {
                for (const auto& send : model::sendsOf (model::findChain (project, t[ids::id].toString())))
                    if (send[ids::target].toString() == track[ids::id].toString())
                        menu.addItem (t[ids::name].toString() + " (send)", false, false, [] {}), any = true;
                if (t[ids::output].toString() == track[ids::id].toString())
                    menu.addItem (t[ids::name].toString() + " (output)", false, false, [] {}), any = true;
            }
        if (! any)
            menu.addItem ("None yet", false, false, [] {});
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (menuTarget != nullptr ? menuTarget : &inputSlot));
        return;
    }

    const auto names = owner.inputNames ? owner.inputNames() : juce::StringArray();
    const int current = track.getProperty (ids::input, 0);
    const bool stereo = track.getProperty (ids::inputStereo, false);
    menu.addSectionHeader ("Input");
    if (names.isEmpty())
        menu.addItem ("No inputs. Check Audio settings.", false, false, [] {});
    auto setInput = [targets = acting()] (int channel, bool isStereo) mutable
    {
        // Every selected audio channel takes the same input (Logic steps them along when asked; here they share it).
        for (auto& t : targets)
            if (! model::isBusTrack (t) && ! model::isInstrumentTrack (t))
            {
                t.removeProperty (ids::inputTrack, nullptr);
                t.setProperty (ids::input, channel, nullptr);
                t.setProperty (ids::inputStereo, isStereo, nullptr);
                t.setProperty (ids::channelFormat, isStereo ? "stereo" : "mono", nullptr);
            }
    };
    juce::PopupMenu mono, both;
    const bool fromTrack = track[ids::inputTrack].toString().isNotEmpty();
    for (int i = 0; i < names.size(); ++i)
        mono.addItem (names[i], true, ! fromTrack && ! stereo && current == i, [setInput, i]() mutable { setInput (i, false); });
    for (int i = 0; i + 1 < names.size(); i += 2)
        both.addItem (names[i] + " + " + names[i + 1], true, ! fromTrack && stereo && current == i, [setInput, i]() mutable { setInput (i, true); });
    menu.addSubMenu ("Mono", mono);
    menu.addSubMenu ("Stereo", both, names.size() >= 2);
    menu.addSeparator();
    routing::addTrackInputItems (menu, project, track, acting());
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (menuTarget != nullptr ? menuTarget : &inputSlot));
}

void ChannelStrip::showOutputMenu()
{
    if (isMaster() || isVca())
        return;   // the master is the Stereo Out

    auto& um = owner.getUndoManager();
    const auto current = track[ids::output].toString();
    juce::Array<juce::ValueTree> targets;
    for (const auto& t : acting())
        targets.add (t);   // every selected channel goes to the same place (as in Logic)
    auto setOutput = [targets, &um] (const juce::String& id) mutable
    {
        um.beginNewTransaction ("Output");
        for (auto& t : targets)
        {
            if (id.isEmpty())
                t.removeProperty (ids::output, &um);
            else if (t[ids::id].toString() != id && ! model::outputWouldLoop (t.getParent(), t, id))
                t.setProperty (ids::output, id, &um);
        }
    };
    juce::PopupMenu menu;
    menu.addSectionHeader ("Output");
    menu.addItem ("Stereo Out", true, current.isEmpty(), [setOutput]() mutable { setOutput ({}); });
    for (const auto& bus : project)
        if (bus.hasType (ids::TRACK) && model::isBusTrack (bus) && bus != track && ! model::outputWouldLoop (project, track, bus[ids::id].toString()))
            menu.addItem (bus[ids::name].toString(), true, current == bus[ids::id].toString(),
                          [setOutput, id = bus[ids::id].toString()]() mutable { setOutput (id); });
    routing::addHardwareOutputItems (menu, current, [setOutput] (const juce::String& id) mutable { setOutput (id); });
    menu.addSeparator();
    menu.addItem ("New Bus", [proj = project, setOutput, &um]() mutable
    {
        int buses = 0;
        for (const auto& c : proj)
            buses += (c.hasType (ids::TRACK) && model::isBusTrack (c)) ? 1 : 0;
        um.beginNewTransaction ("Output to a new bus");
        const auto bus = model::addTrack (proj, "Bus " + juce::String (buses + 1), &um, -1, model::busKind);
        setOutput (bus[ids::id].toString());
    });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (menuTarget != nullptr ? menuTarget : &outputSlot));
}

int ChannelStrip::topSection() const
{
    return showsConsole() ? topHeight : compactTopHeight;
}

bool ChannelStrip::showsConsole() const
{
    return owner.showsConsole() && ! theme::slateSkin();   // (Audio Terminal: the console sections are always on the strip)
}

void ChannelStrip::updateConsoleTag()
{
    if (isMaster() || isVca())
        return;
    const bool plugin = usesPlugin();
    const bool eqWorking = (bool) track.getProperty (ids::consoleIn, true)
                           && (std::abs ((double) track.getProperty (ids::consoleHF, 0.0)) > 0.05 || std::abs ((double) track.getProperty (ids::consoleHMF, 0.0)) > 0.05
                               || std::abs ((double) track.getProperty (ids::consoleLMF, 0.0)) > 0.05 || std::abs ((double) track.getProperty (ids::consoleLF, 0.0)) > 0.05);
    const bool dynWorking = (bool) track.getProperty (ids::consoleDynIn, true) && (double) track.getProperty (ids::consoleDynamics, 0.0) > 0.05;
    const bool on = (bool) track.getProperty (ids::stripIn, true) && (plugin || eqWorking || dynWorking);
    consoleTag.setButtonText (plugin ? "PLUG" : eqWorking && dynWorking ? "EQ DYN" : dynWorking ? "DYN" : "EQ");
    consoleTag.setToggleState (on, juce::dontSendNotification);
}

void ChannelStrip::resized()
{
    const bool console = showsConsole();
    if (! isMaster() && ! isVca())
    {
        for (auto* c : std::initializer_list<juce::Component*> { &hfKnob, &hmfKnob, &lmfKnob, &lfKnob, &dynKnob, &consoleInButton, &dynInButton, &stripInButton, &dynLabel })
            c->setVisible (console);
        consoleTag.setVisible (! console);
        stripPowerKey.setVisible (! console);
        muteButton.onArt = soloButton.onArt = console && theme::imageSkin();
        stripInButton.onArt = consoleInButton.onArt = dynInButton.onArt = theme::imageSkin();
        panKnob.asKnob = ! console;
    }

    transKey.setButtonText (theme::slateSkin() ? "TRN" : "TRANS");
    widthKey.setButtonText (theme::slateSkin() ? "WID" : "WIDTH");
    eqThumb.setVisible (slateLayout());
    if (slateLayout())
    {
        layoutSlate();
        return;
    }

    if (isMaster())
        multiMeterKey.setBounds (getWidth() - 36, 3, 32, 16);
    else
        foldKey.setBounds (2, 3, 14, 16);

    if (! isMaster() && ! console)
    {
        // Compact: number and EQ tag, the pan knob, then mute and solo.
        consoleTag.setBounds (getWidth() - 40, 3, 36, 16);
        stripPowerKey.setBounds (getWidth() - 57, 3, 16, 16);
        foldKey.setBounds (2, 3, 14, 16);
        panKnob.setBounds (8, 24, 30, 30);
        muteButton.setBounds (6, 60, getWidth() / 2 - 8, 24);
        soloButton.setBounds (getWidth() / 2 + 2, 60, getWidth() / 2 - 8, 24);
    }
    else if (! isMaster())
    {
        // Where things are on the picture's strip (art coordinates, 196 wide).
        auto knobAt = [this] (juce::Slider& k, float x, float y, float r) { k.setBounds (fromArt (x - r, y - r, r * 2.0f, r * 2.0f)); };
        knobAt (hfKnob, 76.3f, 140.7f, 31.5f);
        knobAt (hmfKnob, 75.6f, 264.6f, 31.5f);
        knobAt (lmfKnob, 76.3f, 384.3f, 31.5f);
        knobAt (lfKnob, 75.9f, 517.3f, 31.5f);
        knobAt (dynKnob, 98.0f, 752.0f, 43.0f);

        stripInButton.setBounds (fromArt (66.0f, 26.0f, 53.0f, 41.0f));
        foldKey.setBounds (2, 3, 14, 16);
        consoleInButton.setBounds (fromArt (140.0f, 22.0f, 42.0f, 45.0f));
        dynInButton.setBounds (fromArt (140.0f, 432.0f, 42.0f, 36.0f));
        muteButton.setBounds (fromArt (28.0f, 591.0f, 71.0f, 62.0f));
        soloButton.setBounds (fromArt (98.0f, 591.0f, 71.0f, 62.0f));
        dynLabel.setBounds (fromArt (6.0f, 790.0f, 92.0f, 50.0f));
        dynLabel.setFont (juce::FontOptions ((float) dynLabel.getHeight() * 0.62f));
        panKnob.setBounds (fromArt (104.0f, 790.0f, 86.0f, 50.0f));
    }

    auto area = getLocalBounds().reduced (3, 0).withTrimmedTop (topSection() + 4);
    vuArea = {};
    if (theme::stripVu() && ! isVca())
    {
        vuArea = area.removeFromTop (vuBand - 4).reduced (0, 1);
        area.removeFromTop (4);
    }

    {
        // Setting, and the round bypass key at its end (small: it fits the row)
        auto row = area.removeFromTop (15);
        if (bypassKey.isVisible())
        {
            bypassKey.setBounds (row.removeFromRight (15));
            row.removeFromRight (2);
        }
        settingSlot.setBounds (row);
    }
    area.removeFromTop (2);
    {
        auto row = area.removeFromTop (15);
        if (formatButton.isVisible())
        {
            formatButton.setBounds (row.removeFromLeft (15));   // mono / stereo, left of the Input slot (as in Logic)
            row.removeFromLeft (2);
        }
        outputsKey.setVisible (multiOutputs());
        if (outputsKey.isVisible())
        {
            outputsKey.setBounds (row.removeFromRight (15));
            row.removeFromRight (2);
        }
        inputSlot.setBounds (row);
    }
    area.removeFromTop (2);
    if (preampRow() > 0)
    {
        auto row = area.removeFromTop (preampRow() - 3);
        phantomKey.setBounds (row.removeFromLeft (28));
        row.removeFromLeft (2);
        preampGain.setBounds (row);
        area.removeFromTop (3);
    }
    {
        // Input FX: its rows (the same on every strip, so the inserts line up)
        auto fx = area.removeFromTop (inputFxHeight());
        for (int i = 0; i < inputFxKeys.size(); ++i)
            inputFxKeys[i]->setBounds (i < inputFxRows ? fx.removeFromTop (insertRowHeight).withTrimmedBottom (2) : juce::Rectangle<int>());
    }
    for (int i = 0; i < slots.size(); ++i)
    {
        if (i < insertRows())
            slots[i]->setBounds (area.removeFromTop (insertRowHeight - 2));
        else
            slots[i]->setBounds ({});
        slotPower[i]->setBounds (slots[i]->getBounds().withWidth (slots[i]->getHeight() + 1).translated (1, 0));
        area.removeFromTop (i < insertRows() ? 2 : 0);
    }

    area.removeFromTop (4);

    for (int i = 0; i < sendRows(); ++i)
    {
        auto row = area.removeFromTop (sendRowHeight - 2);
        if (hasSends())
        {
            // Logic's send: the bus name, and a knob the full height of the row beside it.
            sendLevels[i]->setBounds (row.removeFromRight (row.getHeight() + 1));
            row.removeFromRight (2);
            sendButtons[i]->setBounds (row.withSizeKeepingCentre (row.getWidth(), 16));
            sendPower[i]->setBounds (sendButtons[i]->getBounds().withWidth (sendButtons[i]->getHeight() + 1).translated (1, 0));
        }
        area.removeFromTop (2);
    }
    outputSlot.setBounds (area.removeFromTop (15));
    area.removeFromTop (2);
    // PRE, TAPE, TRANS, WIDTH: each its key and its knob
    for (auto [key, knob] : { std::pair<juce::Component*, juce::Component*> { &preKey, &preGain }, { &tapeKey, &tapeDrive },
                              { &transKey, &transAmount }, { &widthKey, &widthAmount } })
    {
        auto row = area.removeFromTop (tapeRow / 4 - 2);
        const auto keyWidth = row.getWidth() / 2 + 2;
        key->setBounds (row.removeFromLeft (keyWidth).withSizeKeepingCentre (keyWidth, 16));
        row.removeFromLeft (2);
        knob->setBounds (row);
        area.removeFromTop (1);
    }

    // Fader on the left, the scale, then the meter; the level box under the meter (as in the picture)
    const auto fa = faderArea();
    fader.setBounds (juce::Rectangle<int> (2, fa.getY(), (int) (getWidth() * 0.46f), fa.getHeight()));
    meterRect = juce::Rectangle<int> (getWidth() - 16, fa.getY() + 6, 12, fa.getHeight() - 12);
    grRect = grArea().expanded (1);
    placeMeters();
    dbLabel.setBounds (juce::Rectangle<int> (getWidth() - 46, fa.getBottom() + 2, 42, 19));
    if (isMaster())
        bounceKey.setBounds (juce::Rectangle<int> (getWidth() - 50, fa.getBottom() + 23, 46, 19));
    if (! isMaster())
    {
        auto row = juce::Rectangle<int> (6, fa.getY() - automationRow + 1, getWidth() - 12, automationRow - 3);
        if (canRecord())
        {
            armKey.setBounds (row.removeFromLeft (row.getHeight() + 2));
            row.removeFromLeft (2);
            monitorKey.setBounds (row.removeFromLeft (row.getHeight() + 2));
            row.removeFromLeft (3);
        }
        automationButton.setBounds (row);
        updateAutomationButton();
    }
}

bool ChannelStrip::slateLayout() const
{
    return theme::slateSkin() && ! showsConsole() && ! isVca();
}

void ChannelStrip::setupTerminalKnob (strip::TerminalKnob& k, const juce::String& label, juce::Colour cap, juce::Colour ring,
                                      const juce::Identifier& id, double min, double max, double fallback, double skewMid,
                                      std::function<juce::String (double)> text)
{
    k.label = label;
    k.cap = cap;
    k.ring = ring;
    k.setRange (min, max, 0.0);
    if (skewMid > min && skewMid < max)
        k.setSkewFactorFromMidPoint (skewMid);
    k.setDoubleClickReturnValue (true, fallback);
    k.getProperties().set ("prop", id.toString());
    k.getProperties().set ("fallback", fallback);
    k.textFromValueFunction = [label, text] (double v) { return label + "  " + text (v); };
    k.setValue ((double) track.getProperty (id, fallback), juce::dontSendNotification);
    k.onDragStart = [this, label] { owner.getUndoManager().beginNewTransaction (label); };
    k.onValueChange = [this, &k, id]
    {
        for (auto t : acting())
            t.setProperty (id, k.getValue(), &owner.getUndoManager());
    };
    addChildComponent (k);
}

std::vector<strip::TerminalKnob*> ChannelStrip::terminalKnobs()
{
    return { &tGain, &tHpf, &tThresh, &tRatio, &tRelease, &tGate, &tHf, &tHfFreq, &tHmf, &tHmfFreq, &tLmf, &tLmfFreq, &tLf, &tLfFreq, &tWidth, &tPan };
}

void ChannelStrip::refreshTerminalKnobs()
{
    if (! track.isValid())
        return;
    for (auto* k : terminalKnobs())
    {
        if (k->isMouseButtonDown())
            continue;
        const auto prop = k->getProperties()["prop"].toString();
        if (prop.isNotEmpty())
            k->setValue ((double) track.getProperty (juce::Identifier (prop), k->getProperties()["fallback"]), juce::dontSendNotification);
    }
    if (! tPan.isMouseButtonDown())
        tPan.setValue (panKnob.getValue(), juce::dontSendNotification);
    if (! tWidth.isMouseButtonDown())
        tWidth.setValue (widthAmount.getValue(), juce::dontSendNotification);
}

int ChannelStrip::terminalHeight (int inserts, int sends)
{
    constexpr int head = 13, gap = 4, knobRow = 46;
    return 26 + bridgeHeight + 4 + (head + 2 * 17 + 6 + gap) + (head + inputFxHeight() + knobRow + 6 + gap) + (head + inserts * insertRowHeight + 6 + gap)
         + (head + 2 * knobRow + 6 + gap) + (head + 4 * knobRow + 6 + gap) + (head + sends * sendRowHeight + 6 + gap) + (head + knobRow + 6 + gap)
         + 4 + 22 + 4 + 16 + 4 + 220 + 24 + nameHeight;
}

void ChannelStrip::layoutSlate()
{
    // Audio Terminal: the console strip. Top to bottom: I/O, INPUT (Input FX, GAIN, HPF), INSERTS, DYNAMICS, EQ, SENDS
    // and PAN, each a recessed section with its heading (hidden or folded from the mixer's SHOW bar or its heading),
    // then solo and mute, R, I and the automation mode, and the fader with its meter.
    const auto w = getWidth();
    const auto none = juce::Rectangle<int>();
    for (auto* c : std::initializer_list<juce::Component*> { &eqThumb, &consoleTag, &stripPowerKey, &foldKey, &settingSlot, &formatButton, &bypassKey,
                                                              &preKey, &preGain, &tapeKey, &tapeDrive, &transKey, &transAmount, &widthKey, &widthAmount,
                                                              &panKnob, &phantomKey, &preampGain, &hfKnob, &hmfKnob, &lmfKnob, &lfKnob, &dynKnob,
                                                              &consoleInButton, &dynInButton, &stripInButton, &dynLabel })
        c->setBounds (none);
    if (isMaster())
        multiMeterKey.setBounds (w - 36, 6, 32, 15);
    vuArea = {};

    const auto tokens = [this] (const char* key) { return juce::StringArray::fromTokens (project.getProperty (key).toString(), ",", ""); };
    const auto hidden = tokens ("terminalHidden"), folded = tokens ("terminalFolded");
    const bool knobs = track.isValid() && ! isVca();
    for (auto* k : terminalKnobs())
        k->setVisible (knobs);

    sections.clear();
    // the meter bridge: a tall LED meter in a dark bay above the sections
    bridgeMeter.setVisible (true);
    bridgeMeter.setBounds (juce::Rectangle<int> (w / 2 - 9, 26 + 6, 18, bridgeHeight - 12));
    auto area = getLocalBounds().reduced (5, 0).withTrimmedTop (26 + bridgeHeight + 4);
    constexpr int head = 13, knobRow = 46;
    const auto section = [&] (const juce::String& name, int content, std::function<void (juce::Rectangle<int>)> place, std::function<void()> hide)
    {
        if (hidden.contains (name))
        {
            hide();
            return;
        }
        const bool fold = folded.contains (name);
        auto box = area.removeFromTop (head + (fold ? 0 : content + 6));
        area.removeFromTop (4);
        sections.push_back ({ name, box, fold });
        if (fold)
            hide();
        else
            place (box.withTrimmedTop (head).reduced (3, 0).withTrimmedBottom (4));
    };
    const auto pair = [] (juce::Rectangle<int> row, juce::Component& a, juce::Component& b)
    {
        a.setBounds (row.removeFromLeft (row.getWidth() / 2));
        b.setBounds (row);
    };

    // I/O
    section ("I/O", 2 * 17, [&] (juce::Rectangle<int> r)
    {
        auto in = r.removeFromTop (15).withTrimmedLeft (22);
        outputsKey.setVisible (multiOutputs());
        if (outputsKey.isVisible())
        {
            outputsKey.setBounds (in.removeFromRight (15));
            in.removeFromRight (2);
        }
        inputSlot.setBounds (isMaster() ? none : in);
        r.removeFromTop (2);
        outputSlot.setBounds (r.removeFromTop (15).withTrimmedLeft (22));
    }, [&] { inputSlot.setBounds (none); outputSlot.setBounds (none); outputsKey.setBounds (none); });

    // INPUT: Input FX, then GAIN and HPF
    if (knobs)
        section ("INPUT", inputFxHeight() + knobRow, [&] (juce::Rectangle<int> r)
        {
            auto fx = r.removeFromTop (inputFxHeight());
            for (int i = 0; i < inputFxKeys.size(); ++i)
                inputFxKeys[i]->setBounds (i < inputFxRows ? fx.removeFromTop (insertRowHeight).withTrimmedBottom (2) : none);
            pair (r.removeFromTop (knobRow), tGain, tHpf);
        }, [&] { for (auto* k : inputFxKeys) k->setBounds (none); tGain.setBounds (none); tHpf.setBounds (none); });
    else
        for (auto* k : inputFxKeys)
            k->setBounds (none);

    // INSERTS
    slateInsertsY = -1;
    section ("INSERTS", insertRows() * insertRowHeight, [&] (juce::Rectangle<int> r)
    {
        for (int i = 0; i < slots.size(); ++i)
        {
            slots[i]->setBounds (i < insertRows() ? r.removeFromTop (insertRowHeight).withTrimmedBottom (2) : none);
            slotPower[i]->setBounds (slots[i]->getBounds().withWidth (slots[i]->getHeight() + 1).translated (1, 0));
        }
    }, [&] { for (int i = 0; i < slots.size(); ++i) { slots[i]->setBounds (none); slotPower[i]->setBounds (none); } });

    if (knobs)
    {
        section ("DYNAMICS", 2 * knobRow, [&] (juce::Rectangle<int> r)
        {
            pair (r.removeFromTop (knobRow), tThresh, tRatio);
            pair (r.removeFromTop (knobRow), tRelease, tGate);
        }, [&] { for (auto* k : { &tThresh, &tRatio, &tRelease, &tGate }) k->setBounds (none); });
        section ("EQ", 4 * knobRow, [&] (juce::Rectangle<int> r)
        {
            pair (r.removeFromTop (knobRow), tHf, tHfFreq);
            pair (r.removeFromTop (knobRow), tHmf, tHmfFreq);
            pair (r.removeFromTop (knobRow), tLmf, tLmfFreq);
            pair (r.removeFromTop (knobRow), tLf, tLfFreq);
        }, [&] { for (auto* k : { &tHf, &tHfFreq, &tHmf, &tHmfFreq, &tLmf, &tLmfFreq, &tLf, &tLfFreq }) k->setBounds (none); });
    }

    // SENDS (a + in its heading adds one)
    const auto hideSends = [&]
    {
        for (int i = 0; i < sendButtons.size(); ++i)
        {
            sendButtons[i]->setBounds (none);
            sendLevels[i]->setBounds (none);
            sendPower[i]->setBounds (none);
        }
        addSendKey.setBounds (none);
    };
    if (knobs && hasSends())
        section ("SENDS", sendRows() * sendRowHeight, [&] (juce::Rectangle<int> r)
        {
            addSendKey.setVisible (true);
            addSendKey.setBounds (r.getRight() - 15, r.getY() - head + 1, 16, 11);
            for (int i = 0; i < sendButtons.size(); ++i)
            {
                if (i >= sendRows())
                {
                    sendButtons[i]->setBounds (none);
                    sendLevels[i]->setBounds (none);
                    sendPower[i]->setBounds (none);
                    continue;
                }
                auto row = r.removeFromTop (sendRowHeight).withTrimmedBottom (2);
                sendLevels[i]->setBounds (row.removeFromRight (row.getHeight() + 1));
                row.removeFromRight (2);
                sendButtons[i]->setBounds (row.withSizeKeepingCentre (row.getWidth(), 16));
                sendPower[i]->setBounds (sendButtons[i]->getBounds().withWidth (sendButtons[i]->getHeight() + 1).translated (1, 0));
            }
        }, hideSends);
    else
        hideSends();

    if (knobs)
        section ("PAN", knobRow, [&] (juce::Rectangle<int> r) { pair (r.removeFromTop (knobRow), tWidth, tPan); },
                 [&] { tWidth.setBounds (none); tPan.setBounds (none); });

    // Solo and mute; R, I and the automation mode
    {
        auto row = area.removeFromTop (22);
        if (! isMaster())
        {
            soloButton.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (1, 0));
            muteButton.setBounds (row.reduced (1, 0));
        }
    }
    area.removeFromTop (4);
    {
        auto row = area.removeFromTop (16);
        if (! isMaster())
        {
            if (canRecord())
            {
                armKey.setBounds (row.removeFromLeft (row.getHeight() + 1));
                row.removeFromLeft (2);
                monitorKey.setBounds (row.removeFromLeft (row.getHeight() + 1));
                row.removeFromLeft (3);
            }
            automationButton.setBounds (row);
            updateAutomationButton();
        }
    }
    area.removeFromTop (4);
    slateFaderTop = area.getY();

    const auto fa = faderArea();
    fader.setBounds (juce::Rectangle<int> (30, fa.getY(), 32, fa.getHeight()));
    meterRect = juce::Rectangle<int> (w - 22, fa.getY() + 6, 13, fa.getHeight() - 12);
    grRect = grArea().expanded (1);
    placeMeters();
    dbLabel.setBounds (juce::Rectangle<int> (6, fa.getBottom() + 2, w - 12, 19));
    if (isMaster())
        bounceKey.setBounds (juce::Rectangle<int> (w - 50, fa.getBottom() + 23, 46, 19));
}

void ChannelStrip::EqThumb::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff121c22));
    g.fillRoundedRectangle (r, 3.0f);
    const auto inner = r.reduced (2.0f, 3.0f);
    ConsoleChannel::Settings settings;
    bool on = false;
    if (track.isValid())
    {
        settings = ConsoleChannel::fromTrack (track);
        on = settings.enabled && (bool) track.getProperty (ids::stripIn, true);
    }
    juce::Path curve;
    constexpr int points = 48;
    for (int i = 0; i <= points; ++i)
    {
        const auto f = 20.0 * std::pow (1000.0, i / (double) points);
        const auto db = on ? juce::jlimit (-18.0, 18.0, ConsoleChannel::responseDb (settings, f)) : 0.0;
        const auto x = inner.getX() + inner.getWidth() * (float) i / (float) points;
        const auto y = inner.getCentreY() - (float) (db / 18.0) * inner.getHeight() * 0.5f;
        if (i == 0) curve.startNewSubPath (x, y);
        else        curve.lineTo (x, y);
    }
    const auto teal = on ? juce::Colour (0xff5ff0e8) : juce::Colour (0xff5d6c75);
    auto fill = curve;
    fill.lineTo (inner.getRight(), inner.getBottom());
    fill.lineTo (inner.getX(), inner.getBottom());
    fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (teal.withAlpha (on ? 0.4f : 0.15f), 0.0f, inner.getY(), teal.withAlpha (0.0f), 0.0f, inner.getBottom(), false));
    g.fillPath (fill);
    g.setColour (teal);
    g.strokePath (curve, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (juce::Colour (0xff33454f));
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
}

juce::Array<int> ChannelStrip::preampChannels() const
{
    juce::Array<int> channels;
    if (isMaster() || isVca() || ! track.isValid() || model::isBusTrack (track) || model::isInstrumentTrack (track)
        || track[ids::inputTrack].toString().isNotEmpty())
        return channels;
    const int first = (int) track.getProperty (ids::input, 0) + 1;
    channels.add (first);
    if ((bool) track.getProperty (ids::inputStereo, false))
        channels.add (first + 1);
    return channels;
}

void ChannelStrip::updatePreamp()
{
    auto* ic = owner.getInterfaceControl();
    const auto channels = preampChannels();
    const auto p = ic != nullptr && ic->isConnected() && ! channels.isEmpty() ? ic->preamp (channels.getFirst()) : InterfaceControl::Preamp {};
    const auto show = preampRow() > 0 && p.present;
    phantomKey.setVisible (show);
    preampGain.setVisible (show);
    if (! show)
        return;
    phantomKey.setToggleState (p.phantom, juce::dontSendNotification);
    if (preampGain.getMinimum() != p.minDb || preampGain.getMaximum() != p.maxDb)
        preampGain.setRange (p.minDb, p.maxDb, 1.0);
    if (! preampGain.isMouseButtonDown())
        preampGain.setValue (p.gainDb, juce::dontSendNotification);
    if (std::exchange (preampClipped, p.clip) != p.clip)
        repaint();
    preampGain.setDimmed (p.autoGain ? 0.6f : 1.0f);
    juce::String tip = "Input " + juce::String (channels.getFirst()) + (channels.size() > 1 ? "-" + juce::String (channels.getLast()) : juce::String()) + " preamp";
    if (p.highPass) tip << " - High-pass on";
    if (p.pad) tip << " - Pad on";
    if (p.autoGain) tip << " - Auto Gain";
    if (p.clip) tip << " - CLIPPED";
    phantomKey.setTooltip (tip + ". 48 V phantom power.");
}

void ChannelStrip::showPreampMenu()
{
    auto* ic = owner.getInterfaceControl();
    const auto channels = preampChannels();
    if (ic == nullptr || channels.isEmpty())
        return;
    const auto p = ic->preamp (channels.getFirst());
    juce::PopupMenu menu;
    menu.addSectionHeader ("Input " + juce::String (channels.getFirst()) + " Preamp");
    menu.addItem ("48 V Phantom Power", true, p.phantom, [ic, channels, on = ! p.phantom] { for (const auto c : channels) ic->setPhantom (c, on); });
    menu.addItem ("High-Pass Filter", p.hasHighPass, p.highPass, [ic, channels, on = ! p.highPass] { for (const auto c : channels) ic->setHighPass (c, on); });
    menu.addItem ("Pad", p.hasPad, p.pad, [ic, channels, on = ! p.pad] { for (const auto c : channels) ic->setPad (c, on); });
    menu.addItem ("Auto Gain (play your loudest part)", p.hasAutoGain, p.autoGain, [ic, channels, on = ! p.autoGain] { for (const auto c : channels) ic->setAutoGain (c, on); });
    menu.addSeparator();
    menu.addItem ("Gain: 0 dB", [ic, channels] { for (const auto c : channels) ic->setGain (c, 0.0f); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&preampGain));
}

void ChannelStrip::updateTape()
{
    const auto tree = tapeTree();
    if (! tree.isValid())
        return;
    if (hasAnalogPre())
    {
        preKey.setToggleState ((bool) track.getProperty ("preOn", false), juce::dontSendNotification);
        if (! preGain.isMouseButtonDown())
            preGain.setValue ((double) track.getProperty ("preGain", 0.0), juce::dontSendNotification);
        preGain.setDimmed (preKey.getToggleState() ? 1.0f : 0.5f);
    }
    if (hasShape())
    {
        transKey.setToggleState ((bool) track.getProperty ("transOn", true) && std::abs ((double) track.getProperty ("trans", 0.0)) > 0.5, juce::dontSendNotification);
        widthKey.setToggleState ((bool) track.getProperty ("widthOn", true) && std::abs ((double) track.getProperty (ids::panWidth, 1.0) - 1.0) > 0.005, juce::dontSendNotification);
        if (! transAmount.isMouseButtonDown())
            transAmount.setValue ((double) track.getProperty ("trans", 0.0), juce::dontSendNotification);
        if (! widthAmount.isMouseButtonDown())
            widthAmount.setValue ((double) track.getProperty (ids::panWidth, 1.0) * 100.0, juce::dontSendNotification);
        transAmount.setDimmed ((bool) track.getProperty ("transOn", true) ? 1.0f : 0.5f);
        widthAmount.setDimmed ((bool) track.getProperty ("widthOn", true) ? 1.0f : 0.5f);
    }
    tapeKey.setToggleState ((bool) tree.getProperty (tapeId ("On"), false), juce::dontSendNotification);
    const auto speed = (int) tree.getProperty (tapeId ("Speed"), 1);
    tapeKey.setButtonText (speed == 0 ? "TAPE 15" : "TAPE");
    if (! tapeDrive.isMouseButtonDown())
        tapeDrive.setValue ((double) tree.getProperty (tapeId ("Drive"), 35.0), juce::dontSendNotification);
    tapeDrive.setDimmed (tapeKey.getToggleState() ? 1.0f : 0.5f);
}

void ChannelStrip::showTapeMenu()
{
    const auto tree = tapeTree();
    const auto speed = (int) tree.getProperty (tapeId ("Speed"), 1);
    juce::PopupMenu menu;
    menu.addSectionHeader ("Tape");
    menu.addItem (1, "In", true, (bool) tree.getProperty (tapeId ("On"), false));
    menu.addSeparator();
    menu.addItem (2, "30 ips (tight lows, open top)", true, speed == 1);
    menu.addItem (3, "15 ips (bigger bump, rounder top)", true, speed == 0);
    menu.addSeparator();
    menu.addItem (4, "Drive: Reset to 35%");
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&tapeKey), [this] (int chosen)
    {
        if (chosen == 0)
            return;
        auto& um = owner.getUndoManager();
        um.beginNewTransaction ("Tape");
        juce::Array<juce::ValueTree> trees;
        if (isMaster()) trees.add (project); else trees = acting();
        for (auto t2 : trees)
        {
            const auto id = [&] (const char* what) { return juce::Identifier ((isMaster() ? juce::String ("masterTape") : juce::String ("tape")) + what); };
            if (chosen == 1) t2.setProperty (id ("On"), ! (bool) t2.getProperty (id ("On"), false), &um);
            if (chosen == 2 || chosen == 3) t2.setProperty (id ("Speed"), chosen == 2 ? 1 : 0, &um);
            if (chosen == 4) t2.setProperty (id ("Drive"), 35.0, &um);
        }
    });
}

void ChannelStrip::startRename()
{
    if (isMaster() || ! track.isValid())
        return;
    nameEditor = std::make_unique<juce::TextEditor>();
    auto& ed = *nameEditor;
    ed.setText (track[ids::name].toString(), juce::dontSendNotification);
    ed.setJustification (juce::Justification::centred);
    ed.setFont (juce::FontOptions (14.0f));
    ed.setSelectAllWhenFocused (true);
    ed.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff1b1d21));
    ed.setColour (juce::TextEditor::textColourId, juce::Colours::white);
    ed.setColour (juce::TextEditor::outlineColourId, theme::knobArc);
    ed.setBounds (getLocalBounds().withTop (getHeight() - nameHeight).reduced (2, 2));
    auto finish = [this] (bool keep)
    {
        if (nameEditor == nullptr)
            return;
        const auto text = nameEditor->getText().trim();
        auto editor = std::move (nameEditor);   // (gone once this returns)
        if (keep && text.isNotEmpty() && text != track[ids::name].toString())
        {
            owner.getUndoManager().beginNewTransaction ("Rename Track");
            track.setProperty (ids::name, text, &owner.getUndoManager());
        }
        juce::MessageManager::callAsync ([e = std::shared_ptr<juce::TextEditor> (editor.release())] {});
        repaint();
    };
    ed.onReturnKey = [finish] { finish (true); };
    ed.onFocusLost = [finish] { finish (true); };
    ed.onEscapeKey = [finish] { finish (false); };
    addAndMakeVisible (ed);
    ed.grabKeyboardFocus();
}

void ChannelStrip::showZoneMenu()
{
    const auto zone = MixerPanel::zoneOf (project, track);
    juce::PopupMenu menu;
    menu.addSectionHeader (track[ids::name].toString());
    menu.addItem ("Rename...", [this] { startRename(); });
    menu.addSeparator();
    menu.addSectionHeader ("Mixer Zone");
    menu.addItem (1, "Left Zone", true, zone == "left");
    menu.addItem (2, "Right Zone", true, zone == "right");
    menu.addItem (3, "With the Tracks", true, zone.isEmpty());
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int chosen)
    {
        if (chosen > 0)
            owner.setZone (acting(), chosen == 1 ? "left" : chosen == 2 ? "right" : "none");
    });
}

bool ChannelStrip::canRecord() const
{
    return ! isMaster() && ! isVca() && track.isValid() && ! model::isBusTrack (track) && ! model::isMultiOutputTrack (track);
}

void ChannelStrip::updateAutomationButton()
{
    if (isMaster())
        return;
    const auto mode = AutomationWriter::modeOf (track);
    // Beside the R and I keys there's less room: short names (as on a console).
    const bool narrow = automationButton.getWidth() > 0 && automationButton.getWidth() < 48;
    const auto shortName = mode == "read" ? "Rd" : mode == "touch" ? "Tch" : mode == "latch" ? "Ltch" : mode == "write" ? "Wr" : "Off";
    automationButton.setButtonText (narrow ? juce::String (shortName) : mode.substring (0, 1).toUpperCase() + mode.substring (1));
    const auto colour = mode == "read"  ? juce::Colour (0xff2e9b4f)
                      : mode == "touch" ? juce::Colour (0xffd08a1c)
                      : mode == "latch" ? juce::Colour (0xff8a4fd0)
                      : mode == "write" ? juce::Colour (0xffd23b36)
                                        : theme::slotDark;
    automationButton.setColour (juce::TextButton::buttonColourId, colour);
    automationButton.setColour (juce::TextButton::textColourOffId, mode == "off" ? theme::dimText : juce::Colours::white);
}

void ChannelStrip::showAutomationModeMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Automation");
    const auto current = AutomationWriter::modeOf (track);
    for (auto [mode, name] : { std::pair { "off", "Off" }, std::pair { "read", "Read" }, std::pair { "touch", "Touch" },
                               std::pair { "latch", "Latch" }, std::pair { "write", "Write" } })
    {
        menu.addItem (name, true, current == mode, [this, m = juce::String (mode)]
        {
            // Every selected track follows, as in Logic.
            auto chosen = owner.getSelectedTrackIds();
            if (! selected || ! chosen.contains (track[ids::id].toString()))
                chosen = { track[ids::id].toString() };
            for (const auto& id : chosen)
                if (auto t = model::findById (project, id); t.isValid())
                    t.setProperty (ids::automationMode, m, nullptr);
        });
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (menuTarget != nullptr ? menuTarget : &automationButton));
}

void ChannelStrip::followAutomation (double time)
{
    if (isMaster())
        return;
    updateAutomationButton();

    auto* w = AutomationWriter::current();
    if (w == nullptr)
        return;

    const auto id = track[ids::id].toString();
    if (! fader.isMouseButtonDown())
    {
        const auto gain = w->displayedValue (track, model::volumeParam, time);
        const auto db = gainToDb (gain);
        if (std::abs (db - fader.getValue()) > 0.05)
        {
            fader.setValue (db, juce::dontSendNotification);
            dbLabel.setText (db <= minDb + 0.01 ? juce::String ("-inf") : juce::String (db, 1), juce::dontSendNotification);
        }
    }
    if (! panKnob.isMouseButtonDown())
    {
        const auto pan = w->displayedValue (track, model::panParam, time);
        if (std::abs (pan - panKnob.getValue()) > 0.005)
            panKnob.setValue (pan, juce::dontSendNotification);
    }
}

//==============================================================================
// Master Bus Compressor panel
//==============================================================================
MasterBusCompressorPanel::MasterBusCompressorPanel (juce::UndoManager& um, AudioEngine& e)
    : undoManager (um), engine (e)
{
    addAndMakeVisible (vu);

    using C = MasterBusCompressor;
    setup (threshold, ids::busCompThreshold, look::Knob::blue, C::minThresholdDb, C::maxThresholdDb, 0.1,
           [] (double v) { return juce::String (v, 1) + " dB"; }, "Threshold");
    setup (makeup, ids::busCompMakeup, look::Knob::black, 0.0, C::maxMakeupDb, 0.1,
           [] (double v) { return "+" + juce::String (v, 1) + " dB"; }, "Make-up");
    setup (attack, ids::busCompAttack, look::Knob::black, 0.0, (double) C::attacksMs.size() - 1, 1.0,
           [] (double v) { return C::attackText ((int) v) + " ms"; }, "Attack");
    setup (release, ids::busCompRelease, look::Knob::black, 0.0, (double) C::releasesS.size() - 1, 1.0,
           [] (double v) { return (int) v == C::autoRelease ? juce::String ("Auto") : C::releaseText ((int) v) + " s"; }, "Release");
    setup (ratio, ids::busCompRatio, look::Knob::black, 0.0, (double) C::ratios.size() - 1, 1.0,
           [] (double v) { return C::ratioText ((int) v) + ":1"; }, "Ratio");
    setup (mix, ids::busCompMix, look::Knob::cream, 0.0, 1.0, 0.01,
           [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "% wet"; }, "Mix");

    setup (grit, "busCompGrit", look::Knob::red, 0.0, 1.0, 0.01,
           [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; }, "Grit");
    grit.setDoubleClickReturnValue (true, 0.0);
    grit.setTooltip ("Grit: saturation - from warm weight to a gritty, pushed edge (COLOR is the low bump, not this)");

    look::key (colorButton, look::Key::cream);
    colorButton.getProperties().set ("channelKey", true);
    colorButton.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    colorButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffc8452f));
    colorButton.setWantsKeyboardFocus (false);
    colorButton.setTooltip ("Color: a small bump in the lows (+3 dB round 60 Hz), as the console's bus compressor - "
                            "weight, not saturation (Grit is the saturation)");
    colorButton.onClick = [this]
    {
        undoManager.beginNewTransaction ("Master Bus Compressor colour");
        MasterBusCompressor::setInProject (project, "busCompColor", ! MasterBusCompressor::fromProject (project).color, &undoManager);
    };
    addAndMakeVisible (colorButton);

    threshold.setDoubleClickReturnValue (true, -10.0);
    makeup.setDoubleClickReturnValue (true, 0.0);
    mix.setDoubleClickReturnValue (true, 1.0);

    look::key (inButton, look::Key::cream);
    inButton.getProperties().set ("channelKey", true);   // (Themes > Buttons)
    inButton.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    inButton.setColour (juce::TextButton::buttonOnColourId, theme::knobArc);
    inButton.setWantsKeyboardFocus (false);
    inButton.setTooltip ("Switch the Master Bus Compressor in or out");

    chooseButton.setTooltip ("The compressor: the built-in one, or any compressor plugin you have");
    chooseButton.onClick = [this] { if (onChoose) onChoose (chooseButton); };
    openButton.setTooltip ("Open the compressor plugin's window");
    openButton.onClick = [this] { if (onOpenPlugin) onOpenPlugin(); };
    for (auto* b : { &chooseButton, &openButton })
    {
        look::key (*b, look::Key::dark);
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    inButton.onClick = [this]
    {
        undoManager.beginNewTransaction ("Master Bus Compressor in");
        MasterBusCompressor::setInProject (project, ids::busCompOn, ! MasterBusCompressor::fromProject (project).enabled, &undoManager);
    };
    addAndMakeVisible (inButton);
}

void MasterBusCompressorPanel::setup (juce::Slider& knob, const juce::Identifier& property, look::Knob cap, double min, double max,
                                      double step, std::function<juce::String (double)> text, const juce::String& name)
{
    look::knob (knob, cap);
    look::onLight (knob, false);
    knob.setRange (min, max, step);
    knob.setScrollWheelEnabled (false);
    knob.setPopupDisplayEnabled (true, true, nullptr);
    knob.textFromValueFunction = text;
    knob.setTooltip (name);
    knob.onDragStart = [this, name] { undoManager.beginNewTransaction ("Master Bus Compressor " + name.toLowerCase()); };
    knob.onValueChange = [this, &knob, property, step]
    {
        const auto value = knob.getValue();
        MasterBusCompressor::setInProject (project, property, step >= 1.0 ? juce::var ((int) value) : juce::var (value), &undoManager);
        repaint();
    };
    addAndMakeVisible (knob);
    captions.push_back ({ &knob, name, std::move (text) });
}

void MasterBusCompressorPanel::setProject (juce::ValueTree newProject)
{
    project = newProject;
    refresh();
}

void MasterBusCompressorPanel::refresh()
{
    if (! project.isValid())
        return;

    const auto s = MasterBusCompressor::fromProject (project);
    threshold.setValue (s.thresholdDb, juce::dontSendNotification);
    makeup.setValue (s.makeupDb, juce::dontSendNotification);
    attack.setValue (s.attack, juce::dontSendNotification);
    release.setValue (s.release, juce::dontSendNotification);
    ratio.setValue (s.ratio, juce::dontSendNotification);
    mix.setValue (s.mix, juce::dontSendNotification);
    grit.setValue (s.grit, juce::dontSendNotification);
    inButton.setToggleState (s.enabled, juce::dontSendNotification);
    colorButton.setToggleState (s.color, juce::dontSendNotification);

    // A plugin in use: its name on the chooser; the built-in knobs rest.
    juce::String name;
    if (const auto insert = model::busCompPlugin (project); insert.isValid())
    {
        juce::PluginDescription d;
        if (auto xml = juce::parseXML (insert[ids::pluginDescription].toString()); xml != nullptr && d.loadFromXml (*xml))
            name = d.name;
        else
            name = "Plugin";
    }
    chooseButton.setButtonText ((name.isNotEmpty() ? name : juce::String ("Built-in")) + juce::String::fromUTF8 (" \xe2\x96\xbe"));
    openButton.setVisible (name.isNotEmpty());
    for (auto* k : { &threshold, &makeup, &attack, &release, &ratio, &mix, &grit })
        k->setEnabled (name.isEmpty());
    inButton.setEnabled (name.isEmpty());
    colorButton.setEnabled (name.isEmpty());
    resized();
    repaint();
}

void MasterBusCompressorPanel::updateMeter()
{
    const auto gr = engine.takeBusCompGainReduction();
    vu.push (gr);
    if (theme::slateSkin())
    {
        // (the reduction as a number too: now, and the most in the last 2 seconds)
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const auto shown = vu.getNeedleDb();
        if (shown >= grMax || now - grMaxAt > 2000.0) { grMax = shown; grMaxAt = now; }
        if (std::abs (shown - grShownText) > 0.05f || std::abs (grMax - grMaxText) > 0.05f)
        {
            grShownText = shown;
            grMaxText = grMax;
            repaint (grReadout());
        }
        if (std::abs (shown - barShown) > 0.02f)
        {
            barShown = shown;
            repaint (grBar());
        }
    }
}

juce::Rectangle<int> MasterBusCompressorPanel::grReadout() const
{
    if (theme::slateSkin())
        return { 0, 178 + slateVu, getWidth(), 18 };
    return juce::Rectangle<int> (vu.getX() + 4, vu.getBottom() + 8, vu.getWidth() - 8, 18);
}

juce::Rectangle<int> MasterBusCompressorPanel::grBar() const
{
    return { getWidth() - 18, 14 + (theme::slateSkin() ? slateVu : 0), 9, 152 };
}

void MasterBusCompressorPanel::layoutSlate()
{
    // Two rows of three knobs (Threshold, Ratio, Attack; Release, Make-up, Mix), the reduction's bar beside them;
    // under them its numbers, the compressor chooser, and COLOR, Grit and IN
    const auto w = getWidth();
    const auto knobsWidth = w - 26;
    constexpr int knob = 38;
    int row = 0;
    for (const auto& trio : { std::array<juce::Slider*, 3> { &threshold, &ratio, &attack }, std::array<juce::Slider*, 3> { &release, &makeup, &mix } })
    {
        for (int i = 0; i < 3; ++i)
        {
            const auto cx = 4 + knobsWidth * (2 * i + 1) / 6;
            trio[(size_t) i]->setBounds (cx - knob / 2, slateVu + 22 + row * 80, knob, knob);
        }
        ++row;
    }
    auto area = juce::Rectangle<int> (0, slateVu + 202, w, getHeight() - 202 - slateVu);
    {
        auto line = area.removeFromTop (22);
        openButton.setBounds (line.removeFromRight (openButton.isVisible() ? 48 : 0));
        if (openButton.isVisible())
            line.removeFromRight (4);
        chooseButton.setBounds (line);
    }
    area.removeFromTop (6);
    {
        auto line = area.removeFromTop (24);
        const auto third = line.getWidth() / 3;
        colorButton.setBounds (line.removeFromLeft (third).reduced (2, 0));
        grit.setBounds (line.removeFromLeft (third).withSizeKeepingCentre (24, 24));
        inButton.setBounds (line.reduced (2, 0));
    }
}

void MasterBusCompressorPanel::paintSlate (juce::Graphics& g)
{
    // The knobs' box, screws in its corners
    const auto box = juce::Rectangle<float> (0.0f, (float) slateVu, (float) getWidth(), 172.0f);
    looks::drawMetalPanel (g, box.reduced (1.0f, 0.0f), 4.0f);
    for (auto corner : { box.getTopLeft() + juce::Point<float> (7.0f, 7.0f), box.getTopRight() + juce::Point<float> (-7.0f, 7.0f),
                         box.getBottomLeft() + juce::Point<float> (7.0f, -7.0f), box.getBottomRight() + juce::Point<float> (-7.0f, -7.0f) })
    {
        const auto r = juce::Rectangle<float> (7.0f, 7.0f).withCentre (corner);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6c7378), r.getX(), r.getY(), juce::Colour (0xff22282c), r.getRight(), r.getBottom(), false));
        g.fillEllipse (r);
        g.setColour (juce::Colour (0xff0b0f12));
        g.drawLine (r.getX() + 1.5f, r.getCentreY(), r.getRight() - 1.5f, r.getCentreY(), 1.0f);
    }
    // Each knob: its name above, its setting under it
    for (const auto& c : captions)
    {
        if (c.knob == &grit)
            continue;
        const auto r = c.knob->getBounds();
        g.setColour (theme::text);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (c.name, r.withY (r.getY() - 14).withHeight (12).expanded (14, 0), juce::Justification::centred, false);
        g.setColour (theme::dimText);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.0f, juce::Font::plain));
        g.drawText (c.text (c.knob->getValue()), r.withY (r.getBottom() + 1).withHeight (12).expanded (14, 0), juce::Justification::centred, false);
    }
    g.setColour (theme::dimText);
    g.setFont (juce::FontOptions (9.0f));
    g.drawText ("GR", grBar().withY (slateVu + 2).withHeight (12).expanded (4, 0), juce::Justification::centred, false);
}

void MasterBusCompressorPanel::paintOverChildren (juce::Graphics& g)
{
    if (! theme::slateSkin())
        return;
    {
        // The reduction: a slim amber bar down from the top (0 to 20 dB)
        const auto bar = grBar().toFloat().withSizeKeepingCentre (3.0f, (float) grBar().getHeight());
        g.setColour (juce::Colour (0xff11181d));
        g.fillRoundedRectangle (bar, 1.0f);
        const auto proportion = juce::jlimit (0.0f, 1.0f, barShown / 20.0f);
        if (proportion > 0.0f)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff2ae2e), 0.0f, bar.getY(), juce::Colour (0xffe0702a), 0.0f, bar.getBottom(), false));
            g.fillRoundedRectangle (bar.withHeight (bar.getHeight() * proportion), 1.0f);
        }
    }
    const auto r = grReadout().toFloat();
    g.setColour (theme::lcd);
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (theme::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.0f);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::plain));
    const auto text = [] (float db) { return (db > 0.05f ? "-" : "") + juce::String (db, 1); };
    auto inner = r.reduced (6.0f, 0.0f);
    g.setColour (theme::dimText);
    g.drawText ("GR", inner, juce::Justification::centredLeft);
    g.setColour (theme::solo);
    g.drawText (text (grShownText) + " dB", inner.withTrimmedLeft (22.0f).withTrimmedRight (inner.getWidth() * 0.42f), juce::Justification::centredRight);
    g.setColour (theme::dimText);
    g.drawText ("max " + text (grMaxText), inner, juce::Justification::centredRight);
}

void MasterBusCompressorPanel::paint (juce::Graphics& g)
{
    RIFF_PROFILE ("Bus compressor");
    auto bounds = getLocalBounds();
    if (theme::slateSkin())
    {
        paintSlate (g);
        return;
    }

    // The centre section: the picture's black panel.
    if (theme::imageSkin())
    {
        g.setOpacity (1.0f);
        g.drawImage (skin::panel(), bounds.toFloat());
    }
    else if (theme::xenonSkin())
        skin::tileTexture (g, skin::xenonPanel(), bounds);
    else if (theme::glassSkin())
    {
        // Liquid Glass: a glass card on the mixer's ground, lit along its top edge
        const auto light = theme::glassLight();
        g.fillAll (theme::console);
        const auto card = bounds.toFloat().reduced (3.0f, 3.0f);
        g.setColour (juce::Colours::black.withAlpha (light ? 0.08f : 0.4f));
        g.fillRoundedRectangle (card.translated (0.0f, 3.0f), 18.0f);
        g.setGradientFill (juce::ColourGradient (theme::stripFace.brighter (light ? 0.0f : 0.14f), 0.0f, card.getY(),
                                                 theme::stripFaceLow, 0.0f, card.getBottom(), false));
        g.fillRoundedRectangle (card, 18.0f);
        g.setColour ((light ? juce::Colour (0xff8a93a3) : juce::Colours::white).withAlpha (light ? 0.3f : 0.13f));
        g.drawRoundedRectangle (card.reduced (0.5f), 18.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (light ? 0.9f : 0.3f));
        g.drawLine (card.getX() + 18.0f, card.getY() + 1.0f, card.getRight() - 18.0f, card.getY() + 1.0f, 1.0f);
    }
    else
        g.fillAll (theme::consoleShade);
    if (! theme::glassSkin())
    {
        g.setColour (theme::consoleDark);
        g.fillRect (0, 0, 1, getHeight());
        g.fillRect (getWidth() - 1, 0, 1, getHeight());
    }

    // Title under the meter
    g.setColour (theme::ink);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    if (! theme::slateSkin())   // (Slate: its section is titled; the reduction's numbers here instead)
    {
        g.drawText ("MASTER BUS", juce::Rectangle<int> (0, vu.getBottom() + 6, getWidth(), 15), juce::Justification::centred, false);
        g.drawText ("COMPRESSOR", juce::Rectangle<int> (0, vu.getBottom() + 21, getWidth(), 15), juce::Justification::centred, false);
    }

    // The control box
    const auto box = juce::Rectangle<int> (10, threshold.getY() - 10, getWidth() - 20, grit.getBottom() + 34 - (threshold.getY() - 10)).toFloat();
    if (theme::glassSkin())
    {
        // (a recessed glass section)
        g.setColour ((theme::glassLight() ? juce::Colour (0xff1e2a40) : juce::Colours::black).withAlpha (theme::glassLight() ? 0.05f : 0.25f));
        g.fillRoundedRectangle (box, 14.0f);
        g.setColour ((theme::glassLight() ? juce::Colours::black : juce::Colours::white).withAlpha (0.07f));
        g.drawRoundedRectangle (box.reduced (0.5f), 14.0f, 1.0f);
    }
    else
    {
        g.setColour (theme::consoleShade.darker (0.06f));
        g.fillRoundedRectangle (box, 8.0f);
        g.setColour (theme::consoleDark);
        g.drawRoundedRectangle (box, 8.0f, 1.2f);
    }

    for (const auto& c : captions)
    {
        const auto r = c.knob->getBounds();
        g.setColour (theme::ink);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (c.name, r.translated (0, r.getHeight() - 2).withHeight (13).expanded (12, 0), juce::Justification::centred, false);
        g.setColour (theme::inkDim);
        g.setFont (juce::FontOptions (10.5f));
        g.drawText (c.text (c.knob->getValue()), r.translated (0, r.getHeight() + 10).withHeight (12).expanded (12, 0),
                    juce::Justification::centred, false);
    }

    // IN lamp
    const auto lamp = juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ (float) inButton.getRight() + 22.0f, (float) inButton.getBounds().getCentreY() });
    const bool on = inButton.getToggleState();
    if (theme::glassSkin())
    {
        // (a round glass lamp, glowing green when in)
        const auto green = juce::Colour (0xff30d158);
        if (on)
        {
            g.setColour (green.withAlpha (0.35f));
            g.fillEllipse (lamp.expanded (4.0f));
        }
        g.setColour (on ? green : juce::Colour (0xff2a2d33));
        g.fillEllipse (lamp);
        g.setColour (juce::Colours::white.withAlpha (on ? 0.5f : 0.15f));
        g.drawEllipse (lamp.reduced (0.5f), 1.0f);
    }
    else
    {
    g.setColour (on ? theme::knobArc.brighter (0.4f) : juce::Colour (0xff1c2a3d));
    g.fillRoundedRectangle (lamp, 2.0f);
    if (on)
    {
        g.setColour (theme::knobArc.withAlpha (0.35f));
        g.fillRoundedRectangle (lamp.expanded (3.0f), 4.0f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (lamp, 2.0f, 1.0f);
    }

    g.setColour (theme::ink);
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.drawText ("Bypass / In", inButton.getBounds().translated (0, inButton.getHeight() + 2).withHeight (12).expanded (20, 0),
                juce::Justification::centred, false);
}

void MasterBusCompressorPanel::resized()
{
    vu.setVisible (true);
    if (theme::slateSkin())
    {
        // (Audio Terminal: the black compression meter on top)
        vu.setBounds (getLocalBounds().withHeight (slateVu - 6).reduced (4, 0).withTrimmedTop (2));
        layoutSlate();
        return;
    }
    auto area = getLocalBounds().reduced (12, 8);

    vu.setBounds (area.removeFromTop (118).withSizeKeepingCentre (juce::jmin (area.getWidth(), 220), 118));
    area.removeFromTop (34);
    {
        auto row = area.removeFromTop (22).reduced (14, 0);
        openButton.setBounds (row.removeFromRight (openButton.isVisible() ? 52 : 0));
        if (openButton.isVisible())
            row.removeFromRight (4);
        chooseButton.setBounds (row);
    }
    area.removeFromTop (8);

    constexpr int knob = 46, rowHeight = 74;
    auto column = [&] (juce::Rectangle<int> row, bool left)
    {
        return (left ? row.removeFromLeft (row.getWidth() / 2) : row.withTrimmedLeft (row.getWidth() / 2)).withSizeKeepingCentre (knob, knob);
    };

    for (auto [l, r] : { std::pair { &threshold, &makeup }, std::pair { &attack, &release }, std::pair { &ratio, &mix } })
    {
        auto row = area.removeFromTop (rowHeight);
        l->setBounds (column (row, true).withY (row.getY()));
        r->setBounds (column (row, false).withY (row.getY()));
    }
    {
        // The colour circuit: the Grit knob, the COLOR key beside it
        auto row = area.removeFromTop (rowHeight);
        grit.setBounds (column (row, true).withY (row.getY()));
        colorButton.setBounds (row.withTrimmedLeft (row.getWidth() / 2).withSizeKeepingCentre (64, 26).withY (row.getY() + 10));
    }

    area.removeFromTop (30);
    inButton.setBounds (area.removeFromTop (34).withSizeKeepingCentre (46, 32).translated (-18, 0));
}

//==============================================================================
// MixerPanel
//==============================================================================
MixerPanel::MixerPanel (juce::UndoManager& um, AudioEngine& e, ProjectPlayer& p, EffectRack& fx)
    : undoManager (um), engine (e), player (p), effects (fx), busComp (um, e), consolePanel (um, e, fx)
{
    // (No picture of the whole mixer: with dozens of strips, every moving meter made it all be redrawn and sent again.)
    // Console mode for the strips: the built-in strip, or a channel strip plugin you own
    consoleCaption.setFont (juce::FontOptions (12.0f));
    consoleCaption.setColour (juce::Label::textColourId, theme::dimText);
    consoleCaption.setJustificationType (juce::Justification::centredRight);
    addChildComponent (consoleCaption);
    consoleBox.setTooltip ("The channel strip every track uses: the built-in one, or a channel strip plugin you own "
                           "(UA, bx_console, SSL, API, Waves...). Right-click a strip's EQ tag to give one channel its own.");
    consoleBox.onChange = [this]
    {
        if (consoleBox.getSelectedId() == 98)
        {
            // Any plugin as every track's strip, by maker
            refreshConsoleBox();
            if (! allPluginTypes)
                return;
            std::map<juce::String, juce::PopupMenu> byMaker;
            auto types = std::make_shared<juce::Array<juce::PluginDescription>> (allPluginTypes());
            for (int i = 0; i < types->size(); ++i)
                if (const auto& d = types->getReference (i); ! d.isInstrument)
                    byMaker[d.manufacturerName.isNotEmpty() ? d.manufacturerName : juce::String ("Other")]
                        .addItem (d.name, [this, types, i] { if (onChooseConsole) onChooseConsole (&types->getReference (i)); });
            juce::PopupMenu menu;
            menu.addSectionHeader ("Every track's channel strip");
            for (auto& [maker, sub] : byMaker)
                menu.addSubMenu (maker, sub);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&consoleBox));
            return;
        }
        const auto id = consoleBox.getSelectedId();
        if (id >= 97)
            return;   // (the plugin already in use)
        if (onChooseConsole)
            onChooseConsole (id >= 2 && id - 2 < stripCandidates.size() ? &stripCandidates.getReference (id - 2) : nullptr);
    };
    addChildComponent (consoleBox);

    filterBox.addItemList ({ "All", "Audio", "Instrument", "Aux", "VCA" }, 1);
    filterBox.setSelectedId (1, juce::dontSendNotification);
    filterBox.setTooltip ("Show every strip, or only one kind (as Logic's mixer filters)");
    filterBox.setWantsKeyboardFocus (false);
    filterBox.onChange = [this] { rebuild(); };
    addAndMakeVisible (filterBox);

    narrowButton.setClickingTogglesState (true);
    narrowButton.setTooltip ("Narrow strips: more channels on screen at once");
    narrowButton.setWantsKeyboardFocus (false);
    narrowButton.onClick = [this]
    {
        project.setProperty ("mixerNarrow", narrowButton.getToggleState(), nullptr);   // (kept with the project, not an undo step)
        resized();
    };
    addAndMakeVisible (narrowButton);

    for (auto [button, property, tip] : { std::tuple { &consoleButton, "mixerConsole", "Show the EQ and Dynamics section on every strip (off: as in Logic, each strip's EQ tag opens them)" },
                                          std::tuple { &busCompButton, "mixerBusComp", "Show the Master Bus Compressor beside the master strip" } })
    {
        button->setClickingTogglesState (true);
        button->setTooltip (tip);
        button->setWantsKeyboardFocus (false);
        button->onClick = [this, button, property = juce::Identifier (property)]
        {
            project.setProperty (property, button->getToggleState(), nullptr);   // (kept with the project, not an undo step)
            for (auto* s : strips)
                s->resized(), s->repaint();
            if (masterStrip != nullptr)
                masterStrip->resized(), masterStrip->repaint();
            for (auto* s : extraStrips)
                s->resized(), s->repaint();
            if (onLayoutChanged)
                onLayoutChanged();
            resized();
        };
        addAndMakeVisible (button);
    }

    automixButton.setTooltip ("Automix: set the faders to a balanced starting mix for a genre");
    automixButton.setWantsKeyboardFocus (false);
    automixButton.onClick = [this] { if (onAutomix) onAutomix(); };
    addAndMakeVisible (automixButton);

    commentsButton.setClickingTogglesState (true);
    commentsButton.setTooltip ("Comments: a notes box under each channel. Click to show or hide them (also View > Show Comments in Mixer).");
    commentsButton.setWantsKeyboardFocus (false);
    commentsButton.onClick = [this]
    {
        setShowComments (commentsButton.getToggleState());
        if (onCommentsToggled)
            onCommentsToggled (showComments);
    };
    addAndMakeVisible (commentsButton);

    zonesButton.setTooltip ("Zones: put the buses and summing channels on the left or right side of the mixer, where they stay "
                            "while the tracks scroll (right-click any channel's name for its own zone)");
    zonesButton.setWantsKeyboardFocus (false);
    zonesButton.onClick = [this] { showZonesMenu(); };
    addAndMakeVisible (zonesButton);
    for (auto* b : { &consoleViewButton, &analogButton })
    {
        look::key (*b, look::Key::dark);
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    consoleViewButton.setTooltip ("Console: every channel with its full strip - its Input FX, channel strip and inserts, live - above its fader (as LUNA's mixer)");
    consoleViewButton.onClick = [this] { if (onOpenConsoleView) onOpenConsoleView(); };
    analogButton.setTooltip ("Analog Console: the whole mixer as a large-format desk, every knob of every channel");
    analogButton.onClick = [this] { if (onOpenAnalogConsole) onOpenAnalogConsole(); };

    // Audio Terminal: SHOW - the sections on the strips, each shown or hidden for the whole mixer
    showCaption.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    showCaption.setColour (juce::Label::textColourId, theme::dimText);
    addChildComponent (showCaption);
    for (const auto* name : { "I/O", "INPUT", "INSERTS", "DYNAMICS", "EQ", "SENDS", "PAN" })
    {
        auto* key = showKeys.add (new juce::TextButton (name));
        key->setClickingTogglesState (false);
        key->setWantsKeyboardFocus (false);
        key->setTooltip (juce::String ("Show or hide ") + name + " on every channel");
        key->onClick = [this, n = juce::String (name)]
        {
            auto list = juce::StringArray::fromTokens (project.getProperty ("terminalHidden").toString(), ",", "");
            if (list.contains (n)) list.removeString (n); else list.add (n);
            project.setProperty ("terminalHidden", list.joinIntoString (","), nullptr);   // (kept with the project, not an undo step)
            updateShowKeys();
            relayoutStrips();
            if (onLayoutChanged)
                onLayoutChanged();
        };
        addChildComponent (key);
    }

    title.setText ("Mixer", juce::dontSendNotification);
    title.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, theme::text);
    addAndMakeVisible (title);

    look::key (closeButton, look::Key::dark);
    closeButton.setWantsKeyboardFocus (false);
    closeButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);

    stripHolder.getProperties().set ("repaintBatchRoot", true);
    body.getProperties().set ("repaintBatchRoot", true);
    viewport.setViewedComponent (&stripHolder, false);
    viewport.setScrollBarsShown (false, true);
    body.addAndMakeVisible (viewport);
    body.addAndMakeVisible (busComp);
    body.addChildComponent (consolePanel);
    masterSection = std::make_unique<MasterSection> (engine, undoManager, busComp);
    body.addChildComponent (*masterSection);

    outer.setViewedComponent (&body, false);
    outer.setScrollBarsShown (true, false);
    addAndMakeVisible (outer);

    startTimerHz (30);
    screenFrames = std::make_unique<juce::VBlankAttachment> (this, [this] { screenFrame(); });
}

MixerPanel::~MixerPanel()
{
    project.removeListener (this);
}

void MixerPanel::setProject (juce::ValueTree newProject)
{
    project.removeListener (this);
    project = newProject;
    project.addListener (this);
    busComp.setProject (project);
    consolePanel.setProject (project);
    masterSection->setProject (project);
    narrowButton.setToggleState ((bool) project.getProperty ("mixerNarrow", false), juce::dontSendNotification);
    consoleButton.setToggleState (showsConsole(), juce::dontSendNotification);
    busCompButton.setToggleState (showsBusComp(), juce::dontSendNotification);
    refreshConsoleBox();
    updateRows();
    rebuild();
}

std::pair<int, int> MixerPanel::rowsFor (const juce::ValueTree& project)
{
    // One empty insert slot below the lowest one used, and one empty send below the sends (as in Logic).
    int inserts = ChannelStrip::defaultInserts, sends = ChannelStrip::defaultSends;
    for (const auto& chain : project.getChildWithName (ids::MIXER))
    {
        if (! chain.hasType (ids::CHAIN) || chain[ids::owner].toString().startsWith ("strip:")
            || chain[ids::owner].toString().startsWith ("input:") || chain[ids::owner].toString() == model::busCompOwner)
            continue;
        for (const auto& insert : model::insertsOf (chain))
            inserts = juce::jmax (inserts, model::insertSlot (insert) + 2);
        sends = juce::jmax (sends, model::sendsOf (chain).size() + 1);
    }
    return { juce::jmin (inserts, ChannelStrip::maxInserts), juce::jmin (sends, ChannelStrip::maxSends) };
}

bool MixerPanel::updateRows()
{
    // Input FX: a heading, its plug-ins and one empty slot on the fullest strip (one empty slot when none has any)
    int fx = 1;
    for (const auto& chain : project.getChildWithName (ids::MIXER))
        if (chain.hasType (ids::CHAIN) && chain[ids::owner].toString().startsWith ("input:"))
            if (const auto n = model::insertsOf (chain).size(); n > 0)
                fx = juce::jmax (fx, n + 2);
    fx = juce::jmin (fx, ChannelStrip::maxInputFxRows);
    const auto fxChanged = fx != ChannelStrip::inputFxRows;
    ChannelStrip::inputFxRows = fx;

    const auto now = rowsFor (project);
    if (now == rows && ! fxChanged)
        return false;
    rows = now;
    return true;
}

float MixerPanel::stripScale() const
{
    return narrowButton.getToggleState() ? 0.7f : 1.0f;
}

void MixerPanel::changed (const juce::ValueTree& parent)
{
    if (parent == project)
        needsRebuild = true; // a track was added, removed or moved

    touched (parent, {}, true);
}

void MixerPanel::touched (const juce::ValueTree& tree, const juce::Identifier& property, bool structural)
{
    if (property.toString() == "mixerZone" || property.toString() == "mixerBusZone")
        zonesChanged = true;
    if (tree == project)
    {
        if (property == ids::masterGain)
            dirtyOwners.insert (model::masterOwner);
        else if (! structural || needsRebuild)
            refreshAll = true;
        triggerAsyncUpdate();
        return;
    }

    // Which part of the project: a track (or something in it), or the mixer's chains.
    juce::ValueTree t = tree;
    while (t.isValid() && t.getParent() != project)
        t = t.getParent();
    if (! t.isValid())
        return;

    if (t.hasType (ids::TRACK))
    {
        if (tree != t)
            return;   // a region or a note: nothing on the strips changes
        if (property == ids::collapsed || property == ids::stackParent || property == ids::stack)
            needsRebuild = true;   // (a stack folded or opened: its channels go or come back)
        if (property == ids::name || property == ids::kind || property == ids::colour)
            refreshAll = true;   // (bus names show on other strips' sends and outputs)
        else
            dirtyOwners.insert (t[ids::id].toString());
        triggerAsyncUpdate();
        return;
    }

    if (t.hasType (ids::MIXER))
    {
        // An insert, a send or a chain: the strip it belongs to.
        juce::ValueTree chain = tree;
        while (chain.isValid() && ! chain.hasType (ids::CHAIN))
            chain = chain.getParent();
        if (! chain.isValid())
        {
            if (tree.hasType (ids::LANE) || (tree.getParent().isValid() && tree.getParent().hasType (ids::LANE)))
                return;   // automation points: the strips follow them on their own
            refreshAll = true;
        }
        else
        {
            auto owner = chain[ids::owner].toString();
            if (owner.startsWith ("strip:") || owner.startsWith ("input:"))
                owner = owner.fromFirstOccurrenceOf (":", false, false);
            if (owner == model::busCompOwner)
                refreshAll = true;
            else
                dirtyOwners.insert (owner);
        }
        if (structural || tree.hasType (ids::CHAIN))
            rowsMayChange = true;
        triggerAsyncUpdate();
    }
}

void MixerPanel::setStripCandidates (const juce::Array<juce::PluginDescription>& found)
{
    stripCandidates = found;
    refreshConsoleBox();
    resized();
}

void MixerPanel::refreshConsoleBox()
{
    consoleBox.clear (juce::dontSendNotification);
    consoleBox.addItem ("Built-in", 1);

    const auto current = model::consolePlugin (project);
    int selected = 1;
    for (int i = 0; i < stripCandidates.size(); ++i)
    {
        consoleBox.addItem (stripCandidates[i].name, i + 2);
        if (auto xml = stripCandidates[i].createXml(); xml != nullptr && xml->toString (juce::XmlElement::TextFormat().singleLine()) == current)
            selected = i + 2;
    }

    if (current.isNotEmpty() && selected == 1)
    {
        // A plugin chosen from the full list, or one this computer doesn't have
        juce::PluginDescription d;
        bool installed = false;
        if (allPluginTypes)
            for (const auto& t : allPluginTypes())
                if (auto xml = t.createXml(); xml != nullptr && xml->toString (juce::XmlElement::TextFormat().singleLine()) == current)
                    installed = true;
        if (auto xml = juce::parseXML (current); xml != nullptr && d.loadFromXml (*xml))
            consoleBox.addItem (d.name + (installed ? juce::String() : juce::String (" (not installed)")), 99);
        selected = 99;
    }

    if (allPluginTypes)
    {
        consoleBox.addSeparator();
        consoleBox.addItem ("Other plugin...", 98);
    }
    consoleBox.setSelectedId (selected, juce::dontSendNotification);
    const bool show = ! theme::slateSkin() && (! stripCandidates.isEmpty() || current.isNotEmpty() || allPluginTypes != nullptr);
    consoleBox.setVisible (show);
    consoleCaption.setVisible (show);
}

void MixerPanel::handleAsyncUpdate()
{
    if (std::exchange (zonesChanged, false))
        resized();
    const bool all = std::exchange (refreshAll, false) || needsRebuild;
    const auto owners = std::exchange (dirtyOwners, {});

    // A fader, pan, mute, insert or send on some tracks: just their strips.
    if (! all && ! std::exchange (rowsMayChange, false))
    {
        auto refreshIfDirty = [&owners] (ChannelStrip* s)
        {
            if (s != nullptr && owners.count (s->getOwnerId()) > 0)
                s->refresh();
        };
        for (auto* s : strips)
            refreshIfDirty (s);
        refreshIfDirty (masterStrip.get());
        for (auto* s : extraStrips)
            refreshIfDirty (s);
        if (owners.count (model::busCompOwner) > 0)
        {
            busComp.refresh();
            consolePanel.refresh();
            resized();   // built-in knobs, or the plugin's console face
        }
        return;
    }

    // An insert went in the last slot (or a send in the last send): every strip gets another.
    if (updateRows())
    {
        for (auto* s : strips)
            s->refresh();
        for (auto* s : extraStrips)
            s->refresh();
        relayoutStrips();
        if (onLayoutChanged)
            onLayoutChanged();
    }

    busComp.refresh();
    consolePanel.refresh();
    refreshConsoleBox();

    // The console face appears once a plugin is chosen or found.
    if (consolePanel.isAvailable() != consolePanel.isVisible())
        resized();

    if (std::exchange (needsRebuild, false))
    {
        rebuild();
        for (auto* s : extraStrips)
            s->refresh();
        return;
    }

    for (auto* s : strips)
        s->refresh();
    if (masterStrip != nullptr)
        masterStrip->refresh();
    for (auto* s : extraStrips)   // the Inspector's strips show the same
        s->refresh();
}

void MixerPanel::setSelectedTracks (const juce::StringArray& trackIds, const juce::String& trackId)
{
    selectedTrackId = trackId;
    selectedTrackIds = trackIds;

    for (auto* s : strips)
    {
        const auto id = s->getTrack()[ids::id].toString();
        s->setSelected (trackIds.contains (id) || id == trackId);

        // Scroll the main one into view.
        if (id == trackId && s->getParentComponent() == &stripHolder)   // (one in a zone is always in view)
        {
            const auto x = s->getX(), right = s->getRight();
            const auto viewX = viewport.getViewPositionX(), viewW = viewport.getViewWidth();
            if (x < viewX)
                viewport.setViewPosition (x, viewport.getViewPositionY());
            else if (right > viewX + viewW)
                viewport.setViewPosition (right - viewW, viewport.getViewPositionY());
        }
    }
    // the Console window's strips (and the Inspector's) show it too
    for (auto* s : extraStrips)
        if (s->getTrack().isValid())
            s->setSelected (trackIds.contains (s->getTrack()[ids::id].toString()) || s->getTrack()[ids::id].toString() == trackId);
}

void MixerPanel::rebuild()
{
    // The strips already made stay (making one is costly - dozens of controls - and with many tracks remaking
    // them all each time one is added made the app crawl): only new tracks get new strips, gone ones go.
    std::map<juce::String, std::unique_ptr<ChannelStrip>> existing;
    while (! strips.isEmpty())
    {
        auto* s = strips.removeAndReturn (strips.size() - 1);
        if (s->getTrack().isValid() && s->getTrack().getParent() == project && s->getProject() == project)
            existing[s->getTrack()[ids::id].toString()].reset (s);
        else
            delete s;
    }

    const auto filter = filterBox.getSelectedId();
    const auto shows = [filter] (const juce::ValueTree& track)
    {
        switch (filter)
        {
            case 2: return track[ids::kind].toString() == model::audioKind || track[ids::kind].toString().isEmpty();
            case 3: return model::isInstrumentTrack (track);
            case 4: return model::isBusTrack (track);
            case 5: return model::isVcaTrack (track);
            default: return true;
        }
    };

    for (const auto& track : project)
        if (track.hasType (ids::TRACK) && shows (track) && ! model::isInCollapsedStack (project, track))   // (folded away in a closed stack)
        {
            ChannelStrip* strip = nullptr;
            if (auto it = existing.find (track[ids::id].toString()); it != existing.end() && it->second != nullptr)
            {
                strip = strips.add (it->second.release());
                strip->refresh();
            }
            else
                strip = strips.add (new ChannelStrip (*this, project, track));
            strip->setSelected (track[ids::id].toString() == selectedTrackId || selectedTrackIds.contains (track[ids::id].toString()));
            strip->setComponentID ("strip" + juce::String (strips.size() - 1));
            stripHolder.addAndMakeVisible (strip);
        }

    existing.clear();   // (strips for tracks no longer here)
    if (masterStrip == nullptr || masterStrip->getProject() != project)
    {
        masterStrip = std::make_unique<ChannelStrip> (*this, project, juce::ValueTree());
        masterStrip->setMasterTint (juce::Colour (0xffe8231d));   // (the master fader: red, as in the Console windows)
    }
    else
        masterStrip->refresh();
    body.addAndMakeVisible (*masterStrip);
    resized();
}

void MixerPanel::timerCallback()
{
    // (the screen's frames drive the meters while the mixer's on screen; this keeps the Inspector's strips going otherwise)
    if (juce::Time::getMillisecondCounterHiRes() - lastScreenFrameMs < 250.0)
        return;
    update();
}

void MixerPanel::screenFrame()
{
    // The meters move in step with the screen: every other frame at 60 Hz (every 4th at 120) - evenly 30 times a
    // second, never two updates in one frame and none in the next (the stutter a free-running timer gives)
    const auto now = juce::Time::getMillisecondCounterHiRes();
    lastScreenFrameMs = now;
    // (every frame the screen shows - 60, 120 or 144 a second, as the display runs; Eco mode: 30)
    if (eco::active() && now - lastMeterFrameMs < 1000.0 / 30.0 - 4.0)
        return;
    const auto elapsed = juce::jlimit (1000.0 / 500.0, 100.0, now - lastMeterFrameMs);
    lastMeterFrameMs = now;
    LevelMeter::frameTicks = (float) (elapsed * 30.0 / 1000.0);
    update();
    LevelMeter::frameTicks = 1.0f;
}

void MixerPanel::update()
{
    RIFF_PROFILE ("Mixer update");
    // Eco mode: the meters 15 times a second (the levels in between are kept: a peak isn't missed), and not at all
    // while the app isn't in front
    if (eco::skipFrame (ecoFrame))
        return;
    const bool ecoOn = eco::active();
    const auto inView = viewport.getViewArea();
    bool extraShowing = false;
    for (auto* s : extraStrips)
        extraShowing = extraShowing || s->isShowing();

    if (! isShowing() && ! extraShowing)
        return;

    // Every meter that moves this frame, redrawn together (one area for the strips, not one per meter)
    const repaintbatch::Scope batch;

    // Each track's level is read once and goes to every strip showing that track.
    std::map<juce::String, std::pair<float, float>> levels;
    auto levelOf = [this, &levels] (const juce::String& owner)
    {
        if (auto it = levels.find (owner); it != levels.end())
            return it->second;
        return levels[owner] = engine.takeTrackLevel (player.slotOf (owner));
    };

    // Gain reduction: the strip's Dynamics and every insert that reports it (the most of them).
    std::map<juce::String, float> reductions;
    std::map<juce::String, juce::ValueTree> chains;   // (found once a tick, not once per strip)
    for (const auto& child : project.getChildWithName (ids::MIXER))
        if (child.hasType (ids::CHAIN))
            chains.emplace (child[ids::owner].toString(), child);
    auto reductionOf = [this, &reductions, &chains] (const juce::String& owner)
    {
        if (auto it = reductions.find (owner); it != reductions.end())
            return it->second;
        float gr = owner == model::masterOwner ? 0.0f : engine.getConsoleGainReduction (player.slotOf (owner));
        const auto chain = chains.find (owner);
        for (const auto& insert : model::insertsOf (chain != chains.end() ? chain->second : juce::ValueTree()))
            if (! (bool) insert[ids::bypass])
                gr = juce::jmax (gr, effects.takeGainReduction (insert[ids::id].toString()));
        const auto lead = owner == model::masterOwner ? 0.0 : engine.reportLeadSeconds (player.slotOf (owner));
        return reductions[owner] = whenHeard (owner, gr, lead);
    };

    const auto playhead = engine.getPlayheadSeconds();
    for (auto* s : strips)
    {
        if (! isShowing())
            break;   // (just the Inspector's strips while the mixer is closed)
        if (ecoOn && s->getParentComponent() == &stripHolder && ! inView.intersects (s->getBounds()))
            continue;   // (Eco mode: strips scrolled out of view wait)
        const auto [l, r] = levelOf (s->getOwnerId());
        s->pushLevels (l, r);
        s->pushGainReduction (reductionOf (s->getOwnerId()));
        s->followAutomation (playhead);
    }
    if (masterStrip != nullptr)
        masterStrip->pushGainReduction (reductionOf (model::masterOwner));
    for (auto* s : extraStrips)
        s->pushGainReduction (reductionOf (s->getOwnerId()));
    for (auto* s : extraStrips)
        if (s->getTrack().isValid())
        {
            const auto [l, r] = levelOf (s->getOwnerId());
            s->pushLevels (l, r);
            s->followAutomation (playhead);
        }

    if (! isShowing())
    {
        if (++syncCounter % 3 == 0)
            for (auto* s : extraStrips)
                s->syncFromPlugin();
        return;
    }

    if (consolePanel.isVisible())
        consolePanel.update();
    else
        busComp.updateMeter();

    // Console mode: follow knobs turned in the plugins' own windows (10 times a second), on the strips in view.
    if (++syncCounter % 3 == 0)
    {
        const auto view = viewport.getViewArea();
        for (auto* s : strips)
            if (s->getParentComponent() != &stripHolder || view.intersects (s->getBounds()))
                s->syncFromPlugin();
        for (auto* s : extraStrips)
            s->syncFromPlugin();
    }
}

void MixerPanel::relayoutStrips()
{
    for (auto* s : strips)
        s->resized(), s->repaint();
    if (masterStrip != nullptr)
        masterStrip->resized(), masterStrip->repaint();
    for (auto* s : extraStrips)
        s->resized(), s->repaint();
    resized();
    repaint();
}

void MixerPanel::setMasterLevels (float left, float right)
{
    if (masterStrip != nullptr)
        masterStrip->pushLevels (left, right);
    for (auto* s : extraStrips)
        if (! s->getTrack().isValid())
            s->pushLevels (left, right);
    consolePanel.setOutputLevel (juce::jmax (left, right));
}

void MixerPanel::paint (juce::Graphics& g)
{
    RIFF_PROFILE ("Mixer background");
    const auto frame = theme::glassSkin() ? theme::console : theme::whiteSkin() ? theme::consoleDark : juce::Colour (0xff2b2a2d);   // the console's frame, behind the strips
    if (theme::xenonSkin())
    {
        // The texture with the frame colour under it, as one opaque picture (a copy to draw, not a blend).
        const auto tex = skin::xenonPanel();
        skin::drawCached (g, "mixerBack" + frame.toString(), getLocalBounds(), [frame, tex, size = getLocalBounds()] (juce::Graphics& ig)
        {
            ig.fillAll (frame);
            skin::tileTexture (ig, tex, size, 0.55f);
        }, true);
    }
    else
        g.fillAll (frame);

    // The zones' edges: a dark gap with a light line, as a console's frame between sections
    for (const auto x : { zoneEdges.first, zoneEdges.second })
        if (x > 0)
        {
            g.setColour (juce::Colours::black.withAlpha (theme::glassLight() ? 0.07f : 0.55f));
            g.fillRect (x, headerHeight, zoneGap, getHeight() - headerHeight);
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.fillRect (x + zoneGap / 2, headerHeight, 1, getHeight() - headerHeight);
        }

    const auto header = getLocalBounds().removeFromTop (headerHeight).toFloat();
    g.setGradientFill (juce::ColourGradient (theme::toolbar.brighter (0.1f), 0.0f, 0.0f, theme::toolbarDark, 0.0f, header.getBottom(), false));
    g.fillRect (header);
    g.setColour (juce::Colours::black);
    g.fillRect (0, 0, getWidth(), 1);
    g.fillRect (0, headerHeight - 1, getWidth(), 1);
}

void MixerPanel::updateShowKeys()
{
    const auto hidden = juce::StringArray::fromTokens (project.getProperty ("terminalHidden").toString(), ",", "");
    for (auto* k : showKeys)
    {
        const bool shown = ! hidden.contains (k->getButtonText());
        k->setColour (juce::TextButton::buttonColourId, shown ? juce::Colour (0xffb8bec5) : juce::Colour (0xff2e3338));
        k->setColour (juce::TextButton::textColourOffId, shown ? juce::Colour (0xff15181b) : juce::Colour (0xff8b949e));
    }
}

void MixerPanel::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (headerHeight).reduced (8, 3);
    const bool terminal = theme::slateSkin();
    for (auto* c : std::initializer_list<juce::Component*> { &narrowButton, &consoleButton, &busCompButton, &automixButton, &commentsButton,
                                                              &zonesButton, &consoleViewButton, &analogButton, &consoleBox, &consoleCaption })
        c->setVisible (! terminal);
    showCaption.setVisible (terminal);
    for (auto* k : showKeys)
        k->setVisible (terminal);
    if (terminal)
    {
        updateShowKeys();
        closeButton.setBounds (header.removeFromRight (60));
        title.setBounds (header.removeFromLeft (60));
        filterBox.setBounds (header.removeFromLeft (110));
        header.removeFromLeft (14);
        showCaption.setBounds (header.removeFromLeft (40));
        for (auto* k : showKeys)
        {
            k->setBounds (header.removeFromLeft (k->getButtonText().length() * 7 + 26));
            header.removeFromLeft (4);
        }
    }
    else
    {
    closeButton.setBounds (header.removeFromRight (60));
    header.removeFromRight (16);
    consoleBox.setBounds (header.removeFromRight (240));
    consoleCaption.setBounds (header.removeFromRight (60));
    title.setBounds (header.removeFromLeft (60));
    filterBox.setBounds (header.removeFromLeft (110));
    header.removeFromLeft (8);
    narrowButton.setBounds (header.removeFromLeft (64));
    header.removeFromLeft (6);
    consoleButton.setBounds (header.removeFromLeft (64));
    header.removeFromLeft (6);
    busCompButton.setBounds (header.removeFromLeft (76));
    header.removeFromLeft (6);
    automixButton.setBounds (header.removeFromLeft (70));
    header.removeFromLeft (6);
    commentsButton.setBounds (header.removeFromLeft (80));
    header.removeFromLeft (6);
    zonesButton.setBounds (header.removeFromLeft (64));
    header.removeFromLeft (6);
    consoleViewButton.setBounds (header.removeFromLeft (70));
    header.removeFromLeft (6);
    analogButton.setBounds (header.removeFromLeft (64));
    }

    // Narrow strips are the same strips, drawn smaller.
    const auto scale = stripScale();
    const auto stripW = (int) std::ceil (ChannelStrip::stripWidth * scale);
    const auto minimumHeight = (int) std::ceil (stripMinimumHeight() * scale);

    // Everything scrolls up and down together if the pane is shorter than a strip.
    outer.setBounds (area);
    const auto tall = area.getHeight() < minimumHeight;
    const auto width = area.getWidth() - (tall ? outer.getScrollBarThickness() : 0);
    body.setSize (width, juce::jmax (area.getHeight(), minimumHeight));

    auto content = body.getLocalBounds();

    auto place = [scale] (juce::Component& c, juce::Rectangle<int> r)
    {
        c.setTransform (juce::AffineTransform::scale (scale));
        if (auto* strip = dynamic_cast<ChannelStrip*> (&c))
            strip->setMeterHost (juce::exactlyEqual (scale, 1.0f) ? nullptr : c.getParentComponent());
        c.setBounds (juce::Rectangle<float> ((float) r.getX() / scale, (float) r.getY() / scale,
                                             (float) ChannelStrip::stripWidth, (float) r.getHeight() / scale).toNearestInt());
    };

    if (masterStrip != nullptr)
    {
        if (terminal)
        {
            // Audio Terminal: the master strip, wide: the bus compressor (its meter and knobs) on top, the master below
            auto column = content.removeFromRight (terminalMasterWidth);
            if (busComp.getParentComponent() != &body)
                body.addAndMakeVisible (busComp);
            busComp.setVisible (true);
            busComp.setTransform ({});
            busComp.setBounds (column.removeFromTop (MasterBusCompressorPanel::slateHeight).reduced (4, 4));
            masterStrip->setTransform ({});
            masterStrip->setMeterHost (nullptr);
            masterStrip->setBounds (column);
        }
        else
            place (*masterStrip, content.removeFromRight (stripW));
    }

    // The bus compressor, when shown: the user's own (console mode) or the built-in one. Slate: the master section
    // (scope, bus compressor, meters, Master Vol), the built-in compressor inside it.
    const bool console = consolePanel.isAvailable();
    const bool section = false;   // (Audio Terminal: no centre section; the master strip carries the bus compressor)
    masterSection->setVisible (section);
    // (Slate: it sits in the middle of the channels, as a console's centre section - laid out with them below)
    const int sectionWidth = section ? MasterSection::sectionWidth : 0;
    if (! section)
    {
        if (masterSection->getParentComponent() != &body)
            body.addChildComponent (*masterSection);
        if (busComp.getParentComponent() != &body)
            body.addChildComponent (busComp);
    }
    consolePanel.setVisible (console && showsBusComp());
    if (! section && ! terminal)
        busComp.setVisible (! console && showsBusComp());

    if (consolePanel.isVisible())
        consolePanel.setBounds (content.removeFromRight (consolePanel.widthForHeight (content.getHeight())));
    else if (busComp.isVisible() && ! section && ! terminal)
        busComp.setBounds (content.removeFromRight (MasterBusCompressorPanel::panelWidth));

    // The zones: the left one's strips at the left, the right one's beside the master; the rest scroll between them.
    juce::Array<ChannelStrip*> left, middle, right;
    for (auto* s : strips)
    {
        const auto zone = zoneOf (project, s->getTrack());
        (zone == "left" ? left : zone == "right" ? right : middle).add (s);
    }
    const auto anyZone = ! left.isEmpty() || ! right.isEmpty();
    const auto zoneHeight = content.getHeight() - (anyZone && middle.size() * stripW > content.getWidth() - (left.size() + right.size()) * stripW - 2 * zoneGap
                                                   ? viewport.getScrollBarThickness() : 0);
    const auto zoneStripHeight = zoneHeight - (showComments ? commentsHeight : 0);
    zoneEdges = {};
    if (! right.isEmpty())
    {
        content.removeFromRight (zoneGap);
        auto zone = content.removeFromRight (right.size() * stripW);
        zoneEdges.second = zone.getX() - zoneGap;
        for (auto* s : right)
        {
            if (s->getParentComponent() != &body) body.addAndMakeVisible (s);
            place (*s, zone.removeFromLeft (stripW).withHeight (zoneStripHeight));
        }
    }
    if (! left.isEmpty())
    {
        auto zone = content.removeFromLeft (left.size() * stripW);
        content.removeFromLeft (zoneGap);
        zoneEdges.first = zone.getRight();
        for (auto* s : left)
        {
            if (s->getParentComponent() != &body) body.addAndMakeVisible (s);
            place (*s, zone.removeFromLeft (stripW).withHeight (zoneStripHeight));
        }
    }

    viewport.setBounds (content);

    const auto wide = middle.size() * stripW + sectionWidth > content.getWidth();
    const auto height = content.getHeight() - (wide ? viewport.getScrollBarThickness() : 0);
    stripHolder.setSize (juce::jmax (content.getWidth(), middle.size() * stripW + sectionWidth), height);

    const auto stripHeight = stripHolder.getHeight() - (showComments ? commentsHeight : 0);
    const int split = section ? (middle.size() + 1) / 2 : middle.size();   // (the centre section after the first half)
    for (int i = 0; i < middle.size(); ++i)
    {
        if (middle[i]->getParentComponent() != &stripHolder) stripHolder.addAndMakeVisible (middle[i]);
        place (*middle[i], { i * stripW + (i >= split ? sectionWidth : 0), 0, stripW, stripHeight });
    }
    if (section)
    {
        if (masterSection->getParentComponent() != &stripHolder)
            stripHolder.addAndMakeVisible (*masterSection);
        masterSection->setBounds (split * stripW, 0, sectionWidth, stripHolder.getHeight());
    }
    layOutComments (stripW, stripHeight);
    repaint();
}

void MixerPanel::setInterfaceControl (InterfaceControl* control)
{
    interfaceControl = control;
    if (control == nullptr)
        return;
    control->onChange = [this]
    {
        // Connected or gone: the preamp rows appear or go (every strip's layout); otherwise just the values
        const auto shown = interfaceControl != nullptr && interfaceControl->isConnected();
        if (shown != ChannelStrip::preampRows)
        {
            ChannelStrip::preampRows = shown;
            for (auto* s : strips) s->refresh();
            for (auto* s : extraStrips) s->refresh();
            relayoutStrips();
            if (onLayoutChanged)
                onLayoutChanged();
            return;
        }
        for (auto* s : strips) s->refresh();
        for (auto* s : extraStrips) s->refresh();
    };
}

juce::String MixerPanel::zoneOf (const juce::ValueTree& project, const juce::ValueTree& track)
{
    return model::mixerZoneOf (project, track);
}

void MixerPanel::setZone (const juce::Array<juce::ValueTree>& tracks, const juce::String& zone)
{
    undoManager.beginNewTransaction ("Mixer zone");
    for (auto t : tracks)
        t.setProperty ("mixerZone", zone, &undoManager);
}

void MixerPanel::showZonesMenu()
{
    const auto buses = project.getProperty ("mixerBusZone", "right").toString();
    juce::PopupMenu menu;
    menu.addSectionHeader ("Buses and summing channels");
    menu.addItem (1, "Left Zone", true, buses == "left");
    menu.addItem (2, "Right Zone", true, buses == "right");
    menu.addItem (3, "With the Tracks", true, buses != "left" && buses != "right");
    menu.addSeparator();
    juce::Array<juce::ValueTree> selected;
    for (const auto& id : selectedTrackIds)
        if (auto t = model::findById (project, id); t.isValid())
            selected.add (t);
    menu.addSectionHeader ("Selected channels");
    menu.addItem (4, "Move to Left Zone", ! selected.isEmpty());
    menu.addItem (5, "Move to Right Zone", ! selected.isEmpty());
    menu.addItem (6, "Move Back with the Tracks", ! selected.isEmpty());
    menu.addSeparator();
    menu.addItem (7, "Reset All Zones");
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&zonesButton), [this, selected] (int chosen)
    {
        switch (chosen)
        {
            case 1: case 2: case 3:
                undoManager.beginNewTransaction ("Mixer zones");
                project.setProperty ("mixerBusZone", chosen == 1 ? "left" : chosen == 2 ? "right" : "none", &undoManager);
                break;
            case 4: setZone (selected, "left"); break;
            case 5: setZone (selected, "right"); break;
            case 6: setZone (selected, "none"); break;
            case 7:
                undoManager.beginNewTransaction ("Reset mixer zones");
                project.removeProperty ("mixerBusZone", &undoManager);   // (buses back to the right)
                for (auto t : project)
                    if (t.hasType (ids::TRACK) && t.hasProperty ("mixerZone"))
                        t.removeProperty ("mixerZone", &undoManager);
                break;
            default: break;
        }
    });
}

void MixerPanel::layOutComments (int stripW, int top)
{
    while (commentBoxes.size() < (showComments ? strips.size() : 0))
    {
        // A comment box is only text to read: nothing turns it on (not selecting a channel, not a click, not Tab).
        // Double-click it to type; Return, Esc or clicking elsewhere ends that.
        struct CommentBox final : juce::TextEditor
        {
            CommentBox() { stopEditing(); }

            void startEditing()
            {
                editing = true;
                setReadOnly (false);
                setCaretVisible (true);
                setWantsKeyboardFocus (true);
                setMouseClickGrabsKeyboardFocus (true);
                grabKeyboardFocus();
                moveCaretToEnd();
            }
            void stopEditing()
            {
                editing = false;
                setReadOnly (true);
                setCaretVisible (false);
                setWantsKeyboardFocus (false);
                setMouseClickGrabsKeyboardFocus (false);
            }
            void mouseDown (const juce::MouseEvent& e) override        { if (editing) juce::TextEditor::mouseDown (e); }
            void mouseDrag (const juce::MouseEvent& e) override        { if (editing) juce::TextEditor::mouseDrag (e); }
            void mouseUp (const juce::MouseEvent& e) override          { if (editing) juce::TextEditor::mouseUp (e); }
            void mouseDoubleClick (const juce::MouseEvent& e) override
            {
                if (editing)
                    juce::TextEditor::mouseDoubleClick (e);
                else
                    startEditing();
            }
            void focusLost (FocusChangeType cause) override
            {
                juce::TextEditor::focusLost (cause);   // (saves)
                stopEditing();
                // Back to the window, so the app's keys (Space, X...) keep working
                juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<CommentBox> (this)]
                {
                    if (safe == nullptr || juce::Component::getCurrentlyFocusedComponent() != nullptr)
                        return;
                    for (auto* c = safe->getParentComponent(); c != nullptr; c = c->getParentComponent())
                        if (c->getWantsKeyboardFocus())
                        {
                            c->grabKeyboardFocus();
                            return;
                        }
                });
            }
            bool editing = false;
        };
        auto* box = commentBoxes.add (new CommentBox());
        box->setExplicitFocusOrder (0);
        box->setMultiLine (true, true);
        box->setReturnKeyStartsNewLine (false);
        box->setFont (juce::FontOptions (11.0f));
        box->setTextToShowWhenEmpty ("Comments", theme::dimText.withAlpha (0.6f));
        box->setColour (juce::TextEditor::backgroundColourId, theme::slotDark);
        box->setColour (juce::TextEditor::textColourId, theme::text);
        box->setColour (juce::TextEditor::outlineColourId, theme::outline);
        box->setIndents (4, 3);
        stripHolder.addAndMakeVisible (box);
    }
    while (commentBoxes.size() > (showComments ? strips.size() : 0))
        commentBoxes.removeLast();

    for (int i = 0; i < commentBoxes.size(); ++i)
    {
        auto* box = commentBoxes[i];
        auto track = strips[i]->getTrack();
        // (under its strip, wherever that is: scrolling with the tracks or in a zone)
        if (auto* parent = strips[i]->getParentComponent(); parent != nullptr && box->getParentComponent() != parent)
            parent->addAndMakeVisible (box);
        juce::ignoreUnused (top);
        const auto under = strips[i]->getBoundsInParent();
        box->setBounds (under.getX() + 1, under.getBottom() + 2, stripW - 2, commentsHeight - 4);
        if (! box->hasKeyboardFocus (true))
            box->setText (track[ids::comment].toString(), juce::dontSendNotification);
        box->setTooltip (track[ids::name].toString() + ": your notes on this track. Double-click to write; the Comments key in the header hides them.");
        auto save = [this, box, track]() mutable
        {
            if (box->getText() == track[ids::comment].toString())
                return;
            undoManager.beginNewTransaction ("Comments");
            track.setProperty (ids::comment, box->getText(), &undoManager);
        };
        box->onFocusLost = save;
        box->onReturnKey = [box, save]() mutable { save(); box->giveAwayKeyboardFocus(); };
        box->onEscapeKey = [box, track] { box->setText (track[ids::comment].toString(), juce::dontSendNotification); box->giveAwayKeyboardFocus(); };
    }
}

} // namespace riff

namespace riff
{
juce::ValueTree& ChannelStrip::insertClipboard()
{
    static juce::ValueTree copied;
    return copied;
}

void ChannelStrip::showMenuAt (const juce::String& which, juce::Component& target, int index)
{
    menuTarget = &target;
    if (which == "input") showInputMenu();
    else if (which == "output") showOutputMenu();
    else if (which == "automation") showAutomationModeMenu();
    else if (which == "send") showSendMenu (index);
    else if (which == "insert") showInsertMenu (index, target);
    else if (which == "setting" && owner.onSettingMenu) owner.onSettingMenu (track, target);
    menuTarget = nullptr;
}
}
