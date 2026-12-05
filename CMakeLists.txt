cmake_minimum_required(VERSION 3.22)
project(Gomoku VERSION 0.1.0 LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# Global settings
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# GomokuFlags — compile/link flags applied to our targets only.
# Third-party libs (sqlite3, gtest) are deliberately excluded.
# ---------------------------------------------------------------------------
add_library(GomokuFlags INTERFACE)
target_compile_options(GomokuFlags INTERFACE
    -Wall -Wextra
    $<$<CONFIG:Release>:-O2;-Werror;-DNDEBUG>
    $<$<CONFIG:Debug>:-g>
    $<$<CONFIG:Sanitize>:-g;-fsanitize=address>
)
target_link_options(GomokuFlags INTERFACE
    $<$<CONFIG:Sanitize>:-fsanitize=address>
)

# macOS: link against Homebrew Clang's own libc++ to match SFML's ABI.
if(APPLE AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    get_filename_component(_clang_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
    get_filename_component(_clang_prefix "${_clang_bin}" DIRECTORY)
    if(EXISTS "${_clang_prefix}/lib/c++")
        target_link_options(GomokuFlags INTERFACE
            "LINKER:-L${_clang_prefix}/lib/c++"
            "LINKER:-rpath,${_clang_prefix}/lib/c++"
        )
    endif()
endif()

# ---------------------------------------------------------------------------
# Dependencies
# ---------------------------------------------------------------------------
include(FetchContent)

# SQLite3 — prefer system install, fall back to amalgamation from source
find_package(SQLite3 QUIET)
# CMake's FindSQLite3 module exposes the imported target SQLite::SQLite3, while
# this file links SQLite3::SQLite3 everywhere. Normalise the name when the
# system install wins, otherwise the alias below is never created and the
# generate step fails on an undefined target.
if(TARGET SQLite::SQLite3 AND NOT TARGET SQLite3::SQLite3)
    add_library(SQLite3::SQLite3 ALIAS SQLite::SQLite3)
endif()
if(NOT TARGET SQLite3::SQLite3)
    message(STATUS "SQLite3 target unavailable — fetching amalgamation 3.47.2")
    FetchContent_Declare(
        sqlite3_src
        URL      https://www.sqlite.org/2024/sqlite-amalgamation-3470200.zip
        URL_HASH SHA256=aa73d8748095808471deaa8e6f34aa700e37f2f787f4425744f53fdd15a89c40
    )
    FetchContent_MakeAvailable(sqlite3_src)
    add_library(SQLite3_amalg STATIC ${sqlite3_src_SOURCE_DIR}/sqlite3.c)
    target_include_directories(SQLite3_amalg PUBLIC ${sqlite3_src_SOURCE_DIR})
    add_library(SQLite3::SQLite3 ALIAS SQLite3_amalg)
endif()

# SFML 3 — prefer system install, fall back to building from source
find_package(SFML 3 QUIET COMPONENTS Graphics Window System)
if(NOT SFML_FOUND)
    message(STATUS "SFML 3 not found via find_package — fetching 3.0.2 from source (one-time, ~5 min)")
    FetchContent_Declare(
        SFML
        GIT_REPOSITORY https://github.com/SFML/SFML.git
        GIT_TAG        3.0.2
        GIT_SHALLOW    TRUE
    )
    set(SFML_BUILD_EXAMPLES   OFF CACHE BOOL "" FORCE)
    set(SFML_BUILD_DOC        OFF CACHE BOOL "" FORCE)
    set(SFML_BUILD_TEST_SUITE OFF CACHE BOOL "" FORCE)
    set(SFML_BUILD_AUDIO      OFF CACHE BOOL "" FORCE)
    set(SFML_BUILD_NETWORK    OFF CACHE BOOL "" FORCE)
    set(SFML_USE_SYSTEM_DEPS  OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(SFML)
endif()

# Google Test — fetched at configure time, no manual install needed
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.14.0
    GIT_SHALLOW    TRUE
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# ---------------------------------------------------------------------------
# GomokuShared — one static library for code shared by both binaries.
# Contains: core, protocol, ai.  No SFML, no SQLite.
# ---------------------------------------------------------------------------
file(GLOB_RECURSE SHARED_SOURCES CONFIGURE_DEPENDS
    src/core/*.cpp
    src/protocol/*.cpp
    src/ai/*.cpp
)
list(FILTER SHARED_SOURCES EXCLUDE REGEX ".*\\.test\\.cpp$")

add_library(GomokuShared STATIC ${SHARED_SOURCES})
target_include_directories(GomokuShared PUBLIC src)
target_link_libraries(GomokuShared PRIVATE GomokuFlags)

# ---------------------------------------------------------------------------
# GUI sources — compiled into Gomoku and GomokuTests (not the engine).
# ---------------------------------------------------------------------------
file(GLOB_RECURSE GUI_SOURCES CONFIGURE_DEPENDS
    src/app/*.cpp
    src/screens/*.cpp
    src/storage/*.cpp
)
list(FILTER GUI_SOURCES EXCLUDE REGEX ".*\\.test\\.cpp$")

# ---------------------------------------------------------------------------
# GomokuEngine — AI engine binary (no SFML, no SQLite)
# ---------------------------------------------------------------------------
add_executable(GomokuEngine src/engine/main.cpp)
target_include_directories(GomokuEngine PRIVATE src)
target_link_libraries(GomokuEngine PRIVATE GomokuFlags GomokuShared)

if(NOT APPLE)
    target_link_options(GomokuEngine PRIVATE -static-libstdc++ -static-libgcc)
endif()

# ---------------------------------------------------------------------------
# Gomoku — GUI binary
# ---------------------------------------------------------------------------
add_executable(Gomoku src/main.cpp ${GUI_SOURCES})
target_include_directories(Gomoku PRIVATE src)
target_link_libraries(Gomoku PRIVATE
    GomokuFlags GomokuShared
    SFML::Graphics SFML::Window SFML::System
    SQLite3::SQLite3
)
target_compile_definitions(Gomoku PRIVATE
    "GOMOKU_ENGINE_PATH=\"$<TARGET_FILE:GomokuEngine>\""
)

if(NOT APPLE)
    target_link_options(Gomoku PRIVATE -static-libstdc++ -static-libgcc)
endif()

# Copy DejaVu Sans font into assets/fonts/ after building the GUI binary.
set(_DEJAVU_FONT "")
foreach(_path
    "/usr/share/fonts/dejavu/DejaVuSans.ttf"
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    "/System/Library/Fonts/Supplemental/DejaVu Sans.ttf"
)
    if(EXISTS "${_path}" AND _DEJAVU_FONT STREQUAL "")
        set(_DEJAVU_FONT "${_path}")
    endif()
endforeach()

if(_DEJAVU_FONT)
    add_custom_command(TARGET Gomoku POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_SOURCE_DIR}/assets/fonts
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_DEJAVU_FONT}" ${CMAKE_SOURCE_DIR}/assets/fonts/DejaVuSans.ttf
        COMMENT "Copying DejaVu Sans → assets/fonts/DejaVuSans.ttf"
        VERBATIM
    )
else()
    message(WARNING "DejaVu Sans not found — assets/fonts/ will not be populated")
endif()

# ---------------------------------------------------------------------------
# GomokuBench — headless self-play benchmark (no SFML, no SQLite)
# ---------------------------------------------------------------------------
add_executable(GomokuBench src/bench/main.cpp)
target_include_directories(GomokuBench PRIVATE src)
target_link_libraries(GomokuBench PRIVATE GomokuFlags GomokuShared)

if(NOT APPLE)
    target_link_options(GomokuBench PRIVATE -static-libstdc++ -static-libgcc)
endif()

# ---------------------------------------------------------------------------
# GomokuTests — all *.test.cpp files across the whole src/ tree
# ---------------------------------------------------------------------------
enable_testing()

file(GLOB_RECURSE TEST_SOURCES CONFIGURE_DEPENDS src/*.test.cpp)

if(TEST_SOURCES)
    add_executable(GomokuTests ${TEST_SOURCES} ${GUI_SOURCES})
    target_include_directories(GomokuTests PRIVATE src)
    target_link_libraries(GomokuTests PRIVATE
        GomokuFlags GomokuShared
        SFML::Graphics SFML::Window SFML::System
        SQLite3::SQLite3
        GTest::gtest_main
    )
    target_compile_definitions(GomokuTests PRIVATE
        "GOMOKU_ENGINE_PATH=\"$<TARGET_FILE:GomokuEngine>\""
    )
    include(GoogleTest)
    gtest_add_tests(TARGET GomokuTests)
else()
    message(STATUS "GomokuTests: no test sources found — target skipped")
endif()

# ---------------------------------------------------------------------------
