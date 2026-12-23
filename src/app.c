/*
 * Dum Spiro Spero — application core. See app.h for the contract.
 */
#include <SDL2/SDL.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "app.h"
#include "font.h"

#define RING_MIN 20
#define RING_MAX 200
#define WHEEL_MIN 5
#define WHEEL_MAX 100
#define PEN_MAX 99 /* % of the wheel's radius: strictly inside the wheel */

/* Keeps every configuration physically possible, like on a real spirograph:
 * - the pen is in a hole of the wheel: below 100 % of its radius (fixed
 *   dial range);
 * - inside mode, the wheel fits in the ring: r < R.
 * The limits are set on the dials themselves, so the value being changed
 * stops at the limit. */
static void app_update_limits(App *app)
{
    if (app->wheel_outside) {
        app->dial_R.min = RING_MIN;
        app->dial_r.max = WHEEL_MAX;
    } else {
        /* Coming back inside with an oversized wheel: shrink the wheel. */
        if (app->dial_r.value > app->dial_R.value - 1) {
            app->dial_r.value = app->dial_R.value - 1;
        }
        app->dial_R.min = SDL_max(RING_MIN, app->dial_r.value + 1);
        app->dial_r.max = SDL_min(WHEEL_MAX, app->dial_R.value - 1);
    }
}

/* The pictograms show the circle and the wheel in their true proportion. */
static void app_refresh_pictograms(App *app)
{
    UiDial *cards[] = {&app->dial_R, &app->dial_r};

    for (int i = 0; i < 2; i++) {
        cards[i]->wheel_outside = app->wheel_outside;
        cards[i]->ring_teeth = app->dial_R.value;
        cards[i]->wheel_teeth = app->dial_r.value;
        cards[i]->pen_percent = app->dial_d.value;
    }
}

/* Derives every widget's state from the trace and the mode. While a trace is
 * being drawn, the settings that only apply to the next one are locked. */
static void app_refresh(App *app)
{
    int running = app->spiro.running;
    int incomplete = app->spiro.has_curve && app->spiro.t < app->spiro.t_end;

    app->dial_R.locked = running;
    app->dial_r.locked = running;
    app->dial_d.locked = running;
    app_refresh_pictograms(app);

    app->button_mode.enabled = !running;
    app->button_mode.label = app->wheel_outside ? "Roule \u00e0 l'ext\u00e9rieur"
                                                : "Roule \u00e0 l'int\u00e9rieur";
    app->button_mode.on = app->wheel_outside;

    /* Arr\u00eater / Reprendre: only active while a trace is incomplete. */
    app->button_stop.enabled = incomplete;
    app->button_stop.label =
        incomplete && !running ? "Reprendre" : "Arr\u00eater";
}

/* "Dessiner": starts a trace. Until the user touches the speed slider, the
 * speed adapts to the length of the curve; afterwards their choice is kept. */
static void app_start_trace(App *app)
{
    app_sync_params(app);
    if (spiro_start(&app->spiro) != 0) {
        return;
    }
    if (!app->speed_chosen) {
        /* Snapped to the slider's steps, so the value shown is the truth. */
        app->slider_speed.value =
            SDL_floor(app->spiro.speed / app->slider_speed.step + 0.5) *
            app->slider_speed.step;
    }
    app->spiro.speed = app->slider_speed.value;
}

void app_init(App *app, SDL_Window *window, SDL_Renderer *renderer)
{
    const char *autoquit_ms;

    SDL_memset(app, 0, sizeof(*app));
    app->window = window;
    app->renderer = renderer;
    app->running = SDL_TRUE;

    autoquit_ms = SDL_getenv("DSS_AUTOQUIT_MS");
    if (autoquit_ms != NULL && autoquit_ms[0] != '\0') {
        app->autoquit_deadline =
            SDL_GetTicks() + (Uint32)SDL_strtoul(autoquit_ms, NULL, 10);
    }

    ui_theme_default(&app->theme);

    /* Integer radii: R:r stays rational, so every curve closes. */
    app->dial_R.label = "Grand cercle";
    app->dial_R.unit = "dents";
    app->dial_R.icon = UI_DIAL_ICON_RING;
    app->dial_R.min = RING_MIN;
    app->dial_R.max = RING_MAX;
    app->dial_R.value = 100;

    app->dial_r.label = "Roue";
    app->dial_r.unit = "dents";
    app->dial_r.icon = UI_DIAL_ICON_WHEEL;
    app->dial_r.min = WHEEL_MIN;
    app->dial_r.max = WHEEL_MAX;
    app->dial_r.value = 60;

    app->dial_d.label = "Position du stylo";
    app->dial_d.icon = UI_DIAL_ICON_PEN;
    app->dial_d.unit = "% du rayon";
    app->dial_d.min = 0;
    app->dial_d.max = PEN_MAX;
    app->dial_d.value = 67;

    app->slider_speed.label = "Vitesse";
    app->slider_speed.min = 0.5;
    app->slider_speed.max = 30.0;
    app->slider_speed.value = 3.0;
    app->slider_speed.step = 0.5;
    app->slider_speed.decimals = 1;

    app->button_mode.is_switch = 1;

    app->button_draw.label = "Dessiner";
    app->button_draw.enabled = 1;

    app_update_limits(app);

    spiro_init(&app->spiro);
    app_sync_params(app);
    app_refresh(app);
    app->last_frame_ticks = SDL_GetTicks();
}

void app_layout(App *app)
{
    int inner_w = PANEL_W - 2 * PANEL_PAD;

    app->dial_R.rect = (SDL_Rect){PANEL_PAD, RING_Y, inner_w, CARD_H};
    app->dial_r.rect = (SDL_Rect){PANEL_PAD, WHEEL_Y, inner_w, CARD_H};
    app->dial_d.rect = (SDL_Rect){PANEL_PAD, PEN_Y, inner_w, CARD_H};
    app->slider_speed.rect = (SDL_Rect){PANEL_PAD, SPEED_Y, inner_w, SPEED_H};

    app->button_mode.rect.x = PANEL_PAD;
    app->button_mode.rect.y = MODE_Y;
    app->button_mode.rect.w = inner_w;
    app->button_mode.rect.h = MODE_H;

    app->button_draw.rect.x = PANEL_PAD;
    app->button_draw.rect.y = BUTTONS_Y;
    app->button_draw.rect.w = (inner_w - 10) / 2;
    app->button_draw.rect.h = BUTTON_H;

    app->button_stop.rect.x = PANEL_PAD + (inner_w - 10) / 2 + 10;
    app->button_stop.rect.y = BUTTONS_Y;
    app->button_stop.rect.w = (inner_w - 10) / 2;
    app->button_stop.rect.h = BUTTON_H;
}

void app_sync_params(App *app)
{
    app->spiro.R = app->dial_R.value;
    app->spiro.r = app->dial_r.value;
    app->spiro.d = app->dial_r.value * app->dial_d.value / 100.0;
    app->spiro.outer = app->wheel_outside;
}

void app_handle_event(App *app, const SDL_Event *event)
{
    switch (event->type) {
    case SDL_QUIT:
        app->running = SDL_FALSE;
        break;
#ifndef __EMSCRIPTEN__
    /* Native only: in a browser tab there is nothing to quit to, and Escape
     * would just freeze the page. */
    case SDL_KEYDOWN:
        /* While a number is being typed, Escape only cancels the typing. */
        if (event->key.keysym.sym == SDLK_ESCAPE && !event->key.repeat &&
            !app->dial_R.editing && !app->dial_r.editing &&
            !app->dial_d.editing) {
            app->running = SDL_FALSE;
        }
        break;
#endif
    default:
        break;
    }

    /* A number being typed is applied before the pointer changes anything
     * else, so that the other size gets up-to-date limits. */
    if (event->type == SDL_MOUSEBUTTONDOWN || event->type == SDL_MOUSEWHEEL) {
        ui_dial_validate(&app->dial_R);
        ui_dial_validate(&app->dial_r);
        ui_dial_validate(&app->dial_d);
        app_update_limits(app);
    }

    /* One event changes at most one dial; refreshing the limits right after
     * each one keeps them accurate for the next. */
    ui_dial_event(&app->dial_R, event);
    app_update_limits(app);
    ui_dial_event(&app->dial_r, event);
    app_update_limits(app);
    ui_dial_event(&app->dial_d, event);
    ui_slider_event(&app->slider_speed, event);

    /* Speed is live: the slider writes straight into the running trace. */
    if (app->slider_speed.dragging) {
        app->speed_chosen = 1;
    }
    app->spiro.speed = app->slider_speed.value;

    if (ui_button_event(&app->button_mode, event)) {
        /* Toggle the wheel placement; re-clamp when coming back inside. */
        app->wheel_outside = !app->wheel_outside;
        app_update_limits(app);
    }

    if (ui_button_event(&app->button_draw, event)) {
        app_start_trace(app);
    }
    if (ui_button_event(&app->button_stop, event)) {
        /* Toggle: freeze while drawing, resume while paused. */
        if (app->spiro.running) {
            spiro_stop(&app->spiro);
        } else {
            spiro_resume(&app->spiro);
        }
    }

    /* Parameter changes take effect on the next "Dessiner". */
    app_sync_params(app);
    app_refresh(app);
}

void app_frame(void *arg)
{
    App *app = arg;
    SDL_Event event;
    Uint32 now;
    double dt;
    int w = 0;
    int h = 0;
    SDL_Rect panel;
    SDL_Rect canvas;

    while (SDL_PollEvent(&event)) {
        app_handle_event(app, &event);
    }

    now = SDL_GetTicks();
    dt = (double)(now - app->last_frame_ticks) / 1000.0;
    if (dt > 0.1) {
        dt = 0.1;
    }
    app->last_frame_ticks = now;

    if (app->autoquit_deadline != 0 && now >= app->autoquit_deadline) {
        app->running = SDL_FALSE;
    }

    spiro_update(&app->spiro, dt);
    app_refresh(app); /* The trace may just have completed. */

    SDL_GetRendererOutputSize(app->renderer, &w, &h);
    panel.x = 0;
    panel.y = 0;
    panel.w = PANEL_W;
    panel.h = h;
    canvas.x = PANEL_W;
    canvas.y = 0;
    canvas.w = w - PANEL_W;
    canvas.h = h;
    app_layout(app);

    /* Background. */
    SDL_SetRenderDrawColor(app->renderer, app->theme.bg.r, app->theme.bg.g,
                           app->theme.bg.b, app->theme.bg.a);
    SDL_RenderClear(app->renderer);

    /* Curve (before the panel, so the panel stays on top). */
    SDL_SetRenderDrawColor(app->renderer, app->theme.curve.r,
                           app->theme.curve.g, app->theme.curve.b,
                           app->theme.curve.a);
    spiro_draw(&app->spiro, app->renderer, canvas);

    /* Left panel. */
    SDL_SetRenderDrawColor(app->renderer, app->theme.panel.r,
                           app->theme.panel.g, app->theme.panel.b,
                           app->theme.panel.a);
    SDL_RenderFillRect(app->renderer, &panel);
    SDL_SetRenderDrawColor(app->renderer, app->theme.border.r,
                           app->theme.border.g, app->theme.border.b,
                           app->theme.border.a);
    SDL_RenderDrawLine(app->renderer, PANEL_W, 0, PANEL_W, h);

    font_draw(app->renderer, "Spirographe", app->theme.accent, PANEL_PAD,
              TITLE_Y);
    ui_dial_draw(app->renderer, &app->dial_R, &app->theme);
    ui_dial_draw(app->renderer, &app->dial_r, &app->theme);
    ui_dial_draw(app->renderer, &app->dial_d, &app->theme);
    ui_button_draw(app->renderer, &app->button_mode, &app->theme);
    ui_slider_draw(app->renderer, &app->slider_speed, &app->theme);
    ui_button_draw(app->renderer, &app->button_draw, &app->theme);
    ui_button_draw(app->renderer, &app->button_stop, &app->theme);

    SDL_RenderPresent(app->renderer);

    if (!app->running) {
#ifdef __EMSCRIPTEN__
        /* The simulated-infinite-loop main() never regains control: tear
         * everything down here, then stop the loop. */
        app_teardown(app);
        emscripten_cancel_main_loop();
#endif
    }
}

void app_dispose(App *app)
{
    spiro_shutdown(&app->spiro);
}

void app_teardown(App *app)
{
    app_dispose(app);
    font_shutdown();
    SDL_DestroyRenderer(app->renderer);
    SDL_DestroyWindow(app->window);
    SDL_Quit();
}
