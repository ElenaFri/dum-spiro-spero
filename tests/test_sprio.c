/*
 * Spirograph model tests: state machine, closing period, degenerate cases,
 * and the draw path against a headless renderer.
 */
#include <math.h>

#include "test_util.h"
#include "../src/spiro.h"

#define TWO_PI 6.28318530717958647692

static void test_defaults(void)
{
    Spiro s;

    spiro_init(&s);
    CHECK(s.R == 100.0);
    CHECK(s.r == 60.0);
    CHECK(s.d == 60.0);
    CHECK(s.has_curve == 0);
    CHECK(s.running == 0);
    CHECK(s.t == 0.0);
}

static void test_start_closes_for_integer_ratio(void)
{
    Spiro s;

    spiro_init(&s);
    /* R=100, r=60: gcd 20 -> the curve closes over t in [0, 2*pi*3]. */
    CHECK(spiro_start(&s) == 0);
    CHECK(s.has_curve == 1);
    CHECK(s.running == 1);
    CHECK(s.t == 0.0);
    CHECK_F(fabs(s.t_end - 3.0 * TWO_PI) < 1e-9, "t_end=%f", s.t_end);
    spiro_shutdown(&s);
}

static void test_start_fallback_for_non_integer_ratio(void)
{
    Spiro s;

    spiro_init(&s);
    s.r = 60.5; /* R:r irrational -> fallback winding budget (20 turns). */
    CHECK(spiro_start(&s) == 0);
    CHECK_F(fabs(s.t_end - 20.0 * TWO_PI) < 1e-9, "t_end=%f", s.t_end);
    spiro_shutdown(&s);
}

static void test_start_rejects_invalid_params(void)
{
    Spiro s;

    spiro_init(&s);
    s.R = 0.0;
    CHECK(spiro_start(&s) == -1);
    CHECK(s.has_curve == 0);

    s.R = -5.0;
    s.r = 0.0;
    CHECK(spiro_start(&s) == -1);
    CHECK(s.has_curve == 0);
    spiro_shutdown(&s);
}

static void test_update_advances_and_completes(void)
{
    Spiro s;

    spiro_init(&s);
    spiro_start(&s);
    spiro_update(&s, 1.0);
    CHECK_F(fabs(s.t - s.speed) < 1e-9, "t=%f", s.t);
    CHECK(s.running == 1);

    spiro_update(&s, 1e6); /* Way past the end: clamp and complete. */
    CHECK(s.t == s.t_end);
    CHECK(s.running == 0);
    spiro_shutdown(&s);
}

static void test_update_ignored_when_not_running(void)
{
    Spiro s;

    spiro_init(&s);
    spiro_start(&s);
    spiro_stop(&s);
    {
        double t_frozen = s.t;

        spiro_update(&s, 1.0);
        CHECK(s.t == t_frozen);
    }
    spiro_shutdown(&s);
}

static void test_restart_resets(void)
{
    Spiro s;

    spiro_init(&s);
    spiro_start(&s);
    spiro_update(&s, 1.0);
    spiro_stop(&s);
    CHECK(spiro_start(&s) == 0);
    CHECK(s.t == 0.0);
    CHECK(s.running == 1);
    spiro_shutdown(&s);
}

static void test_draw_paths(void)
{
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Rect canvas = {300, 0, 500, 600};
    Spiro s;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }

    spiro_init(&s);
    /* No curve yet: early return, no crash. */
    spiro_draw(&s, renderer, canvas);

    /* Regular trace. */
    spiro_start(&s);
    spiro_update(&s, 1.0);
    spiro_draw(&s, renderer, canvas);

    /* Degenerate extent (R == r, d == 0): the point curve still draws. */
    s.R = 50.0;
    s.r = 50.0;
    s.d = 0.0;
    spiro_start(&s);
    spiro_draw(&s, renderer, canvas);

    spiro_shutdown(&s);
    dss_test_teardown(window, renderer);
}

int main(void)
{
    test_defaults();
    test_start_closes_for_integer_ratio();
    test_start_fallback_for_non_integer_ratio();
    test_start_rejects_invalid_params();
    test_update_advances_and_completes();
    test_update_ignored_when_not_running();
    test_restart_resets();
    test_draw_paths();
    return dss_test_result("test_sprio");
}
