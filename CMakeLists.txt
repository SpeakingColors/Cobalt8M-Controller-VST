cmake_minimum_required(VERSION 3.22)
project(Cobalt8MController VERSION 0.4.5 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Pure C++ core and its tests (no JUCE needed): ctest, or `sh tests/run.sh`
enable_testing()
add_executable(core_test tests/test_core.cpp)
add_test(NAME core COMMAND core_test ${CMAKE_SOURCE_DIR}/map/params.csv)
add_executable(link_test tests/test_link.cpp)
add_test(NAME link COMMAND link_test ${CMAKE_SOURCE_DIR}/map/params.csv)

# The plugin needs JUCE. CI clones it into third_party/JUCE; COBALT_JUCE_DIR points to another copy.
set(COBALT_JUCE_DIR "${CMAKE_SOURCE_DIR}/third_party/JUCE" CACHE PATH "JUCE source folder")
if(EXISTS ${COBALT_JUCE_DIR}/CMakeLists.txt)
    add_subdirectory(${COBALT_JUCE_DIR} juce)
    include(cmake/HostKeys.cmake)   # the DAW keeps the computer keyboard on Linux
    s87_host_keys(${COBALT_JUCE_DIR})
    # JACK lets the sound input use any PipeWire channel on Linux. It is looked up when the plugin runs, so nobody has to install it.
    if(UNIX AND NOT APPLE)
        include(CheckIncludeFile)
        check_include_file(jack/jack.h COBALT_HAVE_JACK)
        if(COBALT_HAVE_JACK)
            add_compile_definitions(JUCE_JACK=1)
        endif()
    endif()
    include(FetchContent)
    FetchContent_Declare(cat_ui GIT_REPOSITORY https://github.com/SpeakingColors/cat-ui GIT_TAG 70a235c3f3f776b9c88fdafc9f8453554aae7de2)
    FetchContent_MakeAvailable(cat_ui)
    # CLAP version of the plugin (MIT licensed wrapper), pinned to one commit
    FetchContent_Declare(clap_juce GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions GIT_TAG cacbc07d54a86f35c2c4430ab37cdb57b6b746da)
    FetchContent_MakeAvailable(clap_juce)

    juce_add_binary_data(Cobalt8MControllerData SOURCES map/params.csv)
    set_target_properties(Cobalt8MControllerData PROPERTIES POSITION_INDEPENDENT_CODE ON)

    juce_add_plugin(Cobalt8MController
        COMPANY_NAME "Studio 87"
        PLUGIN_MANUFACTURER_CODE Stu8
        PLUGIN_CODE Cb01
        BUNDLE_ID io.github.speakingcolors.cobalt8mcontroller
        FORMATS VST3 Standalone
        PRODUCT_NAME "Cobalt8M Controller"
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
        IS_SYNTH TRUE
        IS_MIDI_EFFECT FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        VST3_CATEGORIES Instrument External
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(Cobalt8MController PRIVATE src/Plugin.cpp)

    # Checks of the real processor and window against a make-believe synth: run under xvfb-run on Linux
    juce_add_console_app(Cobalt8MPluginTest PRODUCT_NAME "Cobalt8MPluginTest")
    target_sources(Cobalt8MPluginTest PRIVATE tests/plugin_test.cpp)
    target_include_directories(Cobalt8MPluginTest PRIVATE src)
    target_compile_definitions(Cobalt8MPluginTest PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(Cobalt8MPluginTest PRIVATE Cobalt8MControllerData cat_ui::cat_ui juce::juce_audio_utils juce::juce_recommended_config_flags)
    set_target_properties(Cobalt8MPluginTest PROPERTIES EXCLUDE_FROM_ALL TRUE)

    if(UNIX AND NOT APPLE)      # who gets the computer keyboard while the plugin window is used, with real clicks and keys: xvfb-run
        juce_add_console_app(Cobalt8MKeysTest PRODUCT_NAME "Cobalt8MKeysTest")
        target_sources(Cobalt8MKeysTest PRIVATE tests/linux_keys.cpp)
        target_include_directories(Cobalt8MKeysTest PRIVATE src)
        target_compile_definitions(Cobalt8MKeysTest PUBLIC JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JucePlugin_VersionString="${PROJECT_VERSION}")
        target_link_libraries(Cobalt8MKeysTest PRIVATE Cobalt8MControllerData cat_ui::cat_ui juce::juce_audio_utils juce::juce_recommended_config_flags X11 Xtst)
        set_target_properties(Cobalt8MKeysTest PROPERTIES EXCLUDE_FROM_ALL TRUE)
    endif()

    # Offscreen snapshot tool (not shipped): renders every editor page to PNG, run under xvfb-run
    juce_add_console_app(Cobalt8MSnap PRODUCT_NAME "snap")
    target_sources(Cobalt8MSnap PRIVATE tools/snap.cpp)
    target_include_directories(Cobalt8MSnap PRIVATE src)
    target_compile_definitions(Cobalt8MSnap PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_XINERAMA=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(Cobalt8MSnap PRIVATE Cobalt8MControllerData cat_ui::cat_ui juce::juce_audio_utils juce::juce_recommended_config_flags)
    set_target_properties(Cobalt8MSnap PROPERTIES EXCLUDE_FROM_ALL TRUE)
    target_include_directories(Cobalt8MController PRIVATE src)
    target_compile_definitions(Cobalt8MController PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(Cobalt8MController PRIVATE Cobalt8MControllerData cat_ui::cat_ui juce::juce_audio_utils juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    clap_juce_extensions_plugin(TARGET Cobalt8MController CLAP_ID "com.studio87.cobalt8mcontroller" CLAP_FEATURES instrument synthesizer)
endif()
