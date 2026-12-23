/*
 * Dum Spiro Spero — sober UI widgets (buttons, sliders) on SDL2.
 * See ui.h for the contract.
 */
#include <math.h>
#include <stdio.h>

#include <SDL2/SDL.h>

#include "font.h"
#include "ui.h"

#define UI_TWO_PI 6.28318530717958647692

#define BUTTON_H     36
#define SLIDER_TRACK_H 10
#define SLIDER_HANDLE_W 10
#define SLIDER_HANDLE_H 20

/* Icon geometry (mode button): a large diagram on top of the label. The
 * wheel rolls along the ring — tangentially correct — and the animation
 * plays only while the (enabled) button is hovered. */
#define ICON_AREA_H 100
#define ICON_RING_R 30.0f
#define ICON_WHEEL_R 10.0f
#define ICON_SEGMENTS 48
#define ICON_ORBIT_MS 4000
#define ICON_REST_ANGLE 1.57079632679f /* resting pose: wheel at the bottom */

/* Pen diagram geometry (slider icon): wheel + arm + pen dot. */
#define PEN_DIAGRAM_H 44
#define PEN_WHEEL_R 14.0f
#define PEN_ARM_MAX 250.0f

void ui_theme_default(UiTheme *t)
{
    t->bg.r = 16;  t->bg.g = 18;  t->bg.b = 26;  t->bg.a = 255;   /* #10121a */
    t->panel.r = 22; t->panel.g = 26; t->panel.b = 36; t->panel.a = 255; /* #161a24 */
    t->border.r = 35; t->border.g = 42; t->border.b = 56; t->border.a = 255; /* #232a38 */
    t->text.r = 214; t->text.g = 218; t->text.b = 227; t->text.a = 255;  /* #d6dae3 */
    t->dim.r = 138;  t->dim.g = 147;  t->dim.b = 163; t->dim.a = 255;   /* #8a93a3 */
    t->widget.r = 36; t->widget.g = 41; t->widget.b = 56; t->widget.a = 255; /* #242938 */
    t->hover.r = 44; t->hover.g = 51;  t->hover.b = 68; t->hover.a = 255; /* #2c3344 */
    t->accent.r = 255; t->accent.g = 179; t->accent.b = 0; t->accent.a = 255; /* #ffb300 */
    t->curve.r = 255; t->curve.g = 179; t->curve.b = 0; t->curve.a = 255;
}

static int point_in_rect(int x, int y, const SDL_Rect *rect)
{
    return x >= rect->x && x < rect->x + rect->w &&
           y >= rect->y && y < rect->y + rect->h;
}

/* ---- Buttons ------------------------------------------------------------------ */

static int button_hovered(const UiButton *button)
{
    int mx = 0;
    int my = 0;

    SDL_GetMouseState(&mx, &my);
    return point_in_rect(mx, my, &button->rect);
}

int ui_button_event(UiButton *button, const SDL_Event *event)
{
    if (event->type == SDL_MOUSEBUTTONDOWN &&
        event->button.button == SDL_BUTTON_LEFT &&
        button->enabled &&
        point_in_rect(event->button.x, event->button.y, &button->rect)) {
        return 1;
    }
    return 0;
}

static void ui_draw_circle(SDL_Renderer *renderer, float cx, float cy,
                           float radius, SDL_Color color)
{
    SDL_FPoint pts[ICON_SEGMENTS + 1];
    int i;

    for (i = 0; i <= ICON_SEGMENTS; i++) {
        float a = (float)UI_TWO_PI * (float)i / (float)ICON_SEGMENTS;

        pts[i].x = cx + radius * cosf(a);
        pts[i].y = cy + radius * sinf(a);
    }
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderDrawLinesF(renderer, pts, ICON_SEGMENTS + 1);
}

/* Orbit angle of the wheel around the ring: animated while hovered (and
 * enabled), static resting pose otherwise. */
static float icon_orbit_angle(const UiButton *button)
{
    if (button->enabled && button_hovered(button)) {
        Uint32 ticks = SDL_GetTicks();

        return (float)UI_TWO_PI * (float)(ticks % ICON_ORBIT_MS) /
               (float)ICON_ORBIT_MS;
    }
    return ICON_REST_ANGLE;
}

/* Draws the mode diagram: the fixed circle, the wheel rolling inside or
 * outside of it (tangent, with its true rolling rotation shown by a spoke
 * and pen dot). Centred horizontally, in the top ICON_AREA_H of the
 * button. */
static void ui_button_draw_icon(SDL_Renderer *renderer, const UiButton *button,
                                const UiTheme *theme)
{
    float cx = (float)button->rect.x + (float)button->rect.w / 2.0f;
    float cy = (float)button->rect.y + (float)ICON_AREA_H / 2.0f;
    int inside = button->icon == UI_BUTTON_ICON_WHEEL_INSIDE;
    float orbit = inside ? (ICON_RING_R - ICON_WHEEL_R)
                         : (ICON_RING_R + ICON_WHEEL_R);
    float theta = icon_orbit_angle(button);
    float wx = cx + orbit * cosf(theta);
    float wy = cy + orbit * sinf(theta);
    /* True rolling rotation of the wheel (matches the trochoid math). */
    float ratio = inside ? -(ICON_RING_R - ICON_WHEEL_R) / ICON_WHEEL_R
                          : (ICON_RING_R + ICON_WHEEL_R) / ICON_WHEEL_R;
    float phi = ratio * theta;
    SDL_Color ring = button->enabled ? theme->text : theme->dim;
    SDL_Color wheel = button->enabled ? theme->accent : theme->dim;
    SDL_FRect pen;

    ui_draw_circle(renderer, cx, cy, ICON_RING_R, ring);
    ui_draw_circle(renderer, wx, wy, ICON_WHEEL_R, wheel);

    /* Spoke + pen dot at its tip: the wheel's rotation is visible. */
    SDL_SetRenderDrawColor(renderer, wheel.r, wheel.g, wheel.b, wheel.a);
    SDL_RenderDrawLineF(renderer, wx, wy,
                        wx + ICON_WHEEL_R * cosf(phi),
                        wy + ICON_WHEEL_R * sinf(phi));
    pen.w = 4.0f;
    pen.h = 4.0f;
    pen.x = wx + ICON_WHEEL_R * cosf(phi) - 2.0f;
    pen.y = wy + ICON_WHEEL_R * sinf(phi) - 2.0f;
    SDL_SetRenderDrawColor(renderer, ring.r, ring.g, ring.b, ring.a);
    SDL_RenderFillRectF(renderer, &pen);
}

void ui_button_draw(SDL_Renderer *renderer, const UiButton *button,
                    const UiTheme *theme)
{
    int hovered = button->enabled && button_hovered(button);
    SDL_Color fill = hovered ? theme->hover : theme->widget;
    SDL_Color label_color = button->enabled ? theme->text : theme->dim;
    int label_w = 0;
    int label_h = 0;
    int label_y;

    SDL_SetRenderDrawColor(renderer, fill.r, fill.g, fill.b, fill.a);
    SDL_RenderFillRect(renderer, &button->rect);
    SDL_SetRenderDrawColor(renderer, theme->border.r, theme->border.g,
                            theme->border.b, theme->border.a);
    SDL_RenderDrawRect(renderer, &button->rect);

    /* Tall layout for icon buttons: the diagram fills the top area, the
     * label is centred in the strip below it. */
    if (button->icon != UI_BUTTON_ICON_NONE) {
        ui_button_draw_icon(renderer, button, theme);
        label_y = button->rect.y + ICON_AREA_H;
        font_measure(button->label, label_color, &label_w, &label_h);
        font_draw(renderer, button->label, label_color,
                  button->rect.x + (button->rect.w - label_w) / 2,
                  label_y + ((button->rect.h - ICON_AREA_H) - label_h) / 2);
        return;
    }

    font_measure(button->label, label_color, &label_w, &label_h);
    font_draw(renderer, button->label, label_color,
              button->rect.x + (button->rect.w - label_w) / 2,
              button->rect.y + (button->rect.h - label_h) / 2);
}

/* ---- Sliders ------------------------------------------------------------------ */

/* The track occupies the bottom strip of the slider rect. */
static SDL_Rect slider_track_rect(const UiSlider *slider)
{
    SDL_Rect track = slider->rect;

    track.y = slider->rect.y + slider->rect.h - SLIDER_HANDLE_H - 2;
    track.h = SLIDER_TRACK_H;
    return track;
}

static SDL_Rect slider_handle_rect(const UiSlider *slider)
{
    SDL_Rect track = slider_track_rect(slider);
    SDL_Rect handle;
    double frac = (slider->value - slider->min) / (slider->max - slider->min);

    if (slider->max <= slider->min) {
        frac = 0.0;
    }
    if (frac < 0.0) {
        frac = 0.0;
    }
    if (frac > 1.0) {
        frac = 1.0;
    }
    handle.w = SLIDER_HANDLE_W;
    handle.h = SLIDER_HANDLE_H;
    handle.x = track.x + (int)((double)(track.w - handle.w) * frac);
    handle.y = track.y - (SLIDER_HANDLE_H - SLIDER_TRACK_H) / 2;
    return handle;
}

static void slider_set_value_from_x(UiSlider *slider, int x)
{
    SDL_Rect track = slider_track_rect(slider);
    double frac;
    double value;

    if (track.w <= 1) {
        return;
    }
    frac = (double)(x - track.x) / (double)(track.w - 1);
    if (frac < 0.0) {
        frac = 0.0;
    }
    if (frac > 1.0) {
        frac = 1.0;
    }
    value = slider->min + frac * (slider->max - slider->min);

    /* Optional snapping (e.g. integer radii, so R:r stays rational and
     * every spirograph curve closes at its exact period). */
    if (slider->step > 0.0) {
        value = slider->min +
                floor((value - slider->min) / slider->step + 0.5) * slider->step;
    }

    if (value < slider->min) {
        value = slider->min;
    }
    if (value > slider->max) {
        value = slider->max;
    }
    slider->value = value;
}

void ui_slider_event(UiSlider *slider, const SDL_Event *event)
{
    switch (event->type) {
    case SDL_MOUSEBUTTONDOWN:
        if (event->button.button == SDL_BUTTON_LEFT &&
            point_in_rect(event->button.x, event->button.y, &slider->rect)) {
            slider->dragging = 1;
            slider_set_value_from_x(slider, event->button.x);
        }
        break;
    case SDL_MOUSEMOTION:
        if (slider->dragging) {
            slider_set_value_from_x(slider, event->motion.x);
        }
        break;
    case SDL_MOUSEBUTTONUP:
        slider->dragging = 0;
        break;
    default:
        break;
    }
}

/* Draws the pen diagram: the wheel (its radius represents r) and the pen
 * dot at the current distance d from the wheel's centre — the ratio that
 * decides between soft curves (d < r) and loops (d > r). */
static void ui_slider_draw_pen_diagram(SDL_Renderer *renderer,
                                        const UiSlider *slider,
                                        const UiTheme *theme)
{
    float x0 = (float)slider->rect.x + 18.0f;
    float cy = (float)slider->rect.y + 22.0f + (float)PEN_DIAGRAM_H / 2.0f;
    double ratio = slider->wheel_radius > 0.0
                       ? slider->value / slider->wheel_radius
                       : 0.0;
    double arm = (double)PEN_WHEEL_R * ratio;
    SDL_FRect pen;

    if (arm > (double)PEN_ARM_MAX) {
        arm = (double)PEN_ARM_MAX; /* very long arms clamp at the strip edge */
    }

    ui_draw_circle(renderer, x0, cy, PEN_WHEEL_R, theme->dim);
    SDL_SetRenderDrawColor(renderer, theme->dim.r, theme->dim.g,
                           theme->dim.b, theme->dim.a);
    SDL_RenderDrawLineF(renderer, x0, cy, x0 + (float)arm, cy);

    pen.w = 4.0f;
    pen.h = 4.0f;
    pen.x = x0 + (float)arm - 2.0f;
    pen.y = cy - 2.0f;
    SDL_SetRenderDrawColor(renderer, theme->accent.r, theme->accent.g,
                           theme->accent.b, theme->accent.a);
    SDL_RenderFillRectF(renderer, &pen);
}

void ui_slider_draw(SDL_Renderer *renderer, const UiSlider *slider,
                    const UiTheme *theme)
{
    char value[32];
    SDL_Rect track = slider_track_rect(slider);
    SDL_Rect handle = slider_handle_rect(slider);

    /* Label on the left, current value on the right. */
    font_draw(renderer, slider->label, theme->text,
              slider->rect.x, slider->rect.y);
    snprintf(value, sizeof(value), "%.*f", slider->decimals, slider->value);
    {
        int value_w = 0;
        int value_h = 0;

        font_measure(value, theme->dim, &value_w, &value_h);
        font_draw(renderer, value, theme->dim,
                  slider->rect.x + slider->rect.w - value_w, slider->rect.y);
    }

    /* Optional illustrative diagram between the label line and the track. */
    if (slider->icon == UI_SLIDER_ICON_PEN) {
        ui_slider_draw_pen_diagram(renderer, slider, theme);
    }

    SDL_SetRenderDrawColor(renderer, theme->widget.r, theme->widget.g,
                           theme->widget.b, theme->widget.a);
    SDL_RenderFillRect(renderer, &track);

    /* Filled portion of the track, up to the handle. */
    {
        SDL_Rect filled = track;

        filled.w = handle.x + handle.w / 2 - track.x;
        if (filled.w > 0) {
            SDL_SetRenderDrawColor(renderer, theme->accent.r, theme->accent.g,
                                   theme->accent.b, theme->accent.a);
            SDL_RenderFillRect(renderer, &filled);
        }
    }

    SDL_SetRenderDrawColor(renderer, theme->dim.r, theme->dim.g,
                           theme->dim.b, theme->dim.a);
    SDL_RenderFillRect(renderer, &handle);
}
