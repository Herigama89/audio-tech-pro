cmake_minimum_required(VERSION 3.22)

# macOS: runs on macOS 11 and later, on Apple Silicon and Intel Macs.
# A universal (both) build:  cmake -B build-universal -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
# (or scripts/build-mac-universal.sh). Must be set before project().
if(NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest macOS the app runs on")
endif()

project(AudioTechPro VERSION 1.28.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(RIFF_BUILD_TESTS "Build the unit tests" ON)

# ---------------------------------------------------------------------------
# Dependencies, fetched on first configure.
# To use a local JUCE checkout instead:  cmake -B build -DRIFF_JUCE_DIR=/path/to/JUCE
# ---------------------------------------------------------------------------
include(FetchContent)

set(RIFF_JUCE_DIR "" CACHE PATH "Optional path to a local JUCE checkout")

if(RIFF_JUCE_DIR)
    add_subdirectory(${RIFF_JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
else()
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.15
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ARA (Melodyne, VocAlign, RX... working right on the regions, as in Logic and Pro Tools): the ARA SDK
# (Apache 2.0), fetched with its parts. Turn off with -DRIFF_ARA=OFF.
option(RIFF_ARA "Host ARA plugins" ON)
if(RIFF_ARA)
    FetchContent_Declare(ara_sdk
        GIT_REPOSITORY https://github.com/Celemony/ARA_SDK.git
        GIT_TAG        releases/2.2.0
        GIT_SHALLOW    TRUE
        GIT_SUBMODULES_RECURSE TRUE
        SOURCE_SUBDIR  do-not-build)   # (headers and library sources only; nothing of it is built on its own)
    FetchContent_MakeAvailable(ara_sdk)
    juce_set_ara_sdk_path("${ara_sdk_SOURCE_DIR}")
endif()

# ---------------------------------------------------------------------------
# Sources shared by the app and the tests (model + engine; no UI)
# ---------------------------------------------------------------------------
# CLAP plugin hosting: the CLAP SDK headers (MIT), vendored.
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/clap/include)

# Opening Pro Tools sessions: libptformat (LGPL 2.1, from the Ardour project), vendored.
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/ptformat)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/onnxruntime/include)   # (headers only: the runtime is loaded when stems are first split)
set_source_files_properties(ThirdParty/ptformat/ptformat.cc PROPERTIES COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/w;/UDEBUG,-w;-UDEBUG>")

set(RIFF_CORE_SOURCES
    Source/engine/StockEq.cpp
    Source/engine/StockDynamics.cpp
    Source/engine/StockDelay.cpp
    Source/engine/StockReverb.cpp
    Source/engine/StockModulation.cpp
    Source/engine/StockDistortion.cpp
    Source/engine/StockFilter.cpp
    Source/engine/StockAmps.cpp
    Source/engine/StockPitch.cpp
    Source/engine/StockUtility.cpp
    Source/engine/StockExtras.cpp
    Source/engine/ReferenceMatch.cpp
    Source/engine/DrumSplitter.cpp
    Source/engine/SampleInfo.cpp
    Source/engine/StockClassic.cpp
    Source/engine/StockMastering.cpp
    Source/engine/StockPedalboard.cpp
    Source/engine/StockMetering.cpp
    Source/engine/StockMulti.cpp
    Source/engine/StockRoomSim.cpp
    Source/engine/StockLegacy.cpp
    Source/engine/PluginScanChild.cpp
    Source/import/ProjectImport.cpp
    Source/import/ReadAbleton.cpp
    Source/import/ReadDawProject.cpp
    Source/import/ReadFlStudio.cpp
    Source/import/ReadStudioOne.cpp
    Source/import/ReadProTools.cpp
    Source/import/ReadLogicCubase.cpp
    Source/import/ReadMidiFile.cpp
    ThirdParty/ptformat/ptformat.cc
    Source/engine/ClapFormat.cpp
    Source/engine/RegionVariants.cpp
    Source/engine/Wav64.cpp
    Source/engine/AudioSuite.cpp
    Source/engine/AraHost.cpp
    Source/model/Project.cpp
    Source/model/StarterTemplates.cpp
    Source/model/UnusedAudio.cpp
    Source/model/Presets.cpp
    Source/model/Automix.cpp
    Source/model/NoteTools.cpp
    Source/engine/PitchCorrect.cpp
    Source/model/Generator.cpp
    Source/model/ProjectFiles.cpp
    Source/engine/AggregateDevice.cpp
    Source/ai/ClaudeApi.cpp
    Source/ai/Assistant.cpp
    Source/ai/AssistantTools.cpp
    Source/engine/AudioEngine.cpp
    Source/engine/AudioFileCache.cpp
    Source/engine/ProjectPlayer.cpp
    Source/engine/AutomationWriter.cpp
    Source/engine/AudioEdit.cpp
    Source/engine/TimeStretch.cpp
    Source/engine/LatencyMeasure.cpp
    Source/engine/BuiltInSynth.cpp
    Source/engine/nemix/NemixParams.cpp
    Source/engine/nemix/Wavetables.cpp
    Source/engine/nemix/NemixFx.cpp
    Source/engine/nemix/Nemix.cpp
    Source/engine/nemix/SampleLibrary.cpp
    Source/engine/nemix/NemixPresets.cpp
    Source/engine/studio/StudioInstrument.cpp
    Source/engine/studio/StudioDrums.cpp
    Source/engine/studio/StudioKeys.cpp
    Source/engine/studio/StudioStrings.cpp
    Source/engine/studio/BeatPad.cpp
    Source/engine/studio/StudioSampler.cpp
    Source/engine/BuiltInInstruments.cpp
    Source/engine/PluginInstrument.cpp
    Source/engine/InstrumentRack.cpp
    Source/engine/BuiltInEffects.cpp
    Source/engine/EffectRack.cpp
    Source/engine/MasterBusCompressor.cpp
    Source/engine/ConsoleChannel.cpp
    Source/engine/TapeSaturation.cpp
    Source/engine/PreampSaturation.cpp
    Source/engine/RenderThreads.cpp
    Source/engine/InterfaceControl.cpp
    Source/engine/StemSeparator.cpp
    Source/engine/KeyDetect.cpp
    Source/engine/ConsolePlugins.cpp
    Source/engine/Resampler.cpp
)

set(RIFF_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_PLUGINHOST_VST3=1
)

# Converting sample rates while playing is heavy maths: optimise it even in Debug
# builds, so a 44.1 kHz song plays smoothly in a 48 kHz session.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(Source/engine/Resampler.cpp PROPERTIES COMPILE_OPTIONS "-O2")
endif()

# Windows (Visual Studio): big source files, UTF-8 sources, parallel compiles.
if(MSVC)
    add_compile_options(/bigobj /utf-8 /MP)
    add_compile_definitions(NOMINMAX _USE_MATH_DEFINES)
endif()

# ASIO (Windows): the audio interface's own low-latency driver, from the ASIO SDK headers JUCE bundles
# (Steinberg's, under GPL v3 here, as JUCE itself is used under the AGPL; a commercial release would sign
# Steinberg's free ASIO licence agreement instead).
if(WIN32)
    list(APPEND RIFF_DEFINITIONS JUCE_ASIO=1)
endif()

# Audio Units exist only on macOS.
if(APPLE)
    list(APPEND RIFF_DEFINITIONS JUCE_PLUGINHOST_AU=1)
endif()

if(RIFF_ARA)
    list(APPEND RIFF_DEFINITIONS JUCE_PLUGINHOST_ARA=1 RIFF_HAS_ARA=1)
endif()

# ---------------------------------------------------------------------------
# The app
# ---------------------------------------------------------------------------
juce_add_gui_app(AudioTechPro
    PRODUCT_NAME "Audio Tech Pro"
    COMPANY_NAME "Audio Tech Pro"
    BUNDLE_ID    "com.audiotechpro.app"
    ICON_BIG     "${CMAKE_CURRENT_SOURCE_DIR}/Resources/AppIcon.png"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Audio Tech Pro needs audio input access to record."
)

juce_generate_juce_header(AudioTechPro)

# Artwork compiled into the app
# (the photographed effect faces and their moving parts, cut by Tools/effect_skins)
file(GLOB RIFF_EFFECT_SKINS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/effects/*.png ${CMAKE_CURRENT_SOURCE_DIR}/Resources/effects/*.jpg)
juce_add_binary_data(AudioTechProData
    HEADER_NAME BinaryData.h
    NAMESPACE   BinaryData
    SOURCES     Resources/Logo.png
                # Nemix's logo and its graffiti-wall skin (from the artwork Nemix was given)
                Resources/nemix/logo.jpg
                Resources/nemix/wall.jpg
                README.md
                # The mixer skin, cut from Resources/skin/source.jpg by Tools/make_skin_from_image.py
                Resources/skin/strip_top.png
                Resources/skin/strip_face.png
                Resources/skin/slot.png
                Resources/skin/send.png
                Resources/skin/db_box.png
                Resources/skin/fader_cap.png
                Resources/skin/knob_black.png
                Resources/skin/knob_white.png
                ${RIFF_EFFECT_SKINS}
                Resources/skin/knob_bus.png
                Resources/skin/vu_face.png
                Resources/skin/panel.png
                # The Studio White skin, cut from your pictures by Tools/make_white_skin.py
                # Themes > Faders / Knobs / Buttons / Bus Comp meter (Tools/make_look_pieces.py)
                Resources/skin/looks/look_cap_black.png
                Resources/skin/looks/look_cap_black_red.png
                Resources/skin/looks/look_cap_silver.png
                Resources/skin/looks/look_knob_black.png
                Resources/skin/looks/look_knob_blackyellow.png
                Resources/skin/looks/look_knob_yellow.png
                Resources/skin/looks/look_knob_red.png
                Resources/skin/looks/look_btn_square_white.png
                Resources/skin/looks/look_btn_square_grey.png
                Resources/skin/looks/look_btn_round.png
                Resources/skin/looks/look_vu_black.png
                Resources/skin/looks/look_vu_cream.png
                Resources/skin/looks/look_vu_amber.png
                Resources/skin/looks/look_cap_dark.png
                Resources/skin/looks/look_cap_whiteglass.png
                Resources/skin/looks/look_knob_dark.png
                Resources/skin/looks/look_btn_dark.png
                # Console caps knobs, cut from your picture by Tools/console_assets/make_cap_knobs.py
                Resources/skin/looks/look_cap_ssl_blue.png
                Resources/skin/looks/look_cap_ssl_red.png
                Resources/skin/looks/look_cap_ssl_green.png
                Resources/skin/looks/look_cap_ssl_dkgreen.png
                Resources/skin/looks/look_cap_ssl_brown.png
                Resources/skin/looks/look_cap_ssl_gold.png
                Resources/skin/looks/look_cap_ssl_purple.png
                Resources/skin/looks/look_cap_ssl_white.png
                Resources/skin/looks/look_cap_ssl_grey.png
                Resources/skin/looks/look_cap_ssl_black.png
                Resources/skin/looks/look_knob_pan.png
                Resources/skin/looks/look_knob_silver.png
                Resources/skin/white/white_fader_cap.png
                Resources/skin/white/white_fader_cap_black.png
                Resources/skin/white/white_fader_rail.png
                Resources/skin/white/white_knob_body.png
                Resources/skin/white/white_knob_ring.png
                Resources/skin/white/white_led_on.png
                Resources/skin/white/white_led_clip.png
                # Xenon, cut from your picture by Tools/make_xenon_skin.py
                Resources/skin/xenon/xenon_knob.png
                Resources/skin/xenon/xenon_cap.png
                Resources/skin/xenon/xenon_slot.png
                Resources/skin/xenon/xenon_meter.png
                Resources/skin/xenon/xenon_panel.png
                Resources/skin/xenon/xenon_bar.png)

# Everything on screen except the app's entry point (the snapshot tool reuses it).
set(RIFF_UI_SOURCES
    Source/MainComponent.cpp
    Source/ui/NativeLayers.cpp
    Source/MainCommands.cpp
    Source/MainAssistant.cpp
    Source/MainExtras.cpp
    Source/MainDashboard.cpp
    Source/ui/ProjectDashboard.cpp
    Source/ui/UnusedAudioPanel.cpp
    Source/MainStems.cpp
    Source/MainStretch.cpp
    Source/MainMixTools.cpp
    Source/MainKey.cpp
    Source/MainFiles.cpp
    Source/MainScreenRecording.cpp
    Source/ui/PluginHostPanel.cpp
    Source/ui/AudioSuitePanel.cpp
    Source/ui/MultiMeter.cpp
    Source/ui/MasterSection.cpp
    Source/ui/StartupSplash.cpp
    Source/MainAudioDevices.cpp
    Source/ui/Theme.cpp
    Source/ui/ThemePack.cpp
    Source/ui/Looks.cpp
    Source/ui/InsertBar.cpp
    Source/ui/AutomixPanel.cpp
    Source/ui/ConsoleLook.cpp
    Source/ui/Eco.cpp
    Source/ui/Commands.cpp
    Source/ui/KeyCommands.cpp
    Source/ui/GeneratorPanel.cpp
    Source/ui/AssistantPanel.cpp
    Source/ui/ScreenRecorder.cpp
    Source/ui/ScreenRecordPanel.cpp
    Source/ui/CombineInterfacesPanel.cpp
    Source/ui/Inspector.cpp
    Source/ui/TrackHeaders.cpp
    Source/ui/ArrangeCanvas.cpp
    Source/ui/LatencyCalibrator.cpp
    Source/ui/PianoRoll.cpp
    Source/ui/InstrumentWindows.cpp
    Source/ui/NemixPanel.cpp
    Source/ui/ManualPanel.cpp
    Source/ui/EffectFace.cpp
    Source/ui/EffectDesigns.cpp
    Source/ui/Mixer.cpp
    Source/ui/ConsoleViews.cpp
    Source/ui/StudioPanel.cpp
    Source/ui/ConsoleStripWindow.cpp
    Source/ui/EventList.cpp
    Source/ui/LiveLoopsGrid.cpp
    Source/ui/PluginPicker.cpp
    Source/ui/ThemePanel.cpp
    Source/ui/SpectrumAnalyzer.cpp
    Source/ui/LibraryPanel.cpp
    Source/ui/AudioEditorPanel.cpp
    Source/ui/PitchEditor.cpp
    Source/ui/SmartControls.cpp
    Source/ui/NoteViews.cpp
    Source/ui/PlayerEditor.cpp
    Source/ui/BusCompConsolePanel.cpp
    Source/ui/StripParts.cpp
)

target_sources(AudioTechPro PRIVATE
    ${RIFF_CORE_SOURCES}
    ${RIFF_UI_SOURCES}
    Source/Main.cpp
)

target_include_directories(AudioTechPro PRIVATE Source)

target_compile_definitions(AudioTechPro PRIVATE
    ${RIFF_DEFINITIONS}
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:AudioTechPro,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:AudioTechPro,JUCE_VERSION>"
)

target_link_libraries(AudioTechPro
    PRIVATE
        AudioTechProData
        juce::juce_audio_utils
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Nemix's recorded instruments (Resources/NemixLibrary) and the manual (Resources/Manual) go with the app: inside the bundle on a Mac, next to the program elsewhere
if(APPLE)
    add_custom_command(TARGET AudioTechPro POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Resources/NemixLibrary"
                "$<TARGET_BUNDLE_CONTENT_DIR:AudioTechPro>/Resources/Nemix Library"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Manual"
                "$<TARGET_BUNDLE_CONTENT_DIR:AudioTechPro>/Resources/Manual")
else()
    add_custom_command(TARGET AudioTechPro POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Resources/NemixLibrary"
                "$<TARGET_FILE_DIR:AudioTechPro>/Nemix Library"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Manual"
                "$<TARGET_FILE_DIR:AudioTechPro>/Manual")
endif()

# ---------------------------------------------------------------------------
# Audio Tech Pro Console: a real-time input console for any audio interface (VST3 / AU / CLAP plugins on
# every input, cue mixes, talkback, direct outs), in the spirit of an Apollo's Console with Unison preamps.
#   cmake --build build --target AudioTechProConsole
# ---------------------------------------------------------------------------
option(RIFF_BUILD_CONSOLE "Build Audio Tech Pro Console" ON)
if(RIFF_BUILD_CONSOLE)
    juce_add_gui_app(AudioTechProConsole
        PRODUCT_NAME "Audio Tech Pro Console"
        COMPANY_NAME "Audio Tech Pro"
        BUNDLE_ID    "com.audiotechpro.console"
        ICON_BIG     "${CMAKE_CURRENT_SOURCE_DIR}/Resources/AppIcon.png"
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "Audio Tech Pro Console needs audio input access to process your inputs live."
    )
    juce_generate_juce_header(AudioTechProConsole)
    target_sources(AudioTechProConsole PRIVATE
        Source/console/ConsoleMain.cpp
        Source/console/ConsoleEngine.cpp
        Source/console/ConsoleUI.cpp
        Source/console/bridge/BridgeServer.cpp
        Source/console/ConsoleSkin.cpp
        Source/engine/AggregateDevice.cpp
        Source/engine/InterfaceControl.cpp
        Source/engine/PluginScanChild.cpp
        Source/engine/ClapFormat.cpp
    )
    target_include_directories(AudioTechProConsole PRIVATE Source)
    # The Analog Desk skin's pictures (tools/console-skin/make_assets.py renders them)
    file(GLOB RIFF_CONSOLE_SKIN_IMAGES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Resources/ConsoleSkin/*.png")
    juce_add_binary_data(ConsoleSkinData HEADER_NAME ConsoleSkinData.h NAMESPACE ConsoleSkinData SOURCES ${RIFF_CONSOLE_SKIN_IMAGES})
    set_target_properties(ConsoleSkinData PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
    set(RIFF_CONSOLE_DEFINITIONS ${RIFF_DEFINITIONS})
    list(REMOVE_ITEM RIFF_CONSOLE_DEFINITIONS JUCE_PLUGINHOST_ARA=1 RIFF_HAS_ARA=1)
    target_compile_definitions(AudioTechProConsole PRIVATE
        ${RIFF_CONSOLE_DEFINITIONS}
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:AudioTechProConsole,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:AudioTechProConsole,JUCE_VERSION>"
    )
    target_link_libraries(AudioTechProConsole
        PRIVATE
            ConsoleSkinData
            juce::juce_audio_utils
            juce::juce_audio_devices
            juce::juce_audio_processors
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags
    )
    if(WIN32)
        target_link_libraries(AudioTechProConsole PRIVATE ole32 gdi32 user32)
    endif()
    if(APPLE)
        target_link_libraries(AudioTechProConsole PRIVATE "-framework CoreAudioKit")
    endif()

    # Windows: the "Audio Tech Pro Console" ASIO driver, for the DAW (no JUCE in it: a small COM DLL,
    # from the ASIO SDK headers JUCE bundles). Built next to the console's .exe; its installer registers it.
    if(WIN32)
        if(RIFF_JUCE_DIR)
            set(RIFF_ASIO_HEADERS "${RIFF_JUCE_DIR}/modules/juce_audio_devices/native/asio")
        else()
            set(RIFF_ASIO_HEADERS "${juce_SOURCE_DIR}/modules/juce_audio_devices/native/asio")
        endif()
        add_library(AudioTechProConsoleASIO SHARED
            Source/console/asio/ConsoleAsioDriver.cpp
            Source/console/asio/ConsoleAsioDriver.def)
        target_include_directories(AudioTechProConsoleASIO PRIVATE "${RIFF_ASIO_HEADERS}")
        target_compile_definitions(AudioTechProConsoleASIO PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
        target_link_libraries(AudioTechProConsoleASIO PRIVATE ole32 advapi32 user32 winmm avrt)
        set_target_properties(AudioTechProConsoleASIO PROPERTIES
            OUTPUT_NAME "AudioTechProConsoleASIO"
            MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"   # (no runtime DLLs needed in the DAW)
            RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/AudioTechProConsole_artefacts/Release"
            RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/AudioTechProConsole_artefacts/Debug")
        add_dependencies(AudioTechProConsole AudioTechProConsoleASIO)
    endif()

    # macOS: the "Audio Tech Pro Console" audio device, for the DAW: a Core Audio driver bundle
    # (AudioTechProConsole.driver, for /Library/Audio/Plug-Ins/HAL; its .pkg installs it).
    if(APPLE)
        add_library(AudioTechProConsoleDriver MODULE Source/console/macdriver/ConsoleDriver.cpp)
        set_target_properties(AudioTechProConsoleDriver PROPERTIES
            BUNDLE TRUE
            BUNDLE_EXTENSION driver
            OUTPUT_NAME "AudioTechProConsole"
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Source/console/macdriver/Info.plist"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
            MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
            LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/ConsoleDriver"
            CXX_VISIBILITY_PRESET hidden)
        target_compile_features(AudioTechProConsoleDriver PRIVATE cxx_std_17)
        target_link_libraries(AudioTechProConsoleDriver PRIVATE "-framework CoreAudio" "-framework CoreFoundation")
        add_dependencies(AudioTechProConsole AudioTechProConsoleDriver)
    endif()
endif()

# ---------------------------------------------------------------------------
# Tests:  cmake --build build --target AudioTechProTests && ./build/AudioTechProTests_artefacts/Debug/AudioTechProTests
# ---------------------------------------------------------------------------
if(RIFF_BUILD_TESTS)
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        v3.16.1
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(Catch2)

    juce_add_console_app(AudioTechProTests PRODUCT_NAME "AudioTechProTests")
    juce_generate_juce_header(AudioTechProTests)

    target_sources(AudioTechProTests PRIVATE
        ${RIFF_CORE_SOURCES}
        Source/ui/Commands.cpp
        Tests/TestMain.cpp
        Tests/ModelTests.cpp
        Tests/EngineTests.cpp
        Tests/StudioTests.cpp
        Tests/ProjectSetupTests.cpp
        Tests/CommandTests.cpp
        Tests/ConsoleTests.cpp
        Tests/GeneratorTests.cpp
        Tests/AssistantTests.cpp
        Tests/ScreenRecordingTests.cpp
        Tests/DeviceTests.cpp
        Tests/ViewTests.cpp
        Tests/EditTests.cpp
        Tests/FilesTests.cpp
        Tests/AutomationWriterTests.cpp
        Tests/AudioEditTests.cpp
        Tests/ClapTests.cpp
        Tests/ImportTests.cpp
        Tests/ThemeTests.cpp
        Tests/AutomixTests.cpp
        Tests/NoteToolsTests.cpp
        Tests/StockEffectsTests.cpp
        Tests/PitchQualityTests.cpp
        Tests/NemixTests.cpp
        Source/ui/Theme.cpp
        Source/ui/ThemePack.cpp
        Source/ui/ScreenRecordPanel.cpp
        Source/ui/ScreenRecorder.cpp
        Source/ui/SpectrumAnalyzer.cpp
    )

    target_include_directories(AudioTechProTests PRIVATE Source)
    target_compile_definitions(AudioTechProTests PRIVATE ${RIFF_DEFINITIONS})
    if(WIN32)
        target_sources(AudioTechProTests PRIVATE Source/ui/ScreenRecorder_win.cpp)
        target_link_libraries(AudioTechProTests PRIVATE mfplat mfreadwrite mfuuid ole32 gdi32 user32)
        # (the tests keep whole engines on the stack: Windows' 1 MB default is too small, the Mac's 8 MB is fine)
        if(MSVC)
            target_link_options(AudioTechProTests PRIVATE /STACK:16777216)
        endif()
    endif()

    # Two tiny CLAP plugins the tests load.
    add_library(TestClapPlugins MODULE Tests/clap/TestClapPlugins.cpp)
    set_target_properties(TestClapPlugins PROPERTIES PREFIX "" SUFFIX ".clap" CXX_VISIBILITY_PRESET hidden)
    add_dependencies(AudioTechProTests TestClapPlugins)
    target_compile_definitions(AudioTechProTests PRIVATE TEST_CLAP_PATH="$<TARGET_FILE:TestClapPlugins>")
    target_compile_definitions(AudioTechProTests PRIVATE TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Tests/data")

    # Tests compare exact silence (0.0f) on purpose.
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        set_source_files_properties(Tests/ClapTests.cpp Tests/ModelTests.cpp Tests/EngineTests.cpp Tests/GeneratorTests.cpp Tests/AssistantTests.cpp Tests/ScreenRecordingTests.cpp Tests/EditTests.cpp
            PROPERTIES COMPILE_OPTIONS -Wno-float-equal)
    endif()

    target_link_libraries(AudioTechProTests
        PRIVATE
            juce::juce_audio_devices
            juce::juce_audio_formats
            juce::juce_data_structures
            juce::juce_graphics
            juce::juce_audio_processors
            juce::juce_dsp
            Catch2::Catch2
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
endif()

# Screen recording on Windows: Media Foundation's encoders
if(WIN32)
    target_sources(AudioTechPro PRIVATE Source/ui/ScreenRecorder_win.cpp)
    target_link_libraries(AudioTechPro PRIVATE mfplat mfreadwrite mfuuid ole32 gdi32 user32)
endif()

# Hosting Audio Units needs CoreAudioKit (for the generic plugin view).
if(APPLE)
    # Screen recording (ScreenCaptureKit is weak-linked: the rest of the app runs on older macOS)
    target_sources(AudioTechPro PRIVATE Source/ui/ScreenRecorder_mac.mm Source/ui/PluginWindowKeys_mac.mm Source/ui/NativeLayers_mac.mm)
    set_source_files_properties(Source/ui/PluginWindowKeys_mac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")

    # Sign the app so macOS's privacy permissions (screen recording, microphone) stay with it when it's
    # rebuilt: the requirement names the app's identifier, not this build's fingerprint.
    add_custom_command(TARGET AudioTechPro POST_BUILD
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/Tools/sign_app.sh" "$<TARGET_BUNDLE_DIR:AudioTechPro>"
        COMMENT "Signing Audio Tech Pro (keeps its permissions across updates)"
        VERBATIM)
    set_source_files_properties(Source/ui/ScreenRecorder_mac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(AudioTechPro PRIVATE "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo"
                                               "-weak_framework ScreenCaptureKit")
    target_link_libraries(AudioTechPro PRIVATE "-framework CoreAudioKit" "-framework IOKit" "-framework QuartzCore")
    # The window drawn by the graphics card (View > Draw with the Graphics Card)
    target_link_libraries(AudioTechPro PRIVATE juce::juce_opengl)
    target_compile_definitions(AudioTechPro PRIVATE RIFF_GPU_DRAWING=1 GL_SILENCE_DEPRECATION=1)
    if(TARGET AudioTechProTests)
        target_link_libraries(AudioTechProTests PRIVATE "-framework CoreAudioKit")
    endif()
endif()

# ---------------------------------------------------------------------------
# UI snapshots: renders the interface to PNG files without a screen (for
# checking the look on build machines). Not part of the app.
# ---------------------------------------------------------------------------
option(RIFF_BUILD_SNAPSHOTS "Build the UI snapshot tool" OFF)

if(RIFF_BUILD_SNAPSHOTS)
    juce_add_console_app(Snapshots PRODUCT_NAME "Snapshots")
    juce_generate_juce_header(Snapshots)
    target_sources(Snapshots PRIVATE Tools/Snapshots.cpp ${RIFF_CORE_SOURCES} ${RIFF_UI_SOURCES})
    target_include_directories(Snapshots PRIVATE Source)
    target_compile_definitions(Snapshots PRIVATE ${RIFF_DEFINITIONS} JUCE_MODAL_LOOPS_PERMITTED=1 RIFF_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(Snapshots PRIVATE AudioTechProData juce::juce_gui_extra juce::juce_audio_utils juce::juce_dsp)
    if(APPLE)
        target_sources(Snapshots PRIVATE Source/ui/ScreenRecorder_mac.mm Source/ui/PluginWindowKeys_mac.mm Source/ui/NativeLayers_mac.mm)
        target_link_libraries(Snapshots PRIVATE "-framework CoreAudioKit" "-framework AVFoundation" "-framework CoreMedia"
                                                "-framework CoreVideo" "-weak_framework ScreenCaptureKit" "-framework QuartzCore")
    endif()
endif()

# The stem separator on its own, for checking it against Demucs itself (CI: .github/workflows/stem-models.yml):
#   StemCheck <onnxruntime library> <model.onnx> <in.wav> <out folder>
option(RIFF_BUILD_STEMCHECK "Build the stem separation check tool" OFF)

if(RIFF_BUILD_STEMCHECK)
    juce_add_console_app(StemCheck PRODUCT_NAME "StemCheck")
    juce_generate_juce_header(StemCheck)
    target_sources(StemCheck PRIVATE Tools/StemCheck.cpp Source/engine/StemSeparator.cpp Source/engine/Resampler.cpp)
    target_include_directories(StemCheck PRIVATE Source)
    target_compile_definitions(StemCheck PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(StemCheck PRIVATE juce::juce_audio_formats juce::juce_dsp juce::juce_recommended_config_flags)
endif()

# ---------------------------------------------------------------------------
# The classic and mastering effects (and the classic EQs) as VST3 and Audio Unit plug-ins for other hosts:
# the same engines and faces as in the app (Source/plugin/FxPlugin.cpp, one plug-in per effect).
#   cmake -B build-plugins -DRIFF_BUILD_PLUGINS=ON -DRIFF_BUILD_TESTS=OFF && cmake --build build-plugins --target RiffPlugins
# ---------------------------------------------------------------------------
option(RIFF_BUILD_PLUGINS "Build the classic and mastering effects as VST3 / AU plug-ins" OFF)

if(RIFF_BUILD_PLUGINS)
    # effect type | plug-in name | its four-letter code
    set(RIFF_PLUGINS
        "classicOpto|Vintage Opto 2A|Ao2a"
        "classicFet|Vintage FET 76|Af76"
        "classicVca|Bus VCA|Abvc"
        "classicPunch|Punch Bus 2500|Ap25"
        "classicVox|Vox Tube Strip VB|Avxb"
        "classicTube|Class A Tube Strip 737|At73"
        "classicDual|Dual Comp 6176|Ad61"
        "masterHill|Mastering Hill Comp|Amhl"
        "masterChild|Mastering Child Comp|Amch"
        "masterIron|Iron Master Comp|Amir"
        "consoleEq|Console EQ|Aceq"
        "tubeEq|Tube EQ|Ateq"
        "graphicEq|Graphic EQ|Ageq"
        "pitchCorrection|Pitch Correction|Apcr|Fx Pitch Shift")
    set(RIFF_PLUGIN_FORMATS VST3)
    if(APPLE)
        list(APPEND RIFF_PLUGIN_FORMATS AU)
    endif()
    set(RIFF_PLUGIN_MODULES juce::juce_audio_utils juce::juce_audio_devices juce::juce_audio_formats juce::juce_audio_processors
                            juce::juce_gui_extra juce::juce_dsp)
    if(APPLE)
        list(APPEND RIFF_PLUGIN_MODULES juce::juce_opengl)
    endif()

    # The app's code, compiled once for all of them (each plug-in links only what it uses from it)
    add_library(RiffFxShared STATIC ${RIFF_CORE_SOURCES} ${RIFF_UI_SOURCES})
    if(APPLE)
        target_sources(RiffFxShared PRIVATE Source/ui/ScreenRecorder_mac.mm Source/ui/PluginWindowKeys_mac.mm Source/ui/NativeLayers_mac.mm)
        set_source_files_properties(Source/ui/ScreenRecorder_mac.mm Source/ui/PluginWindowKeys_mac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    endif()
    set(RIFF_FX_HEADER_DIR ${CMAKE_CURRENT_BINARY_DIR}/RiffFxShared_JuceHeader)
    file(WRITE ${RIFF_FX_HEADER_DIR}/JuceHeader.h
"#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_dsp/juce_dsp.h>
#if __has_include(<juce_opengl/juce_opengl.h>) && defined(JUCE_MODULE_AVAILABLE_juce_opengl)
 #include <juce_opengl/juce_opengl.h>
#endif
#include <BinaryData.h>
#if ! DONT_SET_USING_JUCE_NAMESPACE
using namespace juce;
#endif
namespace ProjectInfo
{
    const char* const  projectName    = \"Audio Tech Pro\";
    const char* const  companyName    = \"Audio Tech Pro\";
    const char* const  versionString  = \"${PROJECT_VERSION}\";
    const int          versionNumber  = 0x10000;
}
")
    target_include_directories(RiffFxShared PRIVATE Source ${RIFF_FX_HEADER_DIR})
    target_compile_definitions(RiffFxShared PRIVATE ${RIFF_DEFINITIONS} JUCE_STANDALONE_APPLICATION=0)
    set_target_properties(RiffFxShared PROPERTIES POSITION_INDEPENDENT_CODE TRUE VISIBILITY_INLINES_HIDDEN TRUE
                                                  C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden)
    target_link_libraries(RiffFxShared PRIVATE AudioTechProData ${RIFF_PLUGIN_MODULES}
                                       PUBLIC juce::juce_recommended_config_flags)
    if(APPLE)
        target_compile_definitions(RiffFxShared PRIVATE RIFF_GPU_DRAWING=1 GL_SILENCE_DEPRECATION=1)
    endif()

    add_custom_target(RiffPlugins)
    foreach(entry IN LISTS RIFF_PLUGINS)
        string(REPLACE "|" ";" parts "${entry}")
        list(GET parts 0 fxType)
        list(GET parts 1 fxName)
        list(GET parts 2 fxCode)
        list(LENGTH parts partCount)
        set(fxCategories Fx Dynamics)
        if(partCount GREATER 3)
            list(GET parts 3 fxCategories)
            string(REPLACE " " ";" fxCategories "${fxCategories}")
        endif()
        set(target "Fx_${fxType}")
        juce_add_plugin(${target}
            PRODUCT_NAME "${fxName}"
            COMPANY_NAME "Audio Tech Pro"
            BUNDLE_ID "com.audiotechpro.fx.${fxType}"
            PLUGIN_MANUFACTURER_CODE Atpr
            PLUGIN_CODE ${fxCode}
            FORMATS ${RIFF_PLUGIN_FORMATS}
            IS_SYNTH FALSE
            NEEDS_MIDI_INPUT FALSE
            EDITOR_WANTS_KEYBOARD_FOCUS FALSE
            COPY_PLUGIN_AFTER_BUILD FALSE
            VST3_CATEGORIES ${fxCategories}
            AU_MAIN_TYPE kAudioUnitType_Effect
            DESCRIPTION "${fxName} by Audio Tech Pro")
        juce_generate_juce_header(${target})
        target_sources(${target} PRIVATE Source/plugin/FxPlugin.cpp)
        target_include_directories(${target} PRIVATE Source)
        target_compile_definitions(${target} PRIVATE ${RIFF_DEFINITIONS} RIFF_FX_TYPE="${fxType}"
                                                     JUCE_VST3_CAN_REPLACE_VST2=0)
        target_link_libraries(${target} PRIVATE RiffFxShared AudioTechProData ${RIFF_PLUGIN_MODULES}
                                        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
        if(APPLE)
            target_link_libraries(${target} PRIVATE "-framework CoreAudioKit" "-framework IOKit" "-framework QuartzCore" "-framework AVFoundation"
                                                    "-framework CoreMedia" "-framework CoreVideo" "-weak_framework ScreenCaptureKit")
        endif()
        if(WIN32)
            target_link_libraries(${target} PRIVATE mfplat mfreadwrite mfuuid ole32 gdi32 user32)
        endif()
        add_dependencies(RiffPlugins ${target}_All)
    endforeach()
endif()
