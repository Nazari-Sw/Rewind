cmake_minimum_required(VERSION 3.22)

project(Rewind VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Windows: runtime de C++ estático, así el plugin no necesita instalar
# "Visual C++ Redistributable" en el PC del usuario.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "" FORCE)
endif()

# JUCE: usa una copia local si existe (carpeta ./JUCE), si no la descarga.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(Rewind
    COMPANY_NAME               "Nazari Software"
    COMPANY_WEBSITE            ""
    COMPANY_COPYRIGHT          "Copyright (c) 2026 Nazari Software"
    BUNDLE_ID                  com.nazarisoftware.rewind
    PLUGIN_MANUFACTURER_CODE   Nzri
    PLUGIN_CODE                Rwd1
    PRODUCT_NAME               "Rewind"
    DESCRIPTION                "Reverse riser generator by Nazari Software"
    FORMATS                    VST3
    IS_SYNTH                   FALSE
    NEEDS_MIDI_INPUT           FALSE
    NEEDS_MIDI_OUTPUT          FALSE
    IS_MIDI_EFFECT             FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES            Fx Reverb
    COPY_PLUGIN_AFTER_BUILD    FALSE)

juce_add_binary_data(RewindData SOURCES
    Resources/title_rewind.png
    Resources/title_nazari.png)

target_sources(Rewind PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Rewind PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Rewind
    PRIVATE
        RewindData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
