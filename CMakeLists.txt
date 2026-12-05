cmake_minimum_required(VERSION 3.22)

project(OrbitSequencer VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(ORBIT_BUILD_TESTS "Build engine unit tests" ON)
option(ORBIT_BUILD_PLUGIN "Build the VST3 plugin" ON)

# Engine library: plain C++, no JUCE
add_library(orbit_engine STATIC
    src/engine/Engine.cpp
    src/engine/Serializer.cpp)
target_include_directories(orbit_engine PUBLIC src/engine)
set_target_properties(orbit_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(ORBIT_BUILD_TESTS)
    enable_testing()
    add_executable(orbit_engine_tests tests/EngineTests.cpp)
    target_link_libraries(orbit_engine_tests PRIVATE orbit_engine)
    add_test(NAME engine COMMAND orbit_engine_tests)
endif()

if(ORBIT_BUILD_PLUGIN)
    # Use a local JUCE checkout if given (-DJUCE_DIR=...), otherwise fetch it.
    if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
        add_subdirectory(${JUCE_DIR} juce)
    else()
        include(FetchContent)
        FetchContent_Declare(juce
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG 8.0.13
            GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(juce)
    endif()

    juce_add_plugin(OrbitSequencer
        COMPANY_NAME "Orbit Audio"
        BUNDLE_ID com.orbitaudio.orbitsequencer
        PLUGIN_MANUFACTURER_CODE Orbt
        PLUGIN_CODE OrSq
        FORMATS VST3 Standalone
        PRODUCT_NAME "Orbit Sequencer"
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Instrument Generator)

    target_sources(OrbitSequencer PRIVATE
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
        src/plugin/DirectMidiOut.cpp
        src/plugin/EditorPanels.cpp)

    target_compile_definitions(OrbitSequencer PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(OrbitSequencer
        PRIVATE
            orbit_engine
            juce::juce_audio_utils
            juce::juce_audio_devices
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()

if(ORBIT_BUILD_PLUGIN AND ORBIT_BUILD_TESTS AND NOT WIN32)
    # Minimal VST3 host used to smoke-test the built plugin
    juce_add_console_app(OrbitHostTest PRODUCT_NAME "OrbitHostTest")
    target_sources(OrbitHostTest PRIVATE tests/HostTest.cpp)
    target_compile_definitions(OrbitHostTest PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(OrbitHostTest PRIVATE
        juce::juce_audio_processors juce::juce_gui_basics
        juce::juce_recommended_config_flags)
endif()
