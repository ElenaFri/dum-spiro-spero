/*
 * Dum Spiro Spero — spirograph model: an animated trochoid trace.
 * See spiro.h for the contract.
 */
#include <math.h>
#include <stdlib.h>

#include <SDL2/SDL.h>

#include <curv2d/curve.h>
#include <curv2d/trochoid.h>
#include <curv2d/types.h>

#include "spiro.h"

#define SPIRO_TWO_PI 6.28318530717958647692

/* Trace resolution: one sample per degree of t. */
#define SPIRO_STEP (SPIRO_TWO_PI / 360.0)

/* Winding budget for non-integer (never-closing) radii. Unreachable from the
 * UI, whose dials are integers — defensive only. */
#define SPIRO_FALLBACK_TEND (20.0 * SPIRO_TWO_PI)

/* Adaptive speed: aim for this trace duration, clamped so short traces
 * stay watchable and extreme ones (e.g. 97 windings) complete in bounded
 * time instead of minutes at a fixed rate. */
#define SPIRO_TRACE_TARGET_S 10.0
#define SPIRO_SPEED_MIN 1.5
#define SPIRO_SPEED_MAX 20.0

typedef struct {
    curv2d_point_t *points;
    size_t          capacity; /* In points. */
} SampleBuffer;

static SampleBuffer g_sample_buffer;

static void sample_buffer_reserve(size_t count)
{
    if (count > g_sample_buffer.capacity) {
        curv2d_point_t *grown = (curv2d_point_t *)realloc(
            g_sample_buffer.points, count * sizeof(curv2d_point_t));
        if (grown != NULL) {
            g_sample_buffer.points = grown;
            g_sample_buffer.capacity = count;
        }
    }
}

void spiro_init(Spiro *spiro)
{
    spiro->R = 100.0;
    spiro->r = 60.0;
    spiro->d = 40.0;
    spiro->outer = 0;
    spiro->active_R = 0.0;
    spiro->active_r = 0.0;
    spiro->active_d = 0.0;
    spiro->active_outer = 0;
    spiro->curve = NULL;
    spiro->has_curve = 0;
    spiro->running = 0;
    spiro->t = 0.0;
    spiro->t_end = 0.0;
    spiro->speed = 3.0; /* rad/s */
}

void spiro_shutdown(Spiro *spiro)
{
    curv2d_curve_destroy(spiro->curve);
    spiro->curve = NULL;
    spiro->has_curve = 0;
    spiro->running = 0;

    free(g_sample_buffer.points);
    g_sample_buffer.points = NULL;
    g_sample_buffer.capacity = 0;
}

int spiro_start(Spiro *spiro)
{
    curv2d_status_t status;

    spiro_shutdown(spiro);

    /* Hypotrochoid (wheel inside) or epitrochoid (wheel outside). Both
     * close over 2*pi * r/gcd(R, r) since gcd(R +/- r, r) == gcd(R, r). */
    if (spiro->outer) {
        curv2d_epitrochoid_params_t params;

        params.R = spiro->R;
        params.r = spiro->r;
        params.d = spiro->d;
        status = curv2d_epitrochoid_create(&params, &spiro->curve);
    } else {
        curv2d_hypotrochoid_params_t params;

        params.R = spiro->R;
        params.r = spiro->r;
        params.d = spiro->d;
        status = curv2d_hypotrochoid_create(&params, &spiro->curve);
    }
    if (status != CURV2D_OK) {
        SDL_Log("trochoid create failed: %d", (int)status);
        return -1;
    }
    spiro->has_curve = 1;
    spiro->active_R = spiro->R;
    spiro->active_r = spiro->r;
    spiro->active_d = spiro->d;
    spiro->active_outer = spiro->outer;

    /* Exact closing period for integer radii; winding budget otherwise. */
    {
        long Ri = lround(spiro->R);
        long ri = lround(spiro->r);
        double tol = 1e-9;
        curv2d_interval_t domain;

        if (fabs(spiro->R - (double)Ri) < tol &&
            fabs(spiro->r - (double)ri) < tol &&
            curv2d_trochoid_period_rational(Ri, ri, &domain, NULL) == CURV2D_OK) {
            spiro->t_end = domain.t_max;
        } else {
            spiro->t_end = SPIRO_FALLBACK_TEND;
        }
    }

    spiro->t = 0.0;
    spiro->running = 1;

    /* Speed adapts to the trace length: ~SPIRO_TRACE_TARGET_S seconds for
     * a typical curve, bounded between SPIRO_SPEED_MIN and SPIRO_SPEED_MAX
     * (so a 97-winding mandala takes ~30 s instead of ~3.5 min, and a bare
     * circle stays slow enough to watch). */
    spiro->speed = spiro->t_end / SPIRO_TRACE_TARGET_S;
    if (spiro->speed < SPIRO_SPEED_MIN) {
        spiro->speed = SPIRO_SPEED_MIN;
    }
    if (spiro->speed > SPIRO_SPEED_MAX) {
        spiro->speed = SPIRO_SPEED_MAX;
    }
    return 0;
}

void spiro_stop(Spiro *spiro)
{
    spiro->running = 0;
}

int spiro_resume(Spiro *spiro)
{
    if (spiro->has_curve && !spiro->running && spiro->t < spiro->t_end) {
        spiro->running = 1;
        return 1;
    }
    return 0;
}

void spiro_update(Spiro *spiro, double dt_seconds)
{
    if (!spiro->running) {
        return;
    }
    spiro->t += spiro->speed * dt_seconds;
    if (spiro->t >= spiro->t_end) {
        spiro->t = spiro->t_end;
        spiro->running = 0; /* Trace complete. */
    }
}

size_t spiro_sample(const Spiro *spiro, const curv2d_point_t **points)
{
    curv2d_sample_params_t sample;
    curv2d_status_t status;
    size_t needed = 0;
    size_t count = 0;
    double spin;
    double density;

    *points = NULL;
    if (!spiro->has_curve) {
        return 0;
    }

    /* BY_COUNT includes both endpoints by contract: the last sample is z(t),
     * and the starting point again once the trace is complete. One sample per
     * degree of t, more when the small wheel spins much faster than that. */
    sample.mode = CURV2D_SAMPLE_BY_COUNT;
    sample.t_start = 0.0;
    sample.t_end = spiro->t;
    sample.step = 0.0;
    spin = (spiro->active_outer ? spiro->active_R + spiro->active_r
                                : fabs(spiro->active_R - spiro->active_r)) /
           spiro->active_r;
    density = SDL_max(1.0, ceil(spin / 8.0));
    sample.count = (size_t)(spiro->t * density / SPIRO_STEP) + 2;

    status = curv2d_sample_count(&sample, &needed);
    if (status != CURV2D_OK || needed == 0) {
        return 0;
    }

    sample_buffer_reserve(needed);
    if (g_sample_buffer.capacity < needed) {
        return 0; /* Allocation failed; skip this frame. */
    }

    status = curv2d_curve_sample(spiro->curve, &sample,
                                 g_sample_buffer.points, needed, &count);
    if (status != CURV2D_OK && status != CURV2D_ERR_NON_FINITE) {
        return 0;
    }
    *points = g_sample_buffer.points;
    return count;
}

double spiro_extent(const Spiro *spiro)
{
    /* Triangle inequality: a hypotrochoid stays within |R - r| + d of the
     * origin, an epitrochoid within R + r + d. Uses the trace's OWN
     * parameters, so a later change never rescales the drawing. */
    double extent =
        spiro->active_outer
            ? spiro->active_R + spiro->active_r + spiro->active_d
            : fabs(spiro->active_R - spiro->active_r) + spiro->active_d;

    return SDL_max(extent, 1e-6); /* a point: avoid a huge scale */
}
