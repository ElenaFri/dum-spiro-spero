cmake_minimum_required(VERSION 3.16)

project(dum-spiro-spero
    VERSION 0.1.0
    DESCRIPTION "Interactive exploration of 2D parametric curves and spirograph patterns"
    LANGUAGES C)

# ---- ISO C17, no compiler extensions ---------------------------------------
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

# ---- libcurv2d (external project, referenced in place, never copied) --------
set(DSS_CURV2D_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../libcurv2d" CACHE PATH
    "Path to a libcurv2d source checkout")
if(NOT EXISTS "${DSS_CURV2D_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR
        "libcurv2d not found at '${DSS_CURV2D_SOURCE_DIR}'. "
        "Set DSS_CURV2D_SOURCE_DIR to a libcurv2d checkout.")
endif()

# Consume libcurv2d as a CMake subproject, building only the pieces we use.
set(CURV2D_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(CURV2D_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(CURV2D_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CURV2D_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CURV2D_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${DSS_CURV2D_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/libcurv2d")

# ---- Warning set for application code ---------------------------------------
option(DSS_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(DSS_ENABLE_COVERAGE "Instrument application code for coverage (GCC/Clang)" OFF)

set(DSS_WARNING_FLAGS "")
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set(DSS_WARNING_FLAGS -Wall -Wextra -Wpedantic -Wshadow)
    if(DSS_WARNINGS_AS_ERRORS)
        list(APPEND DSS_WARNING_FLAGS -Werror)
    endif()
endif()

# ---- Application -------------------------------------------------------------
# Core: all application logic, unit-tested. The executable (main.c) is a thin
# platform shell.
add_library(dss_core STATIC
    src/app.c
    src/font.c
    src/hand.c
    src/mesh.c
    src/relief.c
    src/scene.c
    src/spiro.c
    src/ui.c)

# Bundle the assets (font, pictures) into the build directory: the WASM build
# packs them into the virtual filesystem, the native app loads them from disk.
# configure_file() makes a modified asset be copied again by the next build.
file(GLOB_RECURSE DSS_ASSETS CONFIGURE_DEPENDS
     RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} assets/*)
foreach(asset IN LISTS DSS_ASSETS)
    configure_file(${asset} ${asset} COPYONLY)
endforeach()

target_link_libraries(dss_core PUBLIC curv2d::curv2d)
target_compile_options(dss_core PRIVATE ${DSS_WARNING_FLAGS})

add_executable(dum-spiro-spero src/main.c)
target_link_libraries(dum-spiro-spero PRIVATE dss_core)
target_compile_options(dum-spiro-spero PRIVATE ${DSS_WARNING_FLAGS})

if(DSS_ENABLE_COVERAGE)
    if(NOT CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "DSS_ENABLE_COVERAGE requires GCC or Clang")
    endif()
    # PUBLIC: the instrumented core propagates --coverage to every consumer
    # (executable + tests); gcovr filters the report down to src/.
    target_compile_options(dss_core PUBLIC --coverage -g -O0)
    target_link_options(dss_core PUBLIC --coverage)
endif()

if(EMSCRIPTEN)
    # SDL2, SDL2_ttf and SDL2_image are provided by the Emscripten ports
    # system (-sUSE_SDL...=2): they are downloaded and compiled to
    # WebAssembly automatically on first build. The bundled font and pictures
    # are packed into the virtual filesystem via --preload-file.
    # PUBLIC: the port flags must also reach main.c at compile time
    # (emcc exposes the port headers through -sUSE_SDL=2/-sUSE_SDL_TTF=2).
    target_compile_options(dss_core PUBLIC -sUSE_SDL=2 -sUSE_SDL_TTF=2
        -sUSE_SDL_IMAGE=2 -sSDL2_IMAGE_FORMATS=png,jpg)
    target_compile_definitions(dss_core PRIVATE
        DSS_FONT_PATH="assets/fonts/OpenSans-Regular.ttf"
        DSS_ASSET_DIR="assets")
    target_link_options(dum-spiro-spero PRIVATE
        -sUSE_SDL=2
        -sUSE_SDL_TTF=2
        -sUSE_SDL_IMAGE=2
        -sSDL2_IMAGE_FORMATS=png,jpg
        -sALLOW_MEMORY_GROWTH=1
        --shell-file=${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html
        "SHELL:--preload-file assets")
    # Re-emit the page when the shell, the favicon or an asset changes.
    list(TRANSFORM DSS_ASSETS PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/"
         OUTPUT_VARIABLE DSS_ASSET_PATHS)
    set_property(TARGET dum-spiro-spero APPEND PROPERTY LINK_DEPENDS
        ${DSS_ASSET_PATHS})
    set_property(TARGET dum-spiro-spero APPEND PROPERTY
        LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html"
                    "${CMAKE_CURRENT_SOURCE_DIR}/web/favicon.svg")
    # Emit a self-contained page: dum-spiro-spero.html + .js + .wasm + .data
    set_target_properties(dum-spiro-spero PROPERTIES SUFFIX ".html")
    # Ship the favicon next to the generated page (also picked up by CI).
    configure_file(${CMAKE_CURRENT_SOURCE_DIR}/web/favicon.svg
                   ${CMAKE_CURRENT_BINARY_DIR}/favicon.svg COPYONLY)
else()
    # Native SDL2 / SDL2_ttf: CMake config package when available (upstream,
    # openSUSE), pkg-config otherwise (Debian/Ubuntu libsdl2*-dev).
    find_package(SDL2 CONFIG QUIET)
    if(SDL2_FOUND)
        target_link_libraries(dss_core PUBLIC SDL2::SDL2)
    else()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
        target_link_libraries(dss_core PUBLIC PkgConfig::SDL2)
    endif()

    find_package(SDL2_ttf CONFIG QUIET)
    if(SDL2_ttf_FOUND)
        target_link_libraries(dss_core PUBLIC SDL2_ttf::SDL2_ttf)
    else()
        if(NOT PkgConfig_FOUND)
            find_package(PkgConfig REQUIRED)
        endif()
        pkg_check_modules(SDL2_ttf REQUIRED IMPORTED_TARGET SDL2_ttf)
        target_link_libraries(dss_core PUBLIC PkgConfig::SDL2_ttf)
    endif()

    find_package(SDL2_image CONFIG QUIET)
    if(SDL2_image_FOUND)
        target_link_libraries(dss_core PUBLIC SDL2_image::SDL2_image)
    else()
        if(NOT PkgConfig_FOUND)
            find_package(PkgConfig REQUIRED)
        endif()
        pkg_check_modules(SDL2_image REQUIRED IMPORTED_TARGET SDL2_image)
        target_link_libraries(dss_core PUBLIC PkgConfig::SDL2_image)
    endif()

    # Assets are loaded from the build tree (works from any CWD).
    target_compile_definitions(dss_core PRIVATE
        DSS_FONT_PATH="${CMAKE_CURRENT_BINARY_DIR}/assets/fonts/OpenSans-Regular.ttf"
        DSS_ASSET_DIR="${CMAKE_CURRENT_BINARY_DIR}/assets")
endif()

# ---- Tests (native only) ------------------------------------------------------
# The smoke test runs the real application headlessly (SDL dummy video
# driver, auto-quit); the unit tests drive the core modules and the App with
# synthetic SDL events.
if(NOT EMSCRIPTEN)
    include(CTest)
    if(BUILD_TESTING)
        add_subdirectory(tests)
    endif()
endif()
