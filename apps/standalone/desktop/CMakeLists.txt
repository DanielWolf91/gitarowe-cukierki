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

if(WIN32)
    if(NOT JUCE_WEBVIEW2_PACKAGE_LOCATION)
        FetchContent_Declare(Microsoft.Web.WebView2
            URL https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.3485.44/microsoft.web.webview2.1.0.3485.44.nupkg
            URL_HASH SHA256=bc09150b179246ac90189649b13be8e6b11b3ac200e817e18df106e1f3cf489e
            DOWNLOAD_NAME webview2.zip
            SOURCE_DIR "${CMAKE_CURRENT_BINARY_DIR}/webview2/Microsoft.Web.WebView2"
        )
        FetchContent_MakeAvailable(Microsoft.Web.WebView2)
        set(JUCE_WEBVIEW2_PACKAGE_LOCATION "${CMAKE_CURRENT_BINARY_DIR}/webview2")
    endif()
    set(gc_webview_options NEEDS_WEBVIEW2 TRUE)
endif()

juce_add_gui_app(gitarowe_cukierki
    PRODUCT_NAME "Gitarowe Cukierki"
    COMPANY_NAME "Gitarowe Cukierki"
    BUNDLE_ID pl.gitarowecukierki.desktop
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/app-icon.png"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Gitarowe Cukierki uses the audio input you select for live guitar monitoring."
    NEEDS_CURL FALSE
    NEEDS_WEB_BROWSER FALSE
    ${gc_webview_options}
)

juce_add_binary_data(gc_desktop_art
    NAMESPACE DesktopArt
    SOURCES
        "${PROJECT_SOURCE_DIR}/docs/assets/gc_amp_head.jpg"
        "${PROJECT_SOURCE_DIR}/docs/assets/gc_speaker_cab.jpg"
)

target_sources(gitarowe_cukierki PRIVATE DesktopApp.cpp)
target_compile_definitions(gitarowe_cukierki PRIVATE JUCE_USE_CURL=0)
target_link_libraries(gitarowe_cukierki PRIVATE gc_desktop_art gc_ir_engine juce::juce_audio_devices juce::juce_gui_basics)

if(WIN32)
    option(GC_ENABLE_ASIO "Enable the JUCE ASIO backend under the bundled Steinberg SDK license" OFF)
    if(GC_ENABLE_ASIO)
        target_compile_definitions(gitarowe_cukierki PRIVATE JUCE_ASIO=1)
    endif()
    FetchContent_Declare(gc_nam
        URL https://codeload.github.com/sdatkinson/NeuralAmpModelerCore/tar.gz/refs/tags/v0.6.2
        URL_HASH SHA256=c5431689c06970f4314d7457558b0de6a399a7a2ec373cd9c41a3a28517ed4af
        DOWNLOAD_NAME NeuralAmpModelerCore-0.6.2.tar.gz
        SOURCE_SUBDIR NAM
    )
    FetchContent_Declare(gc_eigen
        URL https://gitlab.com/libeigen/eigen/-/archive/3.4.0/eigen-3.4.0.tar.gz
        URL_HASH SHA256=8586084f71f9bde545ee7fa6d00288b264a2b7ac3607b974e54d13e7162c1c72
        SOURCE_SUBDIR Eigen
    )
    FetchContent_MakeAvailable(gc_nam gc_eigen)
    file(GLOB gc_nam_sources CONFIGURE_DEPENDS
        "${gc_nam_SOURCE_DIR}/NAM/*.cpp" "${gc_nam_SOURCE_DIR}/NAM/*/*.cpp")
    add_library(gc_nam_runtime OBJECT ${gc_nam_sources})
    target_include_directories(gc_nam_runtime SYSTEM PUBLIC
        "${gc_nam_SOURCE_DIR}" "${gc_nam_SOURCE_DIR}/Dependencies/nlohmann"
        "${gc_eigen_SOURCE_DIR}")
    target_compile_definitions(gc_nam_runtime PUBLIC NAM_SAMPLE_FLOAT PRIVATE NOMINMAX NAM_ENABLE_A2_FAST)
    target_link_libraries(gitarowe_cukierki PRIVATE gc_nam_runtime advapi32)

    juce_add_binary_data(gc_studio_assets
        NAMESPACE StudioAssets
        HEADER_NAME StudioAssets.h
        SOURCES "${PROJECT_SOURCE_DIR}/docs/ui-mockup.html"
                "${PROJECT_SOURCE_DIR}/docs/signal-chain-editor-mockup.html"
                studio.css studio-bridge.js
                "${PROJECT_SOURCE_DIR}/docs/assets/gc_effects.png"
    )
    target_compile_definitions(gitarowe_cukierki PRIVATE JUCE_WEB_BROWSER=1 JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1)
    target_link_libraries(gitarowe_cukierki PRIVATE gc_studio_assets juce::juce_gui_extra)
endif()
option(GC_DESKTOP_JACK "Enable JACK as a Linux desktop audio backend" OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND GC_DESKTOP_JACK)
    find_path(GC_JACK_INCLUDE_DIR jack/jack.h REQUIRED)
    target_include_directories(gitarowe_cukierki PRIVATE "${GC_JACK_INCLUDE_DIR}")
    target_compile_definitions(gitarowe_cukierki PRIVATE JUCE_JACK=1)
endif()

