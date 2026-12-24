/*
 * Spirograph model tests: state machine, closing period, degenerate cases,
 * and the sampled points.
 */
#include <math.h>

#include <curv2d/curve.h>

#include "test_util.h"
#include "../src/spiro.h"

#define TWO_PI 6.28318530717958647692

static void test_defaults(void)
{
    Spiro s;

    spiro_init(&s);
    CHECK(s.R == 100.0);
    CHECK(s.r == 60.0);
    CHECK(s.d == 40.0);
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
    s.r = 60.5; /* non-integer radius -> fallback winding budget (20 turns) */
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
    CHECK(s.active_d == 40.0);

    /* Later changes do not affect the running trace's parameters. */
    s.R = 150.0;
    s.r = 33.0;
    s.d = 12.0;
    CHECK(s.active_R == 100.0);
    CHECK(s.active_r == 60.0);
    CHECK(s.active_d == 40.0);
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

static void test_drawn_line_ends_where_it_started(void)
{
    /* The points spiro_draw actually renders: partial trace ends at the pen,
     * complete trace ends back on its first point. */
    Spiro s;
    const curv2d_point_t *points = NULL;
    curv2d_point_t pen;
    size_t count;

    spiro_init(&s);
    CHECK(spiro_sample(&s, &points) == 0); /* no trace yet */
    spiro_start(&s);

    spiro_update(&s, 1.0);
    count = spiro_sample(&s, &points);
    CHECK(count >= 2);
    CHECK(curv2d_curve_evaluate((const curv2d_curve_t *)s.curve, s.t, &pen) ==
          CURV2D_OK);
    CHECK(fabs(points[count - 1].x - pen.x) < 1e-9);
    CHECK(fabs(points[count - 1].y - pen.y) < 1e-9);

    spiro_update(&s, 1e6);
    count = spiro_sample(&s, &points);
    CHECK_F(fabs(points[count - 1].x - points[0].x) < 1e-9, "dx=%g",
            points[count - 1].x - points[0].x);
    CHECK_F(fabs(points[count - 1].y - points[0].y) < 1e-9, "dy=%g",
            points[count - 1].y - points[0].y);
    spiro_shutdown(&s);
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
    Spiro s;

    spiro_init(&s);

    /* Worst duration case: coprime radii (97 windings).
     * The adaptive speed must bound the trace time to ~30 s instead of
     * ~3.5 min, and the completed trace (35k points) must draw. */
    s.R = 200.0;
    s.r = 97.0; /* prime: does not divide 200 */
    s.d = 60.0;
    CHECK(spiro_start(&s) == 0);
    CHECK_F(fabs(s.t_end - 97.0 * TWO_PI) < 1e-9, "t_end=%f", s.t_end);
    CHECK_F(s.speed == 20.0, "speed=%f (should hit the max)", s.speed);
    CHECK_F(s.t_end / s.speed <= 40.0, "duration=%.1fs", s.t_end / s.speed);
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
    CHECK_F(s.speed == 1.5, "speed=%f (should hit the min)", s.speed);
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

    /* The longest trace the UI allows (100 windings) samples entirely. */
    spiro_init(&s);
    s.R = 101.0; /* coprime with 100 */
    s.r = 100.0;
    s.d = 99.0;
    CHECK(spiro_start(&s) == 0);
    spiro_update(&s, 1e6);
    {
        const curv2d_point_t *points = NULL;

        CHECK(spiro_sample(&s, &points) > 36000);
    }
    CHECK(spiro_extent(&s) == 100.0);
    s.active_outer = 1;
    CHECK(spiro_extent(&s) == 300.0);
    spiro_shutdown(&s);
}

/* What was drawn stays where it was: only new samples are added. */
static void test_samples_stay_put(void)
{
    Spiro s;
    const curv2d_point_t *points = NULL;
    curv2d_point_t before[200];
    size_t count;
    unsigned trace;

    spiro_init(&s);
    CHECK(spiro_start(&s) == 0);
    trace = s.trace;
    spiro_update(&s, 0.3);
    count = spiro_sample(&s, &points);
    CHECK(count > 10 && count < 200);
    SDL_memcpy(before, points, count * sizeof(*points));
    spiro_update(&s, 0.21);
    CHECK(spiro_sample(&s, &points) > count);
    for (size_t i = 0; i + 1 < count; i++) { /* all but the pen */
        CHECK(fabs(points[i].x - before[i].x) < 1e-9 &&
              fabs(points[i].y - before[i].y) < 1e-9);
    }
    CHECK(spiro_start(&s) == 0);
    CHECK(s.trace != trace);
    spiro_shutdown(&s);
}

static void test_fast_wheel_is_sampled_densely(void)
{
    /* R=200, r=5: the wheel turns 39 times faster than t, so one sample per
     * degree would show as a polygon. */
    Spiro s;
    const curv2d_point_t *points = NULL;

    spiro_init(&s);
    s.R = 200.0;
    s.r = 5.0;
    CHECK(spiro_start(&s) == 0);
    spiro_update(&s, 1e6);
    CHECK(spiro_sample(&s, &points) == 5 * 360 + 2);
    spiro_shutdown(&s);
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
    test_drawn_line_ends_where_it_started();
    test_fast_wheel_is_sampled_densely();
    test_samples_stay_put();
    return dss_test_result("test_spiro");
}
