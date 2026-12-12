#pragma once

#include <JuceHeader.h>
#if RIFF_GPU_DRAWING
 #include <juce_opengl/juce_opengl.h>
#endif
#include "engine/AudioEngine.h"
#include "engine/AudioFileCache.h"
#include "engine/ProjectPlayer.h"
#include "engine/AutomationWriter.h"
#include "engine/InstrumentRack.h"
#include "ui/TimelineState.h"
#include "ui/WaveformCache.h"
#include "ui/TrackHeaders.h"
#include "ui/ConsoleViews.h"
#include "ui/ArrangeCanvas.h"
#include "ui/LevelMeter.h"
#include "ui/PianoRoll.h"
#include "ui/AudioEditorPanel.h"
#include "ui/InstrumentWindows.h"
#include "ui/Mixer.h"
#include "ui/Inspector.h"
#include "engine/EffectRack.h"
#include "ui/ConsoleLook.h"
#include "ui/GeneratorPanel.h"
#include "ui/AssistantPanel.h"
#include "ui/ScreenRecorder.h"
#include "ui/ScreenRecordPanel.h"
#include "ui/LibraryPanel.h"
#include "ui/SidePanels.h"
#include "ui/PerformanceMeter.h"
#include "ui/AudioSuitePanel.h"
#include "ui/SmartControls.h"
#include "ui/CombineInterfacesPanel.h"
#include "engine/AggregateDevice.h"
#include "model/Automix.h"
#include "model/ProjectFiles.h"
#include "engine/ScreenAudioTap.h"
#include "ai/Assistant.h"
#include "ai/AssistantTools.h"
#include "model/Generator.h"

namespace riff
{

/**
    The main window's content: toolbar, track headers, tracks area, meters
    and status line. Owns the engine, the project tree and the undo history.
*/
class MainComponent final : public juce::Component,
                            public juce::DragAndDropContainer,
                            public juce::ApplicationCommandTarget,
                            public juce::MenuBarModel,
                            private juce::ValueTree::Listener,
                            private juce::ChangeListener,
                            private juce::ScrollBar::Listener,
                            private juce::FocusChangeListener,
                            private juce::Timer
{
public:
    /** `openAudioDevice` false skips the audio device (for the snapshot tool). */
    explicit MainComponent (bool openAudioDevice = true);
    ~MainComponent() override;
    /** When the focused control goes away (a strip rebuilt after selecting a channel, say), the keys come back
        to the main window, so X, Space and the rest keep working. */
    void globalFocusChanged (juce::Component* focused) override;

    /** For the start-up scan: the plugin formats, the list of plugins found, and where a crash is noted. */
    juce::AudioPluginFormatManager& getPluginFormats() noexcept { return rack.getFormatManager(); }
    juce::KnownPluginList& getKnownPlugins() noexcept           { return rack.getKnownPlugins(); }
    juce::File pluginScanCrashFile();
    void saveKnownPlugins();

    /** Asks to save unsaved changes, then calls `then` unless the user cancels. */
    void confirmDiscardChanges (std::function<void()> then);

    void paint (juce::Graphics& g) override;
    void paintToolbar (juce::Graphics& g);           // the control bar and the Toolbar row (in the toolbar's theme)
    void paintToolbarCaptions (juce::Graphics& g);   //   and the captions under its keys
    void resized() override;
    void parentHierarchyChanged() override { updateTitle(); }

    // Commands (menus and key commands)
    juce::ApplicationCommandTarget* getNextCommandTarget() override { return nullptr; }
    void getAllCommands (juce::Array<juce::CommandID>& ids) override;
    void getCommandInfo (juce::CommandID id, juce::ApplicationCommandInfo& info) override;
    bool perform (const InvocationInfo& info) override;

    // The menu bar (the Mac's main menu)
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int index, const juce::String& name) override;
    /** The menus by their place on the Mac's bar (File 0, Edit 1 ... View 6): on Windows the app's menu comes first. */
    juce::PopupMenu menuFor (int index);
    /** Windows' first menu (the Mac's app menu): About, Settings, Key Commands, Exit. */
    juce::PopupMenu appMenuForWindows();
    void menuItemSelected (int, int) override {}

    juce::ApplicationCommandManager& getCommandManager() { return commandManager; }

    /** The New Project window (Create, or `recent`: the Recent tab); at startup when it's on (Main.cpp). */
    void showDashboard (bool recent = false);
    bool dashboardAtStartup();

private:
    // Project lifecycle
    void setProject (juce::ValueTree newProject, const juce::File& file);
    void newProject();
    /** File > Delete Unused Audio */
    void showDeleteUnusedAudio();
    /** The project's sample rate, bit depth and file type: the interface and the recordings follow them. */
    void applyProjectAudio();
    void openProject();
    void saveProject (std::function<void()> then = {});
    void saveProjectAs (std::function<void()> then = {});
    void showError (const juce::String& title, const juce::String& message);

    // Editing
    void addTrack();
    void addTrack (const juce::String& kind);
    void importAudio();
    void splitAtPlayhead();
    void deleteSelection();
    void copySelectedRegions (bool cut);
    void pasteRegions();
    void selectAllRegions();
    void repeatSelectedRegions();
    void joinSelectedRegions();
    void consolidateRegions (const juce::Array<juce::ValueTree>& regions);
    void alignAudioToGuide();
    void splitToStems();
    void stretchRegions (juce::Array<juce::ValueTree> regions, double factor, bool fromStart, juce::String mode);
    bool stretching = false;   // (a stretch being rendered)
    void detectSongKey();
    // Drawing on the graphics card (macOS: OpenGL), for a smooth window with many tracks and meters
    bool gpuDrawing = false;
    void setGpuDrawing (bool on);
   #if RIFF_GPU_DRAWING
    std::unique_ptr<juce::OpenGLContext> openGL;
   #endif
    void muteSelectedRegions();
    void nudgeSelectedRegions (int direction);
    void duplicateSelectedTrack();
    void showToolMenu (bool withShortcuts = false);
    void setTool (TimelineState::Tool tool);
    void applyNoOverlap (const juce::Array<juce::ValueTree>& regions);

    // The region clipboard: copies, with each one's track offset from the topmost and its time
    juce::Array<juce::ValueTree> clipboardRegions;
    juce::Array<int> clipboardTrackOffsets;
    double clipboardStart = 0.0;
    void undo();
    void redo();
    int selectedTrackIndex() const;

    // Transport
    void togglePlay();
    void returnToStart();
    void toggleRecord();
    void beginRecording();
    void finishRecording();
    void replaceUnder (const juce::ValueTree& region);
    bool recordPunchOn = false;
    double recordPunchIn = 0.0, recordPunchOut = 0.0;
    void toggleMetronome();
    void toggleCycle();
    void showAudioMenu();
    void showLatencyCalibration();

    // Instruments and MIDI
    void showInstrumentMenu (juce::ValueTree track, juce::Component& target);
    /** Multi-output (Logic's + on an instrument channel): channels for the instrument's other outputs. */
    void showOutputsMenu (juce::ValueTree track, juce::Component& target);
    /** A track with one of the studio instruments (drums, keys, bass, guitar, beatpad, sampler); returns it. */
    juce::ValueTree addStudioTrack (const juce::String& kind, const juce::String& name = {});
    std::map<int, bool> studioPedals;   // (the keys' latched pedals, by controller)
    void openInstrumentWindow (const juce::ValueTree& track);
    void showPluginScanner();
    void openPianoRoll (juce::ValueTree region);
    void enableHardwareOutputs (int upTo);   // the interface's outputs up to this one switched on
    void closePianoRoll();
    void updateLiveMidiTrack();
    void showFileMenu();
    void exportSong();
    void exportStems();
    void toggleAutopunch();
    void showUndoHistory();
    void showPreferences();
    /** Logic's Process Buffer Range: 0 off, 1 small, 2 medium (the default), 3 large -> the render-ahead chunk. */
    static int processBufferChunk (int range) { return range <= 0 ? 0 : range == 1 ? 256 : range == 3 ? 1024 : 512; }
    void saveAsTemplate();
    void newAlternative();
    void showEventList();
    void showLiveLoops();
    void showThemeSettings();
    void showChannelSettingMenu (juce::ValueTree track, juce::Component& target);
    juce::ValueTree copiedChannelStrip;   // Copy Channel Strip
    void applyTheme (const theme::Settings& settings);
    void recolourArea (juce::Component& c, theme::Area area);
    ConsoleLook areaLooks[3];   // the toolbar's and the MultiMeter's own looks (their themes' colours), when they have themes of their own
    void updateAreaLooks();
    /** A window for a panel, under a bar with a Pin key (remembered under `pinKey`) */
    std::unique_ptr<EditorWindow> makePinnedWindow (const juce::String& title, juce::Component* content, bool resizable,
                                                    std::function<void()> closer, const juce::String& pinKey);
    void showControllerAssignments();
    void toggleLibrary (LibraryPanel::Page page);
    void fitLibraryRegion (juce::ValueTree region);
    void toggleSmartControls();
    void showGroupSettings();
    void showIOLabels();
    void showSignalFlow();
    std::unique_ptr<SmartControls> smartControls;
    std::unique_ptr<LibraryPanel> libraryPanel;
    void handleIncomingMidi();
    juce::ValueTree learningTrack;      // MIDI Learn: waiting for a controller for this track's...
    juce::String learningParam;         // ... parameter
    std::map<juce::String, bool> lastSwitchState;   // mute/solo assignments: pressed or not
    void addTemplateAndAlternativeItems (juce::PopupMenu& menu);
    juce::File templatesFolder() const;
    int autosaveMinutes = 2;
    bool regeneratingPlayer = false;
    void toggleFreeze (juce::ValueTree track);
    void createStackFromSelection (bool summing);
    void newVcaForSelection();
    void trimSelectedToPlayhead (bool start);
    void loopSelectedRegions();
    void bounceInPlace();
    void importTracksFromProject();
    void showMixer();
    void closeMixer();
    void toggleMixer();
    void showEffectMenu (const juce::String& owner, int slot, juce::ValueTree existing, juce::Component& target);

    /** A copy of an insert (with its settings) in the same slot of every selected track. */
    void copyInsertToSelected (juce::ValueTree insert);

    /** The master's MultiMeter (levels, LUFS loudness, goniometer, spectrum), in its own window. */
    void showMultiMeter();
    void showAutomix();
    void showResetChannels();

    // BPM: detect it from an audio region, or tap it
    void detectTempo (juce::ValueTree region);
    void showTapTempo();
    void showTempoMenu();
    void runAutomix (const juce::String& genre, bool cycleOnly, automix::Options options);

    /** Cubase's Extensions: an ARA plugin (Melodyne...) on just the chosen audio regions; the rest of the track plays as usual. */
    void addExtensionItems (juce::PopupMenu& menu, juce::Array<juce::ValueTree> regions);
    void applyExtension (juce::Array<juce::ValueTree> regions, const juce::PluginDescription& plugin);
    void removeExtension (juce::Array<juce::ValueTree> regions);
    void openInsertWindow (const juce::ValueTree& insert);
    void createMidiRegionFromTake (juce::ValueTree track, const AudioEngine::FinishedTake& take, juce::ValueTree& last);
    juce::File recordingFolder() const;
    juce::File nextTakeFile (const juce::ValueTree& track) const;

    // View
    void updateScrollBars();
    void updateTitle();
    void refreshProjectControls();
    void showSignatureMenu();
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    double tempoDragStart = 0.0;   // (the LCD's tempo, dragged up or down as in Logic)
    bool tempoDragging = false;
    juce::String deviceStatusText() const;
    juce::String formatPosition (double seconds) const;
    juce::String formatClock (double seconds) const;
    juce::Rectangle<int> lcdBounds() const;
    int lcdWidth = 560;                       // (narrower on a narrow window)
    bool compactKeys = false;
    int ecoFrame = 0, batteryCheck = 0;       // (Eco mode: frames left out; when to ask about the battery)
    void setEcoMode (int mode);                 // (the control bar's keys narrowed to fit)
    std::vector<juce::Component*> squeezedOut;   // control bar keys left out on a narrow window
    void setCompare (bool on);
    void showAudioSettings();
    void showKeyCommands();
    void showManual (const juce::String& chapter = {});
    void openManualPdf();
    void showGenerator();
    void toggleAssistant();
    void toggleScreenRecording();
    void showCombineInterfaces();
    juce::String combineInterfaces (const aggregate::Setup& setup);
    void separateInterfaces();
    juce::String useAudioDevice (const juce::String& name, int numInputsToEnable);
    void updateInputLabels();
    void saveDeviceState();
    void startScreenRecording (const ScreenRecordSettings& settings);
    void stopScreenRecording (const juce::String& failure = {});
    void updateScreenRecording();
    void showAssistantSettings();
    void createAssistant();
    ai::AppHooks makeAssistantHooks();
    juce::String assistantManual() const;
    void measureMixForAssistant (double start, double end, std::function<void (ai::AppHooks::Measurement)> done);
    void matchReference (const juce::File& reference, double start, double end);
    void generateMidi (const GeneratorPanel::Request& request);
    void applyKeyPreset (const juce::String& preset);
    void saveKeyMappings();
    void zoomHorizontally (double factor);

    // Commands that act on the selection
    juce::ValueTree selectedTrack() const;
    void toggleTrackFlag (const juce::Identifier& flag, const juce::String& undoName);
    void selectAdjacentTrack (int delta);
    void scrollToTrack (int index);
    void zoomVertically (int steps);
    void selectTrackFromMixer (const juce::String& trackId, juce::ModifierKeys mods = {});
    void hideSelectedTracks();
    void toggleInspector();
    void showCreateStackDialog();

    // File > Open Recent
    juce::RecentlyOpenedFilesList recentProjects;
    juce::Component::SafePointer<juce::DialogWindow> dashboardWindow, unusedAudioWindow;
    void openProjectFile (const juce::File& file);

    /** Another program's project (Ableton, FL Studio, Studio One, Pro Tools, Logic, Cubase, DAWproject, MIDI). */
    void openOtherProject();

    /** The plugins the menus offer: every one found, or only the formats chosen (Settings > Plugins, e.g. VST3 only). */
    juce::Array<juce::PluginDescription> visiblePluginTypes();
    juce::StringArray shownPluginFormats();
    void setShownPluginFormats (const juce::StringArray& formats);

    /** The Master Bus Compressor's chooser: built-in, or any effect plugin. */
    void showBusCompChooser (juce::Component& target);
    void openImportedProject (const juce::File& file);
    bool showImportReport = true;   // (off for the snapshot tool)
    bool applyingExclusiveSolo = false;
    void openRecent (const juce::File& file);
    void saveRecentProjects();
    void addRecentItems (juce::PopupMenu& menu);
    void showInspectorTrackMenu (juce::ValueTree track, juce::Component& target);

    // Logic's local menus over the track headers: Edit, Functions, View
    juce::TextButton localEditButton { "Edit" }, localFunctionsButton { "Functions" }, localViewButton { "View" };
    void showLocalMenu (int which, juce::Component& target);
    void showTrackColours();
    void moveByBars (int bars);
    void quantizeSelection();
    void setLocatorsBySelection();
    void togglePianoRoll();
    void deleteSelectedTrack();

    // Listeners
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override        { markDirty(); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override { markDirty(); }
    void valueTreeChildOrderChanged (juce::ValueTree&, int, int) override         { markDirty(); }
    void changeListenerCallback (juce::ChangeBroadcaster* source) override;
    void scrollBarMoved (juce::ScrollBar* bar, double newRangeStart) override;
    void timerCallback() override;
    void markDirty();

    // --- Engine and model ---------------------------------------------------
    ScreenAudioTap screenTap;   // (before the engine, which may hold it while recording)
    AudioEngine engine;
    AudioFileCache fileCache { engine.getFormatManager(), true };   // decodes in the background
    bool wasLoadingAudio = false;
    InstrumentRack rack;
    EffectRack effectRack { rack.getFormatManager() };
    ProjectPlayer player { engine, fileCache, &rack, &effectRack };
    juce::UndoManager undoManager;
    AutomationWriter automation { engine, player, undoManager };
    juce::ValueTree project;
    juce::File projectFile;
    bool dirty = false;

    // Autosave: every couple of minutes while there are unsaved changes
    juce::String sessionId = juce::Uuid().toString().substring (0, 8);
    bool changedSinceAutosave = false;
    juce::uint32 lastAutosaveMs = 0;
    juce::File currentAutosave;
    void autosave();
    void removeAutosave();
    void offerRecovery();
    void consolidate();
    void showBackups();
    // Save a Copy (with its audio), Close Project, finding missing audio, timed backups (MainFiles.cpp)
    void saveCopy();
    void closeProject();
    void findMissingFiles (bool onlyIfMissing = false);
    static int relinkFrom (juce::ValueTree project, const juce::Array<juce::File>& folders, juce::UndoManager* um);
    void backupIfDue();
    bool changedSinceBackup = false;
    juce::uint32 lastBackupMs = 0;
    juce::String startupError;

    // --- View -----------------------------------------------------------------
    TimelineState timeline;
    WaveformCache waveforms { engine.getFormatManager() };

    juce::TextButton fileButton { "File" };
    juce::TextButton undoButton { "Undo" }, redoButton { "Redo" };
    juce::TextButton addTrackButton { "+ Track" }, settingsButton { "Audio" };

    // Transport keys (cream, with icons; their captions are painted underneath)
    IconButton rewindButton    { "Start",   IconButton::Icon::toStart };
    IconButton backBarButton   { "Rewind",  IconButton::Icon::rewind };
    IconButton forwardButton   { "Forward", IconButton::Icon::forward };
    IconButton stopButton      { "Stop",    IconButton::Icon::stop };
    IconButton returnButton    { "Return",  IconButton::Icon::returnToStart, juce::Colour (0xff5a9cff) };   // the small square key by Stop
    IconButton playButton      { "Play",    IconButton::Icon::play,   juce::Colour (0xff3d9f4f) };
    IconButton recordButton    { "Rec",     IconButton::Icon::record, juce::Colour (0xffd8352d) };
    IconButton cycleButton     { "Cycle",   IconButton::Icon::cycle,  juce::Colour (0xffe9b949) };
    IconButton countInButton   { "Count",   IconButton::Icon::countIn, juce::Colour (0xff5a9cff) };
    IconButton clickButton     { "Click",   IconButton::Icon::metronome, juce::Colour (0xff5a9cff) };
    IconButton punchButton     { "Punch",   IconButton::Icon::punch,  juce::Colour (0xffd8352d) };
    IconButton replaceButton   { "Replace", IconButton::Icon::replace, juce::Colour (0xffd8352d) };
    IconButton clipStopButton  { "Clip Stop", IconButton::Icon::clipStop, juce::Colour (0xffd8352d) };
    IconButton compareButton   { "Bypass", IconButton::Icon::bypass, juce::Colour (0xffe8a23a) };
    IconButton mixerButton     { "Mixer",   IconButton::Icon::mixer,  juce::Colour (0xff5a9cff) };
    IconButton editorButton    { "Editor",  IconButton::Icon::pianoRoll, juce::Colour (0xff5a9cff) };
    IconButton keysButton      { "Keys",    IconButton::Icon::keys };
    IconButton inspectorButton { "Inspector", IconButton::Icon::inspector, juce::Colour (0xff5a9cff) };
    IconButton libraryButton   { "Library", IconButton::Icon::library, juce::Colour (0xff5a9cff) };
    IconButton smartButton     { "Smart",   IconButton::Icon::smartControls, juce::Colour (0xff5a9cff) };
    IconButton helpButton      { "Help",    IconButton::Icon::quickHelp, juce::Colour (0xff5a9cff) };
    IconButton toolbarButton   { "Toolbar", IconButton::Icon::toolbar, juce::Colour (0xff5a9cff) };
    IconButton listButton      { "Lists",   IconButton::Icon::listEditors, juce::Colour (0xff5a9cff) };
    IconButton notesButton     { "Notes",   IconButton::Icon::notepad, juce::Colour (0xff5a9cff) };
    IconButton loopsButton     { "Loops",   IconButton::Icon::loopBrowser, juce::Colour (0xff5a9cff) };
    IconButton browserButton   { "Browser", IconButton::Icon::browser, juce::Colour (0xff5a9cff) };

    // Logic's Toolbar (a row of edit keys) and the bar over the tracks (menus, tool, snap, drag, zoom)
    juce::OwnedArray<juce::TextButton> functionKeys;
    juce::Rectangle<int> functionBarArea, tracksBarArea;
    juce::TextButton waveformZoomButton, fitVerticalButton, fitHorizontalButton;
    juce::TextButton catchButton { "Catch" };   // the view follows the playhead (Logic's Catch)
    void setSnapOn (bool on);
    juce::Slider verticalZoom, horizontalZoom;
    static constexpr int functionBarHeight = 34, tracksBarHeight = 30;
    void zoomToFit (bool horizontally, bool vertically);
    void syncZoomSliders();

    // Quick Help, Notepad and Browser
    bool quickHelpShown = false;
    juce::Label quickHelpBox;
    juce::Component* lastHelpTarget = nullptr;
    void updateQuickHelp();
    std::unique_ptr<NotepadPanel> notepadPanel;
    std::unique_ptr<BrowserPanel> browserPanel;
    void toggleNotepad();
    void toggleBrowser();

    // View > Show / Hide (kept between sessions)
    bool showControlBar = true, showToolbarRow = false, showStatusBar = true, showMeters = true, showTrackHeaders = true;
    bool showToolPanel = true;   // (Slate: the tools and media down the right)
    std::unique_ptr<class ToolPanel> toolPanel;
    int barHeight() const;
    void setPanelShown (const juce::String& key, bool& flag, bool shown);
    void applyPanelVisibility();
    IconButton generateButton  { "Generate", IconButton::Icon::generate, juce::Colour (0xffd3ae55) };
    juce::ComboBox toolBox, snapBox, dragBox;   // Logic's tool, Snap and Drag menus
    IconButton screenButton    { "Screen",  IconButton::Icon::screen, juce::Colour (0xffd8352d) };
    IconButton claudeButton    { "Claude",  IconButton::Icon::chat,  juce::Colour (0xffd97757) };

    juce::Label signatureLabel;   // time signature and key, in the display (click to change)
    juce::Label positionLabel, clockLabel, tempoLabel, tempoCaption { {}, "BPM" },
                masterCaption { {}, "Master" }, statusLabel;
    juce::Slider masterSlider;

    TrackHeaderList headers { undoManager, timeline };
    ArrangeCanvas canvas { undoManager, timeline, engine, fileCache, waveforms };
    juce::ScrollBar hScroll { false }, vScroll { true };
    LevelMeter inputMeter { "IN" }, outputMeter { "OUT" };
    PianoRoll pianoRoll { undoManager, engine };
    std::unique_ptr<AudioEditorPanel> audioPane;   // an audio region in the editor pane (Logic's Audio Track Editor, with Flex Pitch)
    void openAudioEditor (juce::ValueTree region);
    void closeAudioEditor();
    bool lastAudioPaneFlexPitch = true;   // (the pane opens as it was left: Flex Pitch on or off)
    bool audioInPane() const { return audioPane != nullptr && audioPane->isVisible(); }
    juce::Component& paneEditor() { return audioInPane() ? static_cast<juce::Component&> (*audioPane) : pianoRoll; }
    MixerPanel mixer { undoManager, engine, player, effectRack };
    InterfaceControl interfaceControl;   // the interface's preamps from the strips (after the mixer: it goes first)

    /** The mixer or the editor in a window of its own (Logic's Mixer and Piano Roll windows): resizable, anywhere. */
    struct DetachedWindow final : juce::DocumentWindow
    {
        DetachedWindow (const juce::String& title, juce::Component& content, const juce::String& savedState, std::function<void()> onCloseRequested);
        void closeButtonPressed() override;
        std::function<void()> onClose;
    };
    std::unique_ptr<DetachedWindow> mixerWindow, editorWindow;
    void openMixerWindow();
    void dockMixer();
    void openEditorWindow();
    void dockEditor();
    bool mixerInPane() const   { return mixer.isVisible() && mixerWindow == nullptr; }
    bool editorInPane() const  { return (pianoRoll.isVisible() && editorWindow == nullptr) || audioInPane(); }

    /** The bar between the tracks and the editor or mixer below: drag it to resize them. */
    struct PaneDivider final : juce::Component
    {
        PaneDivider() { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); setRepaintsOnMouseActivity (true); }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colour (0xff141516));
            g.setColour (isMouseOverOrDragging() ? juce::Colour (0xff2f8cff) : juce::Colour (0xff3e4045));
            g.fillRoundedRectangle (getLocalBounds().toFloat().withSizeKeepingCentre (40.0f, 2.0f), 1.0f);
        }
        void mouseDown (const juce::MouseEvent&) override { if (onStart) onStart(); }
        void mouseDrag (const juce::MouseEvent& e) override { if (onDrag) onDrag (e.getDistanceFromDragStartY()); }
        void mouseDoubleClick (const juce::MouseEvent&) override { if (onReset) onReset(); }
        std::function<void()> onStart, onReset;
        std::function<void (int)> onDrag;
    };
    PaneDivider paneDivider;
    int editorPaneHeight = 0, mixerPaneHeight = 0, paneHeightAtDragStart = 0;   // 0: the default size
    Inspector inspector { mixer };

    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::ScopedMessageBox messageBox;
    double lastPaintedPlayhead = -1.0;
    riff::layers::PlayheadLine playheadLayer { canvas };

    // Settings kept between sessions (not part of any project).
    juce::ApplicationProperties appProperties;

    // Menus and key commands
    juce::ApplicationCommandManager commandManager;
    juce::String keyPreset;
    bool stopReturnsToStart = false;
    void setStopReturnsToStart (bool on);   // saves it, and lights the Return key   // workflow: jump back to where playback started when stopping
    double playStartedAt = 0.0;
    std::unique_ptr<EditorWindow> keyCommandsWindow;
    std::unique_ptr<EditorWindow> manualWindow;

    // MIDI generator
    std::unique_ptr<EditorWindow> generatorWindow;
    generator::Settings generatorSettings;
    bool generatorUsesTempo = true;
    juce::Array<juce::ValueTree> lastGenerated;   // the tracks "Try another" replaces

    // Claude assistant
    std::unique_ptr<ai::HttpTransport> assistantTransport;
    std::unique_ptr<ai::AssistantTools> assistantTools;
    std::unique_ptr<ai::Assistant> assistant;
    std::unique_ptr<AssistantPanel> assistantPanel;
    std::unique_ptr<EditorWindow> assistantSettingsWindow;
    std::unique_ptr<juce::Thread> mixMeasureJob;

    // Several interfaces as one
    aggregate::Setup aggregateSetup;
    std::unique_ptr<EditorWindow> combineWindow;

    // Screen recording
    std::unique_ptr<ScreenRecorder> screenRecorder;
    std::unique_ptr<EditorWindow> screenRecordWindow;
    juce::Time screenRecordStartedAt;
    bool screenRecordStarting = false;
    double recordingOffsetMs = 0.0;

    // The cycle as it was when recording started (it can't change while recording).
    bool recordCycleOn = false;
    double recordCycleStart = 0.0, recordCycleEnd = 0.0;

    // Plugin and synth windows, by track id. Declared last so they close before
    // the instruments they show are destroyed.
    std::map<juce::String, std::unique_ptr<EditorWindow>> editorWindows;
    juce::Component::SafePointer<juce::Component> lastInsertWindow;   // new plugin windows open cascaded from it

    // Input FX, Console and the Analog Console: their windows, and what they need from here
    ConsoleHost consoleHost;
    void setUpConsoleHost();
    std::unique_ptr<juce::Component> makeLiveFace (const juce::ValueTree& insert);
    void openInputFx (juce::ValueTree track);
    void openConsoleView();
    void openAnalogConsole();
    void closeConsoleWindows();
    void setUltraLowBuffer (bool ultra);
    std::map<juce::String, std::unique_ptr<EditorWindow>> inputFxWindows;
    std::unique_ptr<EditorWindow> consoleWindow, analogWindow;
    float consoleMasterL = 0.0f, consoleMasterR = 0.0f;
    int bufferBeforeUltra = 0;

    // The Performance meter (CPU and disk) and its window
    PerformanceMeter performanceMeter;

    /** The control bar and the Toolbar row hold their controls in this layer, so they paint in the toolbar's
        own theme (Themes > Theme for: Toolbar). It only takes clicks on its controls. */
    struct ToolbarLayer final : juce::Component
    {
        explicit ToolbarLayer (MainComponent& m) : owner (m)
        {
            setInterceptsMouseClicks (false, true);
            theme::AreaScope::tag (*this, theme::Area::toolbar);
        }
        void paint (juce::Graphics& g) override              { theme::enterArea (theme::Area::toolbar); entered = true; owner.paintToolbar (g); }
        void paintOverChildren (juce::Graphics& g) override  { owner.paintToolbarCaptions (g); if (std::exchange (entered, false)) theme::leaveArea(); }
        MainComponent& owner;
        bool entered = false;
    };
    ToolbarLayer toolbarLayer { *this };
    void moveToolbarIntoLayer();
    PerformanceReading lastReading;
    std::map<juce::String, float> trackLoads;   // smoothed, by track id
    double lastPerformanceMs = 0.0;
    float uiGapAverage = 33.0f, uiWorstGap = 0.0f;
    float screenGapAverage = 0.0f; double lastVBlankMs = 0.0;
    int screenFramesSeen = 0; bool screenRateChecked = false;   // (a Mac screen faster than 60 Hz: drawn without OpenGL)   // (the frames the screen shows: 60, 120, 144 a second)
    double lastProfileTake = 0.0;
    // The playhead moves with the screen's own frames (as Logic's does), not a timer that drifts against them
    void screenFrame();
    void movePlayhead (bool drawFrame, double playhead);
    double lastScreenFrameMs = 0.0;
    std::unique_ptr<juce::VBlankAttachment> screenFrames;
    std::vector<PerformanceReading::UiPart> uiParts;
    void updatePerformance();
    void showPerformanceWindow();

    // AudioSuite (Pro Tools): offline processing of regions with an effect or plugin
    AudioSuitePanel* audioSuitePanel = nullptr;   // owned by its window in editorWindows
    juce::ValueTree audioSuiteSettings;            // a built-in effect's knobs
    std::unique_ptr<juce::ValueTree::Listener> audioSuiteKnobs;   // its knobs turned: to the effect at once (live preview)
    void showAudioSuite();
    void chooseAudioSuiteEffect (juce::Component& target);
    void setAudioSuiteBuiltIn (const juce::String& type);
    void setAudioSuitePlugin (const juce::PluginDescription& description);
    void renderAudioSuite();
    void previewAudioSuite();
    void addAudioSuiteItems (juce::PopupMenu& menu);
    juce::Array<juce::ValueTree> audioSuiteRegions() const;
    std::unique_ptr<EditorWindow> scannerWindow;
    bool liveLoopsWasPlaying = false;

    friend class SnapshotTool;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

} // namespace riff
