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
set(DSS_WARNING_FLAGS "")
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set(DSS_WARNING_FLAGS -Wall -Wextra -Wpedantic -Wshadow)
endif()

# ---- Application -------------------------------------------------------------
add_executable(dum-spiro-spero src/main.c)

target_link_libraries(dum-spiro-spero PRIVATE curv2d::curv2d)
target_compile_options(dum-spiro-spero PRIVATE ${DSS_WARNING_FLAGS})

if(EMSCRIPTEN)
    # SDL2 is provided by the Emscripten ports system (-sUSE_SDL=2): it is
    # downloaded and compiled to WebAssembly automatically on first build.
    target_compile_options(dum-spiro-spero PRIVATE -sUSE_SDL=2)
    target_link_options(dum-spiro-spero PRIVATE
        -sUSE_SDL=2
        -sALLOW_MEMORY_GROWTH=1
        --shell-file=${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html)
    # Emit a self-contained page: dum-spiro-spero.html + .js + .wasm
    set_target_properties(dum-spiro-spero PROPERTIES SUFFIX ".html")
else()
    # Native SDL2 (e.g. system package or a prefix passed via CMAKE_PREFIX_PATH).
    find_package(SDL2 CONFIG REQUIRED)
    target_link_libraries(dum-spiro-spero PRIVATE SDL2::SDL2)
endif()
