cmake_minimum_required(VERSION 3.16)

project(ksirk_core LANGUAGES CXX)

option(KSIRK_CORE_BUILD_TESTS "Build ksirk_core standalone C++20 unit tests" ON)
option(KSIRK_CORE_BUILD_SHARED "Build shared library for C#/WinUI P/Invoke interop" ON)

set(KSIRK_CORE_SOURCES
    src/ai_controller.cpp
    src/c_api.cpp
    src/dice.cpp
    src/game_engine.cpp
    src/map_mask.cpp
    src/serialization.cpp
    src/world_definition.cpp
)

add_library(ksirk_core STATIC ${KSIRK_CORE_SOURCES})

target_compile_features(ksirk_core PUBLIC cxx_std_20)
set_target_properties(ksirk_core PROPERTIES
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ON
    AUTOMOC OFF
    AUTOUIC OFF
    AUTORCC OFF
)

target_include_directories(ksirk_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

if(WIN32)
    target_link_libraries(ksirk_core PUBLIC windowscodecs ole32)
endif()

if(KSIRK_CORE_BUILD_SHARED)
    add_library(ksirk_core_shared SHARED ${KSIRK_CORE_SOURCES})
    target_compile_features(ksirk_core_shared PUBLIC cxx_std_20)
    target_compile_definitions(ksirk_core_shared PRIVATE KSIRK_CORE_BUILD_SHARED)
    target_include_directories(ksirk_core_shared
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    )
    if(WIN32)
        target_link_libraries(ksirk_core_shared PRIVATE windowscodecs ole32)
    endif()
    set_target_properties(ksirk_core_shared PROPERTIES
        OUTPUT_NAME "ksirk_core"
        CXX_EXTENSIONS OFF
        AUTOMOC OFF
        AUTOUIC OFF
        AUTORCC OFF
    )
endif()

if(KSIRK_CORE_BUILD_TESTS)
    include(CTest)
    add_executable(ksirk_core_tests tests/core_tests.cpp)
    set_target_properties(ksirk_core_tests PROPERTIES
        AUTOMOC OFF
        AUTOUIC OFF
        AUTORCC OFF
    )
    target_link_libraries(ksirk_core_tests PRIVATE ksirk_core)
    target_compile_features(ksirk_core_tests PRIVATE cxx_std_20)
    target_compile_definitions(ksirk_core_tests PRIVATE
        KSIRK_DEFAULT_WORLD_DESKTOP="${CMAKE_CURRENT_SOURCE_DIR}/../ksirk/skins/default/Data/world.desktop"
        KSIRK_DEFAULT_MAP_MASK="${CMAKE_CURRENT_SOURCE_DIR}/../ksirk/skins/default/Images/map-mask.png"
    )
    add_test(NAME ksirk_core_tests COMMAND ksirk_core_tests)
endif()
