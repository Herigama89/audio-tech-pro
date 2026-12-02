#pragma once

#include <JuceHeader.h>
#include "TimelineState.h"
#include "WaveformCache.h"
#include "../engine/AudioEngine.h"
#include "../engine/AudioFileCache.h"
#include "../model/Project.h"

namespace riff
{

/**
    The tracks area: bar ruler, track lanes, regions with waveforms and the
    playhead. Handles selecting, moving (across tracks), trimming, file drops,
    zoom and scroll.
*/
class ArrangeCanvas final : public juce::Component,
                            public juce::FileDragAndDropTarget,
                            public juce::DragAndDropTarget,
                            private juce::ValueTree::Listener,
                            private juce::ChangeListener
{
public:
    ArrangeCanvas (juce::UndoManager& um, TimelineState& timeline, AudioEngine& engine,
                   AudioFileCache& fileCache, WaveformCache& waveforms);
    ~ArrangeCanvas() override;

    void setProject (juce::ValueTree newProject);

    /** Imports files as regions: onto `trackIndex` (or new tracks if out of range) at `time`. */
    void importFiles (const juce::StringArray& files, int trackIndex, double time);
    /** MIDI files dropped: their notes as MIDI regions at the drop (on the instrument track under it, or new ones). */
    void importMidiFiles (const juce::StringArray& files, int trackIndex, double time);

    /** Grid size in seconds at the current zoom: a beat, or a bar when zoomed out. */
    double gridSeconds() const;
    double gridBeats() const;
    double snap (double t) const;

    void paint (juce::Graphics& g) override;

    /** What's drawn changed (here: all of it, or that part). The tracks area is kept as tiles - pictures drawn once
        and only moved when it scrolls, as Logic does - so a change must say so: the tiles there are drawn again. */
    void repaint()                                     { contentChanged = true; juce::Component::repaint(); }
    void repaint (juce::Rectangle<int> area)           { changedArea.add (area); juce::Component::repaint (area); }
    void repaint (int x, int y, int w, int h)          { repaint (juce::Rectangle<int> (x, y, w, h)); }
    /** Only the playhead moved (nothing under it changed: drawn from the tiles). */
    void repaintPlayhead (juce::Rectangle<int> area)   { juce::Component::repaint (area); }

    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragMove (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    // Files dragged from the Loop Browser ("file:<path>").
    bool isInterestedInDragSource (const SourceDetails& details) override { return details.description.toString().startsWith ("file:"); }
    void itemDragMove (const SourceDetails& details) override { fileDragMove ({}, details.localPosition.x, details.localPosition.y); }
    void itemDragExit (const SourceDetails&) override { fileDragExit ({}); }
    void itemDropped (const SourceDetails& details) override
    {
        lastImported = {};
        filesDropped ({ details.description.toString().fromFirstOccurrenceOf ("file:", false, false) }, details.localPosition.x, details.localPosition.y);
        if (lastImported.isValid() && onLibraryRegion)
            onLibraryRegion (lastImported);
    }

    /** A region just added from the Loop Browser (to fit it to the song's tempo and key). */
    std::function<void (juce::ValueTree region)> onLibraryRegion;
    juce::ValueTree lastImported;   // (the last region importFiles added)

    /** After regions were moved, pasted or trimmed (or deleted from `tracks`): what the Drag mode does next
        (No Overlap shortens what they cover, X-Fade crossfades, Shuffle closes the gaps). */
    void applyDragMode (const juce::Array<juce::ValueTree>& regions, juce::Array<juce::ValueTree> tracks);

    /** Region gain, as a slider in a pop-up. */
    void showGainPopup (juce::ValueTree region);

    /** Called when the user scrolls or zooms with the wheel (so scrollbars can update). */
    std::function<void()> onViewChanged;

    /** Called to open a MIDI region in the piano roll. */
    std::function<void (juce::ValueTree region)> onOpenPianoRoll;

    /** Called to open an audio region in the Audio File Editor. */
    std::function<void (juce::ValueTree region)> onOpenAudioEditor;

    /** Audio regions' Extensions menu (ARA plugins such as Melodyne, as in Cubase): filled by the main window. */
    std::function<void (juce::PopupMenu& menu, juce::Array<juce::ValueTree> regions)> addExtensionItems;

private:
    enum class DragMode { none, scrub, move, trimStart, trimEnd, cycleNew, cycleMove, automationPoint, rubberBand, pencilRegion, marker,
                          fadeIn, fadeOut, loopEnd, punch, marquee, zoomRect, solo, tempo, compSwipe, gain,
                          stretchStart, stretchEnd };

    // Stretch (the Stretch tool, or Option-drag of an edge): the region's new place while dragging.
    double stretchPreviewStart = 0.0, stretchPreviewLength = 0.0;
    int stretchTrack = -1;
    juce::ValueTree pendingStretch;   // (its outline stays at stretchPreview* while it renders)
    void startStretch (juce::ValueTree region, int trackIndex, bool fromStart);

    // Clip gain (the handle on an audio region, as in FL Studio; the Gain tool): each region's level when the drag began.
    std::vector<std::pair<juce::ValueTree, double>> gainBefore;
    juce::String gainReadout;
    juce::Point<float> gainReadoutAt;
    juce::String hoverRegionId;
    juce::Rectangle<float> gainHandleOf (const juce::ValueTree& region, int trackIndex) const;
    void startGainDrag (juce::ValueTree region);
    void resetGain (juce::ValueTree region);
    int takeLaneAt (const juce::ValueTree& region, int trackIndex, juce::Point<float> pos) const;   // -1: not on a take lane
    void paintTakeLanes (juce::Graphics& g, const juce::ValueTree& region, juce::Rectangle<float> body);
    void restoreComp (juce::ValueTree region, const std::vector<model::CompPiece>& segments, juce::UndoManager* um);
    std::vector<model::CompPiece> compBefore;
    int swipeLane = -1;
    void paintTempo (juce::Graphics& g);
    juce::ValueTree tempoChangeAt (float x) const;
    void tempoMouseDown (const juce::MouseEvent& e);
    void editTempoChange (juce::ValueTree change, double beat);
    juce::ValueTree dragTempo;
    TempoMap tempoBefore;
    double dragTempoBpm = 120.0;
    juce::ValueTree soloTrack;      // the Solo tool's track while the mouse is held
    bool soloWasOn = false;
    juce::Rectangle<float> punchBounds() const;
    int punchDrag = 0;   // 1: the in point, 2: the out point, 3: the whole range, 0: a new one

    /** What a press at `pos` on a region would do with the pointer: trim, fade, loop or move. */
    DragMode edgeActionAt (const juce::ValueTree& region, int trackIndex, juce::Point<float> pos) const;

    void paintMarkers (juce::Graphics& g);
    juce::ValueTree markerAt (float x) const;
    void markerMouseDown (const juce::MouseEvent& e);
    void renameMarker (juce::ValueTree marker);
    juce::ValueTree dragMarker;

    struct Dragged { juce::ValueTree region; double start; int trackIndex; };
    std::vector<Dragged> dragged;          // every region moving with the one under the mouse
    bool copyOnDrag = false, copiesMade = false;
    juce::Rectangle<float> rubberBand;
    juce::StringArray selectionBeforeRubberBand;

    void startMove (const juce::MouseEvent& e, juce::ValueTree region);
    void dragMove (const juce::MouseEvent& e, bool useSnap);
    void updateRubberBand (const juce::MouseEvent& e);
    void useTool (const juce::MouseEvent& e, juce::ValueTree region, int trackIndex);
    void showRegionMenu (juce::ValueTree region);
    void addStretchMenu (juce::PopupMenu& menu, juce::ValueTree region);

public:
    /** The playhead is a layer over the window (macOS): not drawn here. */
    bool playheadAsLayer = false;

    /** Region commands the window's menus and keys run too. */
    std::function<void()> onSplit, onDelete, onRepeat, onJoin, onMuteRegions;

    /** Right-click on an empty part of the tracks area: the tool menu and everyday edits. */
    std::function<void()> onEmptyAreaMenu;

    /** Detect Tempo (BPM) on an audio region (its shortcut menu). */
    std::function<void (juce::ValueTree region)> onDetectTempo;

    /** Stretch these regions to `factor` times their length (their start edge dragged when `fromStart`, so their
        end stays); `mode`: "pitch" or "tape" (empty: as each is now); factor 0: back to the original. */
    std::function<void (juce::Array<juce::ValueTree> regions, double factor, bool fromStart, juce::String mode)> onStretch;

    /** The outline of a stretch being rendered goes once it's done. */
    void clearPendingStretch() { pendingStretch = {}; repaint(); }

    /** A project from another program dropped on the tracks area (Ableton, FL Studio, Pro Tools...). */
    std::function<void (const juce::File&)> onOpenProject;

    /** For the right-click menus: they list the app's commands with their keys. */
    juce::ApplicationCommandManager* commandManager = nullptr;

private:

    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { repaint(); }
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override             { repaint(); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override      { repaint(); }
    void valueTreeChildOrderChanged (juce::ValueTree&, int, int) override              { repaint(); }
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    // The tiles (see repaint): 256-point squares of the tracks area in its own coordinates (from the song's start
    // and the first track's top), drawn once at the screen's pixels; scrolling draws only the ones that come into view
    static constexpr int tileSize = 256;
    struct Tile { juce::Image image; juce::uint32 lastUsed = 0; };
    std::map<std::pair<int, int>, Tile> tiles;
    float tilesScale = 0.0f;
    double tilesZoom = 0.0, shownZoom = 0.0;
    juce::uint64 tilesLook = 0;
    juce::uint32 tilesClock = 0;
    bool contentChanged = true;
    juce::RectangleList<int> changedArea;
    bool tilesUsable (float scale) const;
    void dropTiles (juce::Rectangle<int> viewArea);
    bool paintFromTiles (juce::Graphics& g, float scale, bool mayDraw);
    void paintContent (juce::Graphics& g);
    void paintRegionLabels (juce::Graphics& g);
    bool labelsApart = false;   // (drawn over the tiles: a name stays at the window's left edge as you scroll)

    juce::Rectangle<float> regionBounds (const juce::ValueTree& region, int trackIndex) const;
    juce::ValueTree regionAt (juce::Point<float> pos, int& trackIndexOut) const;
    void paintRuler (juce::Graphics& g);
    void paintGrid (juce::Graphics& g);
    static juce::Colour slateRegionColour (juce::Colour trackColour);
    void paintRegion (juce::Graphics& g, const juce::ValueTree& region, int trackIndex);
    juce::String regionLabel (const juce::ValueTree& region);
    void paintLoopRepeats (juce::Graphics& g, const juce::ValueTree& region, int trackIndex);
    void paintMidiNotes (juce::Graphics& g, const juce::ValueTree& region, juce::Rectangle<float> body, juce::Colour colour);
    void setWaveformFill (juce::Graphics&, juce::Colour trackColour, juce::Rectangle<float> area, bool live = false);
    void paintLiveTakes (juce::Graphics& g);
    void paintCycle (juce::Graphics& g);
    void showTakeMenu (juce::ValueTree region);
    void addTakeItems (juce::PopupMenu& menu, juce::ValueTree region);
    juce::Rectangle<float> cycleBounds() const;

    // Automation lanes (drawn over a track when its A button is on)
    static juce::String automationParamOf (const juce::ValueTree& track);
    double staticValueOf (const juce::ValueTree& track, const juce::String& param) const;
    float valueToY (double value, const model::ParamRange& range, int trackIndex) const;
    double yToValue (float y, const model::ParamRange& range, int trackIndex) const;
    void paintAutomation (juce::Graphics& g, const juce::ValueTree& track, int trackIndex);
    juce::ValueTree automationPointAt (const juce::ValueTree& track, int trackIndex, juce::Point<float> pos) const;
    bool handleAutomationMouseDown (const juce::MouseEvent& e, int trackIndex);
    void setPlayheadFromX (float x);
    void zoomAround (float x, double factor);

    juce::ValueTree project;
    juce::UndoManager& undoManager;
    TimelineState& timeline;
    AudioEngine& engine;
    AudioFileCache& fileCache;
    WaveformCache& waveforms;

    DragMode dragMode = DragMode::none;
    juce::ValueTree dragRegion;
    double dragOriginalStart = 0.0, dragMouseDownTime = 0.0, dragSourceLength = 0.0;
    double dragCycleStart = 0.0, dragCycleEnd = 0.0;
    bool clickedTakeHeader = false;
    juce::ValueTree dragPoint;
    int dragPointTrack = -1;
    int dropHighlightTrack = -2; // -2: none, -1 / out of range: "new track" zone

    /** Whether a region's file is there (checked on disk at most every two seconds, not on every repaint). */
    bool fileExists (const juce::File& file)
    {
        const auto now = juce::Time::getMillisecondCounter();
        auto& entry = fileChecks[file.getFullPathName()];
        if (entry.second == 0 || now - entry.second > 2000)
            entry = { file.existsAsFile(), now == 0 ? 1u : now };
        return entry.first;
    }
    std::map<juce::String, std::pair<bool, juce::uint32>> fileChecks;
};

} // namespace riff
