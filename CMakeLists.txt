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
add_executable(dum-spiro-spero src/main.c)

target_link_libraries(dum-spiro-spero PRIVATE curv2d::curv2d)
target_compile_options(dum-spiro-spero PRIVATE ${DSS_WARNING_FLAGS})

if(DSS_ENABLE_COVERAGE)
    if(NOT CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "DSS_ENABLE_COVERAGE requires GCC or Clang")
    endif()
    target_compile_options(dum-spiro-spero PRIVATE --coverage -g -O0)
    target_link_options(dum-spiro-spero PRIVATE --coverage)
endif()

if(EMSCRIPTEN)
    # SDL2 is provided by the Emscripten ports system (-sUSE_SDL=2): it is
    # downloaded and compiled to WebAssembly automatically on first build.
    target_compile_options(dum-spiro-spero PRIVATE -sUSE_SDL=2)
    target_link_options(dum-spiro-spero PRIVATE
        -sUSE_SDL=2
        -sALLOW_MEMORY_GROWTH=1
        --shell-file=${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html)
    # Re-emit the page when the shell or favicon changes.
    set_property(TARGET dum-spiro-spero APPEND PROPERTY
        LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html"
                    "${CMAKE_CURRENT_SOURCE_DIR}/web/favicon.svg")
    # Emit a self-contained page: dum-spiro-spero.html + .js + .wasm
    set_target_properties(dum-spiro-spero PROPERTIES SUFFIX ".html")
    # Ship the favicon next to the generated page (also picked up by CI).
    configure_file(${CMAKE_CURRENT_SOURCE_DIR}/web/favicon.svg
                   ${CMAKE_CURRENT_BINARY_DIR}/favicon.svg COPYONLY)
else()
    # Native SDL2: CMake config package when available (upstream, openSUSE),
    # pkg-config otherwise (Debian/Ubuntu libsdl2-dev).
    find_package(SDL2 CONFIG QUIET)
    if(SDL2_FOUND)
        target_link_libraries(dum-spiro-spero PRIVATE SDL2::SDL2)
    else()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
        target_link_libraries(dum-spiro-spero PRIVATE PkgConfig::SDL2)
    endif()
endif()

# ---- Tests (native only) ------------------------------------------------------
# The smoke test runs the application headlessly with SDL's dummy video driver
# and makes it exit by itself via DSS_AUTOQUIT_MS.
if(NOT EMSCRIPTEN)
    include(CTest)
    if(BUILD_TESTING)
        add_test(NAME app_smoke_quit COMMAND dum-spiro-spero)
        set_tests_properties(app_smoke_quit PROPERTIES
            ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy;DSS_AUTOQUIT_MS=500"
            TIMEOUT 30)
    endif()
endif()
