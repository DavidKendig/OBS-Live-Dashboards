# SPDX-FileCopyrightText: 2026 David Kendig
# SPDX-License-Identifier: AGPL-3.0-only
cmake_minimum_required(VERSION 3.24)
project(OBSLiveDashboard LANGUAGES CXX RC)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "OBS Live Dashboard requires the x64 Visual C++ toolchain. Run Build.ps1.")
endif()

add_executable(OBSLiveDashboard WIN32
    src/main.cpp
    src/server.cpp
    src/mcp.cpp
    src/schedule.cpp
    src/engine.cpp
    src/camera.cpp
    src/matte.cpp
    src/head.cpp
    src/stream.rc
)
# The icon is artwork, which some copies of the repository leave out.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/stream.ico")
    set_source_files_properties(src/stream.rc PROPERTIES COMPILE_DEFINITIONS HAS_ICON)
endif()
set_target_properties(OBSLiveDashboard PROPERTIES OUTPUT_NAME "OBS Live Dashboard")
target_compile_features(OBSLiveDashboard PRIVATE cxx_std_20)
target_compile_definitions(OBSLiveDashboard PRIVATE
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00
)
target_compile_options(OBSLiveDashboard PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/EHsc;/W4;/Zc:__cplusplus;/bigobj;/MP>"
    "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CONFIG:Release>>:/O2>"
)

set(DEPS "${CMAKE_CURRENT_SOURCE_DIR}/deps")
set(ORT_NATIVE "${DEPS}/ort/runtimes/win-x64/native")
set(WEBVIEW_NATIVE "${DEPS}/webview2/build/native")
target_include_directories(OBSLiveDashboard SYSTEM PRIVATE
    "${DEPS}"
    "${DEPS}/ort/build/native/include"
    "${DEPS}/dml/include"
    "${WEBVIEW_NATIVE}/include"
)
target_link_libraries(OBSLiveDashboard PRIVATE
    "${ORT_NATIVE}/onnxruntime.lib"
    "${WEBVIEW_NATIVE}/x64/WebView2LoaderStatic.lib"
    mfplat mfreadwrite mfuuid mf ole32 oleaut32 propsys shlwapi shell32
    windowscodecs shcore advapi32 version user32 gdi32 ws2_32 bcrypt
    dxgi d3d12 dwmapi windowsapp
)

# Build.ps1 installs these beside the application's web, models and licenses folders.
install(TARGETS OBSLiveDashboard RUNTIME DESTINATION .)
install(FILES
    "${ORT_NATIVE}/onnxruntime.dll"
    "${ORT_NATIVE}/onnxruntime_providers_shared.dll"
    "${DEPS}/dml/bin/x64-win/DirectML.dll"
    DESTINATION .
)
