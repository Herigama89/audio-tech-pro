// Undo History, Settings, templates, project alternatives, Autopunch and the Event List.
#include "ui/Profile.h"
#include "ui/Eco.h"
#include "MainComponent.h"
#include "engine/AudioEdit.h"
#include "ui/MultiMeter.h"
#include "ui/RoutingMenu.h"
#include "ui/Commands.h"
#include "ui/LiveLoopsGrid.h"
#include "ui/ThemePanel.h"
#include "model/Project.h"
#include "ui/Theme.h"
#include "ui/EventList.h"
#include "AppInfo.h"
#include "engine/BuiltInEffects.h"

namespace riff
{

namespace
{
    /** Logic's Undo History: every step, oldest at the top; click one to go back (or forward) to just after it. */
    class UndoHistoryPanel final : public juce::Component,
                                   private juce::ListBoxModel,
                                   private juce::ChangeListener
    {
    public:
        explicit UndoHistoryPanel (juce::UndoManager& um) : undoManager (um)
        {
            list.setModel (this);
            list.setRowHeight (22);
            list.setColour (juce::ListBox::backgroundColourId, theme::background);
            addAndMakeVisible (list);
            hint.setText ("Click a step to go back to just after it. Steps below the line were undone; click one to redo up to it.",
                          juce::dontSendNotification);
            hint.setFont (juce::FontOptions (11.5f));
            hint.setColour (juce::Label::textColourId, theme::dimText);
            addAndMakeVisible (hint);
            undoManager.addChangeListener (this);
            refresh();
            setSize (360, 480);
        }

        ~UndoHistoryPanel() override { undoManager.removeChangeListener (this); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8);
            hint.setBounds (r.removeFromBottom (34));
            list.setBounds (r);
        }

        void paint (juce::Graphics& g) override { g.fillAll (theme::background); }

    private:
        void refresh()
        {
            done = undoManager.getUndoDescriptions();
            std::reverse (done.strings.begin(), done.strings.end());   // oldest first
            undone = undoManager.getRedoDescriptions();
            list.updateContent();
            list.repaint();
        }

        void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

        int getNumRows() override { return done.size() + undone.size() + 1; }   // +1: the start, before any edit

        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
        {
            const bool isStart = row == 0;
            const auto index = row - 1;
            const bool isDone = ! isStart && index < done.size();
            const bool current = (isStart && done.isEmpty()) || (isDone && index == done.size() - 1);

            g.fillAll (current ? theme::selection : (row % 2 == 0 ? theme::laneA : theme::laneB));
            g.setColour (isStart || isDone ? theme::text : theme::dimText);
            g.setFont (juce::FontOptions (12.5f, current ? juce::Font::bold : juce::Font::plain));
            const auto text = isStart ? juce::String ("(Open / start)") : isDone ? done[index] : undone[index - done.size()];
            g.drawText ((current ? "> " : "   ") + (text.isEmpty() ? juce::String ("Edit") : text), 8, 0, w - 16, h, juce::Justification::centredLeft, true);

            if (isDone && index == done.size() - 1 && ! undone.isEmpty())
            {
                g.setColour (theme::accent);
                g.fillRect (0, h - 2, w, 2);
            }
        }

        void listBoxItemClicked (int row, const juce::MouseEvent&) override
        {
            const auto target = row;              // steps done after the click: `target`
            auto now = done.size();
            while (now > target && undoManager.undo()) --now;
            while (now < target && undoManager.redo()) ++now;
        }

        juce::UndoManager& undoManager;
        juce::ListBox list;
        juce::Label hint;
        juce::StringArray done, undone;
    };

    /** The Settings window. */
    class PreferencesPanel final : public juce::Component
    {
    public:
        PreferencesPanel (juce::PropertiesFile& p, std::function<void()> changed) : props (p), onChange (std::move (changed))
        {
            addRow (autosave, "Autosave", { "Off", "Every minute", "Every 2 minutes", "Every 5 minutes", "Every 10 minutes" },
                    [] (int minutes) { return minutes == 0 ? 1 : minutes == 1 ? 2 : minutes == 5 ? 4 : minutes == 10 ? 5 : 3; } (props.getIntValue ("autosaveMinutes", 2)),
                    [this] (int id) { props.setValue ("autosaveMinutes", std::array<int, 5> { 0, 1, 2, 5, 10 }[(size_t) id - 1]); });
            addRow (backups, "Backups kept", { "3", "5", "10", "20", "50" },
                    [] (int n) { return n <= 3 ? 1 : n <= 5 ? 2 : n <= 10 ? 3 : n <= 20 ? 4 : 5; } (props.getIntValue ("backupsToKeep", 10)),
                    [this] (int id) { props.setValue ("backupsToKeep", std::array<int, 5> { 3, 5, 10, 20, 50 }[(size_t) id - 1]); });
            addRow (autoBackup, "Automatic backups", { "Only when saving", "Every 5 minutes", "Every 10 minutes", "Every 15 minutes" },
                    [] (int m) { return m <= 0 ? 1 : m <= 5 ? 2 : m <= 10 ? 3 : 4; } (props.getIntValue ("backupMinutes", 5)),
                    [this] (int id) { props.setValue ("backupMinutes", std::array<int, 4> { 0, 5, 10, 15 }[(size_t) id - 1]); });
            addRow (bitDepth, "Recording format", { "16-bit", "24-bit", "32-bit float", "64-bit float" },
                    [] (int b) { return b == 16 ? 1 : b == 32 ? 3 : b == 64 ? 4 : 2; } (props.getIntValue ("recordBitDepth", 24)),
                    [this] (int id) { props.setValue ("recordBitDepth", std::array<int, 4> { 16, 24, 32, 64 }[(size_t) id - 1]); });
            bitDepth.setTooltip ("For projects made before the New Project window (a new project keeps the bit depth chosen there)");
            addRow (stopBehaviour, "When you stop", { "Stay where it stopped", "Go back to where play started" },
                    props.getBoolValue ("stopReturnsToStart", false) ? 2 : 1,
                    [this] (int id) { props.setValue ("stopReturnsToStart", id == 2); });
            addRow (ecoMode, "Eco mode", { "Off", "On (for slower computers)", "When on battery" },
                    juce::jlimit (0, 2, props.getIntValue ("ecoMode", 0)) + 1,
                    [this] (int id) { props.setValue ("ecoMode", id - 1); });
            addRow (processRange, "Process buffer range", { "Off (all at the I/O buffer)", "Small", "Medium", "Large" },
                    juce::jlimit (0, 3, props.getIntValue ("processBufferRange", 2)) + 1,
                    [this] (int id) { props.setValue ("processBufferRange", id - 1); });
            addRow (pinWindows, "Plug-in windows", { "Stay pinned (above the main window)", "Not pinned" },
                    props.getBoolValue ("pinPluginWindows", true) ? 1 : 2,
                    [this] (int id) { props.setValue ("pinPluginWindows", id == 1); EditorWindow::pinByDefault = id == 1; });
            pinWindows.setTooltip ("Instrument and effect windows open pinned: they float above the main window and stay open while you work");
            processRange.setTooltip ("As Logic's: the tracks you aren't playing live are processed ahead of time in larger blocks, "
                                     "on their own thread, so the load stays steady and a small I/O buffer doesn't click. The track "
                                     "you play, armed and monitored tracks stay at the I/O buffer. Large: steadiest; Small: changes "
                                     "(a fader, a plugin knob) heard soonest. Off: everything in the audio callback.");

            openLast.setButtonText ("Open the last project when the app starts");
            openLast.setToggleState (props.getBoolValue ("openLastProject", false), juce::dontSendNotification);
            openLast.onClick = [this] { props.setValue ("openLastProject", openLast.getToggleState()); onChange(); };
            openLast.setColour (juce::ToggleButton::textColourId, theme::text);
            addAndMakeVisible (openLast);

            setSize (440, 70 + (int) rows.size() * 36 + 40);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::background);
            g.setColour (theme::text);
            g.setFont (juce::FontOptions (12.5f));
            for (const auto& row : rows)
                g.drawText (row.name, row.box->getBounds().withX (16).withWidth (150), juce::Justification::centredLeft, false);
        }

        void resized() override
        {
            int y = 16;
            for (auto& row : rows)
            {
                row.box->setBounds (170, y, getWidth() - 186, 26);
                y += 36;
            }
            openLast.setBounds (16, y + 4, getWidth() - 32, 26);
        }

    private:
        struct Row { juce::String name; juce::ComboBox* box; };

        void addRow (juce::ComboBox& box, const juce::String& name, const juce::StringArray& items, int selected, std::function<void (int)> set)
        {
            box.addItemList (items, 1);
            box.setSelectedId (selected, juce::dontSendNotification);
            box.onChange = [this, &box, set] { set (box.getSelectedId()); onChange(); };
            addAndMakeVisible (box);
            rows.push_back ({ name, &box });
        }

        juce::PropertiesFile& props;
        std::function<void()> onChange;
        juce::ComboBox autosave, backups, autoBackup, bitDepth, stopBehaviour, ecoMode, processRange, pinWindows;
        juce::ToggleButton openLast;
        std::vector<Row> rows;
    };

    void launch (juce::Component* content, const juce::String& title, juce::Component* near)
    {
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (content);
        options.dialogTitle = title;
        options.dialogBackgroundColour = theme::background;
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.componentToCentreAround = near;
        options.launchAsync();
    }
}

//==============================================================================
void MainComponent::toggleAutopunch()
{
    const bool on = ! (bool) project[ids::autopunch];
    project.setProperty (ids::autopunch, on, nullptr);

    // The first time, the punch range is the cycle (or the bar at the playhead).
    if (on && (double) project.getProperty (ids::punchOut, 0.0) <= (double) project.getProperty (ids::punchIn, 0.0))
    {
        const auto bar = model::secondsPerBeat (project) * (int) project.getProperty (ids::timeSigNumerator, 4);
        const double cycleStart = project.getProperty (ids::cycleStart, 0.0), cycleEnd = project.getProperty (ids::cycleEnd, 0.0);
        const auto in = cycleEnd > cycleStart ? cycleStart : std::floor (engine.getPlayheadSeconds() / bar) * bar + bar;
        const auto out = cycleEnd > cycleStart ? cycleEnd : in + bar;
        project.setProperty (ids::punchIn, in, nullptr);
        project.setProperty (ids::punchOut, out, nullptr);
    }
    canvas.repaint();
}

void MainComponent::setEcoMode (int mode)
{
    eco::mode = juce::jlimit (0, 2, mode);
    eco::batteryNow = eco::runningOnBattery();
    appProperties.getUserSettings()->setValue ("ecoMode", (int) eco::mode.load());
    appProperties.getUserSettings()->saveIfNeeded();
    commandManager.commandStatusChanged();
}

void MainComponent::showUndoHistory()
{
    launch (new UndoHistoryPanel (undoManager), "Undo History", this);
}

void MainComponent::showPreferences()
{
    auto* props = appProperties.getUserSettings();
    launch (new PreferencesPanel (*props, [this, props]
    {
        autosaveMinutes = props->getIntValue ("autosaveMinutes", 2);
        applyProjectAudio();
        setStopReturnsToStart (props->getBoolValue ("stopReturnsToStart", false));
        eco::mode = juce::jlimit (0, 2, props->getIntValue ("ecoMode", 0));
        eco::batteryNow = eco::runningOnBattery();
        // A new process buffer range takes effect as the audio device starts again
        if (const auto chunk = processBufferChunk (props->getIntValue ("processBufferRange", 2)); chunk != engine.getProcessAhead())
        {
            engine.setProcessAhead (chunk);
            auto& devices = engine.getDeviceManager();
            if (devices.getCurrentAudioDevice() != nullptr)
            {
                devices.closeAudioDevice();
                devices.restartLastAudioDevice();
            }
        }
        props->saveIfNeeded();
    }), "Settings", this);
}

//==============================================================================
juce::File MainComponent::templatesFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile (app::name).getChildFile ("Templates");
}

void MainComponent::saveAsTemplate()
{
    auto* window = new juce::AlertWindow ("Save as Template", "A name for the template:", juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("name", project[ids::name].toString());
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
    {
        const auto name = window->getTextEditorContents ("name").trim();
        if (result != 1 || name.isEmpty())
            return;

        rack.storePluginStates (project);
        effectRack.storePluginStates (model::mixerOf (project));
        templatesFolder().createDirectory();
        const auto file = templatesFolder().getChildFile (juce::File::createLegalFileName (name) + model::fileExtension);
        juce::String error;
        if (! model::save (project, file, error))
            showError ("Couldn't save the template", error);
    }), true);
}

void MainComponent::newAlternative()
{
    if (projectFile == juce::File())
    {
        showError ("Save the project first", "Alternatives are kept beside the project file, so save it once first.");
        return;
    }

    auto* window = new juce::AlertWindow ("New Alternative", "A name for this version (it's saved beside the project, and you carry on in it):",
                                          juce::MessageBoxIconType::NoIcon);
    const auto base = projectFile.getFileNameWithoutExtension().upToFirstOccurrenceOf (" - ", false, false);
    int n = 2;
    while (projectFile.getSiblingFile (base + " - Alt " + juce::String (n) + model::fileExtension).exists())
        ++n;
    window->addTextEditor ("name", base + " - Alt " + juce::String (n));
    window->addButton ("Create", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
    {
        const auto name = window->getTextEditorContents ("name").trim();
        if (result != 1 || name.isEmpty())
            return;

        // The current state is saved as it is, then copied to the new name, which becomes the open project.
        saveProject ([this, name]
        {
            const auto file = projectFile.getSiblingFile (juce::File::createLegalFileName (name) + model::fileExtension);
            projectFile = file;
            project.removeListener (this);
            project.setProperty (ids::name, name, nullptr);
            project.addListener (this);
            saveProject();
        });
    }), true);
}

void MainComponent::addTemplateAndAlternativeItems (juce::PopupMenu& menu)
{
    // New from a template.
    juce::PopupMenu templates;
    for (const auto& file : templatesFolder().findChildFiles (juce::File::findFiles, false, "*" + model::fileExtension))
        templates.addItem (file.getFileNameWithoutExtension(), [this, file]
        {
            confirmDiscardChanges ([this, file]
            {
                juce::String error;
                auto loaded = model::load (file, error);
                if (! loaded.isValid())
                {
                    showError ("Couldn't open the template", error);
                    return;
                }
                loaded.setProperty (ids::name, "Untitled", nullptr);
                setProject (loaded, {});
            });
        });
    if (templates.getNumItems() == 0)
        templates.addItem ("(none yet: File > Save as Template)", false, false, [] {});
    menu.addSubMenu ("New from Template", templates);

    // Alternatives: the other projects beside this one with the same name start.
    juce::PopupMenu alternatives;
    if (projectFile != juce::File())
    {
        const auto base = projectFile.getFileNameWithoutExtension().upToFirstOccurrenceOf (" - ", false, false);
        for (const auto& file : projectFile.getParentDirectory().findChildFiles (juce::File::findFiles, false, "*" + model::fileExtension))
        {
            if (! file.getFileNameWithoutExtension().startsWith (base))
                continue;
            alternatives.addItem (file.getFileNameWithoutExtension(), file != projectFile, file == projectFile, [this, file]
            {
                confirmDiscardChanges ([this, file]
                {
                    juce::String error;
                    auto loaded = model::load (file, error);
                    if (! loaded.isValid())
                    {
                        showError ("Couldn't open the alternative", error);
                        return;
                    }
                    loaded.setProperty (ids::name, file.getFileNameWithoutExtension(), nullptr);
                    setProject (loaded, file);
                });
            });
        }
    }
    if (alternatives.getNumItems() <= 1)
        alternatives.addItem ("(File > New Alternative makes one)", false, false, [] {});
    menu.addSubMenu ("Alternatives", alternatives);
}

//==============================================================================
void MainComponent::showEventList()
{
    auto region = model::findById (project, timeline.selectedRegionId);
    if (! region.isValid() || ! model::isMidiRegion (region))
    {
        showError ("Event List", "Select a MIDI region first.");
        return;
    }

    const auto id = "events:" + region[ids::id].toString();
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
    editorWindows[id] = std::make_unique<EditorWindow> (region[ids::name].toString() + ": Event List",
                                                        new EventListPanel (region, undoManager, [this] { return engine.getPlayheadSeconds(); }),
                                                        true, closer);
}

//==============================================================================
namespace
{
    using ColourMap = std::map<juce::uint32, juce::Colour>;

    ColourMap mapBetween (const std::vector<juce::Colour>& from, const std::vector<juce::Colour>& to)
    {
        ColourMap remap;
        for (size_t i = 0; i < from.size() && i < to.size(); ++i)
            if (from[i] != to[i])
                remap.emplace (from[i].getARGB(), to[i]);
        return remap;
    }

    /** Controls that took a theme colour when they were made get the new one (matched by value); a part with a
        theme of its own (the toolbar, the MultiMeter) uses its own map. */
    void recolourTree (juce::Component& c, const ColourMap (&maps)[3], theme::Area area)
    {
        if (c.getProperties().contains ("themeArea"))
            area = theme::AreaScope::of (c);
        const auto& remap = maps[(int) area];
        if (! remap.empty())
            for (const int id : { (int) juce::TextButton::buttonColourId, (int) juce::TextButton::buttonOnColourId,
                                  (int) juce::TextButton::textColourOffId, (int) juce::TextButton::textColourOnId,
                                  (int) juce::Label::textColourId, (int) juce::Label::backgroundColourId, (int) juce::Label::outlineColourId,
                                  (int) juce::ComboBox::backgroundColourId, (int) juce::ComboBox::textColourId, (int) juce::ComboBox::outlineColourId,
                                  (int) juce::TextEditor::backgroundColourId, (int) juce::TextEditor::textColourId, (int) juce::TextEditor::outlineColourId,
                                  (int) juce::Slider::textBoxTextColourId, (int) juce::Slider::trackColourId, (int) juce::Slider::backgroundColourId,
                                  (int) juce::ToggleButton::textColourId, (int) juce::ToggleButton::tickColourId,
                                  (int) juce::ListBox::backgroundColourId })
                if (c.isColourSpecified (id))
                    if (auto it = remap.find (c.findColour (id).getARGB()); it != remap.end())
                        c.setColour (id, it->second);
        for (auto* child : c.getChildren())
            recolourTree (*child, maps, area);
    }
}

void MainComponent::updateAreaLooks()
{
    // Each part with a theme of its own draws its buttons, boxes and sliders with a look in that theme's colours
    for (auto area : { theme::Area::toolbar, theme::Area::meter })
        if (theme::areaOwn (area))
        {
            theme::enterArea (area);
            theme::apply (areaLooks[(int) area]);
            theme::leaveArea();
        }
    toolbarLayer.setLookAndFeel (theme::areaOwn (theme::Area::toolbar) ? &areaLooks[(int) theme::Area::toolbar] : nullptr);
    if (auto it = editorWindows.find ("multimeter"); it != editorWindows.end())
        if (auto* frame = dynamic_cast<PinFrame*> (it->second->getContentComponent()))
            frame->getContent().setLookAndFeel (theme::areaOwn (theme::Area::meter) ? &areaLooks[(int) theme::Area::meter] : nullptr);
}

void MainComponent::recolourArea (juce::Component& c, theme::Area area)
{
    // A part made in the main colours that has a theme of its own: into its colours
    c.setLookAndFeel (theme::areaOwn (area) ? &areaLooks[(int) area] : nullptr);
    if (! theme::areaOwn (area))
        return;
    ColourMap maps[3];
    maps[(int) area] = mapBetween (theme::areaColours (theme::Area::main), theme::areaColours (area));
    theme::AreaScope::tag (c, area);
    recolourTree (c, maps, area);
    c.repaint();
}

void MainComponent::applyTheme (const theme::Settings& settings)
{
    std::vector<juce::Colour> before[3];
    for (int a = 0; a < 3; ++a)
        before[a] = theme::areaColours ((theme::Area) a);
    before[0].clear();
    for (auto* c : theme::allColours())
        before[0].push_back (*c);
    theme::set (settings);
    ColourMap maps[3];
    for (int a = 0; a < 3; ++a)
        maps[a] = mapBetween (before[a], theme::areaColours ((theme::Area) a));
    for (int i = 0; i < juce::TopLevelWindow::getNumTopLevelWindows(); ++i)
        if (auto* w = juce::TopLevelWindow::getTopLevelWindow (i))
            recolourTree (*w, maps, theme::Area::main);
    if (getParentComponent() == nullptr)
        recolourTree (*this, maps, theme::Area::main);
    theme::apply (juce::LookAndFeel::getDefaultLookAndFeel());
    updateAreaLooks();
    appProperties.getUserSettings()->setValue ("theme", settings.toString());

    // Everything repaints in the new colours (and the strips lay out for the skin).
    mixer.relayoutStrips();
    for (int i = 0; i < juce::TopLevelWindow::getNumTopLevelWindows(); ++i)
        if (auto* w = juce::TopLevelWindow::getTopLevelWindow (i))
        {
            w->sendLookAndFeelChange();
            if (auto* doc = dynamic_cast<juce::DocumentWindow*> (w))
                doc->setBackgroundColour (theme::background);
            w->repaint();
        }
    sendLookAndFeelChange();
    repaint();
}

void MainComponent::showChannelSettingMenu (juce::ValueTree track, juce::Component& target)
{
    if (! track.isValid())
        return;
    auto keepPluginStates = [this]
    {
        rack.storePluginStates (project);
        effectRack.storePluginStates (model::mixerOf (project));
    };

    juce::PopupMenu menu;
    menu.addSectionHeader (track[ids::name].toString());
    menu.addItem ("Copy Channel Strip", [this, track, keepPluginStates]
    {
        keepPluginStates();
        copiedChannelStrip = model::makePatch (project, track);
    });
    menu.addItem ("Paste Channel Strip", copiedChannelStrip.isValid(), false, [this, track]() mutable
    {
        undoManager.beginNewTransaction ("Paste Channel Strip");
        model::applyPatch (project, track, copiedChannelStrip, &undoManager);
    });
    menu.addItem ("Reset Channel Strip", [this, track]() mutable
    {
        undoManager.beginNewTransaction ("Reset Channel Strip");
        model::resetChannelStrip (project, track, &undoManager);
    });
    menu.addSeparator();

    // Patches from the Library
    juce::PopupMenu patches;
    const auto files = LibraryPanel::patchesFolder().findChildFiles (juce::File::findFiles, false, "*" + LibraryPanel::patchExtension);
    for (const auto& file : files)
        patches.addItem (file.getFileNameWithoutExtension(), [this, track, file]() mutable
        {
            juce::String error;
            const auto patch = model::load (file, error);
            if (! patch.isValid())
            {
                showError ("Couldn't open the patch", error);
                return;
            }
            undoManager.beginNewTransaction ("Patch: " + file.getFileNameWithoutExtension());
            model::applyPatch (project, track, patch, &undoManager);
        });
    if (files.isEmpty())
        patches.addItem ("No patches saved yet", false, false, [] {});
    menu.addSubMenu ("Load Patch", patches);
    menu.addItem ("Save Channel Strip as Patch...", [this, track, keepPluginStates]
    {
        auto* window = new juce::AlertWindow ("Save as Patch", "A name for this sound:", juce::MessageBoxIconType::NoIcon);
        window->addTextEditor ("name", track[ids::name].toString());
        window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window, track, keepPluginStates] (int result)
        {
            const auto name = window->getTextEditorContents ("name").trim();
            if (result != 1 || name.isEmpty())
                return;
            keepPluginStates();
            LibraryPanel::patchesFolder().createDirectory();
            const auto file = LibraryPanel::patchesFolder().getChildFile (juce::File::createLegalFileName (name) + LibraryPanel::patchExtension);
            juce::String error;
            if (! model::save (model::makePatch (project, track), file, error))
                showError ("Couldn't save the patch", error);
        }), true);
    });
    menu.addSeparator();
    menu.addItem ("Open Channel EQ...", [this, track] { if (mixer.onOpenStripWindow) mixer.onOpenStripWindow (track); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target));
}

void MainComponent::showThemeSettings()
{
    const juce::String id ("theme");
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
    editorWindows[id] = std::make_unique<EditorWindow> ("Theme", new ThemePanel (theme::current(), [this] (const theme::Settings& s) { applyTheme (s); }, appProperties.getUserSettings()),
                                                        false, closer);
}

void MainComponent::showLiveLoops()
{
    const juce::String id ("liveloops");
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
    auto* grid = new LiveLoopsGrid (undoManager, engine, player);
    grid->setProject (project);
    grid->selectedRegion = [this] { return model::findById (project, timeline.selectedRegionId); };
    grid->onClose = closer;
    grid->setSize (LiveLoopsGrid::numScenes * 110 + 140, 420);
    editorWindows[id] = std::make_unique<EditorWindow> ("Live Loops", grid, true, closer);
}

} // namespace riff

namespace riff
{

//==============================================================================
// MIDI from your devices: step input and controller assignments
//==============================================================================
void MainComponent::handleIncomingMidi()
{
    for (const auto& message : engine.takeIncomingMidi())
    {
        // Step input in the piano roll.
        if ((message.isNoteOn() || message.isNoteOff()) && pianoRoll.isVisible() && pianoRoll.isStepInputOn())
        {
            pianoRoll.stepInput (message);
            continue;
        }

        if (! message.isController())
            continue;

        const auto channel = message.getChannel(), cc = message.getControllerNumber(), value = message.getControllerValue();
        auto assignments = project.getChildWithName (ids::ASSIGNMENTS);

        // Learning: this controller now drives the chosen parameter (replacing what it drove before).
        if (learningTrack.isValid())
        {
            if (! assignments.isValid())
            {
                assignments = juce::ValueTree (ids::ASSIGNMENTS);
                project.appendChild (assignments, nullptr);
            }
            for (int i = assignments.getNumChildren(); --i >= 0;)
                if ((int) assignments.getChild (i)[ids::channel] == channel && (int) assignments.getChild (i)[ids::cc] == cc)
                    assignments.removeChild (i, nullptr);

            juce::ValueTree a (ids::ASSIGN);
            a.setProperty (ids::channel, channel, nullptr);
            a.setProperty (ids::cc, cc, nullptr);
            a.setProperty (ids::target, learningTrack[ids::id].toString(), nullptr);
            a.setProperty (ids::param, learningParam, nullptr);
            assignments.appendChild (a, nullptr);
            statusLabel.setText ("CC " + juce::String (cc) + " (channel " + juce::String (channel) + ") now moves "
                                     + learningTrack[ids::name].toString() + " " + learningParam + ".", juce::dontSendNotification);
            learningTrack = {};
            markDirty();
            continue;
        }

        for (const auto& a : assignments)
        {
            if ((int) a[ids::channel] != channel || (int) a[ids::cc] != cc)
                continue;
            auto track = model::findById (project, a[ids::target].toString());
            if (! track.isValid())
                continue;

            const auto param = a[ids::param].toString();
            const auto trackId = track[ids::id].toString();
            if (param == "volume")
            {
                // The fader's own curve: -60 dB (silence) .. +6 dB, with -12 dB in the middle.
                juce::NormalisableRange<double> range (-60.0, 6.0);
                range.setSkewForCentre (-12.0);
                const auto db = range.convertFrom0to1 (value / 127.0);
                const auto gain = db <= -59.9 ? 0.0 : juce::Decibels::decibelsToGain (db);
                if (! automation.move (trackId, model::volumeParam, gain))
                    track.setProperty (ids::volume, gain, nullptr);
            }
            else if (param == "pan")
            {
                const auto pan = juce::jlimit (-1.0, 1.0, value / 63.5 - 1.0);
                if (! automation.move (trackId, model::panParam, pan))
                    track.setProperty (ids::pan, pan, nullptr);
            }
            else if (param.startsWith ("send:"))
            {
                // A send's level, on the fader's curve.
                const auto sends = model::sendsOf (model::findChain (project, trackId));
                const auto index = param.fromFirstOccurrenceOf (":", false, false).getIntValue();
                if (juce::isPositiveAndBelow (index, sends.size()))
                {
                    juce::NormalisableRange<double> range (-60.0, 6.0);
                    range.setSkewForCentre (-12.0);
                    const auto db = range.convertFrom0to1 (value / 127.0);
                    sends[index].setProperty (ids::level, db <= -59.9 ? 0.0 : juce::Decibels::decibelsToGain (db), nullptr);
                }
            }
            else if (param.startsWith ("insert:"))
            {
                // A built-in effect's knob, or a plugin's parameter (any format).
                const auto parts = juce::StringArray::fromTokens (param, ":", {});
                const auto amount = value / 127.0;
                if (parts.size() == 3 && parts[2].startsWith ("#"))
                {
                    if (auto* plugin = effectRack.getPlugin (parts[1]))
                    {
                        const auto index = parts[2].substring (1).getIntValue();
                        if (juce::isPositiveAndBelow (index, plugin->getParameters().size())
                            && ! automation.move (trackId, param, amount))
                            plugin->getParameters()[index]->setValueNotifyingHost ((float) amount);
                    }
                }
                else if (parts.size() == 3)
                {
                    const auto range = model::rangeOf (project, param);
                    const auto v = range.min + amount * (range.max - range.min);
                    if (! automation.move (trackId, param, v))
                        for (const auto& chain : model::mixerOf (project))
                            if (auto insert = chain.getChildWithProperty (ids::id, parts[1]); insert.isValid())
                                insert.setProperty (juce::Identifier (parts[2]), v, nullptr);
                }
            }
            else if (param == "mute" || param == "solo")
            {
                // A button: each press toggles.
                const auto key = trackId + param;
                const bool pressed = value >= 64;
                if (pressed && ! lastSwitchState[key])
                {
                    const auto& id = param == "mute" ? ids::mute : ids::solo;
                    track.setProperty (id, ! (bool) track[id], nullptr);
                }
                lastSwitchState[key] = pressed;
            }
        }
    }
}

void MainComponent::showControllerAssignments()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Controller assignments (click one to remove it)");
    auto assignments = project.getChildWithName (ids::ASSIGNMENTS);
    for (int i = 0; i < assignments.getNumChildren(); ++i)
    {
        const auto a = assignments.getChild (i);
        const auto track = model::findById (project, a[ids::target].toString());
        menu.addItem ("CC " + a[ids::cc].toString() + " ch " + a[ids::channel].toString() + "  ->  "
                          + (track.isValid() ? track[ids::name].toString() : juce::String ("(deleted track)")) + " " + a[ids::param].toString(),
                      [assignments, a]() mutable { assignments.removeChild (a, nullptr); });
    }
    if (assignments.getNumChildren() == 0)
        menu.addItem ("None yet: right-click a track or a strip's fader > Learn MIDI Controller", false, false, [] {});
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&settingsButton));
}

} // namespace riff

namespace riff
{

void MainComponent::fitLibraryRegion (juce::ValueTree region)
{
    // A loop from the Loop Browser follows the song: stretched from its own tempo (Flex with Smart Tempo), moved
    // from its own key (Pitch Source: it follows the key track) - as the browser's switches say
    if (libraryPanel == nullptr || ! region.isValid())
        return;
    const juce::File file (region[ids::file].toString());
    const auto fit = libraryPanel->fitFor (file);
    auto track = region.getParent();
    if (fit.sourceBpm > 0.0)
    {
        const auto song = model::tempoMapOf (project).bpmAt ((double) region[ids::start]);
        region.setProperty (ids::flex, true, &undoManager);
        region.setProperty (ids::smartTempo, "on", &undoManager);
        region.setProperty (ids::sourceBpm, fit.sourceBpm, &undoManager);
        if (track.getProperty (ids::flexMode, "off").toString() == "off")
            track.setProperty (ids::flexMode, "polyphonic", &undoManager);
        if (song > 0.0)
            region.setProperty (ids::length, (double) region[ids::length] * fit.sourceBpm / song, &undoManager);
    }
    if (fit.sourceKeyRoot >= 0)
    {
        region.setProperty (ids::pitchSource, true, &undoManager);
        region.setProperty (ids::pitchSourceKey, fit.sourceKeyRoot, &undoManager);
    }
}

void MainComponent::toggleLibrary (LibraryPanel::Page page)
{
    if (libraryPanel == nullptr)
    {
        libraryPanel = std::make_unique<LibraryPanel> (engine, *appProperties.getUserSettings());
        addChildComponent (*libraryPanel);

        libraryPanel->onClose = [this] { libraryPanel->setVisible (false); engine.stopPreview(); resized(); };
        libraryPanel->onLoadPatch = [this] (const juce::File& file)
        {
            auto track = selectedTrack();
            if (! track.isValid())
            {
                showError ("Library", "Select a track first: the patch goes on it.");
                return;
            }
            juce::String error;
            const auto patch = model::load (file, error);
            if (! patch.isValid())
            {
                showError ("Couldn't open the patch", error);
                return;
            }
            undoManager.beginNewTransaction ("Patch: " + file.getFileNameWithoutExtension());
            model::applyPatch (project, track, patch, &undoManager);
        };
        libraryPanel->onSavePatch = [this] (const juce::String& name)
        {
            auto track = selectedTrack();
            if (! track.isValid())
            {
                showError ("Library", "Select the track whose sound you want to keep first.");
                return;
            }
            rack.storePluginStates (project);
            effectRack.storePluginStates (model::mixerOf (project));
            LibraryPanel::patchesFolder().createDirectory();
            const auto file = LibraryPanel::patchesFolder().getChildFile (juce::File::createLegalFileName (name) + LibraryPanel::patchExtension);
            juce::String error;
            if (! model::save (model::makePatch (project, track), file, error))
                showError ("Couldn't save the patch", error);
        };
        libraryPanel->onAddFile = [this] (const juce::File& file)
        {
            canvas.lastImported = {};
            canvas.importFiles ({ file.getFullPathName() }, selectedTrackIndex(), canvas.snap (engine.getPlayheadSeconds()));
            if (canvas.lastImported.isValid())
                fitLibraryRegion (canvas.lastImported);
        };
        canvas.onLibraryRegion = [this] (juce::ValueTree region) { fitLibraryRegion (region); };
        libraryPanel->songNow = [this]
        {
            LibraryPanel::Song song;
            const auto at = engine.getPlayheadSeconds();
            const auto map = model::tempoMapOf (project);
            song.bpm = map.bpmAt (at);
            const auto [root, minor] = model::keyAt (project, at);
            song.keyRoot = root;
            song.minor = minor;
            song.playing = engine.isPlaying();
            const auto beat = map.beatAt (at);
            song.toNextBeat = juce::jmax (0.0, map.secondsAt (std::floor (beat + 1.0e-6) + 1.0) - at);
            return song;
        };
    }

    const bool showing = libraryPanel->isVisible() && libraryPanel->getPage() == page;
    libraryPanel->setVisible (! showing);
    if (! showing)
        libraryPanel->showPage (page);
    else
        engine.stopPreview();
    resized();
}

} // namespace riff

namespace riff
{

void MainComponent::toggleSmartControls()
{
    if (smartControls == nullptr)
    {
        smartControls = std::make_unique<SmartControls> (undoManager,
            [this] (const juce::String& insertId) { return effectRack.getPlugin (insertId); },
            [this] (const juce::String& trackId) { return rack.getPlugin (trackId); });
        smartControls->onClose = [this] { smartControls->setVisible (false); resized(); };
        addChildComponent (*smartControls);
    }
    smartControls->setVisible (! smartControls->isVisible());
    smartControls->setTrack (project, selectedTrack());
    resized();
}

} // namespace riff

namespace riff
{

namespace
{
    /** Group Settings: each group's name and what it links. */
    class GroupSettingsPanel final : public juce::Component
    {
    public:
        GroupSettingsPanel (juce::ValueTree p, juce::UndoManager& um) : project (p), undoManager (um)
        {
            for (int g = 1; g <= 8; ++g)
            {
                auto* name = names.add (new juce::TextEditor());
                name->setText (project[model::groupProperty (g, "Name")].toString(), juce::dontSendNotification);
                name->setTextToShowWhenEmpty ("Group " + juce::String (g), theme::dimText);
                name->onTextChange = [this, g, name] { project.setProperty (model::groupProperty (g, "Name"), name->getText(), &undoManager); };
                addAndMakeVisible (name);
                for (const auto& what : links())
                {
                    auto* box = toggles.add (new juce::ToggleButton());
                    box->setToggleState (model::groupLinks (project, g, what), juce::dontSendNotification);
                    box->onClick = [this, g, what, box] { project.setProperty (model::groupProperty (g, what), box->getToggleState(), &undoManager); };
                    addAndMakeVisible (box);
                }
            }
            setSize (520, 40 + 8 * 30 + 12);
        }

        static const juce::StringArray& links() { static const juce::StringArray l { "Volume", "Mute", "Solo", "Record" }; return l; }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::background);
            g.setColour (theme::dimText);
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            g.drawText ("Group", 12, 10, 180, 20, juce::Justification::centredLeft);
            for (int i = 0; i < links().size(); ++i)
                g.drawText (links()[i], 220 + i * 72, 10, 72, 20, juce::Justification::centred);
        }

        void resized() override
        {
            for (int g = 0; g < 8; ++g)
            {
                const auto y = 40 + g * 30;
                names[g]->setBounds (12, y, 196, 24);
                for (int i = 0; i < links().size(); ++i)
                    toggles[g * links().size() + i]->setBounds (220 + i * 72 + 26, y, 26, 24);
            }
        }

    private:
        juce::ValueTree project;
        juce::UndoManager& undoManager;
        juce::OwnedArray<juce::TextEditor> names;
        juce::OwnedArray<juce::ToggleButton> toggles;
    };

    /** I/O Labels: your names for the inputs. */
    class IOLabelsPanel final : public juce::Component
    {
    public:
        IOLabelsPanel (const juce::StringArray& inputs, juce::PropertiesFile& p) : props (p)
        {
            const auto labels = juce::StringArray::fromLines (props.getValue ("inputLabels"));
            for (int i = 0; i < inputs.size(); ++i)
            {
                auto* editor = editors.add (new juce::TextEditor());
                editor->setText (labels[i], juce::dontSendNotification);
                editor->setTextToShowWhenEmpty (inputs[i], theme::dimText);
                editor->onTextChange = [this] { save(); };
                addAndMakeVisible (editor);
                deviceNames.add (inputs[i]);
            }
            setSize (420, juce::jmax (80, 20 + inputs.size() * 30));
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::background);
            g.setColour (theme::dimText);
            g.setFont (juce::FontOptions (12.0f));
            if (deviceNames.isEmpty())
                g.drawText ("No inputs: choose an interface under Audio first.", getLocalBounds(), juce::Justification::centred);
            for (int i = 0; i < deviceNames.size(); ++i)
                g.drawText (deviceNames[i], 12, 10 + i * 30, 170, 24, juce::Justification::centredLeft, true);
        }

        void resized() override
        {
            for (int i = 0; i < editors.size(); ++i)
                editors[i]->setBounds (190, 10 + i * 30, getWidth() - 202, 24);
        }

    private:
        void save()
        {
            juce::StringArray labels;
            for (auto* e : editors)
                labels.add (e->getText().trim());
            props.setValue ("inputLabels", labels.joinIntoString ("\n"));
        }

        juce::PropertiesFile& props;
        juce::OwnedArray<juce::TextEditor> editors;
        juce::StringArray deviceNames;
    };

    /** Signal Flow: the selected track's stages, input to main output, as boxes. */
    class SignalFlowPanel final : public juce::Component
    {
    public:
        SignalFlowPanel (juce::ValueTree project, juce::ValueTree track, const juce::StringArray& inputs, EffectRack& effects)
        {
            const auto add = [this] (const juce::String& title, const juce::String& detail, juce::Colour colour) { stages.push_back ({ title, detail, colour }); };
            const auto id = track[ids::id].toString();
            const auto grey = juce::Colour (0xff4b4e54), blue = theme::accent, amber = juce::Colour (0xffd08a1c);

            if (model::isInstrumentTrack (track))
                add ("Instrument", track[ids::instrument].toString() == "plugin" ? (effects.getPlugin (id) != nullptr ? juce::String ("Plug-in") : juce::String ("Plug-in"))
                                                                                  : juce::String ("Tech Synth"), amber);
            else if (! model::isBusTrack (track) && ! model::isVcaTrack (track))
                add ("Input", model::inputName (track, inputs), grey);
            else if (model::isBusTrack (track))
                add ("Sends in", "from other tracks", grey);

            if ((bool) track[ids::frozen])
                add ("Frozen", "plays the frozen file", blue);

            const bool stripIn = track.getProperty (ids::stripIn, true);
            if (auto strip = model::stripPlugin (project, id); strip.isValid())
                add ("Channel strip", juce::String ("plug-in") + (stripIn ? "" : " (out)"), blue);
            else
                add ("Channel strip", juce::String ("EQ, Dynamics") + (stripIn ? "" : " (out)"), blue);

            for (const auto& insert : model::insertsOf (model::findChain (project, id)))
            {
                const auto* info = findBuiltInEffect (insert[ids::effect].toString());
                juce::String name = info != nullptr ? info->name : juce::String ("Plug-in");
                if (auto* p = effects.getPlugin (insert[ids::id].toString()))
                    name = p->getName();
                add ("Insert", name + ((bool) insert[ids::bypass] ? " (bypassed)" : ""), blue);
            }

            for (const auto& send : model::sendsOf (model::findChain (project, id)))
                if (const auto bus = model::findById (project, send[ids::target].toString()); bus.isValid())
                    add ((bool) send[ids::pre] ? "Send (pre-fader)" : "Send", "to " + bus[ids::name].toString(), grey);

            add ("Fader and pan", juce::String (juce::Decibels::gainToDecibels ((double) track.getProperty (ids::volume, 1.0)), 1) + " dB", grey);
            if (const auto vca = model::findById (project, track[ids::vca].toString()); vca.isValid())
                add ("VCA", vca[ids::name].toString(), grey);

            if (const auto out = model::findById (project, track[ids::output].toString()); out.isValid())
                add ("Output", "into " + out[ids::name].toString(), amber);
            if (model::hardwareOutput (track[ids::output].toString()).first >= 0)
                add ("Interface output", "straight to " + model::hardwareOutputName (track[ids::output].toString()) + " (past the master)", amber);
            else
                add ("Main output", "master inserts, bus compressor, master fader", amber);

            title = track[ids::name].toString();
            setSize (300, 50 + (int) stages.size() * 56);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::background);
            g.setColour (theme::text);
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            g.drawText (title, 16, 10, getWidth() - 32, 24, juce::Justification::centredLeft);

            for (size_t i = 0; i < stages.size(); ++i)
            {
                const juce::Rectangle<float> box (24.0f, 44.0f + (float) i * 56.0f, (float) getWidth() - 48.0f, 40.0f);
                g.setColour (stages[i].colour.withAlpha (0.85f));
                g.fillRoundedRectangle (box, 5.0f);
                g.setColour (juce::Colours::white);
                g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
                g.drawText (stages[i].title, box.reduced (10.0f, 3.0f).removeFromTop (17.0f), juce::Justification::centredLeft);
                g.setFont (juce::FontOptions (11.5f));
                g.drawText (stages[i].detail, box.reduced (10.0f, 3.0f).removeFromBottom (17.0f), juce::Justification::centredLeft, true);
                if (i + 1 < stages.size())
                {
                    g.setColour (theme::dimText);
                    const auto x = box.getCentreX(), y = box.getBottom();
                    g.drawArrow ({ x, y + 1.0f, x, y + 15.0f }, 1.5f, 7.0f, 6.0f);
                }
            }
        }

    private:
        struct Stage { juce::String title, detail; juce::Colour colour; };
        std::vector<Stage> stages;
        juce::String title;
    };
}

void MainComponent::showGroupSettings()
{
    launch (new GroupSettingsPanel (project, undoManager), "Group Settings", this);
}

void MainComponent::showIOLabels()
{
    launch (new IOLabelsPanel (engine.getActiveInputChannelNames(), *appProperties.getUserSettings()), "I/O Labels", this);
}

void MainComponent::showSignalFlow()
{
    const auto track = selectedTrack();
    if (! track.isValid())
    {
        showError ("Signal Flow", "Select a track first.");
        return;
    }
    launch (new SignalFlowPanel (project, track, headers.inputNames ? headers.inputNames() : juce::StringArray(), effectRack),
            "Signal Flow: " + track[ids::name].toString(), this);
}

} // namespace riff

namespace riff
{

void MainComponent::showInspectorTrackMenu (juce::ValueTree track, juce::Component& target)
{
    // The Inspector's track menu (on the track's name at its top): the Track menu's items for this
    // track, its routing and channel strip, and what the Inspector shows.
    if (! track.isValid())
        return;
    if (timeline.selectedTrackId != track[ids::id].toString())
    {
        timeline.selectOnly (track[ids::id].toString());
        timeline.changed();
    }

    juce::PopupMenu menu;
    menu.addSectionHeader (track[ids::name].toString());
    auto add = [&] (std::initializer_list<juce::CommandID> list)
    {
        for (auto id : list)
            menu.addCommandItem (&commandManager, id);
    };
    add ({ commands::muteTrack, commands::soloTrack, commands::armTrack, commands::showAutomation });
    menu.addSeparator();
    add ({ commands::trackColours });

    // Mono / stereo, as on the strip's format button
    if (! model::isVcaTrack (track))
    {
        juce::PopupMenu format;
        const bool stereo = model::isStereoChannel (track);
        format.addItem ("Mono", true, ! stereo, [this, track]() mutable
        {
            undoManager.beginNewTransaction ("Channel format");
            model::setStereoChannel (track, false, &undoManager);
        });
        format.addItem ("Stereo", true, stereo, [this, track]() mutable
        {
            undoManager.beginNewTransaction ("Channel format");
            model::setStereoChannel (track, true, &undoManager);
        });
        menu.addSubMenu ("Channel Format", format);
    }

    juce::PopupMenu routingMenu;
    routing::addRoutingItems (routingMenu, project, track, undoManager);
    menu.addSubMenu ("Routing, Groups, VCA and Stacks", routingMenu);

    if (! model::isVcaTrack (track))
        menu.addItem ("Channel Strip Setting...", [this, track, safe = juce::Component::SafePointer<juce::Component> (&target)]
        {
            if (safe != nullptr)
                showChannelSettingMenu (track, *safe);
        });
    if (! model::isVcaTrack (track))
        menu.addItem ("Open Channel EQ...", [this, track] { if (mixer.onOpenStripWindow) mixer.onOpenStripWindow (track); });

    menu.addSeparator();
    add ({ commands::duplicateTrack, commands::createTrackStack, commands::freezeTracks, commands::bounceInPlace });
    menu.addSeparator();
    add ({ commands::hideTrack, commands::showHiddenTracks, commands::deleteTrack });
    menu.addSeparator();
    inspector.addInspectorItems (menu);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target));
}

void MainComponent::showLocalMenu (int which, juce::Component& target)
{
    // Logic's tracks-area menus.
    juce::PopupMenu menu;
    auto add = [&] (std::initializer_list<juce::CommandID> list)
    {
        for (auto id : list)
            menu.addCommandItem (&commandManager, id);
    };

    if (which == 0)
        menu = menuFor (1);
    else if (which == 1)
    {
        menu.addSectionHeader ("Region");
        add ({ commands::quantize, commands::muteRegions, commands::loopRegions, commands::regionGain, commands::removeFades });
        menu.addSeparator();
        add ({ commands::bounceInPlace, commands::audioSuite, commands::generateMidi });
        menu.addSectionHeader ("Track");
        add ({ commands::createTrackStack, commands::freezeTracks, commands::newVca, commands::duplicateTrack });
        menu.addSectionHeader ("Markers and Locators");
        add ({ commands::createMarker, commands::deleteMarker, commands::setLocatorsBySelection });
        menu.addSeparator();
        add ({ commands::splitByLocators, commands::cutSectionBetweenLocators, commands::insertSilenceBetweenLocators,
               commands::repeatSectionBetweenLocators });
    }
    else
    {
        menu = menuFor (6);
        menu.addSeparator();
        add ({ commands::showHiddenTracks, commands::showAutomation });
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target));
}

} // namespace riff

namespace riff
{

void MainComponent::toggleNotepad()
{
    if (notepadPanel == nullptr)
    {
        notepadPanel = std::make_unique<NotepadPanel>();
        addChildComponent (*notepadPanel);
    }
    notepadPanel->setProject (project);
    notepadPanel->setVisible (! notepadPanel->isVisible());
    resized();
}

void MainComponent::toggleBrowser()
{
    if (browserPanel == nullptr)
    {
        browserPanel = std::make_unique<BrowserPanel> (engine.getFormatManager().getWildcardForAllFormats());
        browserPanel->onAddFile = [this] (const juce::File& file)
        {
            canvas.importFiles ({ file.getFullPathName() }, selectedTrackIndex(), canvas.snap (engine.getPlayheadSeconds()));
        };
        addChildComponent (*browserPanel);
    }
    browserPanel->setVisible (! browserPanel->isVisible());
    resized();
}

void MainComponent::updateQuickHelp()
{
    // Logic's Quick Help: what's under the mouse, explained (from its tooltip).
    if (! quickHelpShown)
        return;
    auto* under = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    if (under == lastHelpTarget)
        return;
    lastHelpTarget = under;
    juce::String text;
    juce::String name;
    for (auto* c = under; c != nullptr && text.isEmpty(); c = c->getParentComponent())
        if (auto* client = dynamic_cast<juce::TooltipClient*> (c))
        {
            text = client->getTooltip();
            name = c->getName().isNotEmpty() ? c->getName() : c->getTitle();
            if (auto* b = dynamic_cast<juce::Button*> (c); b != nullptr && name.isEmpty())
                name = b->getButtonText();
        }
    if (text.isEmpty())
        text = "Quick Help: point at anything to see what it does.";
    quickHelpBox.setText ((name.isNotEmpty() && ! text.startsWith (name) ? name + "\n" : juce::String()) + text, juce::dontSendNotification);
    quickHelpBox.toFront (false);
}

void MainComponent::zoomToFit (bool horizontally, bool vertically)
{
    if (horizontally)
    {
        const auto length = juce::jmax (8.0, model::projectEnd (project) + 2.0);
        timeline.pixelsPerSecond = juce::jlimit (TimelineState::minPixelsPerSecond, TimelineState::maxPixelsPerSecond,
                                                 (double) juce::jmax (100, canvas.getWidth() - 20) / length);
        timeline.scrollSeconds = 0.0;
    }
    if (vertically)
    {
        const auto count = juce::jmax (1, model::numTracks (project));
        const auto h = juce::jlimit (TimelineState::minTrackHeight, TimelineState::maxTrackHeight,
                                     (canvas.getHeight() - TimelineState::rulerHeight - 4) / count);
        for (int i = 0; i < model::numTracks (project); ++i)
            project.getChild (i).setProperty (ids::height, h, nullptr);
        timeline.scrollY = 0;
    }
    timeline.changed();
    syncZoomSliders();
}

void MainComponent::syncZoomSliders()
{
    horizontalZoom.setValue (std::log (timeline.pixelsPerSecond), juce::dontSendNotification);
    if (model::numTracks (project) > 0)
        verticalZoom.setValue (timeline.heightOf (0), juce::dontSendNotification);
}

} // namespace riff

namespace riff
{

void MainComponent::updatePerformance()
{
    // The engine's load, the disk's, and each track's share (the main window is the one reader).
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto elapsed = lastPerformanceMs > 0.0 ? (now - lastPerformanceMs) / 1000.0 : 0.0;
    lastPerformanceMs = now;

    // The window's own smoothness: the gaps between these updates (30 a second asked for)
    {
        const auto gapMs = (float) (elapsed * 1000.0);
        if (gapMs > 0.0f)
        {
            uiGapAverage += (gapMs - uiGapAverage) * 0.05f;
            uiWorstGap = juce::jmax (gapMs, uiWorstGap * 0.985f);
        }
    }
    const auto load = engine.takeLoad();
    const auto diskSeconds = juce::Time::highResolutionTicksToSeconds (player.getReadAhead().busyTicks.exchange (0));
    PerformanceReading r;
    r.cpu = load.average;     // (steady: the load over the last moment, as Logic's meter shows it)
    r.peakNow = load.now;     // the single heaviest block since then
    r.peak = load.peak;
    r.overloads = load.overloads;
    r.disk = elapsed > 0.0 ? (float) juce::jlimit (0.0, 1.0, diskSeconds / elapsed) : 0.0f;

    for (const auto& track : project)
    {
        if (! track.hasType (ids::TRACK))
            continue;
        const auto id = track[ids::id].toString();
        const auto [seconds, audio] = engine.takeTrackTime (player.slotOf (id));
        const auto share = audio > 0.0 ? (float) (seconds / audio) : 0.0f;
        auto& smoothed = trackLoads[id];
        smoothed = juce::jmax (share, smoothed * 0.93f);
        if (smoothed > 0.0005f)
            r.tracks.push_back ({ track[ids::name].toString(), smoothed });
    }
    std::sort (r.tracks.begin(), r.tracks.end(), [] (const auto& a, const auto& b) { return a.load > b.load; });
    if (r.tracks.size() > 12)
        r.tracks.resize (12);

    if (auto* device = engine.getDeviceManager().getCurrentAudioDevice())
    {
        const auto rate = device->getCurrentSampleRate();
        const auto buffer = device->getCurrentBufferSizeSamples();
        r.device = device->getName() + ", " + juce::String (rate / 1000.0, 1) + " kHz, " + juce::String (buffer) + " samples ("
                 + juce::String (rate > 0.0 ? buffer * 1000.0 / rate : 0.0, 1) + " ms)"
                 + (engine.isResting() ? "  -  resting (stopped and silent)" : "");
    }
    else
        r.device = "No audio device open";
    if (now - lastProfileTake > 1000.0)
    {
        uiParts.clear();
        for (const auto& [name, e] : profile::take ((now - lastProfileTake) / 1000.0))
            uiParts.push_back ({ name, (float) e.ms, e.calls });
        lastProfileTake = now;
    }
    r.uiParts = uiParts;
    // (the screen's own frame rate while its frames come - the playhead and meters move with each one)
    const bool framesComing = screenGapAverage > 0.0f && juce::Time::getMillisecondCounterHiRes() - lastVBlankMs < 250.0;
    r.uiFps = framesComing ? 1000.0f / screenGapAverage : (uiGapAverage > 0.0f ? 1000.0f / uiGapAverage : 0.0f);
    r.uiWorstMs = uiWorstGap;
    r.drawing = gpuDrawing ? "the graphics card" : "the system";

    lastReading = std::move (r);
    performanceMeter.setReading (lastReading.cpu, lastReading.disk, lastReading.peakNow);
}

void MainComponent::showMultiMeter()
{
    const juce::String id ("multimeter");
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
    auto* panel = new MultiMeterPanel (engine);
    theme::AreaScope::tag (*panel, theme::Area::meter);
    recolourArea (*panel, theme::Area::meter);
    editorWindows[id] = makePinnedWindow ("MultiMeter (Master)", panel, true, closer, "pinMultiMeter");
}

std::unique_ptr<EditorWindow> MainComponent::makePinnedWindow (const juce::String& title, juce::Component* content, bool resizable,
                                                               std::function<void()> closer, const juce::String& pinKey)
{
    const bool pinned = appProperties.getUserSettings()->getBoolValue (pinKey, true);
    auto* frame = new PinFrame (content, pinned);
    auto window = std::make_unique<EditorWindow> (title, frame, resizable, std::move (closer));
    window->setPinned (pinned);
    frame->onPinChanged = [this, w = window.get(), pinKey] (bool on)
    {
        w->setPinned (on);
        appProperties.getUserSettings()->setValue (pinKey, on);
    };
    return window;
}

void MainComponent::showPerformanceWindow()
{
    const juce::String id ("performance");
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
    editorWindows[id] = std::make_unique<EditorWindow> ("Performance",
                                                        new PerformancePanel ([this] { return lastReading; }, [this] { engine.resetLoadPeak(); }),
                                                        true, closer);
}

} // namespace riff

#include "engine/BuiltInEffects.h"
#include "ui/PluginHostPanel.h"
#include "ui/PluginPicker.h"
#include "ui/MultiMeter.h"

namespace riff
{

juce::Array<juce::ValueTree> MainComponent::audioSuiteRegions() const
{
    // The selected audio regions (MIDI regions have no audio to process).
    juce::Array<juce::ValueTree> result;
    for (const auto& r : timeline.selectedRegionTrees())
        if (! model::isMidiRegion (r) && r[ids::file].toString().isNotEmpty())
            result.add (r);
    return result;
}

void MainComponent::showAudioSuite()
{
    const juce::String id ("audiosuite");
    if (auto it = editorWindows.find (id); it != editorWindows.end())
    {
        it->second->toFront (true);
        return;
    }
    auto* panel = new AudioSuitePanel();
    audioSuitePanel = panel;
    panel->onChooseEffect = [this] (juce::Component& target) { chooseAudioSuiteEffect (target); };
    panel->onRender = [this] { renderAudioSuite(); };
    panel->onPreview = [this] { previewAudioSuite(); };
    panel->isPreviewing = [this] { return engine.isPreviewing(); };
    panel->selectionText = [this]
    {
        const auto n = audioSuiteRegions().size();
        return n == 0 ? juce::String ("No audio regions selected") : juce::String (n) + (n == 1 ? " region selected" : " regions selected");
    };
    auto closer = [this, id]
    {
        engine.stopPreview();
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this), id]
        {
            if (safe != nullptr)
            {
                safe->audioSuitePanel = nullptr;
                safe->editorWindows.erase (id);
            }
        });
    };
    editorWindows[id] = std::make_unique<EditorWindow> ("Audio Process", panel, false, closer);
}

void MainComponent::chooseAudioSuiteEffect (juce::Component& target)
{
    std::vector<PluginPicker::Entry> entries;
    for (const auto& info : builtInEffects())
    {
        PluginPicker::Entry e { info.name, (info.category == "Classic Compressors" || info.category == "Mastering Compressors") ? info.category : juce::String (app::effectsName), {}, [this, type = info.type] { setAudioSuiteBuiltIn (type); } };
        e.category = info.category.isNotEmpty() ? info.category : PluginPicker::categoryOf ({}, info.name);
        e.key = "builtin:" + info.type;
        entries.push_back (std::move (e));
    }
    for (const auto& type : visiblePluginTypes())
    {
        if (type.isInstrument)
            continue;
        const auto format = type.pluginFormatName == "AudioUnit" ? juce::String ("AU") : type.pluginFormatName;
        PluginPicker::Entry e { type.name, type.manufacturerName.isNotEmpty() ? type.manufacturerName : "Other", format,
                                [this, type] { setAudioSuitePlugin (type); } };
        e.category = PluginPicker::categoryOf (type.category, type.name);
        e.key = type.createIdentifierString();
        entries.push_back (std::move (e));
    }
    PluginPicker::Settings settings;
    settings.favorites = juce::StringArray::fromLines (appProperties.getUserSettings()->getValue ("pluginFavorites"));
    settings.favorites.removeEmptyStrings();
    settings.view = (PluginPicker::View) juce::jlimit (0, 3, appProperties.getUserSettings()->getIntValue ("pluginView", 1));
    settings.collapsed = juce::StringArray::fromLines (appProperties.getUserSettings()->getValue ("pluginFoldersClosed"));
    settings.collapsed.removeEmptyStrings();
    auto picker = std::make_unique<PluginPicker> (std::move (entries), [this] { showPluginScanner(); }, nullptr, settings,
                                                  [this] (const PluginPicker::Settings& changed)
    {
        appProperties.getUserSettings()->setValue ("pluginFavorites", changed.favorites.joinIntoString ("\n"));
        appProperties.getUserSettings()->setValue ("pluginView", (int) changed.view);
        appProperties.getUserSettings()->setValue ("pluginFoldersClosed", changed.collapsed.joinIntoString ("\n"));
    });
    juce::CallOutBox::launchAsynchronously (std::move (picker), target.getScreenBounds(), nullptr);
}

void MainComponent::setAudioSuiteBuiltIn (const juce::String& type)
{
    showAudioSuite();
    if (audioSuitePanel == nullptr)
        return;
    std::shared_ptr<BuiltInEffect> effect (BuiltInEffect::create (type).release());
    if (effect == nullptr)
        return;
    // Its knobs live in a little tree of their own (not in the project).
    audioSuiteSettings = juce::ValueTree (ids::INSERT);
    audioSuiteSettings.setProperty (ids::effect, type, nullptr);
    audioSuiteSettings.setProperty (ids::id, "audiosuite", nullptr);
    auto settings = audioSuiteSettings;
    auto apply = [effect, settings]
    {
        const auto& params = effect->getInfo().params;
        for (size_t p = 0; p < params.size(); ++p)
            effect->setParameter ((int) p, (float) (double) settings.getProperty (params[p].id, params[p].defaultValue));
        effect->setAttachedFile (settings.getProperty ("irFile").toString());
        effect->messageThreadUpdate();
    };
    engine.stopPreview();
    auto* face = new EffectPanel (audioSuiteSettings, undoManager);
    face->setMeterSource ([effect] (float* dest, int capacity) { return effect->readMeters (dest, capacity); });   // (its meters move in the preview)
    audioSuitePanel->setEffect (effect, effect->getName(), face, apply);

    // A knob turned while previewing: heard at once (Pro Tools' AudioSuite preview)
    struct Knobs final : juce::ValueTree::Listener
    {
        std::function<void()> apply;
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { apply(); }
    };
    if (audioSuiteKnobs != nullptr)
        audioSuiteSettings.removeListener (audioSuiteKnobs.get());
    auto knobs = std::make_unique<Knobs>();
    knobs->apply = apply;
    audioSuiteSettings.addListener (knobs.get());
    audioSuiteKnobs = std::move (knobs);
}

void MainComponent::setAudioSuitePlugin (const juce::PluginDescription& description)
{
    showAudioSuite();
    engine.stopPreview();
    if (audioSuitePanel == nullptr)
        return;
    juce::String error;
    const auto rate = engine.getSampleRate() > 0.0 ? engine.getSampleRate() : 48000.0;
    auto instance = rack.getFormatManager().createPluginInstance (description, rate, 512, error);
    if (instance == nullptr)
    {
        showError ("Couldn't load the plugin", description.name + ": " + error);
        return;
    }
    auto effect = std::make_shared<PluginEffect> (std::move (instance));
    auto& plugin = effect->getPlugin();
    auto* face = new PluginHostPanel (plugin, plugin.createEditorAndMakeActive(), { project, {}, {}, &undoManager });
    audioSuitePanel->setEffect (effect, description.name, face);
}

void MainComponent::addAudioSuiteItems (juce::PopupMenu& menu)
{
    // Every effect, grouped by kind (as Pro Tools' AudioSuite menu is).
    std::map<juce::String, juce::PopupMenu> groups;
    for (const auto& info : builtInEffects())
        groups[info.category.isNotEmpty() ? info.category : PluginPicker::categoryOf ({}, info.name)].addItem (info.name, [this, type = info.type] { setAudioSuiteBuiltIn (type); });
    for (const auto& type : visiblePluginTypes())
        if (! type.isInstrument)
            groups[PluginPicker::categoryOf (type.category, type.name)].addItem (type.name + "  (" + type.manufacturerName + ")",
                                                                                 [this, type] { setAudioSuitePlugin (type); });
    menu.addCommandItem (&commandManager, commands::audioSuite);
    menu.addSeparator();
    for (auto& [name, sub] : groups)
        menu.addSubMenu (name, sub);
}

void MainComponent::renderAudioSuite()
{
    if (audioSuitePanel == nullptr || audioSuitePanel->getEffect() == nullptr)
        return;
    engine.stopPreview();   // (the effect renders now, not plays)
    const auto regions = audioSuiteRegions();
    if (regions.isEmpty())
    {
        audioSuitePanel->setStatus ("Select one or more audio regions first.");
        return;
    }
    engine.stopPreview();
    audioSuitePanel->prepareForUse();
    auto& effect = *audioSuitePanel->getEffect();
    const auto options = audioSuitePanel->getOptions();
    const auto folder = recordingFolder().getChildFile ("Audio Process");

    undoManager.beginNewTransaction ("Audio Process: " + effect.getName());
    int done = 0;
    juce::String lastError;
    for (auto region : regions)
    {
        const juce::File source (region[ids::file].toString());
        const auto name = juce::File::createLegalFileName (region[ids::name].toString() + " " + effect.getName());
        const auto out = folder.getNonexistentChildFile (name, ".wav", false);
        const auto result = audiosuite::render (engine.getFormatManager(), source, (double) region[ids::offset], (double) region[ids::length],
                                                effect, options, out);
        if (result.error.isNotEmpty())
        {
            lastError = result.error;
            continue;
        }
        region.setProperty (ids::file, out.getFullPathName(), &undoManager);
        region.setProperty (ids::offset, result.offset, &undoManager);
        region.setProperty (ids::name, region[ids::name].toString() + "-" + effect.getName(), &undoManager);
        ++done;
    }
    markDirty();
    audioSuitePanel->setStatus (lastError.isNotEmpty() ? "Done " + juce::String (done) + "; " + lastError
                                                       : "Rendered " + juce::String (done) + (done == 1 ? " region." : " regions.") + " Undo puts them back.");
}

void MainComponent::previewAudioSuite()
{
    if (engine.isPreviewing())
    {
        engine.stopPreview();
        return;
    }
    if (audioSuitePanel == nullptr || audioSuitePanel->getEffect() == nullptr)
        return;
    const auto regions = audioSuiteRegions();
    if (regions.isEmpty())
    {
        audioSuitePanel->setStatus ("Select an audio region to preview.");
        return;
    }
    audioSuitePanel->prepareForUse();
    const auto region = regions.getFirst();
    // Live: the region's audio through the effect as it plays (knobs turned are heard at once), round and round
    double rate = 48000.0;
    const auto length = juce::jmin (60.0, (double) region[ids::length]);
    auto audio = std::make_unique<juce::AudioBuffer<float>> (audioedit::readRegion (engine.getFormatManager(), juce::File (region[ids::file].toString()),
                                                                                    (double) region[ids::offset], length, rate));
    if (audio->getNumSamples() < 2)
    {
        audioSuitePanel->setStatus ("Couldn't read " + juce::File (region[ids::file].toString()).getFileName());
        return;
    }
    if (! engine.isPlaying() && ! engine.getDeviceManager().getCurrentAudioDevice())
        audioSuitePanel->setStatus ("No audio device: choose one in Audio settings to hear the preview.");
    engine.previewThrough (std::move (audio), rate, audioSuitePanel->getEffect());
    audioSuitePanel->setStatus ("Previewing " + region[ids::name].toString() + "...");
}

//==============================================================================
// BPM detector and tap tempo
//==============================================================================
void MainComponent::detectTempo (juce::ValueTree region)
{
    if (! region.isValid() || model::isMidiRegion (region))
    {
        statusLabel.setText ("Select an audio region to detect its tempo", juce::dontSendNotification);
        return;
    }
    statusLabel.setText ("Detecting the tempo...", juce::dontSendNotification);
    const juce::File file (region[ids::file].toString());
    const double offset = region[ids::offset], length = region[ids::length];
    auto& formats = engine.getFormatManager();

    // Listening takes a moment on a long file: in the background.
    juce::Thread::launch ([safe = juce::Component::SafePointer<MainComponent> (this), &formats, file, offset, length, region]
    {
        double rate = 48000.0;
        const auto audio = audioedit::readRegion (formats, file, offset, length, rate);
        const auto bpm = audio.getNumSamples() > 1 ? audioedit::detectTempo (audio, rate) : 0.0;
        juce::MessageManager::callAsync ([safe, bpm, region]
        {
            if (safe == nullptr)
                return;
            auto* self = safe.getComponent();
            if (bpm <= 0.0)
            {
                self->statusLabel.setText ("No clear beat in that region", juce::dontSendNotification);
                self->showError ("Detect Tempo", "There's no clear beat in \"" + region[ids::name].toString() + "\".");
                return;
            }
            self->statusLabel.setText ("\"" + region[ids::name].toString() + "\": about " + juce::String (bpm, 1) + " BPM", juce::dontSendNotification);
            juce::PopupMenu menu;
            menu.addSectionHeader (region[ids::name].toString() + ": about " + juce::String (bpm, 1) + " BPM");
            for (const auto value : { bpm, bpm * 0.5, bpm * 2.0 })
                if (value >= 40.0 && value <= 300.0)
                    menu.addItem ("Set the Project Tempo to " + juce::String (value, 1) + " BPM" + (value == bpm ? juce::String() : value < bpm ? "  (half)" : "  (double)"),
                                  [safe, value]
                    {
                        if (safe == nullptr)
                            return;
                        safe->undoManager.beginNewTransaction ("Tempo from region");
                        model::setTempo (safe->project, value, &safe->undoManager);
                        safe->refreshProjectControls();
                    });
            menu.addSeparator();
            menu.addItem ("Close", [] {});
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&self->tempoLabel));
        });
    });
}

namespace
{
    /** Tap Tempo: tap the key (or the space bar while it has focus) on the beat; the tempo is the average of the last taps. */
    class TapTempoPanel final : public juce::Component
    {
    public:
        explicit TapTempoPanel (std::function<void (double)> use) : onUse (std::move (use))
        {
            tap.setButtonText ("TAP");
            tap.onClick = [this] { tapped(); };
            addAndMakeVisible (tap);
            useButton.onClick = [this] { if (bpm > 0.0 && onUse) onUse (std::round (bpm * 10.0) / 10.0); };
            addAndMakeVisible (useButton);
            setWantsKeyboardFocus (true);
            setSize (300, 190);
        }
        bool keyPressed (const juce::KeyPress&) override { tapped(); return true; }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::panel);
            g.setColour (theme::lcd);
            g.fillRoundedRectangle (getLocalBounds().removeFromTop (60).reduced (12, 8).toFloat(), 5.0f);
            g.setColour (theme::lcdText);
            g.setFont (juce::FontOptions (30.0f));
            g.drawText (bpm > 0.0 ? juce::String (bpm, 1) + " BPM" : juce::String ("Tap on the beat"), getLocalBounds().removeFromTop (60), juce::Justification::centred);
        }
        void resized() override
        {
            auto r = getLocalBounds().withTrimmedTop (64).reduced (12, 6);
            useButton.setBounds (r.removeFromBottom (30));
            r.removeFromBottom (8);
            tap.setBounds (r);
        }

    private:
        void tapped()
        {
            const auto now = juce::Time::getMillisecondCounterHiRes();
            if (! taps.empty() && now - taps.back() > 2000.0)
                taps.clear();   // a pause starts again
            taps.push_back (now);
            if (taps.size() > 8)
                taps.erase (taps.begin());
            if (taps.size() >= 2)
                bpm = 60000.0 * (double) (taps.size() - 1) / (taps.back() - taps.front());
            useButton.setButtonText (bpm > 0.0 ? "Use " + juce::String (bpm, 1) + " BPM" : juce::String ("Use"));
            repaint();
        }
        std::vector<double> taps;
        double bpm = 0.0;
        juce::TextButton tap, useButton { "Use" };
        std::function<void (double)> onUse;
    };
}

void MainComponent::showTapTempo()
{
    const juce::String id ("taptempo");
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
    auto* panel = new TapTempoPanel ([this] (double bpm)
    {
        undoManager.beginNewTransaction ("Tap Tempo");
        model::setTempo (project, bpm, &undoManager);
        refreshProjectControls();
    });
    editorWindows[id] = std::make_unique<EditorWindow> ("Tap Tempo", panel, false, closer);
    panel->grabKeyboardFocus();
}

void MainComponent::showTempoMenu()
{
    juce::PopupMenu menu;
    const auto selected = timeline.selectedRegionTrees();
    juce::ValueTree audioRegion;
    for (const auto& r : selected)
        if (! model::isMidiRegion (r))
            audioRegion = r;
    menu.addItem ("Detect Tempo from the Selected Region", audioRegion.isValid(), false, [this, audioRegion] { detectTempo (audioRegion); });
    menu.addItem ("Tap Tempo...", [this] { showTapTempo(); });
    menu.addSeparator();
    const auto bpm = model::secondsPerBeat (project) > 0.0 ? 60.0 / model::secondsPerBeat (project) : 120.0;
    menu.addItem ("Halve (" + juce::String (bpm * 0.5, 1) + ")", [this, bpm] { undoManager.beginNewTransaction ("Tempo"); model::setTempo (project, bpm * 0.5, &undoManager); refreshProjectControls(); });
    menu.addItem ("Double (" + juce::String (bpm * 2.0, 1) + ")", [this, bpm] { undoManager.beginNewTransaction ("Tempo"); model::setTempo (project, bpm * 2.0, &undoManager); refreshProjectControls(); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&tempoLabel));
}

} // namespace riff
