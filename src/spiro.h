/*
 * Dum Spiro Spero — spirograph model: an animated hypotrochoid (wheel inside)
 * or epitrochoid (wheel outside) trace.
 *
 * Uses only the public libcurv2d API: the curve is created from the current
 * (R, r, d) parameters on "Dessiner", then progressively revealed by advancing
 * the trace parameter t. For integer radii the exact closing period is
 * obtained via curv2d_trochoid_period_rational(); otherwise a fixed winding
 * budget is used.
 */
#ifndef DSS_SPIRO_H
#define DSS_SPIRO_H

#include <SDL2/SDL.h>
#include <curv2d/curve.h>

typedef struct {
    /* Current spirograph parameters (driven by the UI); they apply to the
     * NEXT "Dessiner". `outer` selects the curve family: 0 = the wheel rolls
     * INSIDE the fixed circle (hypotrochoid), 1 = OUTSIDE (epitrochoid). */
    double R; /* Fixed-circle radius. */
    double r; /* Rolling-circle radius. */
    double d; /* Pen offset from the rolling circle's centre. */
    int    outer;

    /* Parameters of the ACTIVE trace (frozen at start, so later changes
     * never distort it, e.g. while it is paused). */
    double active_R;
    double active_r;
    double active_d;
    int    active_outer;

    /* Active trace. `curve` is owned by the session; NULL before the first
     * "Dessiner". */
    curv2d_curve_t *curve;
    int    has_curve;
    int    running;
    double t;         /* Trace parameter reached so far. */
    double t_end;     /* Target parameter the trace aims for. */
    double speed;     /* Trace speed, in rad/s. */
    unsigned trace;   /* Counts "Dessiner": tells a trace from the next. */
} Spiro;

void spiro_init(Spiro *spiro);

/* Releases the owned curve (also called internally on restart). */
void spiro_shutdown(Spiro *spiro);

/* (Re)creates the trace from the current parameters and starts drawing.
 * Returns 0 on success, -1 on failure (error logged). */
int spiro_start(Spiro *spiro);

/* Freezes the current trace (the drawn part stays). */
void spiro_stop(Spiro *spiro);

/* Resumes a paused, incomplete trace. Returns 1 when the trace was actually
 * resumed, 0 otherwise (no trace, already running, or complete). */
int spiro_resume(Spiro *spiro);

/* Advances the animation when running. */
void spiro_update(Spiro *spiro, double dt_seconds);

/* Samples the traced portion of the curve: points at multiples of
 * spiro_step(), which therefore stay put as the trace grows, then exactly the
 * pen position. Returns the number of points (0 if there is nothing to draw).
 * *points stays valid until the next call or spiro_shutdown(). */
size_t spiro_sample(const Spiro *spiro, const curv2d_point_t **points);

/* The step of the trace parameter between two samples of the active trace. */
double spiro_step(const Spiro *spiro);

/* Radius of a circle, centred on the origin, holding the whole active curve. */
double spiro_extent(const Spiro *spiro);

#endif /* DSS_SPIRO_H */
