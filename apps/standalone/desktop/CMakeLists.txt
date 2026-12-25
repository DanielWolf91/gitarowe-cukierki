include(FetchContent)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(JUCE
    URL https://codeload.github.com/juce-framework/JUCE/tar.gz/refs/tags/8.0.12
    URL_HASH SHA256=dec1a8baee5aaec4502b717a421b850e257ab7e9c2efd03766185ec1957cf102
    TLS_VERIFY TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_gui_app(gitarowe_cukierki
    PRODUCT_NAME "Gitarowe Cukierki"
    BUNDLE_ID pl.gitarowecukierki.desktop
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Gitarowe Cukierki uses the audio input you select for live guitar monitoring."
    NEEDS_CURL FALSE
    NEEDS_WEB_BROWSER FALSE
)

juce_add_binary_data(gc_desktop_art
    NAMESPACE DesktopArt
    SOURCES
        "${PROJECT_SOURCE_DIR}/docs/assets/gc_amp_head.jpg"
        "${PROJECT_SOURCE_DIR}/docs/assets/gc_speaker_cab.jpg"
)

target_sources(gitarowe_cukierki PRIVATE DesktopApp.cpp)
target_compile_definitions(gitarowe_cukierki PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(gitarowe_cukierki PRIVATE gc_desktop_art gc_ir_engine juce::juce_audio_devices juce::juce_gui_basics)

option(GC_DESKTOP_JACK "Enable JACK as a Linux desktop audio backend" OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND GC_DESKTOP_JACK)
    find_path(GC_JACK_INCLUDE_DIR jack/jack.h REQUIRED)
    target_include_directories(gitarowe_cukierki PRIVATE "${GC_JACK_INCLUDE_DIR}")
    target_compile_definitions(gitarowe_cukierki PRIVATE JUCE_JACK=1)
endif()

