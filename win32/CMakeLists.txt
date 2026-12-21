cmake_minimum_required(VERSION 3.16)

project(ksirk_win32 LANGUAGES CXX RC)

if(NOT WIN32)
    message(FATAL_ERROR "ksirk_win32 is a native Windows (Win32 + Direct2D) frontend.")
endif()

if(NOT TARGET ksirk_core)
    set(KSIRK_CORE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(KSIRK_CORE_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../core" "${CMAKE_CURRENT_BINARY_DIR}/core")
endif()

add_executable(ksirk-win32 WIN32
    src/main.cpp
    src/map_renderer.cpp
    src/new_game_dialog.cpp
    src/invasion_dialog.cpp
    resources.rc
)

target_compile_features(ksirk-win32 PRIVATE cxx_std_20)
set_target_properties(ksirk-win32 PROPERTIES
    CXX_EXTENSIONS OFF
    AUTOMOC OFF
    AUTOUIC OFF
    AUTORCC OFF
)

target_compile_definitions(ksirk-win32 PRIVATE
    UNICODE
    _UNICODE
)

target_link_libraries(ksirk-win32 PRIVATE
    ksirk_core
    d2d1
    d3d11
    dxgi
    dwrite
    shlwapi
    windowscodecs
    ole32
    comctl32
    comdlg32
    gdi32
    user32
)

if(MINGW)
    # Link C++ and pthread runtimes statically so ksirk-win32.exe has ZERO external DLL dependencies!
    target_link_options(ksirk-win32 PRIVATE
        -municode
        -static
        -static-libgcc
        -static-libstdc++
    )
endif()
