#include "ui/Profile.h"
#include "ui/Eco.h"
#include "ui/NemixPanel.h"
#include "ui/InsertBar.h"
#include "ui/EffectDesigns.h"
#include "MainComponent.h"
#include "ui/ToolPanel.h"
#include "engine/Wav64.h"
#include "ui/StudioPanel.h"
#include "model/StudioState.h"
#include "engine/studio/Studio.h"
#include "ui/MultiMeter.h"
#include "ui/PluginWindowKeys.h"
#include "ui/PluginHostPanel.h"
#include "ui/Skin.h"
#include "import/ProjectImport.h"
#include "engine/AraHost.h"
#include "ui/ToolIcons.h"
#include "ui/PluginPicker.h"
#include "model/Project.h"
#include "ui/Theme.h"
#include "AppInfo.h"
#include "ui/LatencyCalibrator.h"
#include "engine/BuiltInEffects.h"
#include "ui/Commands.h"
#include "ui/KeyCommands.h"
#include "ui/TrackPicker.h"
#include "ui/RoutingMenu.h"
#include "ui/ConsoleStripWindow.h"
#include "ui/AudioEditorPanel.h"
#include "engine/ConsolePlugins.h"

namespace riff
{

namespace
{
    constexpr int fullToolbarHeight = 100;    // two rows: display row, transport row
    constexpr int toolbarTopRow = 50;
    constexpr int baseHeaderWidth = 232;
    int headerWidth() { return baseHeaderWidth + (TrackHeader::showInserts ? TrackHeader::insertsWidth : 0) + (TrackHeader::showIO ? TrackHeader::ioWidth : 0); }
    constexpr int scrollBarSize = 12;
    constexpr int meterWidth = 84;
    constexpr int statusHeight = 24;
}

MainComponent::MainComponent (bool openAudioDevice)
{
    // --- Toolbar ----------------------------------------------------------------
    for (auto* b : std::initializer_list<juce::Button*> { &fileButton, &undoButton, &redoButton, &addTrackButton, &settingsButton,
                                                          &rewindButton, &backBarButton, &forwardButton, &stopButton, &returnButton, &playButton,
                                                          &recordButton, &cycleButton, &countInButton, &clickButton, &punchButton, &replaceButton, &clipStopButton, &compareButton,
                                                          &mixerButton, &editorButton, &keysButton, &generateButton, &claudeButton, &screenButton,
                                                          &inspectorButton, &libraryButton, &smartButton, &helpButton, &toolbarButton,
                                                          &listButton, &notesButton, &loopsButton, &browserButton })
    {
        b->setWantsKeyboardFocus (false); // keep Space for play/stop
        addAndMakeVisible (b);
    }

    for (auto* b : { &fileButton, &undoButton, &redoButton, &addTrackButton, &settingsButton })
        look::key (*b, look::Key::dark);

    // The keys run the same commands as the menus and shortcuts.
    auto bind = [this] (juce::Button& b, juce::CommandID id) { b.onClick = [this, id] { commandManager.invokeDirectly (id, true); }; };
    bind (rewindButton, commands::goToStart);
    bind (backBarButton, commands::rewindBar);
    bind (forwardButton, commands::forwardBar);
    bind (playButton, commands::play);
    bind (recordButton, commands::record);
    bind (cycleButton, commands::toggleCycle);
    bind (countInButton, commands::toggleCountIn);
    bind (clickButton, commands::toggleMetronome);
    bind (punchButton, commands::toggleAutopunch);
    bind (replaceButton, commands::toggleReplace);
    bind (clipStopButton, commands::toggleStopOnClip);
    clipStopButton.setTooltip ("Clip Stop: recording stops by itself if an input clips (hits 0 dB)");
    bind (compareButton, commands::compareBypass);
    compareButton.setTooltip ("Bypass all: hear the mix with every channel's preamp, channel strip, inserts and tape, and the "
                              "master's inserts, bus compressor and tape, bypassed - to compare. Click again for it all back.");
    punchButton.setTooltip ("Autopunch: record only between the punch locators (the red bar in the ruler, under the cycle)");
    replaceButton.setTooltip ("Replace: a recording replaces the parts of regions it covers");
    bind (mixerButton, commands::showMixer);
    bind (editorButton, commands::showPianoRoll);
    bind (keysButton, commands::keyCommands);
    bind (inspectorButton, commands::toggleInspector);
    bind (libraryButton, commands::showLibrary);
    bind (smartButton, commands::showSmartControls);
    bind (helpButton, commands::toggleQuickHelp);
    bind (toolbarButton, commands::toggleToolbar);
    bind (listButton, commands::eventList);
    bind (notesButton, commands::showNotepad);
    bind (loopsButton, commands::showLoopBrowser);
    bind (browserButton, commands::showBrowser);
    helpButton.setTooltip ("Quick Help: a box that explains whatever is under the mouse");
    toolbarButton.setTooltip ("Toolbar: a row of keys for the common edits");
    listButton.setTooltip ("List Editors: the selected MIDI region's events as a list");
    notesButton.setTooltip ("Notepad: notes saved with the project");
    loopsButton.setTooltip ("Loop Browser (O)");
    browserButton.setTooltip ("Browser (F): audio files on your computer");

    // Logic's Toolbar: keys for the common edits (shown with the Toolbar key or View > Show Toolbar).
    for (auto [id, name] : { std::pair { commands::splitAtPlayhead, "Split" }, std::pair { commands::joinRegions, "Join" },
                             std::pair { commands::repeatRegions, "Repeat" }, std::pair { commands::quantize, "Quantize" },
                             std::pair { commands::muteRegions, "Mute" }, std::pair { commands::loopRegions, "Loop" },
                             std::pair { commands::setLocatorsBySelection, "Set Locators" }, std::pair { commands::nudgeLeft, "Nudge <" },
                             std::pair { commands::nudgeRight, "Nudge >" }, std::pair { commands::bounceInPlace, "Bounce" },
                             std::pair { commands::freezeTracks, "Freeze" }, std::pair { commands::createTrackStack, "Track Stack" },
                             std::pair { commands::zoomToFitAll, "Zoom to Fit" } })
    {
        auto* key = functionKeys.add (new juce::TextButton (name));
        key->setWantsKeyboardFocus (false);
        for (const auto& info : commands::all())
            if (info.id == id)
                key->setTooltip (info.description);
        key->onClick = [this, cid = (juce::CommandID) id] { commandManager.invokeDirectly (cid, true); };
        addChildComponent (key);
    }

    // The bar over the tracks (as in Logic): Waveform Zoom, Zoom to Fit, and the zoom sliders.
    waveformZoomButton.setButtonText (juce::String::fromUTF8 ("\xe2\x88\xbf"));
    waveformZoomButton.setTooltip ("Waveform Zoom: draw the waveforms taller (click again for more, then back)");
    waveformZoomButton.onClick = [this] { commandManager.invokeDirectly (commands::waveformZoom, true); };
    fitVerticalButton.setButtonText (juce::String::fromUTF8 ("\xe2\x86\x95"));
    fitVerticalButton.setTooltip ("Every track fits the height of the tracks area");
    fitVerticalButton.onClick = [this] { zoomToFit (false, true); };
    fitHorizontalButton.setButtonText (juce::String::fromUTF8 ("\xe2\x86\x94"));
    fitHorizontalButton.setTooltip ("The whole song fits the width of the tracks area");
    fitHorizontalButton.onClick = [this] { zoomToFit (true, false); };
    for (auto* b : { &waveformZoomButton, &fitVerticalButton, &fitHorizontalButton })
    {
        b->setWantsKeyboardFocus (false);
        b->setClickingTogglesState (false);
        addAndMakeVisible (b);
    }
    catchButton.setTooltip ("Catch: the tracks area follows the playhead while it plays. Off, the view stays where you put it (Control-Period).");
    catchButton.setWantsKeyboardFocus (false);
    catchButton.setColour (juce::TextButton::buttonOnColourId, theme::accent);
    catchButton.onClick = [this] { commandManager.invokeDirectly (commands::toggleCatch, true); };
    addAndMakeVisible (catchButton);
    for (auto* s : { &verticalZoom, &horizontalZoom })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s->setWantsKeyboardFocus (false);
        addAndMakeVisible (s);
    }
    verticalZoom.setTooltip ("Track height (all tracks)");
    verticalZoom.setRange ((double) TimelineState::minTrackHeight, 240.0, 1.0);
    verticalZoom.onValueChange = [this]
    {
        for (int i = 0; i < model::numTracks (project); ++i)
            project.getChild (i).setProperty (ids::height, (int) verticalZoom.getValue(), nullptr);
        timeline.changed();
    };
    horizontalZoom.setTooltip ("Horizontal zoom");
    horizontalZoom.setRange (std::log (TimelineState::minPixelsPerSecond), std::log (TimelineState::maxPixelsPerSecond), 0.0);
    horizontalZoom.onValueChange = [this]
    {
        zoomHorizontally (std::exp (horizontalZoom.getValue()) / timeline.pixelsPerSecond);
    };

    quickHelpBox.setColour (juce::Label::backgroundColourId, juce::Colour (0xf0202024));
    quickHelpBox.setColour (juce::Label::outlineColourId, theme::accent.withAlpha (0.6f));
    quickHelpBox.setColour (juce::Label::textColourId, theme::text);
    quickHelpBox.setFont (juce::FontOptions (13.0f));
    quickHelpBox.setJustificationType (juce::Justification::topLeft);
    quickHelpBox.setBorderSize ({ 8, 10, 8, 10 });
    quickHelpBox.setInterceptsMouseClicks (false, false);
    addChildComponent (quickHelpBox);
    inspectorButton.setTooltip ("Inspector (I): the selected region and track, and its channel strips");
    libraryButton.setTooltip ("Library (Y): patches and sounds for the selected track");
    smartButton.setTooltip ("Smart Controls (B): the main knobs of the selected track");
    bind (generateButton, commands::generateMidi);
    bind (claudeButton, commands::showAssistant);
    bind (screenButton, commands::recordScreen);

    // Tool, Snap and Drag, as in Logic's tracks area
    // Each tool with its icon (the box shows the chosen tool's icon too).
    for (const auto tool : toolicons::all)
    {
        juce::PopupMenu::Item item (toolicons::name (tool));
        item.itemID = (int) tool + 1;
        item.image = toolicons::drawable (tool, theme::text);
        toolBox.getRootMenu()->addItem (std::move (item));
    }
    toolBox.getProperties().set ("atpToolIcons", true);
    toolBox.setSelectedId (1, juce::dontSendNotification);
    toolBox.setTooltip ("Tool (T): pointer, pencil (draws MIDI regions), eraser, scissors, glue (joins), mute, fade (drag at a region's start or end; Option-click removes), "
                        "marquee (select a stretch of time on tracks; Delete removes it, Cmd+T splits at its edges), zoom (click or drag; Option-click zooms out), "
                        "solo (hold on a region to hear its track alone from there), text (click a region to rename it)");
    toolBox.onChange = [this] { setTool ((TimelineState::Tool) (toolBox.getSelectedId() - 1)); };
    snapBox.addItemList ({ "Smart", "Bar", "Beat", "Division", "Off" }, 1);
    snapBox.setSelectedId (1, juce::dontSendNotification);
    snapBox.setTooltip ("Snap: where regions land when you move them (Smart follows the zoom). Hold Cmd to move freely.");
    snapBox.onChange = [this] { timeline.snapMode = (TimelineState::Snap) (snapBox.getSelectedId() - 1); };
    dragBox.addItemList ({ "Overlap", "No Overlap", "X-Fade", "Shuffle R", "Shuffle L" }, 1);
    dragBox.setSelectedId (1, juce::dontSendNotification);
    dragBox.setTooltip ("Drag: Overlap lets regions lie on top of each other; No Overlap shortens what they cover; "
                       "X-Fade crossfades where they overlap; Shuffle closes the gaps (to the right or the left).");
    dragBox.onChange = [this] { timeline.dragMode = (TimelineState::Drag) (dragBox.getSelectedId() - 1); };
    for (auto* box : { &toolBox, &snapBox, &dragBox })
    {
        box->setWantsKeyboardFocus (false);
        addAndMakeVisible (box);
    }
    bind (undoButton, commands::undo);
    bind (redoButton, commands::redo);
    stopButton.onClick = [this]
    {
        // Stop; pressed while stopped, go back to the start (as on a tape machine).
        if (engine.isPlaying())
            togglePlay();   // stops (and follows the stop workflow)
        else
            returnToStart();
    };

    fileButton.onClick = [this] { showFileMenu(); };
    addTrackButton.onClick = [this]
    {
        juce::PopupMenu menu;
        menu.addCommandItem (&commandManager, commands::newAudioTrack, "Audio track");
        menu.addCommandItem (&commandManager, commands::newInstrumentTrack, "Instrument track (MIDI)");
        menu.addCommandItem (&commandManager, commands::newAuxBus, "Aux bus (for sends)");
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addTrackButton));
    };
    settingsButton.onClick = [this] { showAudioMenu(); };

    fileButton.setTooltip ("New, open, save, import audio, bounce the song");
    undoButton.setTooltip ("Undo (Cmd+Z)");
    redoButton.setTooltip ("Redo (Shift+Cmd+Z)");
    rewindButton.setTooltip ("Go to beginning (Return)");
    backBarButton.setTooltip ("Back one bar (,)");
    forwardButton.setTooltip ("Forward one bar (.)");
    stopButton.setTooltip ("Stop. Press again to go to the beginning.");
    returnButton.setClickingTogglesState (false);
    returnButton.setTooltip ("Return to start: when on, stopping jumps back to where playback started (as Pro Tools and Logic can)");
    returnButton.onClick = [this] { setStopReturnsToStart (! stopReturnsToStart); };
    playButton.setTooltip ("Play / stop (Space)");
    recordButton.setTooltip ("Record on armed tracks (R). Arms the selected track if none are armed.");
    cycleButton.setTooltip ("Cycle (C). Drag in the top half of the ruler to set the range.\n"
                            "Recording with Cycle on makes a new take on every pass.");
    countInButton.setTooltip ("Count-in: one bar of click before recording (Shift+K)");
    clickButton.setTooltip ("Metronome (K)");
    mixerButton.setTooltip ("Mixer (X)");
    editorButton.setTooltip ("Piano roll for the selected MIDI region (P)");
    keysButton.setTooltip ("Key commands (Option+K)");
    screenButton.setTooltip ("Record the screen with the mix's sound (click again to stop)");
    claudeButton.setTooltip ("Claude: ask questions about your project, or tell it what to do");
    generateButton.setTooltip ("MIDI Generator: drums, bass, chords and a melody in a genre's style");
    addTrackButton.setTooltip ("New audio track, instrument track or aux bus");
    settingsButton.setTooltip ("Audio device settings, latency calibration, key commands");

    // The display in the middle of the bar
    positionLabel.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 24.0f, juce::Font::plain));
    positionLabel.setJustificationType (juce::Justification::centred);
    positionLabel.setColour (juce::Label::textColourId, theme::lcdText);
    positionLabel.setTooltip ("Bar, beat, 16th");
    positionLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (positionLabel);

    clockLabel.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 24.0f, juce::Font::plain));
    clockLabel.setJustificationType (juce::Justification::centred);
    clockLabel.setColour (juce::Label::textColourId, theme::lcdText);
    clockLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (clockLabel);

    tempoLabel.setEditable (false, true, false);
    tempoLabel.setJustificationType (juce::Justification::centred);
    tempoLabel.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 24.0f, juce::Font::plain));
    tempoLabel.setColour (juce::Label::textColourId, theme::lcdText);
    tempoLabel.setTooltip ("Drag up or down to change the tempo (Shift: in tenths); double-click to type it; right-click to detect it from a region, or tap it");
    tempoLabel.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    tempoLabel.addMouseListener (this, false);   // (its right-click: the tempo menu)
    tempoLabel.onTextChange = [this]
    {
        const auto bpm = tempoLabel.getText().getDoubleValue();
        if (bpm >= 20.0 && bpm <= 400.0)
        {
            undoManager.beginNewTransaction ("Tempo");
            model::setTempo (project, bpm, &undoManager);   // MIDI, markers and the cycle stay on their bars
        }
        refreshProjectControls();
    };
    addAndMakeVisible (tempoLabel);

    signatureLabel.setJustificationType (juce::Justification::centred);
    signatureLabel.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 17.0f, juce::Font::plain));
    signatureLabel.setColour (juce::Label::textColourId, theme::lcdText);
    signatureLabel.setTooltip ("Time signature and key. Click to change them.");
    signatureLabel.addMouseListener (this, false);
    addAndMakeVisible (signatureLabel);

    tempoCaption.setColour (juce::Label::textColourId, theme::lcdDim);
    tempoCaption.setFont (juce::FontOptions (10.0f));
    tempoCaption.setJustificationType (juce::Justification::centred);
    tempoCaption.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (tempoCaption);

    masterCaption.setColour (juce::Label::textColourId, theme::dimText);
    masterCaption.setFont (juce::FontOptions (12.0f));
    masterCaption.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (masterCaption);

    masterSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    masterSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    masterSlider.setRange (0.0, 1.0, 0.001);
    masterSlider.setScrollWheelEnabled (false);
    masterSlider.setTooltip ("Master volume");
    masterSlider.onDragStart = [this] { undoManager.beginNewTransaction ("Master volume"); };
    masterSlider.onValueChange = [this] { project.setProperty (ids::masterGain, masterSlider.getValue(), &undoManager); };
    addAndMakeVisible (masterSlider);

    statusLabel.setFont (juce::FontOptions (12.0f));
    statusLabel.setColour (juce::Label::textColourId, theme::dimText);
    addAndMakeVisible (statusLabel);

    // --- Body -------------------------------------------------------------------
    addAndMakeVisible (headers);
    addAndMakeVisible (canvas);
    addAndMakeVisible (hScroll);
    addAndMakeVisible (vScroll);
    addAndMakeVisible (inputMeter);
    addAndMakeVisible (outputMeter);
    addAndMakeVisible (performanceMeter);
    performanceMeter.onClick = [this] { showPerformanceWindow(); };
    outputMeter.usePhotoLeds (true);   // the main output: the photo's blue LEDs (Studio White)
    for (auto* m : { &inputMeter, &outputMeter })
    {
        m->setTooltip ("Input and output levels. Click to clear the peaks; right-click for peak hold, how fast they fall, or to hide them.");
        m->addToMenu = [this] (juce::PopupMenu& menu)
        {
            menu.addCommandItem (&commandManager, commands::toggleMeters, "Show Input and Output Meters");
        };
    }

    hScroll.addListener (this);
    vScroll.addListener (this);
    hScroll.setAutoHide (false);
    vScroll.setAutoHide (false);

    // The wheel over the headers scrolls the tracks too.
    headers.onWheel = [this] (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
    {
        canvas.mouseWheelMove (e.getEventRelativeTo (&canvas), w);
    };
    canvas.onViewChanged = [this] { updateScrollBars(); };
    canvas.onOpenPianoRoll = [this] (juce::ValueTree region) { openPianoRoll (region); };
    canvas.onSplit = [this] { splitAtPlayhead(); };
    mixer.onLayoutChanged = [this] { inspector.resized(); };
    mixer.setInterfaceControl (&interfaceControl);
    if (openAudioDevice)
        interfaceControl.start();   // (looks for the interface's control service; quietly, again every few seconds, if it isn't there)
    inspector.onTrackMenu = [this] (juce::ValueTree t, juce::Component& target) { showInspectorTrackMenu (t, target); };
    inspector.onNewTrack = [this] (int kind) { commandManager.invokeDirectly (kind == 0 ? commands::newAudioTrack : commands::newInstrumentTrack, false); };

    // Logic's local menu bar over the track headers.
    {
        int which = 0;
        for (auto* b : { &localEditButton, &localFunctionsButton, &localViewButton })
        {
            b->setButtonText (b->getButtonText() + juce::String::fromUTF8 (" \xe2\x96\xbe"));
            b->setWantsKeyboardFocus (false);
            b->setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
            b->setColour (juce::TextButton::textColourOffId, theme::text);
            b->setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
            b->onClick = [this, b, which] { showLocalMenu (which, *b); };
            addAndMakeVisible (b);
            ++which;
        }
    }
    canvas.commandManager = &commandManager;
    canvas.onEmptyAreaMenu = [this] { showToolMenu (true); };
    canvas.onOpenProject = [this] (const juce::File& f) { confirmDiscardChanges ([this, f] { openImportedProject (f); }); };
    canvas.onDetectTempo = [this] (juce::ValueTree region) { detectTempo (region); };
    canvas.onStretch = [this] (juce::Array<juce::ValueTree> regions, double factor, bool fromStart, juce::String mode) { stretchRegions (regions, factor, fromStart, mode); };
    canvas.addExtensionItems = [this] (juce::PopupMenu& menu, juce::Array<juce::ValueTree> regions) { addExtensionItems (menu, regions); };
    canvas.onDelete = [this] { deleteSelection(); };
    canvas.onRepeat = [this] { repeatSelectedRegions(); };
    canvas.onJoin = [this] { joinSelectedRegions(); };
    canvas.onMuteRegions = [this] { muteSelectedRegions(); };
    pianoRoll.onClose = [this] { closePianoRoll(); };
    addChildComponent (pianoRoll);
    headers.instrumentMenu = [this] (juce::ValueTree track, juce::Component& target) { showInstrumentMenu (track, target); };

    // Instruments
    rack.onInstrumentReady = [this] { player.requestRebuild(); };
    rack.onLoadError = [this] (const juce::String& trackName, const juce::String& error)
    {
        showError ("Plugin problem on \"" + trackName + "\"", error);
    };
    rack.onPluginReplaced = [this] (const juce::String& trackId) { editorWindows.erase (trackId); };

    // Effects and the mixer
    // ARA (Melodyne, VocAlign, RX...): plugins read the regions' files; they can start, stop and move the song.
    effectRack.setAudioFormats (&engine.getFormatManager());
    effectRack.onAraReady = [this]
    {
        player.requestRebuild();   // the track's regions now play through the plugin
        statusLabel.setText ("ARA plugin connected: it plays this track's regions now (edits are saved with the project).", juce::dontSendNotification);
    };
    effectRack.onAraPlaybackRequest = [this] (bool start)
    {
        if (start != engine.isPlaying())
            commandManager.invokeDirectly (commands::play, false);
    };
    effectRack.onAraPositionRequest = [this] (double seconds) { engine.setPlayheadSeconds (juce::jmax (0.0, seconds)); };

    effectRack.onEffectReady = [this]
    {
        player.requestRebuild();
        mixer.getConsolePanel().refresh();   // a bus compressor plugin may have just loaded
        mixer.pluginsChanged();              // ...or a channel strip plugin
    };

    // Console mode: the user's own bus compressor plugin on the master.
    {
        auto& console = mixer.getConsolePanel();
        console.onLoadPlugin = [this] (const juce::PluginDescription& d)
        {
            if (auto xml = d.createXml())
            {
                undoManager.beginNewTransaction ("Master Bus Compressor plugin");
                model::setBusCompPlugin (project, xml->toString (juce::XmlElement::TextFormat().singleLine()), &undoManager);
            }
        };
        console.onRemovePlugin = [this]
        {
            undoManager.beginNewTransaction ("Remove Master Bus Compressor plugin");
            for (const auto& insert : model::insertsOf (model::findChain (project, model::busCompOwner)))
                model::removeInsert (insert, &undoManager);
        };
        console.onOpenPluginWindow = [this] (juce::ValueTree insert) { openInsertWindow (insert); };

        // The plain Master Bus Compressor: built-in or a plugin, like the channel strips.
        auto& busCompPanel = mixer.getBusCompPanel();
        busCompPanel.onChoose = [this] (juce::Component& target) { showBusCompChooser (target); };
        console.onChooseAny = [this] (juce::Component& target) { showBusCompChooser (target); };
        busCompPanel.onOpenPlugin = [this]
        {
            if (const auto insert = model::busCompPlugin (project); insert.isValid())
                openInsertWindow (insert);
        };

        // ...and on every track: the console chosen in the mixer's header.
        mixer.allPluginTypes = [this] { return visiblePluginTypes(); };
        mixer.onChooseConsole = [this] (const juce::PluginDescription* d)
        {
            juce::String xml;
            if (d != nullptr)
                if (auto e = d->createXml())
                    xml = e->toString (juce::XmlElement::TextFormat().singleLine());

            undoManager.beginNewTransaction (d != nullptr ? "Console: " + d->name : juce::String ("Console: built-in"));
            model::setConsolePlugin (project, xml, &undoManager);
        };
    }
    effectRack.onLoadError = [this] (const juce::String& error) { showError ("Plugin problem", error); };
    // Presets in the plug-in windows: the running plug-in's state in, a preset's state out
    InsertBar::captureState = [this] (const juce::ValueTree& insert) { return effectRack.captureState (insert[ids::id].toString()); };
    InsertBar::applyState = [this] (const juce::ValueTree& insert, const juce::String& state) { effectRack.applyState (insert[ids::id].toString(), state); };
    effectRack.onEffectReplaced = [this] (const juce::String& insertId) { editorWindows.erase (insertId); };
    mixer.onOpenInsert = [this] (juce::ValueTree insert) { openInsertWindow (insert); };
    setUpConsoleHost();
    mixer.onOpenInputFx = [this] (juce::ValueTree track) { openInputFx (track); };
    mixer.inputFxRoundTrip = [this] (juce::ValueTree track) { return InputFxPanel::roundTripMs (consoleHost, project, track); };
    mixer.onOpenConsoleView = [this] { openConsoleView(); };
    mixer.onOpenAnalogConsole = [this] { openAnalogConsole(); };
    mixer.onBounce = [this] { exportSong(); };
    mixer.onCopyInsertToSelected = [this] (juce::ValueTree insert) { copyInsertToSelected (insert); };
    mixer.onStorePluginStates = [this] { effectRack.storePluginStates (model::mixerOf (project)); };
    mixer.onMoveInsert = [this] (juce::ValueTree insert, const juce::String& toOwner, int slot, bool copy)
    {
        effectRack.storePluginStates (model::mixerOf (project));   // (a copy takes its settings as they are now)
        undoManager.beginNewTransaction (copy ? "Copy Plugin" : "Move Plugin");
        model::moveInsert (project, insert, toOwner, slot, copy, &undoManager);
    };
    mixer.onOpenMultiMeter = [this] { showMultiMeter(); };
    mixer.onAutomix = [this] { showAutomix(); };
    HeaderInserts::chooseEffect = [this] (const juce::String& owner, int slot, juce::ValueTree existing, juce::Component& target)
    {
        showEffectMenu (owner, slot, existing, target);
    };
    HeaderInserts::openInsert = [this] (juce::ValueTree insert) { openInsertWindow (insert); };
    HeaderInserts::copyToSelected = [this] (juce::ValueTree insert) { copyInsertToSelected (insert); };
    HeaderInserts::moveInsert = [this] (juce::ValueTree insert, const juce::String& toOwner, int slot, bool copy)
    {
        if (mixer.onMoveInsert)
            mixer.onMoveInsert (insert, toOwner, slot, copy);
    };
    mixer.onChooseEffect = [this] (const juce::String& owner, int slot, juce::ValueTree existing, juce::Component& target)
    {
        showEffectMenu (owner, slot, existing, target);
    };
    mixer.onClose = [this] { closeMixer(); };
    mixer.onSelectTrack = [this] (const juce::String& id, juce::ModifierKeys mods) { selectTrackFromMixer (id, mods); };
    addChildComponent (mixer);
    addChildComponent (inspector);
    mixer.inputNames = [this] { return headers.inputNames ? headers.inputNames() : juce::StringArray(); };
    mixer.onInstrumentMenu = [this] (juce::ValueTree track, juce::Component& target) { showInstrumentMenu (track, target); };
    mixer.outputNamesOf = [this] (const juce::ValueTree& track) { return rack.outputNamesOf (track[ids::id].toString()); };
    mixer.onOutputsMenu = [this] (juce::ValueTree track, juce::Component& target) { showOutputsMenu (track, target); };
    mixer.onSettingMenu = [this] (juce::ValueTree track, juce::Component& target) { showChannelSettingMenu (track, target); };
    headers.inputNames = [this]
    {
        // Your own names for the inputs (I/O Labels), where you gave one.
        auto names = engine.getActiveInputChannelNames();
        const auto labels = juce::StringArray::fromLines (appProperties.getUserSettings()->getValue ("inputLabels"));
        for (int i = 0; i < names.size() && i < labels.size(); ++i)
            if (labels[i].trim().isNotEmpty())
                names.set (i, labels[i].trim());
        return names;
    };
    waveforms.onChange = [this] { canvas.repaint(); };

    timeline.addChangeListener (this);

    addChildComponent (paneDivider);
    paneDivider.onStart = [this] { paneHeightAtDragStart = editorInPane() ? paneEditor().getHeight() : mixer.getHeight(); };
    paneDivider.onDrag = [this] (int dy)
    {
        (editorInPane() ? editorPaneHeight : mixerPaneHeight) = juce::jmax (150, paneHeightAtDragStart - dy);
        resized();
    };
    paneDivider.onReset = [this] { (editorInPane() ? editorPaneHeight : mixerPaneHeight) = 0; resized(); };
    fileCache.addChangeListener (this);
    undoManager.addChangeListener (this);
    engine.getDeviceManager().addChangeListener (this);

    // --- Settings ---------------------------------------------------------------
    juce::PropertiesFile::Options settingsOptions;
    settingsOptions.applicationName = app::name;
    settingsOptions.filenameSuffix = "settings";
    settingsOptions.osxLibrarySubFolder = "Application Support";
    // Settings saved by the app before it was renamed come along once.
    {
        auto oldOptions = settingsOptions;
        oldOptions.applicationName = "Riff";
        const auto oldFile = oldOptions.getDefaultFile();
        const auto newFile = settingsOptions.getDefaultFile();
        if (! newFile.exists() && oldFile.existsAsFile())
        {
            newFile.getParentDirectory().createDirectory();
            oldFile.copyFileTo (newFile);
        }
    }

    appProperties.setStorageParameters (settingsOptions);
    recordingOffsetMs = appProperties.getUserSettings()->getDoubleValue ("recordingOffsetMs", 0.0);
    autosaveMinutes = appProperties.getUserSettings()->getIntValue ("autosaveMinutes", 2);
    engine.setRecordBitDepth (appProperties.getUserSettings()->getIntValue ("recordBitDepth", 24));

    engine.setStopOnClip (appProperties.getUserSettings()->getBoolValue ("stopOnClip", false));
    LevelMeter::ballistics().holdTicks = appProperties.getUserSettings()->getIntValue ("meterHoldTicks", 60);
    LevelMeter::ballistics().release = (float) appProperties.getUserSettings()->getDoubleValue ("meterRelease", 0.85);
    LevelMeter::onBallisticsChanged = [this]
    {
        appProperties.getUserSettings()->setValue ("meterHoldTicks", LevelMeter::ballistics().holdTicks);
        appProperties.getUserSettings()->setValue ("meterRelease", (double) LevelMeter::ballistics().release);
    };
   #if RIFF_GPU_DRAWING
    setGpuDrawing (appProperties.getUserSettings()->getBoolValue ("gpuDrawing", true));
    // (the meters and playhead as Core Animation layers: off - the app's own drawing runs smoothly now, and the
    // layers showed upside down on some Macs)
    riff::layers::setEnabled (false);
    inputMeter.useNativeLayers (true);    // (the editor's tall in/out meters too: layers, nothing drawn again)
    outputMeter.useNativeLayers (true);
   #endif
    engine.setSuspendWhenSilent (appProperties.getUserSettings()->getBoolValue ("suspendPlugins", true));
    eco::mode = juce::jlimit (0, 2, appProperties.getUserSettings()->getIntValue ("ecoMode", 0));
    eco::batteryNow = eco::runningOnBattery();
    timeline.catchPlayhead = appProperties.getUserSettings()->getBoolValue ("catchPlayhead", true);
    catchButton.setClickingTogglesState (false);
    catchButton.setToggleState (timeline.catchPlayhead, juce::dontSendNotification);
    clipStopButton.setToggleState (engine.getStopOnClip(), juce::dontSendNotification);
    recentProjects.setMaxNumberOfItems (12);
    recentProjects.restoreFromString (appProperties.getUserSettings()->getValue ("recentProjects"));

    // The list of plugins found by earlier scans.
    if (auto xml = appProperties.getUserSettings()->getXmlValue ("knownPlugins"))
        rack.getKnownPlugins().recreateFromXml (*xml);

    mixer.getConsolePanel().setCandidates (console::findBusCompressors (visiblePluginTypes()));
    mixer.setStripCandidates (console::findChannelStrips (visiblePluginTypes()));
    rack.getKnownPlugins().addChangeListener (this);   // a new scan may find one

    // --- Menus and key commands -------------------------------------------------
    keyPreset = appProperties.getUserSettings()->getValue ("keyPreset", commands::presetNames()[0]);
    if (! commands::presetNames().contains (keyPreset))
        keyPreset = commands::presetNames()[0];
    stopReturnsToStart = appProperties.getUserSettings()->getBoolValue ("stopReturnsToStart", commands::stopReturnsToStart (keyPreset));
    EditorWindow::pinByDefault = appProperties.getUserSettings()->getBoolValue ("pinPluginWindows", true);
    returnButton.setToggleState (stopReturnsToStart, juce::dontSendNotification);

    commandManager.registerAllCommandsForTarget (this);
    commandManager.setFirstCommandTarget (this);

    if (auto xml = appProperties.getUserSettings()->getXmlValue ("keyMappings"))
        commandManager.getKeyMappings()->restoreFromXml (*xml);

    addKeyListener (commandManager.getKeyMappings());
    EditorWindow::appKeys = commandManager.getKeyMappings();
   #if JUCE_MAC
    // The space bar in plugin windows, even when the plugin's own view has the keyboard
    watchPluginWindowKeys ([safe = juce::Component::SafePointer<MainComponent> (this)] (void* view, bool typing)
    {
        if (safe == nullptr || typing || dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr)
            return false;
        for (int i = 0; i < juce::ComponentPeer::getNumPeers(); ++i)
            if (auto* peer = juce::ComponentPeer::getPeer (i); peer != nullptr && peer->getNativeHandle() == view)
            {
                if (dynamic_cast<EditorWindow*> (&peer->getComponent()) == nullptr)
                    return false;   // (the main window: its own keys)
                safe->commandManager.invokeDirectly (commands::play, true);
                return true;
            }
        return false;
    });
   #endif
    commandManager.getKeyMappings()->addChangeListener (this);
    setApplicationCommandManagerToWatch (&commandManager);

   #if JUCE_MAC
    {
        juce::PopupMenu appMenu;
        appMenu.addCommandItem (&commandManager, commands::audioSettings, "Settings...");
        appMenu.addCommandItem (&commandManager, commands::keyCommands);
        juce::MenuBarModel::setMacMainMenu (this, &appMenu);
    }
   #endif

    // --- Start ------------------------------------------------------------------
    if (openAudioDevice)
    {
        // Combined interfaces are made again before the device opens, so it can be chosen.
        aggregateSetup = aggregate::Setup::fromString (appProperties.getUserSettings()->getValue ("combinedInterfaces"));
        juce::String combineError;
        if (aggregateSetup.isActive())
            combineError = aggregate::create (aggregateSetup);

        const auto saved = appProperties.getUserSettings()->getXmlValue ("audioDevice");
        engine.setProcessAhead (processBufferChunk (appProperties.getUserSettings()->getIntValue ("processBufferRange", 2)));
        startupError = engine.initialise (saved.get());
        updateInputLabels();

        if (combineError.isNotEmpty() && startupError.isEmpty())
            startupError = "Your interfaces couldn't be combined: " + combineError
                           + "\n\nUsing one interface for now. Plug the other in and choose Combine Audio Interfaces again.";
    }
    else
        engine.prepare (48000.0, 512);
    setProject (model::createProject(), {});
    statusLabel.setText (deviceStatusText(), juce::dontSendNotification);
    createAssistant();
    if (appProperties.getUserSettings()->getBoolValue ("inspector", true))
        toggleInspector();
    {
        auto* settings = appProperties.getUserSettings();
        showControlBar = settings->getBoolValue ("viewControlBar", true);
        showToolbarRow = settings->getBoolValue ("viewFunctionToolbar", false);
        showStatusBar = settings->getBoolValue ("viewStatusBar", true);
        showToolPanel = settings->getBoolValue ("viewToolPanel", true);
        showMeters = settings->getBoolValue ("viewMeters", true);
        showTrackHeaders = settings->getBoolValue ("viewTrackHeaders", true);
        TrackHeader::showInserts = settings->getBoolValue ("viewHeaderInserts", false);
        TrackHeader::showIO = settings->getBoolValue ("viewHeaderIO", false);
        mixer.setShowComments (settings->getBoolValue ("mixerCommentsShown", false));
        mixer.onCommentsToggled = [this] (bool shown)
        {
            appProperties.getUserSettings()->setValue ("mixerCommentsShown", shown);
            commandManager.commandStatusChanged();
        };
        applyPanelVisibility();
    }
    screenRecorder = ScreenRecorder::create();

    setWantsKeyboardFocus (true);
    juce::Desktop::getInstance().addFocusChangeListener (this);
    setSize (1440, 920);
    automation.makeCurrent();
    routing::toggleFreeze = [this] (juce::ValueTree track) { toggleFreeze (track); };
    routing::openGroupSettings = [this] { showGroupSettings(); };
    routing::hardwareOutputNames = [this]
    {
        auto* device = engine.getDeviceManager().getCurrentAudioDevice();
        return device != nullptr ? device->getOutputChannelNames() : juce::StringArray();
    };
    routing::enableHardwareOutputs = [this] (int upTo) { enableHardwareOutputs (upTo); };

    // A knob turned in a plugin's own window: written as automation in Touch, Latch or Write.
    effectRack.onPluginParameter = [this] (const juce::String& insertId, int index, float value, int phase)
    {
        juce::ValueTree insert;
        for (const auto& chain : model::mixerOf (project))
            if (chain.hasType (ids::CHAIN))
                if (auto i = chain.getChildWithProperty (ids::id, insertId); i.isValid())
                    insert = i;
        if (! insert.isValid())
            return;
        const auto owner = insert.getParent()[ids::owner].toString();
        const auto param = model::insertParam (insertId, "#" + juce::String (index));
        if (value < 0.0f)
            if (auto* plugin = effectRack.getPlugin (insertId); plugin != nullptr && juce::isPositiveAndBelow (index, plugin->getParameters().size()))
                value = plugin->getParameters()[index]->getValue();

        // As in Logic: the track shows the lane of the knob you just touched (named after it), only while it's
        // writing automation (Touch, Latch or Write). In Read or Off, touching a plugin (or a plugin moving its own
        // controls) leaves the arrange alone.
        if (phase == 0)
            if (auto track = model::findById (project, owner); track.isValid() && track.hasType (ids::TRACK)
                && juce::StringArray { "touch", "latch", "write" }.contains (track.getProperty (ids::automationMode, "read").toString()))
            {
                if (auto* plugin = effectRack.getPlugin (insertId); plugin != nullptr && juce::isPositiveAndBelow (index, plugin->getParameters().size()))
                    model::laneFor (project, owner, param, true).setProperty (ids::name, plugin->getParameters()[index]->getName (40), nullptr);
                track.setProperty (ids::automationParam, param, nullptr);
                track.setProperty (ids::showAutomation, true, nullptr);
            }

        if (phase == 0)      automation.begin (owner, param, value);
        else if (phase == 1) automation.move (owner, param, value);
        else                 automation.end (owner, param);
    };
    canvas.onOpenAudioEditor = [this] (juce::ValueTree region)
    {
        // In the editor pane under the tracks, as Logic's Audio Track Editor (Option: in a window of its own)
        if (! juce::ModifierKeys::getCurrentModifiers().isAltDown())
        {
            openAudioEditor (region);
            return;
        }
        const auto id = "audio:" + region[ids::id].toString();
        if (auto it = editorWindows.find (id); it != editorWindows.end())
        {
            it->second->toFront (true);
            return;
        }
        auto closer = [this, id]
        {
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this), id]
            {
                if (safe != nullptr)
                    safe->editorWindows.erase (id);
            });
        };
        editorWindows[id] = std::make_unique<EditorWindow> (region[ids::name].toString() + ": Audio File Editor",
                                                            new AudioEditorPanel (region, undoManager, engine.getFormatManager(),
                                                                                  recordingFolder().getChildFile ("Edits")),
                                                            true, closer);
    };
    routing::learnController = [this] (juce::ValueTree track, juce::String param)
    {
        learningTrack = track;
        learningParam = param;
        statusLabel.setText ("MIDI Learn: move a knob, fader or button on your controller for " + track[ids::name].toString()
                                 + " " + param + ".", juce::dontSendNotification);
    };
    mixer.onOpenStripWindow = [this] (juce::ValueTree track)
    {
        const auto id = "strip-window:" + track[ids::id].toString();
        if (auto it = editorWindows.find (id); it != editorWindows.end())
        {
            it->second->toFront (true);
            return;
        }
        auto closer = [this, id]
        {
            engine.setAnalyzerSlot (-1);
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this), id]
            {
                if (safe != nullptr)
                    safe->editorWindows.erase (id);
            });
        };
        // The analyzer listens to this track (after its EQ).
        engine.setAnalyzerSlot (player.slotOf (track[ids::id].toString()));
        float discard[4096];
        while (engine.readAnalyzer (discard, 4096) > 0) {}
        auto* stripWindow = new ConsoleStripWindow (track, undoManager,
                                                                                    [this] (float* dest, int max) { return engine.readAnalyzer (dest, max); },
                                                                                    [this] { return engine.getSampleRate(); },
                                                                                    [this, slot = player.slotOf (track[ids::id].toString())]
                                                                                    {
                                                                                        const auto [in, out] = engine.takeStripLevels (slot);
                                                                                        return std::array<float, 5> { in, out, engine.getConsoleGainReduction (slot),
                                                                                                                      engine.getConsoleDeEssReduction (slot),
                                                                                                                      engine.getConsoleGateReduction (slot) };
                                                                                    });
        // The 48V key: the interface's phantom power for the track's input (its preamp, through the maker's control app)
        const auto preampsOf = [track]
        {
            juce::Array<int> channels;
            if (! track.isValid() || model::isBusTrack (track) || model::isInstrumentTrack (track) || track[ids::inputTrack].toString().isNotEmpty())
                return channels;
            const int first = (int) track.getProperty (ids::input, 0) + 1;
            channels.add (first);
            if ((bool) track.getProperty (ids::inputStereo, false))
                channels.add (first + 1);
            return channels;
        };
        stripWindow->interfacePhantom = [this, preampsOf]() -> std::optional<bool>
        {
            const auto channels = preampsOf();
            if (! interfaceControl.isConnected() || channels.isEmpty())
                return std::nullopt;
            const auto p = interfaceControl.preamp (channels.getFirst());
            return p.present ? std::optional<bool> (p.phantom) : std::nullopt;
        };
        stripWindow->setInterfacePhantom = [this, preampsOf] (bool on)
        {
            for (const auto c : preampsOf())
                interfaceControl.setPhantom (c, on);
        };
        // The track's own MultiMeter under the EQ (the engine taps this track's sound for it)
        {
            const auto slot = player.slotOf (track[ids::id].toString());
            engine.setStripTapSlot (slot);
            stripWindow->setMeter (std::make_unique<MultiMeterPanel> (engine, [this, slot] (float* l, float* r, int max)
            {
                // (the last strip window brought up meters its track; another one's meter waits)
                return engine.getStripTapSlot() == slot ? engine.readStripTap (l, r, max) : 0;
            }));
            stripWindow->setSize (stripWindow->getWidth(), stripWindow->preferredHeight());
        }
        editorWindows[id] = makePinnedWindow (track[ids::name].toString() + ": Channel Strip", stripWindow, true, closer, "pinStripWindow");
        if (auto* window = editorWindows[id].get())
        {
            window->setResizeLimits (800, 300, 4000, 3000);
            stripWindow->onPreferredHeightChanged = [stripWindow, window]
            {
                window->setSize (window->getWidth(), window->getHeight() - stripWindow->getHeight() + stripWindow->preferredHeight());
            };
        }
    };
    routing::createStack = [this] (bool summing) { createStackFromSelection (summing); };
    TrackHeader::pluginParameterNames = [this] (const juce::String& insertId)
    {
        juce::StringArray names;
        if (auto* plugin = effectRack.getPlugin (insertId))
            for (auto* p : plugin->getParameters())
                names.add (p->getName (40));
        return names;
    };
    startTimerHz (30);
    screenFrames = std::make_unique<juce::VBlankAttachment> (this, [this] { screenFrame(); });

    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ArrangeCanvas> (&canvas)]
    {
        if (safe != nullptr)
            safe->grabKeyboardFocus();
    });

    updateAreaLooks();
    moveToolbarIntoLayer();

    if (startupError.isNotEmpty())
        showError ("Audio device problem", startupError);
    else if (openAudioDevice)
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)]
        {
            if (safe == nullptr)
                return;

            // Settings: open the last project at startup.
            if (safe->appProperties.getUserSettings()->getBoolValue ("openLastProject", false))
            {
                const juce::File last (safe->appProperties.getUserSettings()->getValue ("lastProject"));
                juce::String error;
                if (last.existsAsFile())
                    if (auto loaded = model::load (last, error); loaded.isValid())
                    {
                        loaded.setProperty (ids::name, last.getFileNameWithoutExtension(), nullptr);
                        safe->setProject (loaded, last);
                    }
            }
            safe->offerRecovery();
        });
}

void MainComponent::moveToolbarIntoLayer()
{
    // Everything on the control bar and the Toolbar row moves into the toolbar layer (same coordinates)
    resized();
    juce::Array<juce::Component*> controls { &fileButton, &undoButton, &redoButton, &addTrackButton, &settingsButton,
                                             &masterSlider, &masterCaption, &performanceMeter,
                                             &positionLabel, &clockLabel, &tempoLabel, &tempoCaption, &signatureLabel };
    for (auto* key : functionKeys)
        controls.add (key);
    const auto barBottom = barHeight();
    for (auto* child : getChildren())
        if (child != &toolbarLayer && child->isVisible() && ! child->getBounds().isEmpty() && child->getBottom() <= barBottom)
            controls.addIfNotAlreadyThere (child);
    for (auto* c : controls)
    {
        const auto visible = c->isVisible();
        toolbarLayer.addChildComponent (c);
        c->setVisible (visible);
    }
    addAndMakeVisible (toolbarLayer);
    toolbarLayer.toFront (false);
    recolourArea (toolbarLayer, theme::Area::toolbar);
    resized();
}

void MainComponent::globalFocusChanged (juce::Component* focused)
{
    if (focused != nullptr)
        return;
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safe == nullptr || juce::Component::getCurrentlyFocusedComponent() != nullptr || ! safe->isShowing())
            return;
        if (auto* peer = safe->getPeer(); peer != nullptr && peer->isFocused())
            safe->grabKeyboardFocus();
    });
}

MainComponent::~MainComponent()
{
   #if RIFF_GPU_DRAWING
    if (openGL != nullptr)
        openGL->detach();
   #endif
    juce::Desktop::getInstance().removeFocusChangeListener (this);
    toolbarLayer.setLookAndFeel (nullptr);
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif
    keyCommandsWindow.reset();
    if (mixerWindow != nullptr)
        mixerWindow->clearContentComponent();
    if (editorWindow != nullptr)
        editorWindow->clearContentComponent();
    mixerWindow.reset();
    editorWindow.reset();
    generatorWindow.reset();
    assistantSettingsWindow.reset();
    screenRecordWindow.reset();
    combineWindow.reset();
    engine.setScreenAudioTap (nullptr);
    screenRecorder.reset();
    if (mixMeasureJob != nullptr)
        mixMeasureJob->stopThread (10000);
    assistantPanel.reset();
    assistant.reset();
    assistantTools.reset();
    assistantTransport.reset();
   #if JUCE_MAC
    stopWatchingPluginWindowKeys();
   #endif
    EditorWindow::appKeys = nullptr;
    LevelMeter::onBallisticsChanged = nullptr;
    commandManager.getKeyMappings()->removeChangeListener (this);
    removeKeyListener (commandManager.getKeyMappings());

    closeConsoleWindows();
    editorWindows.clear();
    scannerWindow.reset();

    // Stop the audio and drop the playback graph first, so plugins are released
    // while the plugin host that loaded them still exists.
    engine.getDeviceManager().closeAudioDevice();
    engine.setGraph (std::make_unique<PlaybackGraph>());

    if (auto xml = rack.getKnownPlugins().createXml())
        appProperties.getUserSettings()->setValue ("knownPlugins", xml.get());
    appProperties.saveIfNeeded();

    stopTimer();
    engine.stop();
    engine.getDeviceManager().removeChangeListener (this);
    rack.getKnownPlugins().removeChangeListener (this);
    fileCache.removeChangeListener (this);
    undoManager.removeChangeListener (this);
    timeline.removeChangeListener (this);
    project.removeListener (this);
}

//==============================================================================
// Layout
//==============================================================================
int MainComponent::barHeight() const
{
    return showControlBar ? fullToolbarHeight : 0;
}

void MainComponent::setPanelShown (const juce::String& key, bool& flag, bool shown)
{
    flag = shown;
    appProperties.getUserSettings()->setValue (key, shown);
    applyPanelVisibility();
}

void MainComponent::applyPanelVisibility()
{
    // The control bar's two rows
    for (auto* c : std::initializer_list<juce::Component*> { &fileButton, &undoButton, &redoButton, &addTrackButton, &settingsButton,
                                                            &masterSlider, &masterCaption, &performanceMeter, &positionLabel, &clockLabel, &tempoLabel,
                                                            &tempoCaption, &signatureLabel })
        c->setVisible (showControlBar);
    for (auto* c : std::initializer_list<juce::Component*> { &rewindButton, &backBarButton, &forwardButton, &stopButton, &returnButton, &playButton,
                                                            &recordButton, &cycleButton, &countInButton, &clickButton, &punchButton,
                                                            &replaceButton, &clipStopButton, &compareButton, &mixerButton, &editorButton, &keysButton, &generateButton,
                                                            &claudeButton, &screenButton, &inspectorButton, &libraryButton, &smartButton,
                                                            &helpButton, &toolbarButton, &listButton, &notesButton, &loopsButton, &browserButton })
        c->setVisible (showControlBar);
    statusLabel.setVisible (showStatusBar);
    inputMeter.setVisible (showMeters);
    outputMeter.setVisible (showMeters);
    headers.setVisible (showTrackHeaders);
    resized();
    repaint();
    commandManager.commandStatusChanged();
}

juce::Rectangle<int> MainComponent::lcdBounds() const
{
    return juce::Rectangle<int> (lcdWidth, 42).withCentre ({ getWidth() / 2, toolbarTopRow / 2 + 1 });
}

void MainComponent::setCompare (bool on)
{
    engine.setCompare (on);
    compareButton.setToggleState (on, juce::dontSendNotification);
    statusLabel.setText (on ? "BYPASS ALL: every channel's and the master's processing is bypassed (click Bypass again for it back)"
                            : "Bypass all off: the mix as it is", juce::dontSendNotification);
    commandManager.commandStatusChanged();
    if (toolbarLayer.isShowing())
        toolbarLayer.repaint();
}

void MainComponent::paint (juce::Graphics& g)
{
    RIFF_PROFILE ("Window background");
    g.fillAll (theme::background);

    // The bar over the tracks
    if (! tracksBarArea.isEmpty())
    {
        auto area = tracksBarArea;
        g.setColour (theme::toolbarDark);
        g.fillRect (area);
        g.setColour (juce::Colours::black);
        g.fillRect (area.removeFromBottom (1));
        g.setColour (theme::text.withAlpha (0.75f));
        g.setFont (juce::FontOptions (12.0f));
        g.drawText ("Snap:", snapBox.getBounds().translated (-38, 0).withWidth (36), juce::Justification::centredRight, false);
        g.drawText ("Drag:", dragBox.getBounds().translated (-36, 0).withWidth (34), juce::Justification::centredRight, false);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (juce::String::fromUTF8 ("\xe2\x86\x95"), verticalZoom.getBounds().translated (-16, 0).withWidth (14), juce::Justification::centred, false);
        g.drawText (juce::String::fromUTF8 ("\xe2\x86\x94"), horizontalZoom.getBounds().translated (-16, 0).withWidth (14), juce::Justification::centred, false);
    }
}

void MainComponent::paintToolbar (juce::Graphics& g)
{
    // (in the toolbar layer, which sits at the window's top left: the same coordinates)
    if (! functionBarArea.isEmpty())
    {
        auto area = functionBarArea;
        g.setColour (theme::toolbarDark);
        g.fillRect (area);
        g.setColour (juce::Colours::black);
        g.fillRect (area.removeFromBottom (1));
    }

    if (! showControlBar)
        return;   // View > Hide Control Bar

    // Navy control bar
    const auto bar = getLocalBounds().removeFromTop (barHeight()).toFloat();
    g.setGradientFill (juce::ColourGradient (theme::toolbar.brighter (0.08f), 0.0f, bar.getY(),
                                             theme::toolbarDark, 0.0f, bar.getBottom(), false));
    g.fillRect (bar);
    if (theme::xenonSkin())
    {
        // Xenon: the picture's carved bar, along the control bar.
        // (drawn once into a picture of the bar's size: the clock and the meters repaint over it all the time)
        const auto ornament = skin::xenonBar();
        skin::drawCached (g, "xenonBar" + juce::String ((juce::int64) ornament.getPixelData().get()), bar.toNearestInt(),
                          [ornament, bar] (juce::Graphics& ig)
        {
            const auto h = bar.getHeight();
            const auto w = h * (float) ornament.getWidth() / (float) ornament.getHeight();
            ig.setOpacity (0.85f);
            for (float x = 0.0f; x < bar.getWidth(); x += w)
                ig.drawImage (ornament, juce::Rectangle<float> (x, 0.0f, w, h));
        });
    }
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillRect (0, toolbarTopRow, getWidth(), 1);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.fillRect (0, toolbarTopRow + 1, getWidth(), 1);
    g.setColour (juce::Colours::black);
    g.fillRect (0, barHeight() - 1, getWidth(), 1);

    // The display
    const auto lcd = lcdBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (lcd.translated (0.0f, 1.0f).expanded (1.0f), 6.0f);
    g.setGradientFill (juce::ColourGradient (theme::lcd.brighter (0.06f), 0.0f, lcd.getY(), theme::lcd, 0.0f, lcd.getBottom(), false));
    g.fillRoundedRectangle (lcd, 5.0f);
    g.setColour (theme::outline.darker (0.3f));
    g.drawRoundedRectangle (lcd.reduced (0.5f), 5.0f, 1.0f);

    g.setColour (theme::lcdDim.withAlpha (0.4f));
    for (auto* c : { &positionLabel, &clockLabel })
        g.fillRect ((float) c->getRight() + 1.0f, lcd.getY() + 8.0f, 1.0f, lcd.getHeight() - 16.0f);

    g.setColour (theme::lcdDim);
    g.setFont (juce::FontOptions (9.5f));
    const auto captionY = lcd.getBottom() - 13.0f;
    g.drawText ("BAR   BEAT   DIV", juce::Rectangle<float> ((float) positionLabel.getX(), captionY, (float) positionLabel.getWidth(), 11.0f),
                juce::Justification::centred, false);
    g.drawText ("SIGNATURE   KEY", juce::Rectangle<float> ((float) signatureLabel.getX(), captionY, (float) signatureLabel.getWidth(), 11.0f),
                juce::Justification::centred, false);
    g.drawText ("TIME", juce::Rectangle<float> ((float) clockLabel.getX(), captionY, (float) clockLabel.getWidth(), 11.0f),
                juce::Justification::centred, false);
}

void MainComponent::paintToolbarCaptions (juce::Graphics& g)
{
    if (! showControlBar)
        return;
    // Captions under the keys
    for (auto* b : std::initializer_list<juce::Button*> { &rewindButton, &backBarButton, &forwardButton, &stopButton, &playButton,
                                                          &recordButton, &cycleButton, &countInButton, &clickButton, &punchButton, &replaceButton, &clipStopButton, &compareButton,
                                                          &mixerButton, &editorButton, &keysButton, &generateButton, &claudeButton, &screenButton,
                                                          &inspectorButton, &libraryButton, &smartButton, &helpButton, &toolbarButton,
                                                          &listButton, &notesButton, &loopsButton, &browserButton })
    {
        if (! b->isVisible())
            continue;
        g.setColour (b->getToggleState() ? theme::cream : theme::text.withAlpha (0.78f));
        g.setFont (juce::FontOptions (compactKeys ? 9.5f : 12.0f));
        g.drawFittedText (b->getName(), b->getBounds().translated (0, b->getHeight() + 1).withHeight (13).expanded (compactKeys ? 2 : 8, 0),
                          juce::Justification::centred, 1, 0.8f);
    }
}

void MainComponent::resized()
{
    auto area = getLocalBounds();
    auto toolbar = area.removeFromTop (barHeight());

    // Row 1: file and edit keys | the display | master volume and audio
    {
        auto row = toolbar.removeFromTop (toolbarTopRow).reduced (12, 10);
        auto left = [&row] (juce::Component& c, int width, int gap = 6) { c.setBounds (row.removeFromLeft (width)); row.removeFromLeft (gap); };
        auto right = [&row] (juce::Component& c, int width, int gap = 6) { c.setBounds (row.removeFromRight (width)); row.removeFromRight (gap); };

        left (fileButton, 54, 12);
        left (undoButton, 54);
        left (redoButton, 54, 12);
        left (addTrackButton, 74);

        // The display stays centred; on a narrow window the performance meter and the master's caption make
        // way first, then the display narrows (nothing overlaps)
        const auto leftEnd = addTrackButton.getRight() + 12;
        const auto room = [this, leftEnd] (int rightWidth) { return getWidth() - 2 * juce::jmax (leftEnd, rightWidth + 12) - 16; };
        const int full = 62 + 14 + 120 + 4 + 52 + 14 + 120, noMeter = 62 + 14 + 120 + 4 + 52 + 14, bare = 62 + 14 + 120;
        const bool showMeter = room (full) >= 560, showCaption = showMeter || room (noMeter) >= 520;
        lcdWidth = juce::jlimit (360, 560, room (showMeter ? full : showCaption ? noMeter : bare));
        performanceMeter.setVisible (showControlBar && showMeter);
        masterCaption.setVisible (showControlBar && showCaption);

        right (settingsButton, 62, 14);
        right (masterSlider, 120, 4);
        if (showCaption)
            right (masterCaption, 52, 14);
        if (showMeter)
            right (performanceMeter, 120);

        auto lcd = lcdBounds().reduced (6, 2);
        auto numbers = lcd.withTrimmedBottom (12);
        const auto scale = (float) lcdWidth / 560.0f;
        positionLabel.setBounds (numbers.removeFromLeft (juce::roundToInt (150 * scale)));
        clockLabel.setBounds (numbers.removeFromLeft (juce::roundToInt (190 * scale)));
        auto tempo = lcd.withLeft (numbers.getX()).withWidth (juce::roundToInt (100 * scale));
        tempoLabel.setBounds (tempo.withTrimmedBottom (12));
        tempoCaption.setBounds (tempo.removeFromBottom (12).translated (0, 1));
        signatureLabel.setBounds (lcd.withLeft (tempo.getRight()).withTrimmedBottom (12));
    }

    // Row 2: transport keys in the middle, views at the left and right. On a narrow window the keys get narrower,
    // then the least used ones make way (the menus still have them), so nothing overlaps.
    {
        auto row = toolbar.withTrimmedTop (5);
        const std::vector<juce::Component*> transport { &rewindButton, &backBarButton, &forwardButton, &stopButton, &returnButton,
                                                        &playButton, &recordButton, &cycleButton, &countInButton, &clickButton,
                                                        &punchButton, &replaceButton, &clipStopButton, &compareButton };
        const std::vector<juce::Component*> leftKeys { &libraryButton, &inspectorButton, &helpButton, &toolbarButton, &smartButton, &mixerButton, &editorButton };
        const std::vector<juce::Component*> rightKeys { &keysButton, &screenButton, &claudeButton, &generateButton, &browserButton, &loopsButton,
                                                        &notesButton, &listButton };
        // (the first to go first)
        const std::vector<juce::Component*> leaveOut { &browserButton, &loopsButton, &notesButton, &helpButton, &toolbarButton, &listButton,
                                                       &screenButton, &claudeButton, &keysButton, &generateButton, &replaceButton, &punchButton,
                                                       &smartButton, &libraryButton, &countInButton, &backBarButton, &forwardButton };

        squeezedOut.clear();
        const auto shown = [this] (juce::Component* c) { return std::find (squeezedOut.begin(), squeezedOut.end(), c) == squeezedOut.end(); };
        int keyWidth = 44, gap = 6;
        const auto widthOf = [&] (const std::vector<juce::Component*>& keys, bool isTransport)
        {
            int w = 0, count = 0;
            for (auto* c : keys)
                if (shown (c))
                {
                    w += (c == &returnButton ? 22 - gap + 4 : keyWidth) + gap;
                    ++count;
                }
            return count == 0 ? 0 : w - gap + (isTransport ? 14 : 14);
        };
        const auto needed = [&] { return 12 + widthOf (leftKeys, false) + 16 + widthOf (transport, true) + 16 + widthOf (rightKeys, false) + 12; };
        size_t next = 0;
        for (int tier = 0; needed() > getWidth(); )
        {
            if (tier < 2)
            {
                ++tier;
                keyWidth = tier == 1 ? 38 : 34;
                gap = tier == 1 ? 4 : 3;
            }
            else if (next < leaveOut.size())
                squeezedOut.push_back (leaveOut[next++]);
            else
                break;
        }
        compactKeys = keyWidth < 44;
        const int keyHeight = 30;
        for (auto* c : transport)   c->setVisible (showControlBar && shown (c));
        for (auto* c : leftKeys)    c->setVisible (showControlBar && shown (c));
        for (auto* c : rightKeys)   c->setVisible (showControlBar && shown (c));

        int lx = 14;
        for (auto* c : leftKeys)
            if (shown (c))
            {
                c->setBounds (lx, row.getY(), keyWidth, keyHeight);
                lx += keyWidth + gap + (c == &toolbarButton ? 14 : 0);
            }
        int rx = getWidth() - 12 - keyWidth;
        for (auto* c : rightKeys)
            if (shown (c))
            {
                c->setBounds (rx, row.getY(), keyWidth, keyHeight);
                rx -= keyWidth + gap + (c == &generateButton ? 14 : 0);
            }

        // The transport: centred, unless that runs into the keys either side
        const auto total = widthOf (transport, true);
        const auto leftLimit = lx - gap + 16, rightLimit = rx + keyWidth + gap - 16;
        int x = juce::jlimit (leftLimit, juce::jmax (leftLimit, rightLimit - total), getWidth() / 2 - total / 2);
        for (auto* c : transport)
        {
            if (! shown (c))
                continue;
            if (c == &returnButton)
            {
                // the small square key, tucked in by Stop
                constexpr int small = 22;
                c->setBounds (x - gap + 2, row.getY() + (keyHeight - small) / 2, small, small);
                x += small - gap + 4;
                continue;
            }
            c->setBounds (x, row.getY(), keyWidth, keyHeight);
            x += keyWidth + gap + (c == &recordButton || c == &clipStopButton ? 14 : 0);
        }
    }

    // Logic's Toolbar: a row of edit keys (when shown).
    functionBarArea = showToolbarRow ? area.removeFromTop (functionBarHeight) : juce::Rectangle<int>();
    {
        auto row = functionBarArea.reduced (12, 5);
        for (auto* key : functionKeys)
        {
            const auto w = juce::jmax (58, key->getBestWidthForHeight (row.getHeight()) + 10);
            key->setVisible (showToolbarRow && w <= row.getWidth());   // (the ones that don't fit wait for a wider window)
            key->setBounds (row.removeFromLeft (juce::jmin (w, row.getWidth())));
            row.removeFromLeft (4);
        }
    }

    toolbarLayer.setBounds (0, 0, getWidth(), barHeight() + functionBarArea.getHeight());

    // Status line
    statusLabel.setBounds (showStatusBar ? area.removeFromBottom (statusHeight).reduced (10, 0) : juce::Rectangle<int>());

    // Slate: the tools and media down the right of the tracks area
    if (toolPanel == nullptr)
    {
        toolPanel = std::make_unique<ToolPanel>();
        toolPanel->currentTool = [this] { return timeline.tool; };
        toolPanel->onTool = [this] (TimelineState::Tool t) { setTool (t); };
        toolPanel->onMedia = [this] (int which)
        {
            commandManager.invokeDirectly (which == 0 ? commands::showBrowser : which == 1 ? commands::showLoopBrowser : commands::showLibrary, false);
        };
        toolPanel->onClose = [this] { commandManager.invokeDirectly (commands::toggleToolPanel, false); };
        addChildComponent (*toolPanel);
    }
    toolPanel->setVisible (theme::slateSkin() && showToolPanel);
    if (toolPanel->isVisible())
        toolPanel->setBounds (area.removeFromRight (ToolPanel::preferredWidth));

    // The Claude panel down the right side
    if (assistantPanel != nullptr && assistantPanel->isVisible())
        assistantPanel->setBounds (area.removeFromRight (AssistantPanel::preferredWidth));
    if (libraryPanel != nullptr && libraryPanel->isVisible())
        libraryPanel->setBounds (area.removeFromRight (LibraryPanel::preferredWidth));
    if (notepadPanel != nullptr && notepadPanel->isVisible())
        notepadPanel->setBounds (area.removeFromRight (NotepadPanel::preferredWidth));
    if (browserPanel != nullptr && browserPanel->isVisible())
        browserPanel->setBounds (area.removeFromRight (BrowserPanel::preferredWidth));

    // The Inspector down the left side, beside the tracks and the editors, as in Logic
    if (inspector.isVisible())
        inspector.setBounds (area.removeFromLeft (Inspector::preferredWidth));

    // Smart Controls at the very bottom.
    if (smartControls != nullptr && smartControls->isVisible())
        smartControls->setBounds (area.removeFromBottom (150));

    // The editor or the mixer below the tracks, with a divider to drag (double-click it for the default size).
    paneDivider.setVisible (editorInPane() || mixerInPane());
    if (editorInPane())
    {
        const auto h = editorPaneHeight > 0 ? editorPaneHeight : juce::jlimit (200, 360, getHeight() / 3);
        paneEditor().setBounds (area.removeFromBottom (juce::jlimit (150, juce::jmax (150, area.getHeight() - 120), h)));
        paneDivider.setBounds (area.removeFromBottom (6));
    }
    else if (mixerInPane())
    {
        const auto fallback = juce::jmax (200, juce::jmin (area.getHeight() - 100, mixer.stripMinimumHeight() + MixerPanel::headerHeight + 40,
                                                         (int) (getHeight() * 0.8)));
        const auto h = mixerPaneHeight > 0 ? mixerPaneHeight : fallback;
        mixer.setBounds (area.removeFromBottom (juce::jlimit (150, juce::jmax (150, area.getHeight() - 60), h)));
        paneDivider.setBounds (area.removeFromBottom (6));
    }

    // The bar over the tracks, as in Logic: Edit, Functions, View and the tool on the left;
    // Snap, Drag, Waveform Zoom, Zoom to Fit and the zoom sliders on the right.
    tracksBarArea = area.removeFromTop (tracksBarHeight);
    {
        auto bar = tracksBarArea.reduced (6, 4);
        for (auto [b, w] : { std::pair { &localEditButton, 54 }, std::pair { &localFunctionsButton, 86 }, std::pair { &localViewButton, 58 } })
        {
            b->setVisible (true);
            b->setBounds (bar.removeFromLeft (w));
            bar.removeFromLeft (2);
        }
        bar.removeFromLeft (10);
        toolBox.setBounds (bar.removeFromLeft (110));
        toolBox.setVisible (true);
        bar.removeFromLeft (8);
        catchButton.setBounds (bar.removeFromLeft (58));

        auto right = [&bar] (juce::Component& c, int w, int gapAfter = 6) { c.setBounds (bar.removeFromRight (w)); bar.removeFromRight (gapAfter); };
        right (horizontalZoom, 90, 2);
        bar.removeFromRight (16);   // (the <-> mark)
        right (verticalZoom, 90, 2);
        bar.removeFromRight (16);   // (the up-down mark)
        right (fitHorizontalButton, 26, 2);
        right (fitVerticalButton, 26, 8);
        right (waveformZoomButton, 30, 12);
        right (dragBox, 116, 2);
        bar.removeFromRight (36);   // "Drag:"
        right (snapBox, 104, 2);
        bar.removeFromRight (38);   // "Snap:"
        for (auto* c : { (juce::Component*) &snapBox, (juce::Component*) &dragBox })
            c->setVisible (true);
    }

    // Meters on the right
    auto meters = showMeters ? area.removeFromRight (meterWidth).reduced (8, 10) : juce::Rectangle<int>();
    inputMeter.setBounds (meters.removeFromLeft (meters.getWidth() / 2 - 2));
    meters.removeFromLeft (4);
    outputMeter.setBounds (meters);

    // Headers | tracks area + scroll bars
    headers.setBounds (showTrackHeaders ? area.removeFromLeft (headerWidth()).withTrimmedBottom (scrollBarSize) : juce::Rectangle<int>());
    vScroll.setBounds (area.removeFromRight (scrollBarSize).withTrimmedTop (TimelineState::rulerHeight).withTrimmedBottom (scrollBarSize));
    hScroll.setBounds (area.removeFromBottom (scrollBarSize));
    canvas.setBounds (area);
    quickHelpBox.setBounds (juce::Rectangle<int> (canvas.getX() + 10, canvas.getBottom() - 112, juce::jmin (360, canvas.getWidth() - 20), 100));

    updateScrollBars();
}

void MainComponent::updateScrollBars()
{
    const auto visibleSeconds = canvas.getWidth() / timeline.pixelsPerSecond;
    const auto totalSeconds = juce::jmax (model::projectEnd (project) + 30.0, timeline.scrollSeconds + visibleSeconds);
    hScroll.setRangeLimits (0.0, totalSeconds, juce::dontSendNotification);
    hScroll.setCurrentRange (timeline.scrollSeconds, visibleSeconds, juce::dontSendNotification);

    const auto visibleHeight = canvas.getHeight() - TimelineState::rulerHeight;
    const auto contentHeight = juce::jmax (timeline.contentHeight(),
                                           timeline.scrollY + visibleHeight);
    vScroll.setRangeLimits (0.0, contentHeight, juce::dontSendNotification);
    vScroll.setCurrentRange (timeline.scrollY, visibleHeight, juce::dontSendNotification);
}

void MainComponent::scrollBarMoved (juce::ScrollBar* bar, double newRangeStart)
{
    if (bar == &hScroll)
        timeline.scrollSeconds = juce::jmax (0.0, newRangeStart);
    else
        timeline.scrollY = juce::jmax (0, juce::roundToInt (newRangeStart));

    timeline.viewMoved();
}

//==============================================================================
// Zoom
//==============================================================================
void MainComponent::zoomHorizontally (double factor)
{
    // Keeps the playhead (or the left edge, if it's off screen) where it is, as in Logic.
    const auto x = juce::jlimit (0.0f, (float) canvas.getWidth(), timeline.timeToX (engine.getPlayheadSeconds()));
    const auto timeAtX = timeline.xToTime (x);
    timeline.pixelsPerSecond = juce::jlimit (TimelineState::minPixelsPerSecond, TimelineState::maxPixelsPerSecond,
                                             timeline.pixelsPerSecond * factor);
    timeline.scrollSeconds = juce::jmax (0.0, timeAtX - (double) x / timeline.pixelsPerSecond);
    timeline.viewMoved();
}

//==============================================================================
// Project lifecycle
//==============================================================================
void MainComponent::setProject (juce::ValueTree newProject, const juce::File& file)
{
    if (engine.isRecording())
        finishRecording();

    closePianoRoll();
    closeAudioEditor();
    closeConsoleWindows();
    editorWindows.clear();
    if (notepadPanel != nullptr)
        notepadPanel->setProject (newProject);
    engine.stop();
    engine.setPlayheadSeconds (0.0);

    if (assistant != nullptr)
        assistant->cancel();   // its actions belong to the old project

    project.removeListener (this);
    project = newProject;
    timeline.project = project;
    projectFile = file;

    // Channels playing to the interface's other outputs: those outputs switched on
    {
        int upTo = 0;
        for (const auto& t : project)
            if (const auto [first, count] = model::hardwareOutput (t[ids::output].toString()); first >= 0)
                upTo = juce::jmax (upTo, first + count);
        if (upTo > 2)
            enableHardwareOutputs (upTo);
    }
    project.addListener (this);
    if (file.existsAsFile())
    {
        recentProjects.addFile (file);
        saveRecentProjects();
    }

    undoManager.clearUndoHistory();

    timeline.selectedRegionId = {};
    timeline.selectedTrackId = {};
    timeline.scrollSeconds = 0.0;
    timeline.scrollY = 0;

    player.setProject (project);
    automation.setProject (project);
    headers.setProject (project);
    mixer.setProject (project);
    canvas.setProject (project);

    applyProjectAudio();
    dirty = false;
    refreshProjectControls();
    updateTitle();
    timeline.changed();
}

void MainComponent::confirmDiscardChanges (std::function<void()> then)
{
    if (! dirty)
    {
        then();
        return;
    }

    auto options = juce::MessageBoxOptions::makeOptionsYesNoCancel (
        juce::MessageBoxIconType::QuestionIcon,
        "Save changes?",
        "Do you want to save the changes to \"" + project[ids::name].toString() + "\"?",
        "Save", "Don't Save", "Cancel", this);

    messageBox = juce::NativeMessageBox::showScopedAsync (options, [this, then] (int result)
    {
        if (result == 1)       saveProject (then);                  // Save
        else if (result == 2)  { removeAutosave(); then(); }        // Don't Save
    });                                              // 0: Cancel
}


void MainComponent::openProject()
{
    confirmDiscardChanges ([this]
    {
        fileChooser = std::make_unique<juce::FileChooser> ("Open a project",
                                                           juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                           "*" + app::projectExtension + ";*" + app::oldProjectExtension + ";" + projectimport::wildcard());

        fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& chooser)
        {
            if (const auto file = chooser.getResult(); file.existsAsFile())
                openProjectFile (file);
        });
    });
}

void MainComponent::openProjectFile (const juce::File& file)
{
    if (projectimport::canImport (file))
    {
        openImportedProject (file);
        return;
    }

    juce::String error;
    auto loaded = model::load (file, error);

    if (! loaded.isValid())
    {
        showError ("Couldn't open project", error);
        return;
    }

    loaded.setProperty (ids::name, file.getFileNameWithoutExtension(), nullptr);
    appProperties.getUserSettings()->setValue ("lastProject", file.getFullPathName());
    // Audio that isn't where the project says (a copy from another computer, a moved folder): found by name in its folder
    if (! model::files::missingFilesOf (loaded).isEmpty())
        relinkFrom (loaded, { file.getParentDirectory() }, nullptr);

    // A newer autosave (the app closed before saving): offer it.
    if (const auto autosaved = model::files::newerAutosave (file); autosaved.existsAsFile())
    {
        messageBox = juce::AlertWindow::showScopedAsync (
            juce::MessageBoxOptions::makeOptionsYesNo (juce::MessageBoxIconType::QuestionIcon, "Recover unsaved changes?",
                "There's an autosave of \"" + file.getFileNameWithoutExtension() + "\" from "
                    + autosaved.getLastModificationTime().formatted ("%H:%M on %d %b")
                    + ", newer than the last save. Open the autosaved version?",
                "Open Autosave", "Open Last Save", this),
            [this, loaded, file, autosaved] (int result)
            {
                if (result == 1)
                {
                    juce::String err;
                    if (auto recovered = model::load (autosaved, err); recovered.isValid())
                    {
                        recovered.setProperty (ids::name, file.getFileNameWithoutExtension(), nullptr);
                        setProject (recovered, file);
                        markDirty();
                        return;
                    }
                }
                setProject (loaded, file);
            });
        return;
    }

    setProject (loaded, file);
    findMissingFiles (true);
}

juce::StringArray MainComponent::shownPluginFormats()
{
    auto formats = juce::StringArray::fromTokens (appProperties.getUserSettings()->getValue ("pluginFormatsShown", "VST3;AudioUnit;CLAP"), ";", {});
    formats.removeEmptyStrings();
    return formats;
}

void MainComponent::setShownPluginFormats (const juce::StringArray& formats)
{
    appProperties.getUserSettings()->setValue ("pluginFormatsShown", formats.joinIntoString (";"));
    appProperties.saveIfNeeded();
    mixer.getConsolePanel().setCandidates (console::findBusCompressors (visiblePluginTypes()));
    mixer.setStripCandidates (console::findChannelStrips (visiblePluginTypes()));
}

juce::Array<juce::PluginDescription> MainComponent::visiblePluginTypes()
{
    const auto formats = shownPluginFormats();
    juce::Array<juce::PluginDescription> out;
    for (const auto& type : rack.getKnownPlugins().getTypes())
        if (formats.isEmpty() || formats.contains (type.pluginFormatName))
            out.add (type);
    return out;
}

void MainComponent::showBusCompChooser (juce::Component& target)
{
    juce::PopupMenu menu;
    const auto insert = model::busCompPlugin (project);
    juce::String current;
    if (insert.isValid())
        current = insert[ids::pluginDescription].toString();

    menu.addSectionHeader ("Master Bus Compressor");
    menu.addItem ("Built-in", true, ! insert.isValid(), [this]
    {
        undoManager.beginNewTransaction ("Built-in Master Bus Compressor");
        for (const auto& i : model::insertsOf (model::findChain (project, model::busCompOwner)))
            model::removeInsert (i, &undoManager);
    });
    menu.addSeparator();

    // Compressors first (found by name), then every effect by maker.
    const auto pick = [this] (const juce::PluginDescription& d)
    {
        return [this, d]
        {
            if (auto xml = d.createXml())
            {
                undoManager.beginNewTransaction ("Master Bus Compressor: " + d.name);
                model::setBusCompPlugin (project, xml->toString (juce::XmlElement::TextFormat().singleLine()), &undoManager);
            }
        };
    };
    const auto isCurrent = [&current] (const juce::PluginDescription& d)
    {
        auto xml = d.createXml();
        return xml != nullptr && xml->toString (juce::XmlElement::TextFormat().singleLine()) == current;
    };
    const auto types = visiblePluginTypes();
    juce::PopupMenu compressors;
    std::map<juce::String, juce::PopupMenu> byMaker;
    for (const auto& d : types)
    {
        if (d.isInstrument)
            continue;
        const auto label = d.name + "  (" + (d.pluginFormatName == "AudioUnit" ? juce::String ("AU") : d.pluginFormatName) + ")";
        if (d.name.containsIgnoreCase ("comp") || d.name.containsIgnoreCase ("bus") || d.name.containsIgnoreCase ("glue")
            || d.category.containsIgnoreCase ("dynamics"))
            compressors.addItem (label, true, isCurrent (d), pick (d));
        byMaker[d.manufacturerName.isNotEmpty() ? d.manufacturerName : juce::String ("Other")].addItem (label, true, isCurrent (d), pick (d));
    }
    if (compressors.getNumItems() > 0)
        menu.addSubMenu ("Compressors", compressors);
    juce::PopupMenu all;
    for (auto& [maker, sub] : byMaker)
        all.addSubMenu (maker, sub);
    menu.addSubMenu ("All Plugins", all, ! byMaker.empty());

    if (insert.isValid())
    {
        menu.addSeparator();
        menu.addItem ("Open Plugin Window", [this, insert] { openInsertWindow (insert); });
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target));
}

void MainComponent::openOtherProject()
{
    confirmDiscardChanges ([this]
    {
        fileChooser = std::make_unique<juce::FileChooser> ("Open a project from Ableton Live, FL Studio, Studio One, Pro Tools, Logic, Cubase...",
                                                           juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                           projectimport::wildcard());
        // (a Logic project is a package: picked as a file on the Mac)
        fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& chooser)
        {
            if (const auto file = chooser.getResult(); file != juce::File())
                openImportedProject (file);
        });
    });
}

void MainComponent::openImportedProject (const juce::File& file)
{
    if (! projectimport::canImport (file))
    {
        showError ("Can't open this", "\"" + file.getFileName() + "\" isn't a project this app can open.");
        return;
    }

    juce::StringArray notes;
    juce::String error;
    juce::ValueTree imported;
    {
        juce::MouseCursor::showWaitCursor();
        imported = projectimport::open (file, [this] (const interchange::Plugin& p) { return projectimport::matchPlugin (getKnownPlugins(), p); },
                                        notes, error);
        juce::MouseCursor::hideWaitCursor();
    }
    if (! imported.isValid())
    {
        showError ("Couldn't open the " + projectimport::formatName (file) + " project", error);
        return;
    }

    // Audio the session's own reader didn't find: looked for by name (any case, accents, extension, a stereo pair's
    // halves) all through the session's folder and the one it's in
    if (! model::files::missingFilesOf (imported).isEmpty())
        relinkFrom (imported, { file.isDirectory() ? file : file.getParentDirectory(), (file.isDirectory() ? file : file.getParentDirectory()).getParentDirectory() }, nullptr);

    // An untitled project of ours (Save puts it where you like); the original is left as it was.
    setProject (imported, {});
    markDirty();
    recentProjects.addFile (file);
    saveRecentProjects();

    juce::String message;
    message << "\"" << file.getFileNameWithoutExtension() << "\" (" << projectimport::formatName (file) << ") opened: "
            << model::numTracks (imported) << (model::numTracks (imported) == 1 ? " track" : " tracks")
            << ". It isn't saved yet: File > Save keeps it as a project of this app.";
    // (notes about audio that has since been found are dropped)
    const auto stillMissing = model::files::missingFilesOf (imported);
    for (int i = notes.size(); --i >= 0;)
        if (notes[i].startsWith ("Audio file not found"))
        {
            const auto name = notes[i].fromLastOccurrenceOf (": ", false, false).trim();
            if (! std::any_of (stillMissing.begin(), stillMissing.end(), [&name] (const juce::File& f) { return f.getFileName() == name; }))
                notes.remove (i);
        }
    if (! showImportReport)
        return;
    if (! stillMissing.isEmpty())
        message << "\n\n" << stillMissing.size() << (stillMissing.size() == 1 ? " audio file wasn't" : " audio files weren't")
                << " found in the session's folders. Find Missing Audio looks for them in a folder you choose.";
    if (! notes.isEmpty())
    {
        message << "\n\nWhat to know:\n";
        for (int i = 0; i < juce::jmin (12, notes.size()); ++i)
            message << juce::String::fromUTF8 ("\xe2\x80\xa2 ") << notes[i] << "\n";
        if (notes.size() > 12)
            message << "...and " << (notes.size() - 12) << " more.\n";
    }
    auto options = juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::InfoIcon)
                                            .withTitle ("Opened from " + projectimport::formatName (file))
                                            .withMessage (message)
                                            .withAssociatedComponent (this);
    options = stillMissing.isEmpty() ? options.withButton ("OK") : options.withButton ("Find Missing Audio...").withButton ("Later");
    messageBox = juce::AlertWindow::showScopedAsync (options, [safe = juce::Component::SafePointer<MainComponent> (this), any = ! stillMissing.isEmpty()] (int result)
    {
        if (safe != nullptr && any && result == 1)
            safe->findMissingFiles();
    });
}

void MainComponent::openRecent (const juce::File& file)
{
    if (! file.existsAsFile() && ! (file.isDirectory() && projectimport::canImport (file)))
    {
        recentProjects.removeFile (file);
        saveRecentProjects();
        showError ("Project not found", "\"" + file.getFullPathName() + "\" isn't there any more (moved or deleted). It's off the list now.");
        return;
    }
    confirmDiscardChanges ([this, file] { openProjectFile (file); });
}

void MainComponent::saveRecentProjects()
{
    appProperties.getUserSettings()->setValue ("recentProjects", recentProjects.toString());
    appProperties.saveIfNeeded();
}

void MainComponent::addRecentItems (juce::PopupMenu& menu)
{
    // Logic's File > Open Recent: the projects you opened or saved last, newest first.
    juce::PopupMenu recent;
    for (int i = 0; i < recentProjects.getNumFiles(); ++i)
    {
        const auto f = recentProjects.getFile (i);
        recent.addItem (f.getFileNameWithoutExtension() + "   (" + f.getParentDirectory().getFileName() + ")", true, f == projectFile,
                        [this, f] { openRecent (f); });
    }
    if (recentProjects.getNumFiles() == 0)
        recent.addItem ("No recent projects yet", false, false, [] {});
    else
    {
        recent.addSeparator();
        recent.addItem ("Clear Menu", [this] { recentProjects.clear(); saveRecentProjects(); });
    }
    menu.addSubMenu ("Open Recent", recent);
}

void MainComponent::saveProject (std::function<void()> then)
{
    if (projectFile == juce::File())
    {
        saveProjectAs (std::move (then));
        return;
    }

    // Plugins keep their own settings; copy them into the project first.
    rack.storePluginStates (project);
    effectRack.storePluginStates (model::mixerOf (project));

    // The version on disk becomes a backup before it's replaced.
    model::files::makeBackup (projectFile, appProperties.getUserSettings()->getIntValue ("backupsToKeep", 10));

    juce::String error;
    if (! model::save (project, projectFile, error))
    {
        showError ("Couldn't save", error);
        return;
    }

    dirty = false;
    removeAutosave();   // saved: the autosave isn't needed
    updateTitle();
    appProperties.getUserSettings()->setValue ("lastProject", projectFile.getFullPathName());

    if (then)
        then();
}

void MainComponent::saveProjectAs (std::function<void()> then)
{
    const auto suggested = (projectFile != juce::File() ? projectFile.getParentDirectory()
                                                        : juce::File::getSpecialLocation (juce::File::userMusicDirectory))
                               .getChildFile (project[ids::name].toString() + model::fileExtension);

    fileChooser = std::make_unique<juce::FileChooser> ("Save project", suggested, "*" + model::fileExtension);

    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, then] (const juce::FileChooser& chooser)
    {
        auto file = chooser.getResult();
        if (file == juce::File())
            return; // cancelled

        file = file.withFileExtension (model::fileExtension);
        projectFile = file;
        recentProjects.addFile (file);
        saveRecentProjects();

        project.removeListener (this); // renaming isn't an edit
        project.setProperty (ids::name, file.getFileNameWithoutExtension(), nullptr);
        project.addListener (this);

        saveProject (then);
    });
}

void MainComponent::showError (const juce::String& title, const juce::String& message)
{
    messageBox = juce::AlertWindow::showScopedAsync (
        juce::MessageBoxOptions::makeOptionsOk (juce::MessageBoxIconType::WarningIcon, title, message, "OK", this),
        nullptr);
}

void MainComponent::markDirty()
{
    changedSinceAutosave = true;
    changedSinceBackup = true;
    if (! dirty)
    {
        dirty = true;
        updateTitle();
    }
    updateScrollBars();
}

//==============================================================================
// Autosave, backups, Consolidate
//==============================================================================
void MainComponent::autosave()
{
    if (! changedSinceAutosave || engine.isRecording() || engine.isRenderingOffline())
        return;

    rack.storePluginStates (project);
    effectRack.storePluginStates (model::mixerOf (project));

    const auto file = model::files::autosaveFileFor (projectFile, project[ids::name].toString(), sessionId);
    if (currentAutosave != file)
        removeAutosave();   // e.g. the project was saved under a new name

    file.getParentDirectory().createDirectory();
    juce::String error;
    if (model::save (project, file, error))
    {
        currentAutosave = file;
        changedSinceAutosave = false;
    }
}

void MainComponent::removeAutosave()
{
    if (currentAutosave != juce::File())
        currentAutosave.deleteFile();
    currentAutosave = juce::File();
    if (projectFile != juce::File())
        model::files::autosaveFileFor (projectFile, {}, {}).deleteFile();
    changedSinceAutosave = dirty;
}

void MainComponent::offerRecovery()
{
    // An untitled project's autosave left behind: the app closed before it was saved.
    const auto leftovers = model::files::leftoverUntitledAutosaves();
    if (leftovers.isEmpty())
        return;

    const auto newest = leftovers.getFirst();
    messageBox = juce::AlertWindow::showScopedAsync (
        juce::MessageBoxOptions::makeOptionsYesNoCancel (juce::MessageBoxIconType::QuestionIcon, "Recover your last session?",
            "Audio Terminal closed before \"" + newest.getFileNameWithoutExtension().upToLastOccurrenceOf (" ", false, false)
                + "\" was saved. Its autosave is from " + newest.getLastModificationTime().formatted ("%H:%M on %d %b") + ".",
            "Recover", "Delete It", "Later", this),
        [this, leftovers] (int result)
        {
            if (result == 1)
            {
                juce::String error;
                if (auto recovered = model::load (leftovers.getFirst(), error); recovered.isValid())
                {
                    setProject (recovered, {});
                    leftovers.getFirst().deleteFile();
                    markDirty();
                    autosave();   // safe again straight away, under this session
                }
                else
                {
                    showError ("Couldn't recover", error);
                }
            }
            else if (result == 2)
            {
                for (const auto& f : leftovers)
                    f.deleteFile();
            }
        });
}

void MainComponent::consolidate()
{
    if (projectFile == juce::File())
    {
        showError ("Save the project first", "Consolidate copies the audio into the project's folder, so the project needs one. Save it, then try again.");
        return;
    }

    undoManager.beginNewTransaction ("Consolidate");
    juce::String error;
    const auto copied = model::files::consolidate (project, projectFile, &undoManager, error);
    saveProject();
    statusLabel.setText (copied == 0 ? juce::String ("Everything was already in the project folder")
                                     : "Copied " + juce::String (copied) + (copied == 1 ? " audio file" : " audio files") + " into Audio Files",
                         juce::dontSendNotification);
    if (error.isNotEmpty())
        showError ("Consolidate", error);
}

void MainComponent::showBackups()
{
    if (projectFile == juce::File())
    {
        showError ("No backups yet", "Backups are made each time you save a project.");
        return;
    }

    const auto backups = model::files::backupsOf (projectFile);
    if (backups.isEmpty())
    {
        showError ("No backups yet", "A backup is made each time you save over the project, so there's one after your second save.");
        return;
    }

    juce::PopupMenu menu;
    menu.addSectionHeader ("Revert to the version saved at");
    for (const auto& b : backups)
        menu.addItem (b.getFileNameWithoutExtension().fromFirstOccurrenceOf (projectFile.getFileNameWithoutExtension() + " ", false, false)
                          .replaceFirstOccurrenceOf (" ", ",  ").replace (".", ":"), [this, b]
        {
            confirmDiscardChanges ([this, b]
            {
                juce::String error;
                auto loaded = model::load (b, error);
                if (! loaded.isValid())
                {
                    showError ("Couldn't open the backup", error);
                    return;
                }
                loaded.setProperty (ids::name, projectFile.getFileNameWithoutExtension(), nullptr);
                setProject (loaded, projectFile);   // saving will put it back in place of the current version
                markDirty();
            });
        });
    menu.showMenuAsync (juce::PopupMenu::Options());
}

void MainComponent::updateTitle()
{
    if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
        window->setName (project[ids::name].toString() + (dirty ? " (edited)" : "") + " - " + app::name);
}

void MainComponent::refreshProjectControls()
{
    const double bpm = project.getProperty (ids::tempo, 120.0);
    tempoLabel.setText (std::abs (bpm - std::round (bpm)) < 0.05 ? juce::String ((int) bpm) : juce::String (bpm, 1),
                        juce::dontSendNotification);
    masterSlider.setValue (project.getProperty (ids::masterGain, 0.8), juce::dontSendNotification);

    // "4/4  Cmaj", as Logic's display shows them
    static const char* names[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    const auto root = ((int) project.getProperty (ids::keyRoot, 0) % 12 + 12) % 12;
    signatureLabel.setText (juce::String ((int) project.getProperty (ids::timeSigNumerator, 4)) + "/4  "
                            + names[root] + ((bool) project.getProperty (ids::keyMinor, false) ? "min" : "maj"),
                            juce::dontSendNotification);
    canvas.repaint();
}

void MainComponent::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent == &signatureLabel)
        showSignatureMenu();
    else if (e.eventComponent == &tempoLabel && e.mods.isPopupMenu())
        showTempoMenu();
    else if (e.eventComponent == &tempoLabel)
    {
        tempoDragStart = (double) project.getProperty (ids::tempo, 120.0);
        tempoDragging = false;
    }
}

void MainComponent::mouseDrag (const juce::MouseEvent& e)
{
    // the LCD's tempo: drag up or down to change it (as in Logic); Shift for tenths
    if (e.eventComponent != &tempoLabel || e.mods.isPopupMenu() || tempoLabel.isBeingEdited())
        return;
    const auto dy = -e.getDistanceFromDragStartY();
    if (! tempoDragging && std::abs (dy) < 3)
        return;
    if (! tempoDragging)
    {
        tempoDragging = true;
        undoManager.beginNewTransaction ("Tempo");
    }
    const auto bpm = e.mods.isShiftDown() ? std::round ((tempoDragStart + dy * 0.1) * 10.0) / 10.0
                                          : std::round (tempoDragStart) + std::round (dy / 3.0);
    if (std::abs (bpm - (double) project.getProperty (ids::tempo, 120.0)) > 1.0e-6)
    {
        model::setTempo (project, juce::jlimit (20.0, 400.0, bpm), &undoManager);
        refreshProjectControls();
    }
}

void MainComponent::mouseUp (const juce::MouseEvent& e)
{
    if (e.eventComponent == &tempoLabel)
        tempoDragging = false;
}

void MainComponent::showSignatureMenu()
{
    juce::PopupMenu menu, keys;
    menu.addSectionHeader ("Time signature");
    const int current = project.getProperty (ids::timeSigNumerator, 4);
    for (int beats : { 2, 3, 4, 5, 6, 7, 9, 12 })
        menu.addItem (juce::String (beats) + "/4", true, beats == current, [this, beats]
        {
            undoManager.beginNewTransaction ("Time signature");
            project.setProperty (ids::timeSigNumerator, beats, &undoManager);
        });

    static const char* names[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    const int root = project.getProperty (ids::keyRoot, 0);
    const bool minor = project.getProperty (ids::keyMinor, false);
    for (bool isMinor : { false, true })
    {
        for (int r = 0; r < 12; ++r)
            keys.addItem (juce::String (names[r]) + (isMinor ? " minor" : " major"), true, r == root && isMinor == minor, [this, r, isMinor]
            {
                undoManager.beginNewTransaction ("Key");
                project.setProperty (ids::keyRoot, r, &undoManager);
                project.setProperty (ids::keyMinor, isMinor, &undoManager);
            });
        keys.addSeparator();
    }
    keys.addItem ("Detect Song Key...", [this] { detectSongKey(); });
    menu.addSeparator();
    menu.addSubMenu ("Key: " + model::keyName (project), keys);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&signatureLabel));
}

//==============================================================================
// Editing
//==============================================================================
int MainComponent::selectedTrackIndex() const
{
    const auto track = model::findById (project, timeline.selectedTrackId);
    return track.isValid() ? project.indexOf (track) : -1;
}

void MainComponent::addTrack (const juce::String& kind)
{
    const bool instrument = kind == model::instrumentKind;
    undoManager.beginNewTransaction ("New track");
    const auto prefix = instrument ? "Inst " : (kind == model::busKind ? "Bus " : "Audio ");
    auto track = model::addTrack (project, prefix + juce::String (model::numTracks (project) + 1), &undoManager, -1, kind);
    timeline.selectedTrackId = track[ids::id].toString();
    timeline.changed();
}

juce::ValueTree MainComponent::addStudioTrack (const juce::String& kind, const juce::String& name)
{
    undoManager.beginNewTransaction ("New " + studio::displayName (kind) + " track");
    auto track = model::addTrack (project, name.isNotEmpty() ? name : studio::displayName (kind), &undoManager, -1, model::instrumentKind);
    track.setProperty (ids::instrument, studiostate::prefix + kind, &undoManager);
    studiostate::getOrCreate (track, &undoManager);
    StudioWindow::applyDefault (track, &undoManager);   // (Set as Default: every new one starts so)
    timeline.selectedTrackId = track[ids::id].toString();
    timeline.changed();
    juce::Timer::callAfterDelay (250, [safe = juce::Component::SafePointer<MainComponent> (this), track]
    {
        if (safe != nullptr)
            safe->openInstrumentWindow (track);
    });
    return track;
}

void MainComponent::addTrack()
{
    undoManager.beginNewTransaction ("New track");
    auto track = model::addTrack (project, "Audio " + juce::String (model::numTracks (project) + 1), &undoManager);
    timeline.selectedTrackId = track[ids::id].toString();
    timeline.changed();
}

void MainComponent::importAudio()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Import audio",
                                                       juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       engine.getFormatManager().getWildcardForAllFormats());

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode
                                  | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& chooser)
    {
        juce::StringArray paths;
        for (const auto& f : chooser.getResults())
            paths.add (f.getFullPathName());

        if (! paths.isEmpty())
            canvas.importFiles (paths, selectedTrackIndex(), canvas.snap (engine.getPlayheadSeconds()));
    });
}

void MainComponent::splitAtPlayhead()
{
    const auto time = engine.getPlayheadSeconds();
    undoManager.beginNewTransaction ("Split");

    // With a marquee selection, split at both of its edges.
    if (timeline.hasMarquee())
    {
        for (const auto& id : timeline.marqueeTracks)
        {
            auto track = model::findById (project, id);
            juce::Array<juce::ValueTree> regions;
            for (const auto& r : track)
                if (r.hasType (ids::REGION))
                    regions.add (r);
            for (auto r : regions)
            {
                model::splitRegion (r, timeline.marqueeEnd, &undoManager);
                model::splitRegion (r, timeline.marqueeStart, &undoManager);
            }
        }
        return;
    }

    // The selected regions under the playhead; otherwise every region under the
    // playhead on the selected track.
    bool splitAny = false;
    for (auto& region : timeline.selectedRegionTrees())
        if ((double) region[ids::start] < time && time < model::regionEnd (region))
            splitAny = model::splitRegion (region, time, &undoManager).isValid() || splitAny;
    if (splitAny)
        return;

    auto track = model::findById (project, timeline.selectedTrackId);
    if (! track.isValid())
        return;

    juce::Array<juce::ValueTree> toSplit;
    for (const auto& region : track)
        toSplit.add (region);

    for (auto& region : toSplit)
        model::splitRegion (region, time, &undoManager);
}

void MainComponent::deleteSelection()
{
    // A marquee selection: cut that stretch out of the regions under it.
    if (timeline.hasMarquee())
    {
        undoManager.beginNewTransaction ("Delete marquee selection");
        for (const auto& id : timeline.marqueeTracks)
        {
            auto track = model::findById (project, id);
            juce::Array<juce::ValueTree> regions;
            for (const auto& r : track)
                if (r.hasType (ids::REGION))
                    regions.add (r);
            for (auto r : regions)
            {
                if (auto right = model::splitRegion (r, timeline.marqueeEnd, &undoManager); right.isValid())
                    juce::ignoreUnused (right);
                auto middle = model::splitRegion (r, timeline.marqueeStart, &undoManager);
                auto inside = middle.isValid() ? middle : r;
                if ((double) inside[ids::start] >= timeline.marqueeStart - 1.0e-6 && model::regionEnd (inside) <= timeline.marqueeEnd + 1.0e-6)
                    model::deleteRegion (inside, &undoManager);
            }
        }
        timeline.clearMarquee();
        timeline.changed();
        return;
    }

    const auto regions = timeline.selectedRegionTrees();
    if (regions.isEmpty())
        return;

    undoManager.beginNewTransaction (regions.size() > 1 ? "Delete regions" : "Delete region");
    juce::Array<juce::ValueTree> tracks;
    for (auto region : regions)
    {
        tracks.addIfNotAlreadyThere (region.getParent());
        model::deleteRegion (region, &undoManager);
    }
    canvas.applyDragMode ({}, tracks);   // Shuffle closes the gaps
    timeline.selectOnlyRegion ({});
    timeline.changed();
}

void MainComponent::undo() { undoManager.undo(); }
void MainComponent::redo() { undoManager.redo(); }

//==============================================================================
// Transport
//==============================================================================
void MainComponent::togglePlay()
{
    if (engine.isRecording())
        finishRecording();

    if (engine.isPlaying())
    {
        engine.stop();

        // Pro Tools / Live / FL Studio workflow: back to where playback started.
        if (stopReturnsToStart)
        {
            engine.setPlayheadSeconds (playStartedAt);
            canvas.repaint();
        }
        return;
    }

    // With Cycle on, playback starts inside the cycle.
    if ((bool) project[ids::cycleEnabled])
    {
        const double start = project[ids::cycleStart], end = project[ids::cycleEnd];
        const auto now = engine.getPlayheadSeconds();
        if (now < start || now >= end)
            engine.setPlayheadSeconds (start);
    }

    playStartedAt = engine.getPlayheadSeconds();
    engine.play();
}

void MainComponent::toggleCycle()
{
    if (engine.isRecording())
        return; // the cycle is locked while recording

    project.setProperty (ids::cycleEnabled, ! (bool) project[ids::cycleEnabled], nullptr);
}

void MainComponent::toggleMetronome()
{
    // A live setting rather than an edit, so it isn't undoable.
    project.setProperty (ids::metronome, ! (bool) project[ids::metronome], nullptr);
}

void MainComponent::toggleRecord()
{
    if (engine.isRecording())
        finishRecording(); // punch out; playback carries on
    else
        beginRecording();
}

void MainComponent::beginRecording()
{
    const auto numInputs = engine.getNumActiveInputChannels();

    juce::Array<juce::ValueTree> armed;
    for (const auto& track : project)
        if ((bool) track[ids::armed])
            armed.add (track);

    // Nothing armed: arm the selected track, or make a new one.
    if (armed.isEmpty())
    {
        auto track = model::findById (project, timeline.selectedTrackId);

        if (! track.isValid())
        {
            undoManager.beginNewTransaction ("New track");
            track = model::addTrack (project, "Audio " + juce::String (model::numTracks (project) + 1), &undoManager);
            timeline.selectedTrackId = track[ids::id].toString();
            timeline.changed();
        }

        track.setProperty (ids::armed, true, nullptr);
        armed.add (track);
    }

    std::vector<AudioEngine::RecordRequest> requests;

    for (const auto& track : armed)
    {
        // Instrument tracks record what you play on a MIDI keyboard.
        if (model::isInstrumentTrack (track))
        {
            AudioEngine::RecordRequest request;
            request.trackId = track[ids::id].toString();
            request.midi = true;
            requests.push_back (request);
            continue;
        }

        // Recording another track's output (Track or Bus Output as the input): no interface input needed.
        if (const auto source = model::findById (project, track[ids::inputTrack].toString()); source.isValid() && source != track)
        {
            AudioEngine::RecordRequest request;
            request.trackId = track[ids::id].toString();
            request.file = nextTakeFile (track);
            request.numChannels = 2;
            request.sourceSlot = player.slotOf (source[ids::id].toString());
            if (request.sourceSlot >= 0)
            {
                requests.push_back (request);
                continue;
            }
        }

        if (numInputs == 0)
        {
            showError ("No audio input",
                       app::name + " can't hear any inputs. Click Audio to choose an input device.\n\n"
                       "On a Mac, also check System Settings > Privacy & Security > Microphone and allow " + app::name + ".");
            return;
        }

        const int first = track.getProperty (ids::input, 0);
        const int channels = (bool) track.getProperty (ids::inputStereo, false) ? 2 : 1;

        if (first + channels > numInputs)
        {
            showError ("Input not available",
                       "\"" + track[ids::name].toString() + "\" is set to record from an input that isn't active. "
                       "Right-click its R button to pick another input, or enable more inputs under Audio.");
            return;
        }

        AudioEngine::RecordRequest request { track[ids::id].toString(), nextTakeFile (track), first, channels, false };
        // Printed inserts (LUNA style): the input recorded through them.
        for (const auto& insert : model::insertsOf (model::findChain (project, track[ids::id].toString())))
            if ((bool) insert[ids::print] && ! (bool) insert[ids::bypass])
            {
                request.printSlot = player.slotOf (track[ids::id].toString());
                if (auto* plugin = effectRack.getPlugin (insert[ids::id].toString()))
                    request.printLatency += plugin->getLatencySamples();
            }
        // Input FX: recorded through (Wet), or the input as it comes (Dry), or both (the dry kept beside the take)
        const auto inputFx = model::insertsOf (model::findChain (project, model::inputOwner (track[ids::id].toString())));
        const auto record = track.getProperty (ids::inputFxRecord, "wet").toString();
        if ((bool) track.getProperty (ids::inputFxOn, true) && ! inputFx.isEmpty() && record != "dry")
        {
            request.printSlot = player.slotOf (track[ids::id].toString());
            const auto ultra = (bool) track.getProperty (ids::inputFxUltra, false);
            const auto skip = (double) track.getProperty (ids::inputFxSkipMs, 1.0) * engine.getSampleRate() / 1000.0;
            for (const auto& insert : inputFx)
                if (! (bool) insert[ids::bypass])
                    if (auto* plugin = effectRack.getPlugin (insert[ids::id].toString()))
                        if (const auto latency = plugin->getLatencySamples(); ! ultra || latency <= skip)
                            request.printLatency += latency;
            if (record == "both")
            {
                auto dry = request;
                dry.file = request.file.getSiblingFile (request.file.getFileNameWithoutExtension() + " (dry)" + request.file.getFileExtension());
                dry.printSlot = -1;
                dry.printLatency = 0;
                dry.dry = true;
                requests.push_back (dry);
            }
        }
        requests.push_back (request);
    }

    // Where recording begins: right here when punching in during playback;
    // otherwise at the playhead, or at the cycle start when Cycle is on.
    const auto rate = engine.getSampleRate();
    recordCycleOn = project[ids::cycleEnabled];
    recordCycleStart = project[ids::cycleStart];
    recordCycleEnd = project[ids::cycleEnd];

    const bool wasPlaying = engine.isPlaying();
    auto start = engine.getPlayheadSeconds();

    if (! wasPlaying && recordCycleOn && (start < recordCycleStart || start >= recordCycleEnd))
        start = recordCycleStart;

    // Autopunch: playback starts here (or a bar before the punch-in when we're past it); recording at the punch-in.
    auto playFrom = start;
    recordPunchOn = project[ids::autopunch];
    recordPunchIn = project.getProperty (ids::punchIn, 0.0);
    recordPunchOut = project.getProperty (ids::punchOut, 0.0);
    if (recordPunchOn && recordPunchOut > recordPunchIn)
    {
        const auto barLength = model::secondsPerBeat (project) * (int) project.getProperty (ids::timeSigNumerator, 4);
        if (! wasPlaying && (playFrom > recordPunchIn || playFrom < recordPunchIn - 4.0 * barLength))
            playFrom = juce::jmax (0.0, recordPunchIn - barLength);
        start = juce::jmax (recordPunchIn, wasPlaying ? engine.getPlayheadSeconds() : recordPunchIn);
    }
    else
    {
        recordPunchOn = false;
    }

    juce::String error;
    if (! engine.startRecording (requests, error, (juce::int64) std::llround (start * rate)))
    {
        showError ("Couldn't start recording", error);
        return;
    }

    if (! wasPlaying)
    {
        const bool countIn = project[ids::countIn];
        const auto barLength = model::secondsPerBeat (project) * (int) project.getProperty (ids::timeSigNumerator, 4)
                             * juce::jlimit (1, 2, (int) project.getProperty (ids::countInBars, 1));
        engine.setPlayheadSecondsAllowingNegative (countIn ? playFrom - barLength : playFrom);
        engine.play();
    }
}

void MainComponent::replaceUnder (const juce::ValueTree& region)
{
    // Replace mode: the new recording shortens, splits or removes what it covers.
    if (! (bool) project[ids::replaceMode] || ! region.isValid())
        return;
    model::clearOverlaps (region, [this] (const juce::ValueTree& r) { return fileCache.getLengthSeconds (juce::File (r[ids::file].toString())); },
                          &undoManager);
}

void MainComponent::finishRecording()
{
    const auto takes = engine.stopRecording();
    if (takes.empty())
        return;

    const auto rate = engine.getSampleRate();
    const auto latency = engine.getRoundTripLatencySamples() / rate;

    undoManager.beginNewTransaction ("Record");
    juce::ValueTree last;
    // Device latency, your calibration offset, and plugin latency (delay compensation).
    const auto totalLatency = latency + recordingOffsetMs / 1000.0 + engine.getPlaybackLatencySamples() / rate;
    const auto cycleLength = recordCycleEnd - recordCycleStart;

    std::map<juce::String, const AudioEngine::FinishedTake*> dryTakes;   // (Input FX's Both: the dry recordings, by track)
    for (const auto& take : takes)
        if (take.dry)
            dryTakes[take.trackId] = &take;

    for (const auto& take : takes)
    {
        auto track = model::findById (project, take.trackId);
        if (! track.isValid() || take.dry)
            continue; // the track was deleted while recording (the file stays on disk), or the dry one beside a take
        // (the dry recording beside this take, and how much earlier it is)
        const auto markDry = [&] (juce::ValueTree region)
        {
            if (const auto it = dryTakes.find (take.trackId); it != dryTakes.end() && region.isValid())
            {
                region.setProperty (ids::dryFile, it->second->file.getFullPathName(), &undoManager);
                region.setProperty (ids::dryShift, (double) (take.startSample - it->second->startSample) / rate, &undoManager);
            }
        };

        if (take.isMidi)
        {
            createMidiRegionFromTake (track, take, last);
            continue;
        }

        const auto pieces = model::splitRecording ((double) take.startSample / rate, (double) take.numSamples / rate,
                                                   totalLatency, recordCycleOn, recordCycleStart, recordCycleEnd);
        if (pieces.empty())
            continue;

        // One pass: an ordinary region (cut at the punch-out with Autopunch).
        if (pieces.size() == 1)
        {
            const auto& p = pieces.front();
            auto length = p.length;
            if (recordPunchOn)
                length = juce::jmin (length, recordPunchOut - p.timelineStart);
            if (length < model::minRegionLength)
                continue;
            auto region = model::addRegion (track, take.file, p.timelineStart, length, &undoManager);
            region.setProperty (ids::offset, p.fileOffset, &undoManager);
            markDry (region);
            replaceUnder (region);
            last = region;
            continue;
        }

        // Several passes over the cycle: whole passes become takes in one take
        // folder. A partial first pass (punched in mid-cycle) stays its own region,
        // and a last pass shorter than a quarter of the cycle is dropped.
        std::vector<double> takeOffsets;

        for (size_t i = 0; i < pieces.size(); ++i)
        {
            const auto& p = pieces[i];
            const bool startsAtCycle = std::abs (p.timelineStart - recordCycleStart) < 1e-6;
            const bool isLast = i == pieces.size() - 1;

            if (! startsAtCycle)
            {
                auto region = model::addRegion (track, take.file, p.timelineStart, p.length, &undoManager);
                region.setProperty (ids::offset, p.fileOffset, &undoManager);
                last = region;
            }
            else if (! isLast || p.length >= cycleLength * 0.25)
            {
                takeOffsets.push_back (p.fileOffset);
            }
        }

        if (takeOffsets.size() == 1)
        {
            auto region = model::addRegion (track, take.file, recordCycleStart, cycleLength, &undoManager);
            region.setProperty (ids::offset, takeOffsets.front(), &undoManager);
            replaceUnder (region);
            last = region;
        }
        else if (takeOffsets.size() > 1)
        {
            // The newest take plays, as in Logic.
            last = model::addTakeFolder (track, take.file, recordCycleStart, cycleLength, takeOffsets,
                                         (int) takeOffsets.size() - 1, &undoManager);
        }
    }

    if (last.isValid())
    {
        timeline.selectedRegionId = last[ids::id].toString();
        timeline.changed();
    }
}

juce::File MainComponent::recordingFolder() const
{
    // Saved projects record next to the project file; unsaved ones go to Music/Riff/Recordings.
    if (projectFile != juce::File())
        return projectFile.getParentDirectory().getChildFile ("Audio Files");

    return juce::File::getSpecialLocation (juce::File::userMusicDirectory)
               .getChildFile (app::name).getChildFile ("Recordings")
               .getChildFile (juce::File::createLegalFileName (project[ids::name].toString()));
}

juce::File MainComponent::nextTakeFile (const juce::ValueTree& track) const
{
    // Logic-style names: "Vocals#01.wav", "Vocals#02.wav", ...
    const auto folder = recordingFolder();
    const auto base = juce::File::createLegalFileName (track[ids::name].toString());

    for (int n = 1; n < 10000; ++n)
    {
        auto f = folder.getChildFile (base + "#" + juce::String (n).paddedLeft ('0', 2) + extensionForFileType (engine.getRecordFileType()));
        if (! f.exists())
            return f;
    }

    return folder.getNonexistentChildFile (base, extensionForFileType (engine.getRecordFileType()));
}

void MainComponent::returnToStart()
{
    engine.setPlayheadSeconds (0.0);
    timeline.scrollSeconds = 0.0;
    timeline.changed();
}

//==============================================================================
// Listeners and timer
//==============================================================================
void MainComponent::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    // Input FX's gain link: the chosen knob of the input chain turns the interface's own preamp
    if (tree.hasType (ids::INSERT) && interfaceControl.isConnected())
        if (const auto owner = tree.getParent()[ids::owner].toString(); owner.startsWith ("input:"))
            if (const auto track = project.getChildWithProperty (ids::id, owner.fromFirstOccurrenceOf (":", false, false)); track.hasType (ids::TRACK)
                && track[ids::inputFxLink].toString() == tree[ids::id].toString() + "|" + property.toString())
                if (const auto* info = findBuiltInEffect (tree[ids::effect].toString()))
                    for (const auto& param : info->params)
                        if (param.id == property.toString() && param.max > param.min)
                        {
                            const auto t = juce::jlimit (0.0f, 1.0f, ((float) tree[property] - param.min) / (param.max - param.min));
                            const int first = (int) track.getProperty (ids::input, 0) + 1;
                            for (int c = first; c <= first + ((bool) track.getProperty (ids::inputStereo, false) ? 1 : 0); ++c)
                                if (const auto p = interfaceControl.preamp (c); p.present)
                                    interfaceControl.setGain (c, p.minDb + t * (p.maxDb - p.minDb));
                        }

    if (tree == project && (property == ids::tempo || property == ids::masterGain || property == ids::timeSigNumerator
                            || property == ids::keyRoot || property == ids::keyMinor))
        refreshProjectControls();

    // Exclusive Solo (as in LUNA): soloing a track unsolos the others (except other selected tracks soloed with it).
    if (property == ids::solo && tree.hasType (ids::TRACK) && (bool) tree[ids::solo] && ! applyingExclusiveSolo
        && appProperties.getUserSettings()->getBoolValue ("exclusiveSolo", false))
    {
        const juce::ScopedValueSetter<bool> busy (applyingExclusiveSolo, true);
        const auto selected = timeline.selectedTrackIds();
        const bool inSelection = selected.contains (tree[ids::id].toString());
        for (auto other : project)
            if (other.hasType (ids::TRACK) && other != tree && (bool) other[ids::solo]
                && ! (inSelection && selected.contains (other[ids::id].toString())))
                other.setProperty (ids::solo, false, &undoManager);
    }

    // Menu ticks follow these.
    if (property == ids::cycleEnabled || property == ids::metronome || property == ids::countIn
        || property == ids::mute || property == ids::solo || property == ids::armed || property == ids::showAutomation)
        commandManager.commandStatusChanged();

    // A player region made longer or shorter plays to its new length (written again, in the same undo step).
    if (property == ids::length && tree.hasType (ids::REGION) && tree.hasProperty (generator::player::kind) && ! regeneratingPlayer)
    {
        const juce::ScopedValueSetter<bool> busy (regeneratingPlayer, true);
        generator::player::regenerate (tree, &undoManager);
    }

    markDirty();
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &timeline && timeline.viewOnly)
    {
        updateScrollBars();   // (only scrolled or zoomed: the selection, the editor and the menus are as they were)
        return;
    }
    if (source == &timeline)
    {
        mixer.setSelectedTracks (timeline.selectedTrackIds(), timeline.selectedTrackId);   // one selection, as in Logic

        // The open editor follows the selection: the selected MIDI region, or the one on the
        // selected instrument track under the playhead (else its first).
        if (pianoRoll.isVisible())
        {
            auto region = model::findById (project, timeline.selectedRegionId);
            if (! (region.isValid() && model::isMidiRegion (region)))
            {
                region = {};
                const auto track = model::findById (project, timeline.selectedTrackId);
                if (track.isValid() && model::isInstrumentTrack (track) && pianoRoll.getRegion().getParent() != track)
                {
                    const auto t = engine.getPlayheadSeconds();
                    for (const auto& r : track)
                        if (model::isMidiRegion (r) && (! region.isValid() || ((double) r[ids::start] <= t && t < model::regionEnd (r))))
                            region = r;
                }
            }
            if (region.isValid() && region != pianoRoll.getRegion())
                pianoRoll.setRegion (region);
        }
        updateScrollBars();
        commandManager.commandStatusChanged(); // the selection changed what the Track commands act on
    }
    else if (source == &fileCache)
    {
        canvas.repaint();   // "loading" labels go away
    }
    else if (source == &rack.getKnownPlugins())
    {
        mixer.getConsolePanel().setCandidates (console::findBusCompressors (visiblePluginTypes()));
        mixer.setStripCandidates (console::findChannelStrips (visiblePluginTypes()));
    }
    else if (source == commandManager.getKeyMappings())
    {
        saveKeyMappings();
    }
    else if (source == &undoManager)
    {
        undoButton.setEnabled (undoManager.canUndo());
        redoButton.setEnabled (undoManager.canRedo());
        undoButton.setTooltip (undoManager.canUndo() ? "Undo " + undoManager.getUndoDescription() : "Nothing to undo");
        redoButton.setTooltip (undoManager.canRedo() ? "Redo " + undoManager.getRedoDescription() : "Nothing to redo");
        commandManager.commandStatusChanged();
    }
    else
    {
        if (source == &engine.getDeviceManager())
            saveDeviceState();
        statusLabel.setText (deviceStatusText(), juce::dontSendNotification);
    }
}

void MainComponent::timerCallback()
{
    RIFF_PROFILE ("Main update");
    updateLiveMidiTrack();
    updatePerformance();
    updateQuickHelp();
    if (! verticalZoom.isMouseButtonDown() && ! horizontalZoom.isMouseButtonDown())
        syncZoomSliders();

    // Automation: passes start with playback (Write mode) and go into the project when it stops.
    if (! engine.isRenderingOffline())
    {
        automation.transportChanged (engine.isPlaying());
        automation.tick();
        headers.followAutomation (engine.getPlayheadSeconds());
        if (theme::slateSkin())
            headers.pushLevels ([this] (const juce::String& id) { return engine.takeTrackLevelForConsole (player.slotOf (id)); });
    }

    handleIncomingMidi();

    // Live Loops cells stop with the song.
    if (const auto playingNow = engine.isPlaying(); liveLoopsWasPlaying != playingNow)
    {
        if (! playingNow)
            player.clearLiveCells();
        liveLoopsWasPlaying = playingNow;
    }

    // Autosave every two minutes while there are unsaved changes.
    if (const auto now = juce::Time::getMillisecondCounter();
        autosaveMinutes > 0 && now - lastAutosaveMs > (juce::uint32) autosaveMinutes * 60000u)
    {
        lastAutosaveMs = now;
        if (changedSinceAutosave)
            autosave();
    }
    backupIfDue();
    if (inspector.isVisible())
        inspector.setTrack (project, model::findById (project, timeline.selectedTrackId)), inspector.setRegion (model::findById (project, timeline.selectedRegionId));
    if (smartControls != nullptr && smartControls->isVisible())
        smartControls->setTrack (project, model::findById (project, timeline.selectedTrackId));
    updateScreenRecording();


    // Eco mode: on battery? (asked every few seconds)
    if (++batteryCheck % 90 == 1 && eco::mode.load() == (int) eco::Mode::onBattery)
        eco::batteryNow = eco::runningOnBattery();

    // The display: in Eco mode 15 times a second, and still while the app isn't in front (the levels in between are
    // kept, so a peak isn't missed). What isn't display - recording, punching, automation - runs every time.
    const bool drawFrame = ! eco::skipFrame (ecoFrame);
    if (drawFrame)
    {
    const auto levels = engine.takeLevels();
    inputMeter.push (levels.inL, levels.inR);
    outputMeter.push (levels.outL, levels.outR);
    mixer.setMasterLevels (levels.outL, levels.outR);
    consoleMasterL = juce::jmax (consoleMasterL, levels.outL);
    consoleMasterR = juce::jmax (consoleMasterR, levels.outR);
    }
    mixerButton.setToggleState (mixer.isVisible(), juce::dontSendNotification);
    editorButton.setToggleState (pianoRoll.isVisible(), juce::dontSendNotification);
    inspectorButton.setToggleState (inspector.isVisible(), juce::dontSendNotification);
    libraryButton.setToggleState (libraryPanel != nullptr && libraryPanel->isVisible(), juce::dontSendNotification);
    smartButton.setToggleState (smartControls != nullptr && smartControls->isVisible(), juce::dontSendNotification);

    // (While the song renders offline, the playhead races ahead: keep showing where it was.)
    const bool offline = engine.isRenderingOffline();
    const auto playhead = offline ? juce::jmax (0.0, lastPaintedPlayhead) : engine.getPlayheadSeconds();
    if (drawFrame)
    {
        positionLabel.setText (formatPosition (playhead), juce::dontSendNotification);
        clockLabel.setText (formatClock (playhead), juce::dontSendNotification);
    }

    const bool playing = engine.isPlaying() && ! offline;
    if (playing != playButton.getToggleState() || engine.isRecording() != recordButton.getToggleState())
        repaint (0, toolbarTopRow, getWidth(), fullToolbarHeight - toolbarTopRow);   // the captions under the keys
    playButton.setToggleState (playing, juce::dontSendNotification);
    recordButton.setToggleState (engine.isRecording(), juce::dontSendNotification);
    clickButton.setToggleState ((bool) project[ids::metronome], juce::dontSendNotification);
    cycleButton.setToggleState ((bool) project[ids::cycleEnabled], juce::dontSendNotification);
    countInButton.setToggleState ((bool) project[ids::countIn], juce::dontSendNotification);
    punchButton.setToggleState ((bool) project[ids::autopunch], juce::dontSendNotification);
    replaceButton.setToggleState ((bool) project[ids::replaceMode], juce::dontSendNotification);

    // An input clipped while recording: stop (Clip Stop on), or at least say so.
    if (engine.isRecording() && engine.takeRecordingClipped())
    {
        if (engine.getStopOnClip())
        {
            finishRecording();
            statusLabel.setText ("Recording stopped: the input clipped (Clip Stop is on). Turn the input gain down and record again.", juce::dontSendNotification);
        }
        else
            statusLabel.setText ("The input clipped while recording (hit 0 dB). Turn on Clip Stop to stop recording when that happens.", juce::dontSendNotification);
    }

    // Autopunch: recording stops at the punch-out locator (the region is cut exactly there).
    if (engine.isRecording() && (bool) project[ids::autopunch] && ! recordCycleOn
        && engine.getPlayheadSeconds() >= (double) project.getProperty (ids::punchOut, 0.0))
        finishRecording();

    // While audio decodes in the background, say so in the status line.
    if (const bool loading = fileCache.isLoading(); loading || wasLoadingAudio)
    {
        statusLabel.setText (loading ? "Loading audio: " + fileCache.currentlyLoading() + "..." : deviceStatusText(),
                             juce::dontSendNotification);
        wasLoadingAudio = loading;
    }

    if (engine.takeRecordingOverflow())
        showError ("Recording glitch", "The disk couldn't keep up, so a moment of audio was lost. "
                                       "Try a larger buffer size under Audio, or record to a faster drive.");

    // Follow the playhead: page forward when it reaches the right edge (unless Catch is off).
    if (playing && timeline.catchPlayhead)
    {
        const auto x = timeline.timeToX (playhead);
        if (x > (float) canvas.getWidth() - 20.0f || x < 0.0f)
        {
            timeline.scrollSeconds = juce::jmax (0.0, playhead - 0.05 * canvas.getWidth() / timeline.pixelsPerSecond);
            timeline.viewMoved();
        }
    }

    // (no screen-frame callbacks lately - the window hidden, say: the playhead moves with this update instead)
    if (juce::Time::getMillisecondCounterHiRes() - lastScreenFrameMs > 250.0)
        movePlayhead (drawFrame, offline ? playhead : engine.updateShownPlayhead());
}

void MainComponent::screenFrame()
{
    // Each frame the screen shows (60, 120 or 144 a second, in step with it): the playhead moved on, smoothly
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (lastVBlankMs > 0.0 && now - lastVBlankMs < 250.0)
        screenGapAverage = screenGapAverage > 0.0f ? screenGapAverage + ((float) (now - lastVBlankMs) - screenGapAverage) * 0.05f
                                                   : (float) (now - lastVBlankMs);
    lastVBlankMs = now;
   #if JUCE_MAC && RIFF_GPU_DRAWING
    // A Mac screen faster than 60 Hz (120 Hz ProMotion, 144 Hz displays): OpenGL there is held to 60 frames a second,
    // so the window is drawn by macOS's own Core Animation instead - in step with every frame the screen shows.
    // (Unless you chose View > Draw with the Graphics Card yourself.)
    if (! screenRateChecked && ++screenFramesSeen > 90 && screenGapAverage > 0.0f)
    {
        screenRateChecked = true;
        if (gpuDrawing && 1000.0f / screenGapAverage > 75.0f
            && ! appProperties.getUserSettings()->getBoolValue ("gpuDrawingChosen", false))
            setGpuDrawing (false);
    }
   #endif
    if (eco::active() && now - lastScreenFrameMs < 30.0)
        return;   // (Eco mode: 30 a second is plenty)
    lastScreenFrameMs = now;
    if (engine.isRenderingOffline())
        return;
    movePlayhead (true, engine.updateShownPlayhead());
}

void MainComponent::movePlayhead (bool drawFrame, double playhead)
{
    if (! drawFrame)
        return;
    // As a layer over the window (macOS, as Logic): the graphics card moves the line, the tracks aren't drawn again.
    // (While recording the canvas is drawn anyway - the new region grows.)
    const bool layered = ! engine.isRecording()
                      && playheadLayer.place (canvas.getLocalBounds().toFloat(), timeline.timeToX (playhead), true);
    if (! layered)
        playheadLayer.hide();
    if (layered != canvas.playheadAsLayer)
    {
        canvas.playheadAsLayer = layered;
        canvas.repaint();
    }
    if (layered)
    {
        lastPaintedPlayhead = playhead;
        if (pianoRoll.isShowing())
            pianoRoll.playheadMoved();
        return;
    }
    if (! juce::exactlyEqual (playhead, lastPaintedPlayhead))
    {
        // Only the strips where the playhead was and is now are drawn again (not every track and region).
        const auto oldX = juce::roundToInt (timeline.timeToX (lastPaintedPlayhead)), newX = juce::roundToInt (timeline.timeToX (playhead));
        lastPaintedPlayhead = playhead;
        if (engine.isRecording())
            canvas.repaint();   // the new region grows as you record
        else
        {
            canvas.repaintPlayhead ({ oldX - 8, 0, 16, canvas.getHeight() });
            canvas.repaintPlayhead ({ newX - 8, 0, 16, canvas.getHeight() });
        }
        if (pianoRoll.isShowing())
            pianoRoll.playheadMoved();   // (its playhead: just the strips it moves across)
    }
}

juce::String MainComponent::formatPosition (double seconds) const
{
    // Bars.Beats.16ths (from the tempo) and minutes:seconds
    const auto beatLength = model::secondsPerBeat (project);
    const int beatsPerBar = project.getProperty (ids::timeSigNumerator, 4);

    if (seconds < 0.0) // count-in: show the beats left
        return "- " + juce::String ((int) std::ceil (-seconds / beatLength - 1e-9)) + " -";

    juce::ignoreUnused (beatsPerBar);
    const auto position = model::barPositionAt (project, seconds);
    const auto bar = position.bar, beat = position.beat, sixteenth = position.sixteenth;

    return juce::String::formatted ("%3d  %d  %d", bar, beat, sixteenth);
}

juce::String MainComponent::formatClock (double seconds) const
{
    const auto totalMs = (juce::int64) std::llround (juce::jmax (0.0, seconds) * 1000.0);
    return juce::String::formatted ("%02d:%02d:%02d.%03d", (int) (totalMs / 3600000), (int) (totalMs / 60000) % 60,
                                    (int) (totalMs / 1000) % 60, (int) (totalMs % 1000));
}

juce::String MainComponent::deviceStatusText() const
{
    auto* device = const_cast<AudioEngine&> (engine).getDeviceManager().getCurrentAudioDevice();

    if (device == nullptr)
        return "No audio device open - click Audio to choose one";

    const auto sr = device->getCurrentSampleRate();
    const auto bs = device->getCurrentBufferSizeSamples();
    const auto latencyMs = 1000.0 * (device->getInputLatencyInSamples() + device->getOutputLatencyInSamples() + 2 * bs) / sr;

    return device->getName() + "  |  " + juce::String (sr / 1000.0, 1) + " kHz  |  buffer " + juce::String (bs)
         + "  |  ~" + juce::String (latencyMs, 1) + " ms round trip"
         + "        Drag regions to move (hold Cmd to skip the grid), drag edges to trim, Cmd+scroll to zoom";
}

//==============================================================================
// Instruments and MIDI
//==============================================================================
void MainComponent::createMidiRegionFromTake (juce::ValueTree track, const AudioEngine::FinishedTake& take, juce::ValueTree& last)
{
    const auto rate = engine.getSampleRate();
    const auto start = (double) take.startSample / rate;
    const auto length = (double) take.numSamples / rate;

    // With Cycle on, passes overlap and their notes merge into one region over the cycle.
    const bool wrapped = recordCycleOn && start < recordCycleEnd && start + length > recordCycleEnd;
    const auto regionStart = wrapped ? juce::jmin (start, recordCycleStart) : start;
    const auto regionEnd = wrapped ? recordCycleEnd : start + length;

    std::vector<model::RecordedMidiEvent> events;
    for (const auto& e : take.midiEvents)
        events.push_back ({ (double) e.sample / rate, e.status, e.data1, e.data2 });

    const auto notes = model::notesFromEvents (events, regionStart, regionEnd);

    // Controllers and pitch bend you played come along too.
    struct Controller { int controller; double time, value; };
    std::vector<Controller> controllers;
    for (const auto& e : events)
    {
        const auto type = e.status & 0xf0;
        if (e.time < regionStart || e.time > regionEnd)
            continue;
        if (type == 0xb0 && e.data1 < 120)
            controllers.push_back ({ e.data1, e.time - regionStart, e.data2 / 127.0 });
        else if (type == 0xe0)
            controllers.push_back ({ model::pitchBend, e.time - regionStart, ((e.data2 << 7) | e.data1) / 16383.0 });
    }

    if (notes.empty() && controllers.empty())
        return;

    auto region = model::addMidiRegion (track, regionStart, regionEnd - regionStart, &undoManager);
    for (const auto& n : notes)
        model::addNote (region, n.pitch, n.start, n.length, n.velocity, &undoManager);
    for (const auto& c : controllers)
        model::addControllerEvent (region, c.controller, c.time, c.value, &undoManager);

    // Merge: played over a MIDI region, it joins it (otherwise, with Replace, it replaces what's under it).
    if ((bool) project[ids::midiMerge])
    {
        juce::Array<juce::ValueTree> overlapping { region };
        for (const auto& r : track)
            if (r != region && model::isMidiRegion (r) && (double) r[ids::start] < model::regionEnd (region) && model::regionEnd (r) > (double) region[ids::start])
                overlapping.add (r);
        if (overlapping.size() > 1)
            if (auto joined = model::joinRegions (overlapping, &undoManager); joined.isValid())
                region = joined;
    }
    else
    {
        replaceUnder (region);
    }

    last = region;
}

void MainComponent::updateLiveMidiTrack()
{
    // Your MIDI keyboard plays the first armed instrument track, otherwise the
    // selected one (or the one open in the piano roll).
    juce::String target;

    for (const auto& track : project)
        if (model::isInstrumentTrack (track) && (bool) track[ids::armed])
        {
            target = track[ids::id].toString();
            break;
        }

    if (target.isEmpty())
    {
        const auto selected = model::findById (project, timeline.selectedTrackId);
        if (model::isInstrumentTrack (selected))
            target = selected[ids::id].toString();
        else if (pianoRoll.isVisible() && pianoRoll.getRegion().isValid())
            target = pianoRoll.getRegion().getParent()[ids::id].toString();
    }

    player.setLiveMidiTrack (target);
}

void MainComponent::openAudioEditor (juce::ValueTree region)
{
    timeline.selectedRegionId = region[ids::id].toString();
    timeline.selectedTrackId = region.getParent()[ids::id].toString();
    timeline.changed();

    const bool flexPitch = audioPane != nullptr ? audioPane->showsFlexPitch() : lastAudioPaneFlexPitch;
    if (audioPane != nullptr && audioPane->getRegion() == region && audioPane->isVisible())
        return;
    if (editorWindow == nullptr && pianoRoll.isVisible())
    {
        pianoRoll.setRegion ({});
        pianoRoll.setVisible (false);
    }
    if (mixerWindow == nullptr)
        mixer.setVisible (false);

    audioPane = std::make_unique<AudioEditorPanel> (region, undoManager, engine.getFormatManager(), recordingFolder().getChildFile ("Edits"));
    audioPane->liveCache = &fileCache;
    audioPane->playheadSeconds = [this] { return engine.getPlayheadSeconds(); };
    audioPane->setPlayheadSeconds = [this] (double t) { engine.setPlayheadSeconds (juce::jmax (0.0, t)); };
    audioPane->isPlaying = [this] { return engine.isPlaying(); };
    addAndMakeVisible (*audioPane);
    if (flexPitch)
        audioPane->showFlexPitch (true);
    resized();
    commandManager.commandStatusChanged();
}

void MainComponent::closeAudioEditor()
{
    if (audioPane == nullptr)
        return;
    lastAudioPaneFlexPitch = audioPane->showsFlexPitch();
    audioPane.reset();
    resized();
    canvas.grabKeyboardFocus();
    commandManager.commandStatusChanged();
}

void MainComponent::openPianoRoll (juce::ValueTree region)
{
    closeAudioEditor();
    timeline.selectedRegionId = region[ids::id].toString();
    timeline.selectedTrackId = region.getParent()[ids::id].toString();
    timeline.changed();

    if (editorWindow != nullptr)
    {
        // The editor has its own window: show the region there.
        pianoRoll.setRegion (region);
        editorWindow->setName ("Editor: " + region[ids::name].toString());
        editorWindow->toFront (true);
        commandManager.commandStatusChanged();
        return;
    }
    if (mixerWindow == nullptr)
        mixer.setVisible (false);
    pianoRoll.setVisible (true);
    resized();
    pianoRoll.setRegion (region);
    pianoRoll.grabKeyboardFocus();
    commandManager.commandStatusChanged();
}

void MainComponent::closePianoRoll()
{
    if (editorWindow != nullptr)
    {
        dockEditor();
        return;
    }
    if (! pianoRoll.isVisible())
        return;

    pianoRoll.setRegion ({});
    pianoRoll.setVisible (false);
    resized();
    canvas.grabKeyboardFocus();
    commandManager.commandStatusChanged();
}

void MainComponent::showOutputsMenu (juce::ValueTree track, juce::Component& target)
{
    const auto names = rack.outputNamesOf (track[ids::id].toString());
    const auto existing = model::multiOutputsOf (project, track);
    const auto has = [existing] (int pair)
    {
        for (const auto& t : existing)
            if ((int) t.getProperty (ids::multiPair, 1) == pair)
                return true;
        return false;
    };
    const auto shortName = [names] (int pair) { return names[pair].upToFirstOccurrenceOf (" (", false, false); };
    const auto add = [this, track, shortName] (juce::Array<int> pairs)
    {
        undoManager.beginNewTransaction ("Multi-output");
        for (const auto pair : pairs)
        {
            model::addMultiOutput (project, track, pair, track[ids::name].toString() + " " + shortName (pair), &undoManager);
            // a studio instrument's part goes out to its new channel straight away (as Logic's multi-output kits)
            if (studiostate::isStudio (track))
                studiostate::getOrCreate (track, &undoManager).setProperty ("p" + juce::String (pair - 1) + "out", 1.0f, &undoManager);
        }
    };

    juce::PopupMenu menu;
    menu.addSectionHeader (track[ids::name].toString() + ": outputs");
    int next = -1;
    juce::Array<int> missing;
    for (int pair = 1; pair < names.size(); ++pair)
        if (! has (pair))
        {
            missing.add (pair);
            if (next < 0) next = pair;
        }
    menu.addItem (next > 0 ? "Add Next Output (" + names[next] + ")" : juce::String ("Add Next Output"), next > 0, false,
                  [add, next] { add ({ next }); });
    menu.addItem ("Add All Outputs (" + juce::String (names.size() - 1) + ")", ! missing.isEmpty(), false, [add, missing] { add (missing); });
    menu.addItem ("Remove Unused Outputs", ! existing.isEmpty(), false, [this, track, names]
    {
        // the channels past the instrument's outputs now, or with nothing on them (no inserts, sends or automation)
        undoManager.beginNewTransaction ("Multi-output");
        for (auto t : model::multiOutputsOf (project, track))
        {
            const auto chain = model::findChain (project, t[ids::id].toString());
            const bool used = (int) t.getProperty (ids::multiPair, 1) < names.size()
                              && (model::insertsOf (chain).size() > 0 || model::sendsOf (chain).size() > 0);
            if (! used)
                model::deleteTrack (t, &undoManager);
        }
    });
    menu.addSeparator();
    juce::PopupMenu each;
    for (int pair = 1; pair < names.size(); ++pair)
        each.addItem (names[pair], ! has (pair), has (pair), [add, pair] { add ({ pair }); });
    menu.addSubMenu ("Outputs", each, names.size() > 1);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target));
}

void MainComponent::showInstrumentMenu (juce::ValueTree track, juce::Component& target)
{
    const bool isPlugin = track[ids::instrument].toString() == "plugin";
    const auto currentDescription = track[ids::pluginDescription].toString();

    juce::PopupMenu menu;
    menu.addItem (isPlugin ? "Show plugin window" : "Show instrument window", [this, track] { openInstrumentWindow (track); });
    menu.addSeparator();

    const auto kind = track[ids::instrument].toString();
    if (kind == "synth" || kind == "drums" || kind == "sampler")
        menu.addItem ("(this track's old built-in " + juce::String (kind == "drums" ? "Drum Kit" : kind == "sampler" ? "Sampler" : "Synth")
                      + " is retired: choose another instrument)", false, false, [] {});
    {
        // the studio instruments
        juce::PopupMenu studioMenu;
        for (const auto& k : studio::kinds())
            studioMenu.addItem (studio::displayName (k), true, kind == studiostate::prefix + k, [this, track, k]() mutable
            {
                undoManager.beginNewTransaction ("Choose instrument");
                track.setProperty (ids::instrument, studiostate::prefix + k, &undoManager);
                studiostate::getOrCreate (track, &undoManager);
                juce::Timer::callAfterDelay (300, [safe = juce::Component::SafePointer<MainComponent> (this), track]
                {
                    if (safe != nullptr)
                        safe->openInstrumentWindow (track);
                });
            });
        menu.addSubMenu ("Studio Instruments", studioMenu);
    }
    menu.addItem ("Nemix (wavetable synth)", true, kind == "nemix", [this, track]() mutable
    {
        undoManager.beginNewTransaction ("Choose instrument");
        track.setProperty (ids::instrument, "nemix", &undoManager);
        juce::Timer::callAfterDelay (300, [safe = juce::Component::SafePointer<MainComponent> (this), track]
        {
            if (safe != nullptr)
                safe->openInstrumentWindow (track);
        });
    });
    // Instrument plugins found by the scanner, grouped by maker.
    std::map<juce::String, juce::PopupMenu> byMaker;
    int numInstruments = 0;

    for (const auto& type : visiblePluginTypes())
    {
        if (! type.isInstrument)
            continue;

        ++numInstruments;
        const auto xml = type.createXml()->toString (juce::XmlElement::TextFormat().singleLine());
        const auto label = type.name + "  (" + type.pluginFormatName + ")";

        byMaker[type.manufacturerName.isNotEmpty() ? type.manufacturerName : "Other"]
            .addItem (label, true, isPlugin && xml == currentDescription, [this, track, xml]() mutable
            {
                undoManager.beginNewTransaction ("Choose instrument");
                track.setProperty (ids::instrument, "plugin", &undoManager);
                track.setProperty (ids::pluginDescription, xml, &undoManager);
                track.setProperty (ids::pluginState, juce::String(), &undoManager);

                // Open the plugin's window once it has loaded.
                juce::Timer::callAfterDelay (600, [safe = juce::Component::SafePointer<MainComponent> (this), track]
                {
                    if (safe != nullptr)
                        safe->openInstrumentWindow (track);
                });
            });
    }

    if (numInstruments > 0)
    {
        juce::PopupMenu plugins;
        for (auto& [maker, sub] : byMaker)
            plugins.addSubMenu (maker, sub);
        menu.addSubMenu ("Plugins", plugins);
    }
    else
    {
        menu.addItem ("No plugins yet. Scan for them first.", false, false, [] {});
    }

    menu.addSeparator();
    menu.addItem ("Scan for plugins...", [this] { showPluginScanner(); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target));
}

void MainComponent::openInstrumentWindow (const juce::ValueTree& track)
{
    const auto id = track[ids::id].toString();

    if (auto it = editorWindows.find (id); it != editorWindows.end())
    {
        it->second->toFront (true);
        return;
    }

    auto closer = [this, id]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this), id]
        {
            if (safe != nullptr)
                safe->editorWindows.erase (id);
        });
    };

    const auto title = track[ids::name].toString();

    // A studio instrument: its own window (the picture, the knobs, the screen, the MIX tab)
    if (studiostate::isStudio (track))
    {
        StudioPanel::Host host;
        host.instrument = [this, id] { return rack.getStudio (id); };
        host.chooseEffect = consoleHost.chooseEffect;
        host.openInsert = consoleHost.openInsert;
        host.playNote = [this, id] (int note, int velocity, bool on)
        {
            if (player.getLiveMidiTrack() != id)
                player.setLiveMidiTrack (id);
            if (note < 0)
            {
                // a pedal key (sustain, sostenuto, soft): latched on and off
                auto& down = studioPedals[-note];
                down = ! down;
                engine.sendLiveMidi (juce::MidiMessage::controllerEvent (1, -note, down ? 127 : 0));
                return;
            }
            engine.sendLiveMidi (on ? juce::MidiMessage::noteOn (1, note, (juce::uint8) juce::jlimit (1, 127, velocity))
                                    : juce::MidiMessage::noteOff (1, note));
        };
        host.slicesToBeatPad = [this, title] (const juce::Array<juce::File>& slices)
        {
            auto pad = addStudioTrack ("beatpad", title + " Slices");
            auto tree = studiostate::getOrCreate (pad, &undoManager);
            for (int i = 0; i < slices.size(); ++i)
                tree.setProperty (studiostate::fileProperty (i), slices[i].getFullPathName(), &undoManager);
        };
        auto* panel = new StudioWindow (project, track, undoManager, host);
        auto window = std::make_unique<EditorWindow> (title + " - " + studio::displayName (studiostate::kindOf (track)), panel, true, closer);
        const auto natural = StudioWindow::naturalSize (studiostate::kindOf (track));
        window->setResizeLimits (natural.getWidth() / 2, natural.getHeight() / 2, natural.getWidth() * 2, natural.getHeight() * 2);
        if (auto* constrainer = window->getConstrainer())
            constrainer->setFixedAspectRatio ((double) natural.getWidth() / (double) natural.getHeight());
        window->setPinned (EditorWindow::pinByDefault);
        editorWindows[id] = std::move (window);
        return;
    }

    if (track[ids::instrument].toString() == "plugin")
    {
        auto* plugin = rack.getPlugin (id);
        if (plugin == nullptr)
        {
            showError ("Plugin not loaded yet", "The plugin is still loading, or it failed to load. Try again in a moment.");
            return;
        }

        // The plugin's face under a header (Editor / Controls, and its parameters for MIDI Learn).
        auto* host = new PluginHostPanel (*plugin, plugin->createEditorAndMakeActive(), { project, id, {}, &undoManager });
        editorWindows[id] = std::make_unique<EditorWindow> (title + ": " + plugin->getName(), host, host->isResizableHost(), closer);
        editorWindows[id]->setPinned (EditorWindow::pinByDefault);
        return;
    }

    if (track[ids::instrument].toString() == "nemix")
    {
        auto* panel = new NemixPanel (track, undoManager, [this, id] { return rack.getNemix (id); });
        editorWindows[id] = std::make_unique<EditorWindow> (title + ": Nemix", panel, false, closer);
        editorWindows[id]->setPinned (EditorWindow::pinByDefault);
        return;
    }

    const auto kind = track[ids::instrument].toString();
    const auto name = kind == "drums" ? juce::String ("Drum Kit") : kind == "sampler" ? juce::String ("Sampler") : app::synthName;
    editorWindows[id] = std::make_unique<EditorWindow> (title + ": " + name,
                                                        new SynthPanel (track, undoManager, kind == "drums" || kind == "sampler" ? kind : juce::String ("synth")),
                                                        false, closer);
}

juce::File MainComponent::pluginScanCrashFile()
{
    return appProperties.getUserSettings()->getFile().getSiblingFile ("PluginScanCrashes.txt");
}

void MainComponent::saveKnownPlugins()
{
    if (auto xml = rack.getKnownPlugins().createXml())
        appProperties.getUserSettings()->setValue ("knownPlugins", xml.get());
    appProperties.saveIfNeeded();
}

void MainComponent::showPluginScanner()
{
    if (scannerWindow != nullptr)
    {
        scannerWindow->toFront (true);
        return;
    }

    // If a plugin crashes Riff while scanning, it's listed in this file and skipped next time.
    const auto deadMansPedal = appProperties.getUserSettings()->getFile().getSiblingFile ("PluginScanCrashes.txt");

    auto* list = new juce::PluginListComponent (rack.getFormatManager(), rack.getKnownPlugins(),
                                                deadMansPedal, appProperties.getUserSettings(), true);
    list->setSize (760, 520);

    // Closing the window saves the list for next time.
    scannerWindow = std::make_unique<EditorWindow> ("Plugins (use Options to scan)", list, true, [this]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)]
        {
            if (safe == nullptr)
                return;
            if (auto xml = safe->rack.getKnownPlugins().createXml())
                safe->appProperties.getUserSettings()->setValue ("knownPlugins", xml.get());
            safe->appProperties.saveIfNeeded();
            safe->scannerWindow.reset();
        });
    });
}

//==============================================================================
// Mixer and effects
//==============================================================================
void MainComponent::showMixer()
{
    if (mixerWindow != nullptr)
    {
        mixerWindow->toFront (true);
        return;
    }
    if (editorWindow == nullptr)
        closePianoRoll();
    closeAudioEditor();
    mixer.setVisible (true);
    resized();
    commandManager.commandStatusChanged();
}

void MainComponent::closeMixer()
{
    if (mixerWindow != nullptr)
    {
        dockMixer();
        return;
    }
    mixer.setVisible (false);
    resized();
    canvas.grabKeyboardFocus();
    commandManager.commandStatusChanged();
}

void MainComponent::toggleMixer()
{
    // Audio Terminal: the mixer is the Analog Console (X opens it, filling the screen, and closes it); the mixer
    // pane under the tracks isn't used
    if (mixer.isVisible())
        closeMixer();
    openAnalogConsole();
}

void MainComponent::showEffectMenu (const juce::String& owner, int slot, juce::ValueTree existing, juce::Component& target)
{
    // Puts the chosen effect in the slot (replacing what's there), as one undo step.
    // With several channels selected (and this one among them), every one of them gets it, in the same slot (as in Logic).
    juce::StringArray owners { owner };
    if (auto track = model::findById (project, owner); track.isValid())
        for (const auto& t : routing::actingTracks (project, track, timeline.selectedTrackIds()))
            owners.addIfNotAlreadyThere (t[ids::id].toString());

    auto place = [this, owner, chosenOwners = owners, slot, existing] (std::function<juce::ValueTree (juce::ValueTree chain, int index)> make)
    {
        // Option held as you choose (as in Pro Tools and Cubase): every selected track gets it too.
        auto owners = chosenOwners;
        if (juce::ModifierKeys::getCurrentModifiersRealtime().isAltDown())
            for (const auto& id : timeline.selectedTrackIds())
                if (auto t = model::findById (project, id); t.isValid() && ! model::isVcaTrack (t))
                    owners.addIfNotAlreadyThere (id);

        undoManager.beginNewTransaction (existing.isValid() ? "Replace effect" : "Add effect");
        const auto targetSlot = existing.isValid() ? model::insertSlot (existing) : slot;
        for (const auto& other : owners)
            if (other != owner)
                model::placeInsert (model::chainFor (project, other), targetSlot, make, &undoManager);

        // It goes in the slot you clicked, and stays there (as in Logic), even with empty slots above it.
        auto chain = model::chainFor (project, owner);
        auto insert = model::placeInsert (chain, targetSlot, make, &undoManager);

        // Open its window (plugins need a moment to load).
        juce::Timer::callAfterDelay (insert[ids::kind].toString() == model::pluginKind ? 600 : 50,
                                     [safe = juce::Component::SafePointer<MainComponent> (this), insert]
        {
            if (safe != nullptr && insert.getParent().isValid())
                safe->openInsertWindow (insert);
        });
    };

    // The chooser with a search field (as in Logic): built-in effects, then every plugin found.
    std::vector<PluginPicker::Entry> entries;
    for (const auto& info : builtInEffects())
    {
        PluginPicker::Entry e { info.name, (info.category == "Classic Compressors" || info.category == "Mastering Compressors") ? info.category : juce::String (app::effectsName), {}, [this, place, type = info.type]
        {
            place ([this, type] (juce::ValueTree chain, int index) { return model::addBuiltinInsert (chain, type, index, &undoManager); });
        } };
        e.category = info.category.isNotEmpty() ? info.category : PluginPicker::categoryOf ({}, info.name);
        e.key = "builtin:" + info.type;
        entries.push_back (std::move (e));
    }

    for (const auto& type : visiblePluginTypes())
    {
        if (type.isInstrument)
            continue;
        const auto xml = type.createXml()->toString (juce::XmlElement::TextFormat().singleLine());
        const auto format = type.pluginFormatName == "AudioUnit" ? juce::String ("AU") : type.pluginFormatName;
        PluginPicker::Entry e { type.name, type.manufacturerName.isNotEmpty() ? type.manufacturerName : "Other", format, [this, place, xml]
        {
            place ([this, xml] (juce::ValueTree chain, int index) { return model::addPluginInsert (chain, xml, index, &undoManager); });
        } };
        e.category = PluginPicker::categoryOf (type.category, type.name);
        e.key = type.createIdentifierString();
        entries.push_back (std::move (e));
    }

    std::function<void()> remove;
    if (existing.isValid())
        remove = [this, existing]
        {
            undoManager.beginNewTransaction ("Remove effect");
            model::removeInsert (existing, &undoManager);
        };

    // Favorites and the chosen view are kept between sessions.
    PluginPicker::Settings settings;
    settings.favorites = juce::StringArray::fromLines (appProperties.getUserSettings()->getValue ("pluginFavorites"));
    settings.favorites.removeEmptyStrings();
    settings.view = (PluginPicker::View) juce::jlimit (0, 3, appProperties.getUserSettings()->getIntValue ("pluginView", 1));
    settings.collapsed = juce::StringArray::fromLines (appProperties.getUserSettings()->getValue ("pluginFoldersClosed"));
    settings.collapsed.removeEmptyStrings();
    auto picker = std::make_unique<PluginPicker> (std::move (entries), [this] { showPluginScanner(); }, remove, settings,
                                                  [this] (const PluginPicker::Settings& changed)
    {
        appProperties.getUserSettings()->setValue ("pluginFavorites", changed.favorites.joinIntoString ("\n"));
        appProperties.getUserSettings()->setValue ("pluginView", (int) changed.view);
        appProperties.getUserSettings()->setValue ("pluginFoldersClosed", changed.collapsed.joinIntoString ("\n"));
    });
    juce::CallOutBox::launchAsynchronously (std::move (picker), target.getScreenBounds(), nullptr);
}

void MainComponent::addExtensionItems (juce::PopupMenu& menu, juce::Array<juce::ValueTree> regions)
{
    if (! araAvailable())
        return;
    bool anyMarked = false;
    for (const auto& r : regions)
        anyMarked = anyMarked || (bool) r[ids::araEdit];

    int found = 0;
    for (const auto& d : visiblePluginTypes())
        if (d.hasARAExtension && ! d.isInstrument)
        {
            ++found;
            menu.addItem (d.name + "  (" + (d.pluginFormatName == "AudioUnit" ? juce::String ("AU") : d.pluginFormatName) + ")",
                          [this, regions, d] { applyExtension (regions, d); });
        }
    if (found == 0)
        menu.addItem ("No ARA plugins found (Melodyne, VocAlign, RX...)", false, false, [] {});
    if (anyMarked)
    {
        menu.addSeparator();
        menu.addItem ("Remove Extension", [this, regions] { removeExtension (regions); });
    }
}

void MainComponent::applyExtension (juce::Array<juce::ValueTree> regions, const juce::PluginDescription& plugin)
{
    auto xml = plugin.createXml();
    if (xml == nullptr)
        return;
    const auto description = xml->toString (juce::XmlElement::TextFormat().singleLine());
    undoManager.beginNewTransaction ("Extension: " + plugin.name);

    juce::ValueTree toOpen;
    std::set<juce::String> done;
    for (auto region : regions)
    {
        if (model::isMidiRegion (region))
            continue;
        region.setProperty (ids::araEdit, true, &undoManager);
        auto track = region.getParent();
        const auto trackId = track[ids::id].toString();
        if (! done.insert (trackId).second)
            continue;

        // The plugin on the track (once): in the first free insert slot, marked as an Extension.
        auto chain = model::chainFor (project, trackId);
        juce::ValueTree insert;
        for (const auto& i : model::insertsOf (chain))
            if (i[ids::pluginDescription].toString() == description)
                insert = i;
        if (! insert.isValid())
        {
            int slot = 0;
            while (model::insertAtSlot (chain, slot).isValid() && slot < 15)
                ++slot;
            insert = model::placeInsert (chain, slot, [this, description] (juce::ValueTree c, int index)
            {
                return model::addPluginInsert (c, description, index, &undoManager);
            }, &undoManager);
            insert.setProperty ("araExtension", true, &undoManager);
        }
        if (! toOpen.isValid())
            toOpen = insert;
    }

    // Its editor opens once it has the regions (as Cubase opens it in the lower zone).
    if (toOpen.isValid())
        juce::Timer::callAfterDelay (1200, [safe = juce::Component::SafePointer<MainComponent> (this), toOpen]
        {
            if (safe != nullptr && toOpen.getParent().isValid())
                safe->openInsertWindow (toOpen);
        });
    statusLabel.setText (plugin.name + " is working on " + juce::String (regions.size()) + (regions.size() == 1 ? " region" : " regions")
                         + "; the rest of the track plays as before.", juce::dontSendNotification);
}

void MainComponent::removeExtension (juce::Array<juce::ValueTree> regions)
{
    undoManager.beginNewTransaction ("Remove Extension");
    std::set<juce::String> tracks;
    std::set<juce::String> leaving;
    for (const auto& region : regions)
    {
        tracks.insert (region.getParent()[ids::id].toString());
        leaving.insert (region[ids::id].toString());
    }
    // A track with no Extension regions left loses the plugin it was given as one - taken out first (its window closed,
    // then the plugin), so it never has to take on the whole track's audio on its way out
    for (const auto& id : tracks)
    {
        auto track = model::findById (project, id);
        if (! track.isValid())
            continue;
        bool othersStay = false;
        for (const auto& r : track)
            othersStay = othersStay || (r.hasType (ids::REGION) && (bool) r[ids::araEdit] && leaving.count (r[ids::id].toString()) == 0);
        if (othersStay)
            continue;
        for (const auto& insert : model::insertsOf (model::findChain (project, id)))
            if ((bool) insert.getProperty ("araExtension", false))
            {
                editorWindows.erase (insert[ids::id].toString());
                model::removeInsert (insert, &undoManager);
            }
    }
    for (auto region : regions)
        region.setProperty (ids::araEdit, false, &undoManager);
}

void MainComponent::copyInsertToSelected (juce::ValueTree insert)
{
    if (! insert.isValid())
        return;
    effectRack.storePluginStates (model::mixerOf (project));   // (its settings as they are now)
    const auto from = insert.getParent()[ids::owner].toString();
    const auto slot = model::insertSlot (insert);
    int copies = 0;
    undoManager.beginNewTransaction ("Copy plugin to selected channels");
    for (const auto& id : timeline.selectedTrackIds())
    {
        auto track = model::findById (project, id);
        if (id == from || ! track.isValid() || model::isVcaTrack (track))
            continue;
        model::placeInsert (model::chainFor (project, id), slot, [this, &insert] (juce::ValueTree chain, int index)
        {
            auto copy = insert.createCopy();
            copy.setProperty (ids::id, juce::Uuid().toString(), nullptr);
            copy.removeProperty (ids::araArchive, nullptr);
            chain.addChild (copy, index, &undoManager);
            return copy;
        }, &undoManager);
        ++copies;
    }
    statusLabel.setText (copies > 0 ? "Copied to " + juce::String (copies) + (copies == 1 ? " channel" : " channels")
                                    : juce::String ("Select the channels to copy it to first (Shift- or Cmd-click their names), then Option-click the plugin"),
                         juce::dontSendNotification);
}

void MainComponent::openInsertWindow (const juce::ValueTree& insert)
{
    const auto id = insert[ids::id].toString();

    if (auto it = editorWindows.find (id); it != editorWindows.end())
    {
        it->second->toFront (true);
        return;
    }

    auto closer = [this, id]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this), id]
        {
            if (safe != nullptr)
                safe->editorWindows.erase (id);
        });
    };

    // Title: "<track name>: <effect>" (or "Master: ...").
    const auto owner = insert.getParent()[ids::owner].toString();
    const auto track = model::findById (project, owner);
    const auto where = track.isValid() ? track[ids::name].toString() : juce::String ("Master");

    if (insert[ids::kind].toString() == model::pluginKind)
    {
        auto* plugin = effectRack.getPlugin (id);
        if (plugin == nullptr)
        {
            showError ("Plugin not loaded yet", "The plugin is still loading, or it failed to load. Try again in a moment.");
            return;
        }

        // As in Logic: a header over the plugin's own face with Editor / Controls and its parameters' automation.
        PluginHostPanel::Context context { project, owner, id, &undoManager, insert };
        context.onLinkedChange = [this, insert] (int index, float value)
        {
            // The same plugin, in the same slot (or as the channel strip), on the other selected channels.
            const auto chainOwner = insert.getParent()[ids::owner].toString();
            const bool strip = chainOwner.startsWith ("strip:");
            const auto trackId = strip ? chainOwner.fromFirstOccurrenceOf ("strip:", false, false) : chainOwner;
            const auto selectedIds = timeline.selectedTrackIds();
            if (! selectedIds.contains (trackId))
                return;
            const auto description = insert[ids::pluginDescription].toString();
            for (const auto& other : selectedIds)
            {
                if (other == trackId)
                    continue;
                const auto otherInsert = strip ? model::stripPlugin (project, other)
                                               : model::insertAtSlot (model::findChain (project, other), model::insertSlot (insert));
                if (! otherInsert.isValid() || otherInsert[ids::pluginDescription].toString() != description)
                    continue;
                if (auto* p = effectRack.getPlugin (otherInsert[ids::id].toString()))
                    if (const auto& params = p->getParameters(); juce::isPositiveAndBelow (index, params.size()))
                        params[index]->setValueNotifyingHost (value);
            }
        };
        auto* host = new PluginHostPanel (*plugin, plugin->createEditorAndMakeActive(), context);
        auto window = std::make_unique<EditorWindow> (where + ": " + plugin->getName(), host, host->isResizableHost(), closer);
        window->cascadeFrom (lastInsertWindow.getComponent());
        window->setPinned (EditorWindow::pinByDefault);
        lastInsertWindow = window.get();
        editorWindows[id] = std::move (window);
        return;
    }

    // A built-in effect: its knobs, under the same Pin / Bypass / Side Chain keys.
    const auto* info = findBuiltInEffect (insert[ids::effect].toString());
    auto* running = effectRack.getBuiltIn (id);
    const bool sidechain = running != nullptr ? running->acceptsSidechain() : insert[ids::effect].toString() == "compressor";
    struct Host final : juce::Component
    {
        Host (juce::ValueTree i, juce::ValueTree p, juce::UndoManager& um, bool sidechainKey)
            : bar (i, p, um, sidechainKey), panel (i, um), insert (i), undo (um)
        {
            addAndMakeVisible (bar);
            addAndMakeVisible (panel);
            // A face that comes in several skins: the Skin menu, at the bar's right
            const auto* design = effectdesign::designFor (i[ids::effect].toString());
            if (design != nullptr && design->skins)
            {
                skinButton.onClick = [this] { showSkins(); };
                addAndMakeVisible (skinButton);
                updateSkinButton();
            }
            setSize (juce::jmax (panel.getWidth(), InsertBar::preferredWidth + 12 + (skinButton.isVisible() ? 190 : 0)), panel.getHeight() + 32);
        }
        void updateSkinButton()
        {
            const auto* d = effectdesign::designFor (insert[ids::effect].toString());
            if (d == nullptr) return;
            const auto names = effectdesign::skinNamesOf (*d);
            const auto skin = (int) insert.getProperty ("skin", d->defaultSkin);
            skinButton.setButtonText ("Skin: " + names[juce::jlimit (0, names.size() - 1, skin)]);
        }
        void showSkins()
        {
            juce::PopupMenu menu;
            const auto* d = effectdesign::designFor (insert[ids::effect].toString());
            if (d == nullptr) return;
            const auto current = (int) insert.getProperty ("skin", d->defaultSkin);
            const auto names = effectdesign::skinNamesOf (*d);
            const bool classic = d->skinNames.isEmpty();
            for (int k = 0; k < names.size(); ++k)
                menu.addItem (names[k] + (classic && k == 0 ? " (follows the app)" : ""), true, k == current, [this, k]
                {
                    undo.beginNewTransaction ("Skin");
                    insert.setProperty ("skin", k, &undo);
                    updateSkinButton();
                });
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (skinButton));
        }
        void paint (juce::Graphics& g) override { g.fillAll (theme::toolbarDark); }
        void resized() override
        {
            bar.setBounds (6, 4, InsertBar::preferredWidth, 24);
            if (skinButton.isVisible())
                skinButton.setBounds (getWidth() - 186, 4, 180, 24);
            if (! fitting)
                panel.setBounds (0, 32, getWidth(), getHeight() - 32);
        }
        // (a face whose pages differ in size: the window follows it)
        void childBoundsChanged (juce::Component* child) override
        {
            if (child != &panel || fitting)
                return;
            const juce::ScopedValueSetter<bool> guard (fitting, true);
            setSize (juce::jmax (panel.getWidth(), InsertBar::preferredWidth + 12 + (skinButton.isVisible() ? 190 : 0)), panel.getHeight() + 32);
            panel.setTopLeftPosition (0, 32);
        }
        bool fitting = false;
        InsertBar bar;
        EffectPanel panel;
        juce::ValueTree insert;
        juce::UndoManager& undo;
        juce::TextButton skinButton;
    };
    auto* host = new Host (insert, project, undoManager, sidechain);
    host->panel.setLiveValue ([this, id]
    {
        // (looked up each time: the effect may be rebuilt while the window is open)
        auto* effect = effectRack.getBuiltIn (id);
        return effect != nullptr ? effect->displayValue() : 0.0f;
    });
    host->panel.setMeterSource ([this, id] (float* dest, int capacity)
    {
        auto* effect = effectRack.getBuiltIn (id);
        return effect != nullptr ? effect->readMeters (dest, capacity) : 0;
    });
    host->panel.setAnalyzerSource ([this, id] (float* dest, int count)
    {
        auto* effect = effectRack.getBuiltIn (id);
        if (effect == nullptr)
            return 0.0;
        effect->setAnalyzerOn (true);
        effect->readTap (dest, std::min (count, BuiltInEffect::tapSize));
        return effect->getSampleRate();
    });
    auto window = std::make_unique<EditorWindow> (where + ": " + (info != nullptr ? info->name : juce::String ("Effect")),
                                                  host, false, closer);
    window->cascadeFrom (lastInsertWindow.getComponent());
    window->setPinned (EditorWindow::pinByDefault);
    lastInsertWindow = window.get();
    editorWindows[id] = std::move (window);
}

//==============================================================================
// File menu and export
//==============================================================================
void MainComponent::showFileMenu()
{
    juce::PopupMenu menu;
    menu.addItem ("New", [this] { newProject(); });
    menu.addItem ("Open...", [this] { openProject(); });
    addRecentItems (menu);
    menu.addItem ("Close Project", [this] { closeProject(); });
    menu.addSeparator();
    menu.addItem ("Save", [this] { saveProject(); });
    menu.addItem ("Save As...", [this] { saveProjectAs(); });
    menu.addItem ("Save a Copy As... (with its audio)", [this] { saveCopy(); });
    menu.addSeparator();
    menu.addItem ("Revert to Backup...", [this] { showBackups(); });
    menu.addItem ("Consolidate Project...", [this] { consolidate(); });
    menu.addItem ("Find Missing Audio Files...", [this] { findMissingFiles(); });
    menu.addSeparator();
    menu.addItem ("Import Audio...", [this] { importAudio(); });
    menu.addItem ("Import Tracks from Project...", [this] { importTracksFromProject(); });
    menu.addItem ("Open Project from Another Program...", [this] { openOtherProject(); });
    menu.addSeparator();
    menu.addItem ("Export Song as WAV...", [this] { exportSong(); });
    menu.addItem ("Export All Tracks as Audio Files...", [this] { exportStems(); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&fileButton));
}

namespace
{
    /** Renders offline on a background thread with a progress window. */
    class ExportJob final : public juce::ThreadWithProgressWindow
    {
    public:
        using Work = std::function<juce::String (std::function<bool (double)>)>;

        ExportJob (AudioEngine& e, const juce::String& title, Work w, std::function<void (const juce::String&)> done)
            : ThreadWithProgressWindow (title, true, true),
              engine (e), work (std::move (w)), onDone (std::move (done)) {}

        ExportJob (AudioEngine& e, juce::File f, double s, double en, std::function<void (const juce::String&)> done)
            : ExportJob (e, "Exporting " + f.getFileName(),
                         [&e, f, s, en] (std::function<bool (double)> progress) { return e.renderOffline (f, s, en, 24, std::move (progress)); },
                         std::move (done)) {}

        void run() override
        {
            error = work ([this] (double p)
            {
                setProgress (p);
                return ! threadShouldExit();
            });
        }

        void threadComplete (bool userPressedCancel) override
        {
            engine.endOfflineRender();
            onDone (userPressedCancel ? juce::String ("cancelled") : error);
            delete this;
        }

    private:
        AudioEngine& engine;
        Work work;
        std::function<void (const juce::String&)> onDone;
        juce::String error;
    };
}

void MainComponent::exportSong()
{
    if (engine.isRecording())
        return;

    // With Cycle on, export the cycle; otherwise the whole song plus two seconds for tails.
    const bool cycle = project[ids::cycleEnabled];
    const double start = cycle ? (double) project[ids::cycleStart] : 0.0;
    const double end = cycle ? (double) project[ids::cycleEnd] : model::projectEnd (project) + 2.0;

    if (fileCache.isLoading())
    {
        showError ("Still loading audio", "Some audio files are still loading. Try again in a moment.");
        return;
    }

    if (! cycle && model::projectEnd (project) <= 0.0)
    {
        showError ("Nothing to export", "Record or import something first.");
        return;
    }

    const auto folder = projectFile != juce::File() ? projectFile.getParentDirectory()
                                                    : juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    fileChooser = std::make_unique<juce::FileChooser> ("Export song", folder.getChildFile (project[ids::name].toString() + ".wav"), "*.wav");

    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, start, end] (const juce::FileChooser& chooser)
    {
        auto file = chooser.getResult();
        if (file == juce::File())
            return;

        file = file.withFileExtension (".wav");
        engine.stop();
        engine.beginOfflineRender();

        auto* job = new ExportJob (engine, file, start, end, [safe = juce::Component::SafePointer<MainComponent> (this), file] (const juce::String& error)
        {
            if (safe == nullptr)
                return;

            if (error.isEmpty())
            {
                safe->messageBox = juce::AlertWindow::showScopedAsync (
                    juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::InfoIcon, "Export finished",
                                                                  "Saved " + file.getFileName() + ".", "Show in Finder", "OK", safe.getComponent()),
                    [file] (int result) { if (result == 1) file.revealToUser(); });
            }
            else if (error != "cancelled")
            {
                safe->showError ("Export failed", error);
            }
        });

        job->launchThread();
    });
}

//==============================================================================
// Stems, bounce in place, importing tracks
//==============================================================================
void MainComponent::exportStems()
{
    if (engine.isRecording())
        return;

    if (fileCache.isLoading())
    {
        showError ("Still loading audio", "Some audio files are still loading. Try again in a moment.");
        return;
    }

    const bool cycle = project[ids::cycleEnabled];
    const double start = cycle ? (double) project[ids::cycleStart] : 0.0;
    const double end = cycle ? (double) project[ids::cycleEnd] : model::projectEnd (project) + 2.0;

    if (! cycle && model::projectEnd (project) <= 0.0)
    {
        showError ("Nothing to export", "Record or import something first.");
        return;
    }

    const auto base = projectFile != juce::File() ? projectFile.getParentDirectory()
                                                  : juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    fileChooser = std::make_unique<juce::FileChooser> ("Choose a folder for the track files", base, juce::String());

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this, start, end] (const juce::FileChooser& chooser)
    {
        const auto chosen = chooser.getResult();
        if (chosen == juce::File())
            return;

        const auto folder = chosen.getChildFile (juce::File::createLegalFileName (project[ids::name].toString() + " Tracks"));

        // Every track as if nothing were soloed; muted tracks and empty tracks are left out.
        player.setIgnoreSolo (true);
        player.rebuildNow();

        std::vector<AudioEngine::StemTarget> targets;
        int number = 0;
        for (const auto& track : project)
        {
            if (! track.hasType (ids::TRACK))
                continue;
            ++number;
            if ((bool) track[ids::mute] || (! model::isBusTrack (track) && track.getNumChildren() == 0))
                continue;
            const auto slot = player.slotOf (track[ids::id].toString());
            if (slot < 0)
                continue;
            const auto name = juce::String (number).paddedLeft ('0', 2) + " " + track[ids::name].toString();
            targets.push_back ({ slot, folder.getChildFile (juce::File::createLegalFileName (name) + ".wav") });
        }

        if (targets.empty())
        {
            player.setIgnoreSolo (false);
            player.rebuildNow();
            showError ("Nothing to export", "Every track is empty or muted.");
            return;
        }

        engine.stop();
        engine.beginOfflineRender();

        auto& eng = engine;
        const auto count = (int) targets.size();
        auto* job = new ExportJob (engine, "Exporting " + juce::String (count) + " tracks",
            [&eng, targets, start, end] (std::function<bool (double)> progress)
            {
                return eng.renderStems (targets, start, end, 24, std::move (progress));
            },
            [safe = juce::Component::SafePointer<MainComponent> (this), folder, count] (const juce::String& error)
            {
                if (safe == nullptr)
                    return;

                safe->player.setIgnoreSolo (false);
                safe->player.rebuildNow();

                if (error.isEmpty())
                {
                    safe->messageBox = juce::AlertWindow::showScopedAsync (
                        juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::InfoIcon, "Export finished",
                                                                      "Saved " + juce::String (count) + " track files in " + folder.getFileName() + ".",
                                                                      "Show in Finder", "OK", safe.getComponent()),
                        [folder] (int result) { if (result == 1) folder.revealToUser(); });
                }
                else if (error != "cancelled")
                {
                    safe->showError ("Export failed", error);
                }
            });

        job->launchThread();
    });
}

void MainComponent::bounceInPlace()
{
    auto track = selectedTrack();
    if (! track.isValid() || engine.isRecording())
        return;

    if (model::isBusTrack (track))
    {
        showError ("Bounce in Place", "Choose an audio or instrument track: a bus has no regions of its own.");
        return;
    }

    if ((bool) track[ids::mute])
    {
        showError ("Bounce in Place", "The track is muted. Unmute it first.");
        return;
    }

    double start = std::numeric_limits<double>::max(), end = 0.0;
    for (const auto& region : track)
    {
        if (! region.hasType (ids::REGION) || model::isRegionMuted (region))
            continue;
        start = juce::jmin (start, (double) region[ids::start]);
        end = juce::jmax (end, model::regionEnd (region));
    }

    if (end <= start)
    {
        showError ("Bounce in Place", "The track has no regions to bounce.");
        return;
    }

    if (fileCache.isLoading())
    {
        showError ("Still loading audio", "Some audio files are still loading. Try again in a moment.");
        return;
    }

    end += 2.0;   // tails: reverb, delay, release
    const auto folder = recordingFolder();
    const auto file = folder.getNonexistentChildFile (juce::File::createLegalFileName (track[ids::name].toString() + " Bounce"), ".wav", false);

    player.setIgnoreSolo (true);
    player.rebuildNow();
    const auto slot = player.slotOf (track[ids::id].toString());
    if (slot < 0)
    {
        player.setSourceOnlyTrack ({});
        player.setIgnoreSolo (false);
        player.rebuildNow();
        return;
    }

    engine.stop();
    engine.beginOfflineRender();

    auto& eng = engine;
    std::vector<AudioEngine::StemTarget> targets { { slot, file } };
    const auto trackId = track[ids::id].toString();

    auto* job = new ExportJob (engine, "Bouncing " + track[ids::name].toString(),
        [&eng, targets, start, end] (std::function<bool (double)> progress)
        {
            return eng.renderStems (targets, start, end, 24, std::move (progress));
        },
        [safe = juce::Component::SafePointer<MainComponent> (this), file, start, end, trackId] (const juce::String& error)
        {
            if (safe == nullptr)
                return;

            auto& self = *safe;
            self.player.setIgnoreSolo (false);

            if (error.isNotEmpty())
            {
                self.player.rebuildNow();
                if (error != "cancelled")
                    self.showError ("Bounce failed", error);
                return;
            }

            auto source = model::findById (self.project, trackId);
            if (! source.isValid())
                return;

            self.undoManager.beginNewTransaction ("Bounce in Place");
            auto bounced = model::addTrack (self.project, source[ids::name].toString() + " Bounce", &self.undoManager,
                                            self.project.indexOf (source) + 1, model::audioKind);
            model::setStripPlugin (self.project, bounced[ids::id].toString(), {}, &self.undoManager);   // already through the strip
            bounced.setProperty (ids::colour, source[ids::colour], &self.undoManager);
            model::addRegion (bounced, file, start, end - start, &self.undoManager);
            source.setProperty (ids::mute, true, &self.undoManager);

            self.timeline.selectOnly (bounced[ids::id].toString());
            self.timeline.changed();
            self.player.rebuildNow();
        });

    job->launchThread();
}

void MainComponent::toggleFreeze (juce::ValueTree track)
{
    if (! track.isValid() || engine.isRecording())
        return;

    // Unfreeze: back to the regions and plugins (the frozen file goes).
    if ((bool) track[ids::frozen])
    {
        juce::File (track[ids::frozenFile].toString()).deleteFile();
        track.removeProperty (ids::frozen, nullptr);
        track.removeProperty (ids::frozenFile, nullptr);
        player.rebuildNow();
        return;
    }

    if (model::isBusTrack (track) || model::isVcaTrack (track))
        return;

    if (fileCache.isLoading())
    {
        showError ("Still loading audio", "Some audio files are still loading. Try again in a moment.");
        return;
    }

    const auto end = model::projectEnd (project) + 3.0;   // and the tails
    const auto file = recordingFolder().getChildFile ("Freeze Files")
                          .getNonexistentChildFile (juce::File::createLegalFileName (track[ids::name].toString() + " Freeze"), ".wav", false);

    // Everything plays (solo ignored); the frozen part is what comes out of the plugins, before the fader
    // (Freeze Mode Source Only: what comes out before the plugins).
    player.setIgnoreSolo (true);
    if (track.getProperty (ids::freezeMode, "preFader").toString() == "sourceOnly")
        player.setSourceOnlyTrack (track[ids::id].toString());
    player.rebuildNow();
    const auto slot = player.slotOf (track[ids::id].toString());
    if (slot < 0)
    {
        player.setIgnoreSolo (false);
        player.rebuildNow();
        return;
    }

    engine.stop();
    engine.beginOfflineRender();
    auto& eng = engine;
    std::vector<AudioEngine::StemTarget> targets { { slot, file } };
    const auto trackId = track[ids::id].toString();

    auto* job = new ExportJob (engine, "Freezing " + track[ids::name].toString(),
        [&eng, targets, end] (std::function<bool (double)> progress)
        {
            return eng.renderStems (targets, 0.0, end, 24, std::move (progress), true);
        },
        [safe = juce::Component::SafePointer<MainComponent> (this), file, trackId] (const juce::String& error)
        {
            if (safe == nullptr)
                return;
            safe->player.setIgnoreSolo (false);
            safe->player.setSourceOnlyTrack ({});
            if (error.isEmpty())
                if (auto t = model::findById (safe->project, trackId); t.isValid())
                {
                    t.setProperty (ids::frozenFile, file.getFullPathName(), nullptr);
                    t.setProperty (ids::frozen, true, nullptr);
                }
            safe->player.rebuildNow();
            if (error.isNotEmpty() && error != "cancelled")
                safe->showError ("Freeze failed", error);
        });
    job->launchThread();
}

void MainComponent::importTracksFromProject()
{
    if (engine.isRecording())
        return;

    const auto folder = projectFile != juce::File() ? projectFile.getParentDirectory().getParentDirectory()
                                                    : juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    fileChooser = std::make_unique<juce::FileChooser> ("Import tracks from a project", folder, "*" + model::fileExtension + ";*.riff");

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (file == juce::File())
            return;

        juce::String error;
        auto source = model::load (file, error);
        if (! source.isValid())
        {
            showError ("Couldn't open the project", error);
            return;
        }

        if (model::numTracks (source) == 0)
        {
            showError ("No tracks", file.getFileNameWithoutExtension() + " has no tracks.");
            return;
        }

        auto picker = std::make_unique<TrackPicker> (source, "Import", [this, source] (const juce::StringArray& chosen)
        {
            undoManager.beginNewTransaction ("Import tracks");
            const auto added = model::importTracks (project, source, chosen, &undoManager);
            if (! added.isEmpty())
            {
                timeline.selectOnly (added.getFirst()[ids::id].toString());
                timeline.changed();
                markDirty();
            }
        });

        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (picker.release());
        options.dialogTitle = "Import tracks from " + file.getFileNameWithoutExtension();
        options.dialogBackgroundColour = theme::background;
        options.useNativeTitleBar = true;
        options.resizable = false;
        options.launchAsync();
    });
}

void MainComponent::showAudioMenu()
{
    juce::PopupMenu menu;
    menu.addItem ("Audio device settings...", [this] { showAudioSettings(); });
    menu.addItem ("Calibrate recording latency...", [this] { showLatencyCalibration(); });
    menu.addCommandItem (&commandManager, commands::combineInterfaces);
    menu.addSeparator();
    menu.addCommandItem (&commandManager, commands::keyCommands);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&settingsButton));
}

//==============================================================================
// Input FX, Console and the Analog Console
//==============================================================================
void MainComponent::setUpConsoleHost()
{
    consoleHost.undo = &undoManager;
    consoleHost.engine = &engine;
    consoleHost.player = &player;
    consoleHost.mixer = &mixer;
    consoleHost.makeFace = [this] (juce::ValueTree insert) { return makeLiveFace (insert); };
    consoleHost.openInsert = [this] (juce::ValueTree insert) { openInsertWindow (insert); };
    consoleHost.chooseEffect = [this] (const juce::String& owner, int slot, juce::ValueTree existing, juce::Component& target)
    {
        if (mixer.onChooseEffect)
            mixer.onChooseEffect (owner, slot, existing, target);
    };
    consoleHost.openLatencyCalibration = [this] { showLatencyCalibration(); };
    consoleHost.setUltraLowBuffer = [this] (bool ultra) { setUltraLowBuffer (ultra); };
    consoleHost.deviceRoundTripMs = [this]
    {
        const auto rate = engine.getSampleRate();
        return rate > 0.0 ? engine.getRoundTripLatencySamples() * 1000.0 / rate : 0.0;
    };
    consoleHost.latencyOf = [this] (const juce::String& insertId)
    {
        if (auto* plugin = effectRack.getPlugin (insertId))
            return plugin->getLatencySamples();
        if (auto* effect = effectRack.getBuiltIn (insertId))
            return effect->getLatencySamples();
        return 0;
    };
    consoleHost.sampleRate = [this] { return engine.getSampleRate() > 0.0 ? engine.getSampleRate() : 48000.0; };
    consoleHost.bounce = [this] { exportSong(); };
    consoleHost.openMultiMeter = [this] { showMultiMeter(); };
    consoleHost.selectTrack = [this] (const juce::String& id, juce::ModifierKeys mods) { selectTrackFromMixer (id, mods); };
    consoleHost.masterLevels = [this]
    {
        const std::pair<float, float> levels { consoleMasterL, consoleMasterR };
        consoleMasterL = consoleMasterR = 0.0f;
        return levels;
    };
}

std::unique_ptr<juce::Component> MainComponent::makeLiveFace (const juce::ValueTree& insert)
{
    // A built-in effect's face, live: its meters move, its knobs are the insert's (a plug-in draws its own window)
    if (insert[ids::kind].toString() == model::pluginKind)
        return nullptr;
    auto panel = std::make_unique<EffectPanel> (insert, undoManager);
    const auto id = insert[ids::id].toString();
    panel->setLiveValue ([this, id]
    {
        auto* effect = effectRack.getBuiltIn (id);
        return effect != nullptr ? effect->displayValue() : 0.0f;
    });
    panel->setMeterSource ([this, id] (float* dest, int capacity)
    {
        auto* effect = effectRack.getBuiltIn (id);
        return effect != nullptr ? effect->readMeters (dest, capacity) : 0;
    });
    return panel;
}

void MainComponent::openInputFx (juce::ValueTree track)
{
    const auto id = track[ids::id].toString();
    if (auto it = inputFxWindows.find (id); it != inputFxWindows.end())
    {
        it->second->toFront (true);
        return;
    }
    auto closer = [this, id]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this), id]
        {
            if (safe != nullptr)
                safe->inputFxWindows.erase (id);
        });
    };
    inputFxWindows[id] = std::make_unique<EditorWindow> ("Input FX: " + track[ids::name].toString(),
                                                         new InputFxPanel (consoleHost, project, track), true, closer);
}

void MainComponent::openConsoleView()
{
    if (consoleWindow != nullptr)
    {
        consoleWindow.reset();                     // the same shortcut closes it
        return;
    }
    auto closer = [this]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)]
        {
            if (safe != nullptr)
                safe->consoleWindow.reset();
        });
    };
    consoleWindow = std::make_unique<EditorWindow> ("Console", new ConsoleView (consoleHost, project), true, closer);
    consoleWindow->fillScreen();   // (opens filling the screen)
}

void MainComponent::openAnalogConsole()
{
    if (analogWindow != nullptr)
    {
        analogWindow.reset();                     // the same shortcut closes it
        return;
    }
    auto closer = [this]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)]
        {
            if (safe != nullptr)
                safe->analogWindow.reset();
        });
    };
    analogWindow = std::make_unique<EditorWindow> ("Analog Console", new AnalogConsole (consoleHost, project), true, closer);
    analogWindow->fillScreen();    // (opens filling the screen)
}

void MainComponent::closeConsoleWindows()
{
    inputFxWindows.clear();
    consoleWindow.reset();
    analogWindow.reset();
}

void MainComponent::setUltraLowBuffer (bool ultra)
{
    // Ultra Low: the interface's smallest buffer for playing live (the rest of the session rendered ahead, as
    // with Logic's Process Buffer Range), and back to what it was when it's switched off
    auto& dm = engine.getDeviceManager();
    auto* device = dm.getCurrentAudioDevice();
    if (device == nullptr)
        return;
    auto setup = dm.getAudioDeviceSetup();
    if (ultra)
    {
        auto sizes = device->getAvailableBufferSizes();
        if (sizes.isEmpty())
            return;
        int smallest = sizes[0];
        for (const auto s : sizes)
            smallest = juce::jmin (smallest, s);
        smallest = juce::jmax (16, smallest);
        if (setup.bufferSize == smallest)
            return;
        bufferBeforeUltra = setup.bufferSize;
        setup.bufferSize = smallest;
    }
    else
    {
        if (bufferBeforeUltra <= 0)
            return;
        setup.bufferSize = bufferBeforeUltra;
        bufferBeforeUltra = 0;
    }
    if (dm.setAudioDeviceSetup (setup, true).isEmpty())
        saveDeviceState();
}

void MainComponent::showLatencyCalibration()
{
    if (engine.isRecording())
        return;

    engine.stop();

    auto calibrator = std::make_unique<LatencyCalibrator> (engine, recordingOffsetMs, [this] (double ms)
    {
        recordingOffsetMs = ms;
        appProperties.getUserSettings()->setValue ("recordingOffsetMs", ms);
        appProperties.saveIfNeeded();
    });

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (calibrator.release());
    options.dialogTitle = "Calibrate recording latency";
    options.dialogBackgroundColour = theme::background;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.launchAsync();
}

namespace
{
    /** Audio settings: JUCE's device selector in the theme's colours, and a newly chosen interface comes up with
        all its inputs and outputs on. */
    class AudioSettingsPanel final : public juce::Component,
                                     private juce::ChangeListener
    {
    public:
        AudioSettingsPanel (juce::AudioDeviceManager& m, std::function<void()> onDeviceChanged)
            : dm (m), changed (std::move (onDeviceChanged)), selector (m, 0, 256, 2, 256, true, false, true, false)
        {
            // (the channel lists, labels and boxes read these: no black writing on the dark ground)
            for (const int id : { (int) juce::ListBox::textColourId, (int) juce::Label::textColourId, (int) juce::ToggleButton::textColourId,
                                  (int) juce::ComboBox::textColourId, (int) juce::TextButton::textColourOffId })
                setColour (id, theme::text);
            setColour (juce::ListBox::backgroundColourId, theme::panel);
            setColour (juce::ListBox::outlineColourId, theme::text.withAlpha (0.15f));
            setColour (juce::ToggleButton::tickColourId, theme::accent);
            setColour (juce::ToggleButton::tickDisabledColourId, theme::text.withAlpha (0.4f));
            addAndMakeVisible (selector);
            lastDevice = currentName();
            dm.addChangeListener (this);
            setSize (520, 460);
        }
        ~AudioSettingsPanel() override { dm.removeChangeListener (this); }

        void resized() override { selector.setBounds (getLocalBounds()); }
        void paint (juce::Graphics& g) override { g.fillAll (theme::background); }

    private:
        juce::AudioDeviceManager& dm;
        std::function<void()> changed;
        juce::AudioDeviceSelectorComponent selector;
        juce::String lastDevice;

        juce::String currentName() const
        {
            auto* device = dm.getCurrentAudioDevice();
            return device != nullptr ? device->getTypeName() + "/" + device->getName() : juce::String();
        }

        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            const auto now = currentName();
            if (now == lastDevice || now.isEmpty())
                return;
            lastDevice = now;
            // A different interface: every input and output on (its own channel lists can still turn some off)
            auto* device = dm.getCurrentAudioDevice();
            auto setup = dm.getAudioDeviceSetup();
            setup.useDefaultInputChannels = setup.useDefaultOutputChannels = false;
            setup.inputChannels.clear();
            setup.inputChannels.setRange (0, juce::jmin (256, device->getInputChannelNames().size()), true);
            setup.outputChannels.clear();
            setup.outputChannels.setRange (0, juce::jmin (256, device->getOutputChannelNames().size()), true);
            juce::MessageManager::callAsync ([this, setup, safe = juce::Component::SafePointer<AudioSettingsPanel> (this)]
            {
                if (safe == nullptr)
                    return;
                if (dm.setAudioDeviceSetup (setup, true).isEmpty() && changed)
                    changed();
            });
        }
    };
}

void MainComponent::showAudioSettings()
{
    auto selector = std::make_unique<AudioSettingsPanel> (engine.getDeviceManager(), [this] { saveDeviceState(); });

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (selector.release());
    options.dialogTitle = "Audio settings";
    options.dialogBackgroundColour = theme::background;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.launchAsync();
}

void MainComponent::setStopReturnsToStart (bool on)
{
    stopReturnsToStart = on;
    returnButton.setToggleState (on, juce::dontSendNotification);
    appProperties.getUserSettings()->setValue ("stopReturnsToStart", on);
    appProperties.saveIfNeeded();
    if (keyCommandsWindow != nullptr)
        if (auto* panel = dynamic_cast<KeyCommandsPanel*> (keyCommandsWindow->getContentComponent()))
            panel->setStopReturnsToStart (on);
}

} // namespace riff
