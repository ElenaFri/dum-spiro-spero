# Dum Spiro Spero — unit and integration tests (native only).
#
# Each area is a small standalone binary registered with CTest. The tests run
# headlessly (SDL dummy video driver, set via the test ENVIRONMENT) against
# the dss_core library.

set(DSS_TESTS
    test_spiro
    test_relief
    test_mesh
    test_hand
    test_scene
    test_ui
    test_font
    test_app)

foreach(test_name IN LISTS DSS_TESTS)
    add_executable(${test_name} ${test_name}.c)
    target_link_libraries(${test_name} PRIVATE dss_core)
    target_compile_options(${test_name} PRIVATE ${DSS_WARNING_FLAGS})
    add_test(NAME ${test_name} COMMAND ${test_name})
    set_tests_properties(${test_name} PROPERTIES
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
        TIMEOUT 30)
endforeach()

# The mesh tests read the model from the bundled assets.
target_compile_definitions(test_mesh PRIVATE
    DSS_ASSET_DIR="${PROJECT_BINARY_DIR}/assets")

# Smoke test: the real executable, headless, exiting by itself.
add_test(NAME app_smoke_quit COMMAND dum-spiro-spero)
set_tests_properties(app_smoke_quit PROPERTIES
    ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy;DSS_AUTOQUIT_MS=500"
    TIMEOUT 30)
