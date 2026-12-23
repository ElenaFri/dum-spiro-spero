/*
 * Spirograph model tests: state machine, closing period, degenerate cases,
 * and the draw path against a headless renderer.
 */
#include <math.h>

#include <curv2d/curve.h>
#include <curv2d/trochoid.h>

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

static void test_resume(void)
{
    Spiro s;

    spiro_init(&s);
    /* No trace: resume is a no-op. */
    CHECK(spiro_resume(&s) == 0);

    /* Pause then resume an incomplete trace. */
    spiro_start(&s);
    spiro_update(&s, 0.5);
    spiro_stop(&s);
    {
        double t_frozen = s.t;

        CHECK(spiro_resume(&s) == 1);
        CHECK(s.running == 1);
        spiro_update(&s, 0.5);
        CHECK(s.t > t_frozen);

        /* Already running: no-op. */
        CHECK(spiro_resume(&s) == 0);
    }

    /* Completed trace: resume refused. */
    spiro_update(&s, 1e6);
    CHECK(s.running == 0);
    CHECK(s.t == s.t_end);
    CHECK(spiro_resume(&s) == 0);
    CHECK(s.running == 0);
    spiro_shutdown(&s);
}

static void test_active_params_frozen(void)
{
    Spiro s;

    spiro_init(&s);
    spiro_start(&s);
    CHECK(s.active_R == 100.0);
    CHECK(s.active_r == 60.0);
    CHECK(s.active_d == 60.0);

    /* Live slider changes do not affect the running trace's parameters. */
    s.R = 150.0;
    s.r = 33.0;
    s.d = 12.0;
    CHECK(s.active_R == 100.0);
    CHECK(s.active_r == 60.0);
    CHECK(s.active_d == 60.0);
    spiro_shutdown(&s);
}

static void test_closes_exactly_at_period(void)
{
    Spiro s;
    curv2d_point_t p_start;
    curv2d_point_t p_end;
    curv2d_point_t p_before;

    spiro_init(&s);
    spiro_start(&s); /* R=100, r=60: exact closing period 6*pi. */

    CHECK(curv2d_curve_evaluate((const curv2d_curve_t *)s.curve, 0.0,
                                &p_start) == CURV2D_OK);
    CHECK(curv2d_curve_evaluate((const curv2d_curve_t *)s.curve, s.t_end,
                                &p_end) == CURV2D_OK);
    /* At the end of the trace, the pen is back at the starting point. */
    CHECK_F(fabs(p_start.x - p_end.x) < 1e-9, "dx=%g", p_start.x - p_end.x);
    CHECK_F(fabs(p_start.y - p_end.y) < 1e-9, "dy=%g", p_start.y - p_end.y);

    /* One degree before the period: NOT back at the start — the trace must
     * not stop even a step early. */
    CHECK(curv2d_curve_evaluate((const curv2d_curve_t *)s.curve,
                                s.t_end - TWO_PI / 360.0,
                                &p_before) == CURV2D_OK);
    CHECK(fabs(p_start.x - p_before.x) + fabs(p_start.y - p_before.y) > 1e-6);
    spiro_shutdown(&s);
}

static void test_final_sample_is_the_closing_point(void)
{
    /* The draw path samples BY_COUNT over [0, t], so the LAST sampled vertex
     * is exactly z(t). Replicate the mechanism at completion and verify the
     * line joins precisely at the starting point. */
    Spiro s;
    curv2d_point_t pts[1200];
    curv2d_sample_params_t sample;
    curv2d_point_t p_start;
    size_t count = 0;

    spiro_init(&s);
    spiro_start(&s);
    s.t = s.t_end; /* completed trace */

    sample.mode = CURV2D_SAMPLE_BY_COUNT;
    sample.t_start = 0.0;
    sample.t_end = s.t;
    sample.step = 0.0;
    sample.count = (size_t)(s.t / (TWO_PI / 360.0)) + 2;

    CHECK(curv2d_curve_sample((const curv2d_curve_t *)s.curve, &sample, pts,
                              1200, &count) == CURV2D_OK);
    CHECK(count == sample.count);

    CHECK(curv2d_curve_evaluate((const curv2d_curve_t *)s.curve, 0.0,
                                &p_start) == CURV2D_OK);
    CHECK_F(fabs(pts[count - 1].x - p_start.x) < 1e-9,
            "dx=%g", pts[count - 1].x - p_start.x);
    CHECK_F(fabs(pts[count - 1].y - p_start.y) < 1e-9,
            "dy=%g", pts[count - 1].y - p_start.y);
    spiro_shutdown(&s);
}

static void test_by_step_also_closes(void)
{
    /* libcurv2d's BY_STEP snaps span/step to an integer when near-exact
     * (CURV2D_SAMPLE_EPS, API_DESIGN.md §7.1), so even the R=20, r=11 case —
     * where a naive fixed grid falls a degree short — lands its last sample
     * exactly on the closing point. Both sampling modes close; spiro_draw
     * uses BY_COUNT for the by-contract endpoint guarantee. */
    curv2d_hypotrochoid_params_t params = {20.0, 11.0, 60.0};
    curv2d_curve_t *curve = NULL;
    curv2d_sample_params_t sample;
    curv2d_point_t pts[4200];
    curv2d_point_t p_end;
    curv2d_interval_t domain;
    size_t count = 0;

    CHECK(curv2d_hypotrochoid_create(&params, &curve) == CURV2D_OK);
    CHECK(curv2d_trochoid_period_rational(20, 11, &domain, NULL) == CURV2D_OK);
    CHECK(curv2d_curve_evaluate(curve, domain.t_max, &p_end) == CURV2D_OK);

    sample.mode = CURV2D_SAMPLE_BY_STEP;
    sample.t_start = 0.0;
    sample.t_end = domain.t_max;
    sample.step = TWO_PI / 360.0;
    sample.count = 0;
    CHECK(curv2d_curve_sample(curve, &sample, pts, 4200, &count) == CURV2D_OK);
    CHECK(count >= 2);
    CHECK_F(fabs(pts[count - 1].x - p_end.x) + fabs(pts[count - 1].y - p_end.y)
                 < 1e-9,
            "ecart=%.3g",
            fabs(pts[count - 1].x - p_end.x) + fabs(pts[count - 1].y - p_end.y));

    curv2d_curve_destroy(curve);
}

static void test_epitrochoid_mode(void)
{
    Spiro s;
    curv2d_point_t p_start;
    curv2d_point_t p_end;

    spiro_init(&s);
    s.outer = 1;
    CHECK(spiro_start(&s) == 0);
    CHECK(s.has_curve == 1);
    CHECK(s.active_outer == 1);

    /* Same closing period as the hypotrochoid: gcd(R + r, r) == gcd(R, r). */
    CHECK_F(fabs(s.t_end - 3.0 * TWO_PI) < 1e-9, "t_end=%f", s.t_end);
    CHECK(curv2d_curve_evaluate((const curv2d_curve_t *)s.curve, 0.0,
                                &p_start) == CURV2D_OK);
    CHECK(curv2d_curve_evaluate((const curv2d_curve_t *)s.curve, s.t_end,
                                &p_end) == CURV2D_OK);
    CHECK_F(fabs(p_start.x - p_end.x) < 1e-9, "dx=%g", p_start.x - p_end.x);
    CHECK_F(fabs(p_start.y - p_end.y) < 1e-9, "dy=%g", p_start.y - p_end.y);

    /* Mode is frozen at start: flipping `outer` afterwards does not change
     * the active trace. */
    s.outer = 0;
    CHECK(s.active_outer == 1);

    /* Epitrochoid with invalid parameters is rejected too. */
    spiro_shutdown(&s);
    s.outer = 1;
    s.R = 0.0;
    CHECK(spiro_start(&s) == -1);
    CHECK(s.has_curve == 0);
    spiro_shutdown(&s);
}

static void test_extreme_configurations(void)
{
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Rect canvas = {300, 0, 500, 600};
    Spiro s;

    spiro_init(&s);

    /* Worst duration case: consecutive integers are coprime (97 windings).
     * The adaptive speed must bound the trace time to ~30 s instead of
     * ~3.5 min, and the completed trace (35k points) must draw. */
    s.R = 200.0;
    s.r = 97.0;
    s.d = 60.0;
    CHECK(spiro_start(&s) == 0);
    CHECK_F(fabs(s.t_end - 97.0 * TWO_PI) < 1e-9, "t_end=%f", s.t_end);
    CHECK_F(s.speed == 20.0, "speed=%f (doit etre borne au max)", s.speed);
    CHECK_F(s.t_end / s.speed <= 40.0, "duree=%.1fs", s.t_end / s.speed);
    spiro_update(&s, 1e6);
    CHECK(s.t == s.t_end);
    spiro_shutdown(&s);

    /* Shortest case: a bare circle stays slow enough to watch (speed floor). */
    spiro_init(&s);
    s.R = 200.0;
    s.r = 5.0; /* gcd 5 -> a single winding */
    s.d = 0.0;
    CHECK(spiro_start(&s) == 0);
    CHECK_F(fabs(s.t_end - TWO_PI) < 1e-9, "t_end=%f", s.t_end);
    CHECK_F(s.speed == 1.5, "speed=%f (doit etre borne au min)", s.speed);
    spiro_shutdown(&s);

    /* Wheel larger than the ring, outside mode: legitimate epitrochoid. */
    spiro_init(&s);
    s.outer = 1;
    s.R = 20.0;
    s.r = 100.0; /* gcd(120,100)=20 -> 5 windings */
    s.d = 0.0;
    CHECK(spiro_start(&s) == 0);
    CHECK_F(fabs(s.t_end - 5.0 * TWO_PI) < 1e-9, "t_end=%f", s.t_end);
    spiro_shutdown(&s);

    /* The big trace needs a renderer for the draw path. */
    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    spiro_init(&s);
    s.R = 101.0; /* coprime with 100: 100 windings */
    s.r = 100.0;
    s.d = 200.0;
    CHECK(spiro_start(&s) == 0);
    spiro_update(&s, 1e6);
    spiro_draw(&s, renderer, canvas); /* 36k points: must not fail */
    spiro_shutdown(&s);

    dss_test_teardown(window, renderer);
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
    test_resume();
    test_active_params_frozen();
    test_epitrochoid_mode();
    test_extreme_configurations();
    test_closes_exactly_at_period();
    test_final_sample_is_the_closing_point();
    test_by_step_also_closes();
    test_draw_paths();
    return dss_test_result("test_sprio");
}
