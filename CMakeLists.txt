# M∞ Mateo Infinity Pro - Professional Audio Engineering System
# (until version 2.0: Mateo Engineering Studio Pro; the plugin ID stays the same)
cmake_minimum_required (VERSION 3.22)
project (MateoInfinityPro VERSION 4.0.0 LANGUAGES C CXX)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set (CMAKE_BUILD_TYPE Release)
endif()

option (MATEO_BUILD_PLUGIN "Build the VST3 / Standalone plugin (needs JUCE)" ON)
option (MATEO_BUILD_TESTS  "Build the engine / solver test suite" ON)
# ASIO for the Standalone needs Steinberg's ASIO SDK, which may not be published in a repository.
# Point MATEO_ASIO_SDK_PATH at a local copy (the folder that contains common/iasiodrv.h).
option (MATEO_ENABLE_ASIO "Standalone: enable ASIO (needs the Steinberg ASIO SDK)" OFF)
set (MATEO_ASIO_SDK_PATH "" CACHE PATH "Folder of the Steinberg ASIO SDK")
set (MATEO_JUCE_PATH "" CACHE PATH "Use a local JUCE checkout instead of downloading it")

#------------------------------------------------------------------------------
# SOFA HRTF files (etap M7): libmysofa (BSD-3-Clause) and zlib, compiled here as static C libraries.
# Their own CMake files are not used (on Windows libmysofa wants NuGet); only the sources are taken.
# No HRTF data set is shipped with the program: the user opens his own .sofa file.
option (MATEO_WITH_SOFA "HEADPHONE LAB: read SOFA files (libmysofa + zlib)" ON)
set (MATEO_MYSOFA_PATH "" CACHE PATH "Use a local libmysofa checkout instead of downloading it")
set (MATEO_ZLIB_PATH "" CACHE PATH "Use a local zlib checkout instead of downloading it")
if (MATEO_WITH_SOFA)
    include (FetchContent)
    if (MATEO_MYSOFA_PATH)
        set (mateo_mysofa_dir ${MATEO_MYSOFA_PATH})
    else()
        FetchContent_Declare (mateo_mysofa_src GIT_REPOSITORY https://github.com/hoene/libmysofa.git GIT_TAG v1.3.5
                              GIT_SHALLOW TRUE SOURCE_SUBDIR do_not_build_with_its_cmake)
        FetchContent_MakeAvailable (mateo_mysofa_src)
        set (mateo_mysofa_dir ${mateo_mysofa_src_SOURCE_DIR})
    endif()
    if (MATEO_ZLIB_PATH)
        set (mateo_zlib_dir ${MATEO_ZLIB_PATH})
    else()
        FetchContent_Declare (mateo_zlib_src GIT_REPOSITORY https://github.com/madler/zlib.git GIT_TAG v1.3.1
                              GIT_SHALLOW TRUE SOURCE_SUBDIR do_not_build_with_its_cmake)
        FetchContent_MakeAvailable (mateo_zlib_src)
        set (mateo_zlib_dir ${mateo_zlib_src_SOURCE_DIR})
    endif()
    add_library (mateo_zlib STATIC
        ${mateo_zlib_dir}/adler32.c ${mateo_zlib_dir}/compress.c ${mateo_zlib_dir}/crc32.c ${mateo_zlib_dir}/deflate.c
        ${mateo_zlib_dir}/infback.c ${mateo_zlib_dir}/inffast.c ${mateo_zlib_dir}/inflate.c ${mateo_zlib_dir}/inftrees.c
        ${mateo_zlib_dir}/trees.c ${mateo_zlib_dir}/uncompr.c ${mateo_zlib_dir}/zutil.c)
    target_include_directories (mateo_zlib PUBLIC ${mateo_zlib_dir})
    set_target_properties (mateo_zlib PROPERTIES POSITION_INDEPENDENT_CODE ON C_STANDARD 99)
    if (MSVC)
        target_compile_definitions (mateo_zlib PRIVATE _CRT_SECURE_NO_DEPRECATE _CRT_NONSTDC_NO_DEPRECATE)
        target_compile_options (mateo_zlib PRIVATE /W0)
    else()
        target_compile_options (mateo_zlib PRIVATE -w)
    endif()

    set (mateo_ms ${mateo_mysofa_dir}/src)
    add_library (mateo_mysofa STATIC
        ${mateo_ms}/hrtf/reader.c ${mateo_ms}/hdf/superblock.c ${mateo_ms}/hdf/dataobject.c ${mateo_ms}/hdf/btree.c
        ${mateo_ms}/hdf/fractalhead.c ${mateo_ms}/hdf/gunzip.c ${mateo_ms}/hdf/gcol.c ${mateo_ms}/hrtf/check.c
        ${mateo_ms}/hrtf/spherical.c ${mateo_ms}/hrtf/lookup.c ${mateo_ms}/hrtf/tools.c ${mateo_ms}/hrtf/kdtree.c
        ${mateo_ms}/hrtf/neighbors.c ${mateo_ms}/hrtf/interpolate.c ${mateo_ms}/hrtf/resample.c ${mateo_ms}/hrtf/loudness.c
        ${mateo_ms}/hrtf/minphase.c ${mateo_ms}/hrtf/easy.c ${mateo_ms}/hrtf/cache.c ${mateo_ms}/resampler/speex_resampler.c)
    # config.h and mysofa_export.h normally come from libmysofa's CMake
    set (mateo_ms_gen ${CMAKE_CURRENT_BINARY_DIR}/mateo_mysofa_gen)
    file (WRITE ${mateo_ms_gen}/config.h "#pragma once\n#define CMAKE_INSTALL_PREFIX \"\"\n#define CPACK_PACKAGE_VERSION_MAJOR 1\n#define CPACK_PACKAGE_VERSION_MINOR 3\n#define CPACK_PACKAGE_VERSION_PATCH 5\n")
    file (WRITE ${mateo_ms_gen}/mysofa_export.h "#pragma once\n#define MYSOFA_EXPORT\n")
    target_include_directories (mateo_mysofa PRIVATE ${mateo_ms_gen} ${mateo_ms}/hrtf PUBLIC ${mateo_ms}/hrtf ${mateo_ms_gen})
    target_link_libraries (mateo_mysofa PUBLIC mateo_zlib)
    set_target_properties (mateo_mysofa PROPERTIES POSITION_INDEPENDENT_CODE ON C_STANDARD 99)
    target_compile_definitions (mateo_mysofa PRIVATE _USE_MATH_DEFINES)
    if (MSVC)
        target_compile_definitions (mateo_mysofa PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_compile_options (mateo_mysofa PRIVATE /W0)
    else()
        target_compile_options (mateo_mysofa PRIVATE -w)
        find_library (MATEO_LIBM m)
        if (MATEO_LIBM)
            target_link_libraries (mateo_mysofa PUBLIC ${MATEO_LIBM})
        endif()
    endif()
    # the MIT KEMAR file inside the libmysofa sources: used by the tests only, never shipped
    set (MATEO_TEST_SOFA ${mateo_mysofa_dir}/share/MIT_KEMAR_normal_pinna.sofa)
endif()

#------------------------------------------------------------------------------
# Core: circuit solver, device models, real-time engine, measurement lab (no JUCE)
add_library (mateo_core STATIC
    Source/Core/Circuit/Circuit.cpp
    Source/Core/Circuit/SpiceParser.cpp
    Source/Core/Circuit/Schematic.cpp
    Source/Core/Circuit/CircuitTools.cpp
    Source/Core/Engine/AnalogEngine.cpp
    Source/Core/Engine/Measurement.cpp
    Source/Core/Engine/HardwareMatch.cpp
    Source/Core/Analysis/Loudness.cpp
    Source/Core/Analysis/ReferenceMatch.cpp
    Source/Core/Monitor/MonitorEngine.cpp
    Source/Core/Monitor/InfinityChain.cpp
    Source/Core/Measure/Loopback.cpp
    Source/Core/Acoustic/MicCalibration.cpp
    Source/Core/Acoustic/AcousticMeasurement.cpp
    Source/Core/Acoustic/RoomAnalysis.cpp
    Source/Core/Acoustic/Assessment.cpp
    Source/Core/Acoustic/Correction.cpp
    Source/Core/Monitor/RoomCorrection.cpp
    Source/Core/Monitor/BassManager.cpp
    Source/Core/Acoustic/BassAlignment.cpp
    Source/Core/DSP/Fir.cpp
    Source/Core/Headphone/HeadphoneProfile.cpp
    Source/Core/Spatial/Hrir.cpp
    Source/Core/Spatial/VirtualRoom.cpp
    Source/Core/Monitor/HeadphoneStage.cpp
    Source/Core/Monitor/AsyncSource.cpp
    Source/Core/Spatial/Ambisonics.cpp
    Source/Core/Spatial/AmbiDecoder.cpp
    Source/Core/Spatial/AmbiScene.cpp
    Source/Core/Spatial/Xml.cpp
    Source/Core/Spatial/Bw64.cpp
    Source/Core/Spatial/Adm.cpp
    Source/Core/Spatial/ObjectRenderer.cpp
    Source/Core/Spatial/ObjectStream.cpp
    Source/Core/Monitor/AmbisonicStage.cpp
    Source/Core/Acoustic/SpatialCalibration.cpp
    Source/Core/Analysis/Analyzers.cpp)
target_include_directories (mateo_core PUBLIC Source)
# etap M11: the reader thread of ADM streaming (std::thread)
find_package (Threads REQUIRED)
target_link_libraries (mateo_core PUBLIC Threads::Threads)
if (MATEO_WITH_SOFA)
    target_link_libraries (mateo_core PUBLIC mateo_mysofa)
    target_compile_definitions (mateo_core PUBLIC MATEO_WITH_SOFA=1)
endif()
target_compile_definitions (mateo_core PUBLIC MATEO_VERSION="${PROJECT_VERSION}")
target_compile_features (mateo_core PUBLIC cxx_std_17)
set_target_properties (mateo_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if (MSVC)
    target_compile_options (mateo_core PRIVATE /W3 /fp:precise /bigobj $<$<CONFIG:Release>:/O2 /Ob2>)
    # sources contain Polish text (UTF-8)
    target_compile_options (mateo_core PUBLIC /utf-8)
    target_compile_definitions (mateo_core PUBLIC _USE_MATH_DEFINES NOMINMAX)
else()
    target_compile_options (mateo_core PRIVATE -Wall -Wextra $<$<CONFIG:Release>:-O3>)
endif()

#------------------------------------------------------------------------------
if (MATEO_BUILD_TESTS)
    add_executable (mateo_tests Tests/TestMain.cpp Tests/CrashReport.cpp Tests/LabSolverTests.cpp Tests/EngineTests.cpp Tests/Stage2Tests.cpp Tests/Stage3Tests.cpp Tests/Stage4Tests.cpp Tests/Stage5Tests.cpp Tests/InfinityM2Tests.cpp Tests/InfinityM3Tests.cpp Tests/InfinityM4Tests.cpp Tests/InfinityM5Tests.cpp Tests/InfinityM6Tests.cpp Tests/InfinityM7Tests.cpp Tests/InfinityM8Tests.cpp Tests/InfinityM9Tests.cpp Tests/InfinityM10Tests.cpp Tests/InfinityM11Tests.cpp Tests/InfinityM12Tests.cpp)
    target_link_libraries (mateo_tests PRIVATE mateo_core)
    if (MATEO_WITH_SOFA)
        target_compile_definitions (mateo_tests PRIVATE MATEO_TEST_SOFA="${MATEO_TEST_SOFA}")
    endif()
    enable_testing()
    add_test (NAME mateo_tests COMMAND mateo_tests)
endif()

#------------------------------------------------------------------------------
if (MATEO_BUILD_PLUGIN)
    if (MATEO_JUCE_PATH)
        add_subdirectory (${MATEO_JUCE_PATH} JUCE)
    else()
        include (FetchContent)
        FetchContent_Declare (JUCE
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG 8.0.9
            GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable (JUCE)
    endif()

    set (MATEO_GUI_SOURCES
        Source/Plugin/Gui/Render3D.cpp
        Source/Plugin/Gui/MateoLookAndFeel.cpp
        Source/Plugin/Gui/Meters.cpp
        Source/Plugin/Gui/Pages.cpp
        Source/Plugin/Gui/ChainPage.cpp
        Source/Plugin/Gui/MatrixPage.cpp
        Source/Plugin/Gui/DnaSpacePages.cpp
        Source/Plugin/Gui/LabPages.cpp
        Source/Plugin/Gui/Stage5Pages.cpp
        Source/Plugin/Gui/Logo.cpp
        Source/Plugin/Gui/MonitorPages.cpp
        Source/Plugin/Gui/SettingsPage.cpp
        Source/Plugin/Gui/AcousticLabPage.cpp
        Source/Plugin/Gui/AcousticLabM5.cpp
        Source/Plugin/Gui/M7Pages.cpp
        Source/Plugin/Gui/M8Pages.cpp
        Source/Plugin/Gui/M9Pages.cpp
        Source/Plugin/Gui/M10Pages.cpp
        Source/Plugin/Gui/M11Pages.cpp
        Source/Plugin/AdmPlayback.cpp
        Source/Plugin/Settings.cpp
        Source/Plugin/LoopbackRunner.cpp
        Source/Plugin/AcousticRunner.cpp
        Source/Plugin/AcousticSession.cpp
        Source/Plugin/CorrectionProfiles.cpp
        Source/Plugin/HeadphoneProfiles.cpp
        Source/Plugin/ListeningProfiles.cpp
        Source/Plugin/Platform/SystemAudioCapture.cpp
        Source/Plugin/StandaloneAccess.cpp)

    # application icon (drawn by the GUI snapshot tool: mateo_gui_snapshot docs icon)
    set (MATEO_ICON_ARGS "")
    if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon_512.png")
        set (MATEO_ICON_ARGS ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon_512.png" ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon_64.png")
    endif()

    # PLUGIN_MANUFACTURER_CODE and PLUGIN_CODE must never change: they form the VST3 class ID,
    # so Cubase projects saved with version 1.x / 2.x open with this plugin.
    juce_add_plugin (MateoInfinityPro
        COMPANY_NAME "Mateo"
        COMPANY_WEBSITE ""
        PLUGIN_MANUFACTURER_CODE Mteo
        PLUGIN_CODE Mesp
        FORMATS VST3 Standalone
        PRODUCT_NAME "Mateo Infinity Pro"
        ${MATEO_ICON_ARGS}
        BUNDLE_ID "com.mateo.engineeringstudiopro"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        VST3_CATEGORIES Fx Distortion Analyzer Tools
        COPY_PLUGIN_AFTER_BUILD FALSE)

    target_sources (MateoInfinityPro PRIVATE
        Source/Plugin/PluginProcessor.cpp
        Source/Plugin/PluginEditor.cpp
        Source/Plugin/StandaloneApp.cpp
        ${MATEO_GUI_SOURCES})

    target_compile_definitions (MateoInfinityPro PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)

    if (MATEO_ENABLE_ASIO)
        if (EXISTS "${MATEO_ASIO_SDK_PATH}/common/iasiodrv.h")
            target_compile_definitions (MateoInfinityPro PUBLIC JUCE_ASIO=1)
            target_include_directories (MateoInfinityPro PUBLIC "${MATEO_ASIO_SDK_PATH}/common")
            message (STATUS "ASIO enabled with the SDK in ${MATEO_ASIO_SDK_PATH}")
        else()
            message (WARNING "MATEO_ENABLE_ASIO is ON but ${MATEO_ASIO_SDK_PATH}/common/iasiodrv.h was not found - building without ASIO")
        endif()
    endif()

    target_link_libraries (MateoInfinityPro
        PRIVATE
            mateo_core
            juce::juce_audio_utils
            juce::juce_gui_extra
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()

#------------------------------------------------------------------------------
# Optional: offscreen GUI snapshot tool (renders every page to PNG with live audio)
option (MATEO_BUILD_SNAPSHOT "Build the GUI snapshot tool" OFF)
if (MATEO_BUILD_PLUGIN AND MATEO_BUILD_SNAPSHOT)
    juce_add_console_app (mateo_gui_snapshot PRODUCT_NAME "mateo_gui_snapshot")
    target_sources (mateo_gui_snapshot PRIVATE
        Tools/GuiSnapshot.cpp
        Source/Plugin/PluginProcessor.cpp
        Source/Plugin/PluginEditor.cpp
        ${MATEO_GUI_SOURCES})
    target_compile_definitions (mateo_gui_snapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_USE_MP3AUDIOFORMAT=1
        JucePlugin_Name="Mateo Infinity Pro" JucePlugin_IsSynth=0)
    if (MATEO_WITH_SOFA AND EXISTS "${MATEO_TEST_SOFA}")
        target_compile_definitions (mateo_gui_snapshot PRIVATE MATEO_TEST_SOFA="${MATEO_TEST_SOFA}")
    endif()
    target_link_libraries (mateo_gui_snapshot PRIVATE mateo_core juce::juce_audio_utils juce::juce_gui_extra juce::juce_recommended_config_flags)
endif()

#------------------------------------------------------------------------------
# Plugin-level tests: session compatibility with 2.0, bus layouts, modes, reference loading
option (MATEO_BUILD_PLUGIN_TESTS "Build the plugin-level test suite" ON)
if (MATEO_BUILD_PLUGIN AND MATEO_BUILD_PLUGIN_TESTS)
    juce_add_console_app (mateo_plugin_tests PRODUCT_NAME "mateo_plugin_tests")
    target_sources (mateo_plugin_tests PRIVATE
        Tests/CrashReport.cpp
        Tests/PluginM2Tests.cpp
        Tests/PluginM3Tests.cpp
        Tests/PluginM4Tests.cpp
        Tests/PluginM5Tests.cpp
        Tests/PluginM6Tests.cpp
        Tests/PluginM7Tests.cpp
        Tests/PluginM8Tests.cpp
        Tests/PluginM9Tests.cpp
        Tests/PluginM10Tests.cpp
        Tests/PluginM11Tests.cpp
        Tests/PluginM12Tests.cpp
        Source/Plugin/PluginProcessor.cpp
        Source/Plugin/PluginEditor.cpp
        ${MATEO_GUI_SOURCES})
    target_compile_definitions (mateo_plugin_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_USE_MP3AUDIOFORMAT=1
        JucePlugin_Name="Mateo Infinity Pro" JucePlugin_IsSynth=0
        MATEO_TEST_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/Tests/fixtures")
    if (MATEO_WITH_SOFA AND EXISTS "${MATEO_TEST_SOFA}")
        target_compile_definitions (mateo_plugin_tests PRIVATE MATEO_TEST_SOFA="${MATEO_TEST_SOFA}")
    endif()
    target_link_libraries (mateo_plugin_tests PRIVATE mateo_core juce::juce_audio_utils juce::juce_gui_extra juce::juce_recommended_config_flags)
endif()
