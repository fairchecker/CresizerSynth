cmake_minimum_required(VERSION 3.22)

project(Cresizer
    VERSION 0.1.0
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(JUCE)

juce_add_plugin(Cresizer
    VERSION 0.1.0
    COMPANY_NAME "Cresizer"
    # Fixed IDs: without them JUCE picks a random plugin code on configure,
    # and hosts cannot find the plugin in saved projects. Never change these.
    PLUGIN_MANUFACTURER_CODE Crsz
    PLUGIN_CODE Crs1
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    FORMATS VST3 Standalone
    PRODUCT_NAME "Cresizer"
    VST3_CATEGORIES Instrument Synth
)

target_compile_definitions(Cresizer
    PUBLIC
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)

target_sources(Cresizer PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/Oscillator.cpp
    src/Sinewave.cpp
    src/Waveform.cpp
    src/Filter.cpp
    src/Effects.cpp
    src/Envelope.cpp
    src/Voice.cpp
    src/Synthesiser.cpp
    src/params/ParameterLayout.cpp
    src/integration/ParameterBridge.cpp
)

target_include_directories(Cresizer PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(Cresizer PRIVATE
    juce::juce_audio_utils
    juce::juce_gui_extra
)

juce_generate_juce_header(Cresizer)

include(CTest)
if(BUILD_TESTING)
    find_package(Threads REQUIRED)

    add_executable(CresizerTests tests/dsp_tests.cpp)
    target_include_directories(CresizerTests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/tests
        ${CMAKE_BINARY_DIR}/Cresizer_artefacts/JuceLibraryCode
    )
    target_link_libraries(CresizerTests PRIVATE Cresizer juce::juce_audio_utils Threads::Threads)
    if(MSVC)
        target_compile_options(CresizerTests PRIVATE /bigobj)
    endif()
    add_test(NAME CresizerTests COMMAND CresizerTests)

    add_executable(CresizerRegressionTests tests/regression_tests.cpp)
    target_include_directories(CresizerRegressionTests PRIVATE
        ${CMAKE_BINARY_DIR}/Cresizer_artefacts/JuceLibraryCode
    )
    target_link_libraries(CresizerRegressionTests PRIVATE Cresizer juce::juce_audio_utils)
    if(MSVC)
        target_compile_options(CresizerRegressionTests PRIVATE /bigobj)
    endif()
    foreach(case IN ITEMS stuck-note cancelled-steal steal-released host-notes release-automation
                          retrigger-velocity sustain-automation retrigger-during-release triangle-return
                          filter-modes tremolo-drive delay-impulse delay-automation panic-echo effects-state)
        add_test(NAME regression.${case} COMMAND CresizerRegressionTests ${case})
    endforeach()
endif()
