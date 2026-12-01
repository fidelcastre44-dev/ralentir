cmake_minimum_required(VERSION 3.22)

project(Ralentir VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(RALENTIR_BUILD_PLUGIN "Construire le plugin" ON)
option(RALENTIR_BUILD_TEST   "Construire l'outil de rendu de test" OFF)

# JUCE : dossier local (-DJUCE_DIR=...) ou téléchargé automatiquement
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

if(RALENTIR_BUILD_PLUGIN)
    if(APPLE)
        set(RALENTIR_FORMATS AU VST3)
    else()
        set(RALENTIR_FORMATS VST3)
    endif()

    juce_add_plugin(Ralentir
        COMPANY_NAME "Duno"
        BUNDLE_ID "com.duno.ralentir"
        PLUGIN_MANUFACTURER_CODE Duno
        PLUGIN_CODE Rlnt
        FORMATS ${RALENTIR_FORMATS}
        PRODUCT_NAME "Ralentir"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        AU_MAIN_TYPE kAudioUnitType_Effect
        VST3_CATEGORIES Fx)

    target_sources(Ralentir PRIVATE
        Source/StretchEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)

    target_compile_definitions(Ralentir PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(Ralentir
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()

if(RALENTIR_BUILD_TEST)
    juce_add_console_app(RenderTest PRODUCT_NAME "RenderTest")
    target_sources(RenderTest PRIVATE test/RenderTest.cpp Source/StretchEngine.cpp)
    target_include_directories(RenderTest PRIVATE Source)
    target_compile_definitions(RenderTest PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    target_link_libraries(RenderTest PRIVATE
        juce::juce_audio_formats juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
