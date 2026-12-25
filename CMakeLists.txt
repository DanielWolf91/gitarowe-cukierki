cmake_minimum_required(VERSION 3.20)
project(GitaroweCukierki VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(ANDROID)
    option(GC_ENABLE_DESKTOP_VST_HOST "Enable desktop external VST3 plugin hosting" OFF)
else()
    option(GC_ENABLE_DESKTOP_VST_HOST "Enable desktop external VST3 plugin hosting" ON)
endif()

if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(
        "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall;-Wextra;-Wpedantic>"
    )
endif()

# 1. Portable Real-Time DSP Core (Desktop + Android Oboe compatible)
add_library(gc_dsp_core INTERFACE)
target_include_directories(gc_dsp_core INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/dsp_core/include
)

# 2. IR Engine & Farina Custom IR Creator
add_library(gc_ir_engine INTERFACE)
target_include_directories(gc_ir_engine INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/ir_engine/include
)
target_link_libraries(gc_ir_engine INTERFACE gc_dsp_core gc_tone3000_client)

# 3. AI Tone Capture & dBu Calibration Engine
add_library(gc_neural_capture INTERFACE)
target_include_directories(gc_neural_capture INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/neural_capture/include
)
target_link_libraries(gc_neural_capture INTERFACE gc_dsp_core)

# 4. TONE3000 API v1 & Tone2Vec Client Core (PKCE S256, Content Hash, Embeddings)
add_library(gc_tone3000_client INTERFACE)
target_include_directories(gc_tone3000_client INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/tone3000_client/include
)

# 5. Lock-Free MIDI, BLE-MIDI & Stage Scene Engine
add_library(gc_midi_engine INTERFACE)
target_include_directories(gc_midi_engine INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/midi_engine/include
)
target_link_libraries(gc_midi_engine INTERFACE gc_dsp_core)

# 6. Desktop-Only External VST3 Host Layer
add_library(gc_vst_host INTERFACE)
target_include_directories(gc_vst_host INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/vst_host/include
)
target_link_libraries(gc_vst_host INTERFACE gc_dsp_core)
if(GC_ENABLE_DESKTOP_VST_HOST)
    target_compile_definitions(gc_vst_host INTERFACE GC_ENABLE_DESKTOP_VST_HOST=1)
else()
    target_compile_definitions(gc_vst_host INTERFACE GC_ENABLE_DESKTOP_VST_HOST=0)
endif()

# Standalone Diagnostic & Benchmark Runner
add_executable(gc_standalone_demo apps/standalone/main.cpp)
target_link_libraries(gc_standalone_demo PRIVATE
    gc_dsp_core
    gc_ir_engine
    gc_neural_capture
    gc_tone3000_client
    gc_midi_engine
    gc_vst_host
)

# Automated Unit & Audio Quality Verification Suite
enable_testing()
add_executable(gc_dsp_tests tests/dsp_engine_tests.cpp)
target_link_libraries(gc_dsp_tests PRIVATE
    gc_dsp_core
    gc_ir_engine
    gc_neural_capture
    gc_tone3000_client
    gc_midi_engine
    gc_vst_host
)
add_test(NAME GitaroweCukierkiDspSuite COMMAND gc_dsp_tests)

add_executable(gc_desktop_rig_tests tests/desktop_rig_tests.cpp)
target_include_directories(gc_desktop_rig_tests PRIVATE apps/standalone/desktop)
target_link_libraries(gc_desktop_rig_tests PRIVATE gc_ir_engine)
add_test(NAME GitaroweCukierkiDesktopRig COMMAND gc_desktop_rig_tests)

option(GC_BUILD_DESKTOP_APP "Build the JUCE desktop guitar rig" OFF)
if(GC_BUILD_DESKTOP_APP)
    if(ANDROID OR IOS)
        message(FATAL_ERROR "The desktop guitar rig requires a desktop platform.")
    endif()
    if(CMAKE_VERSION VERSION_LESS 3.22)
        message(FATAL_ERROR "The JUCE desktop guitar rig requires CMake 3.22 or newer.")
    endif()
    enable_language(C)
    add_subdirectory(apps/standalone/desktop)
endif()
