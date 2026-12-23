/*
 * Dum Spiro Spero — application core. See app.h for the contract.
 */
#include <stdlib.h>

#include <SDL2/SDL.h>
#include <curv2d/curv2d.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "app.h"
#include "font.h"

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

    app->slider_R.label = "Grand cercle";
    app->slider_R.min = 20.0;
    app->slider_R.max = 200.0;
    app->slider_R.value = 100.0;
    app->slider_R.step = 1.0; /* Integer radii: R:r stays rational, every curve closes. */

    app->slider_r.label = "Roue";
    app->slider_r.min = 5.0;
    app->slider_r.max = 100.0;
    app->slider_r.value = 60.0;
    app->slider_r.step = 1.0;

    app->slider_d.label = "Position du stylo";
    app->slider_d.min = 0.0;
    app->slider_d.max = 200.0;
    app->slider_d.value = 60.0;
    app->slider_d.step = 1.0;
    app->slider_d.icon = UI_SLIDER_ICON_PEN;
    app->slider_d.wheel_radius = 60.0; /* kept in sync with slider_r */

    app->slider_speed.label = "Vitesse";
    app->slider_speed.min = 0.5;
    app->slider_speed.max = 30.0;
    app->slider_speed.value = 3.0;
    app->slider_speed.step = 0.5;
    app->slider_speed.decimals = 1;

    app->button_mode.label = "Roule \u00e0 l'int\u00e9rieur";
    app->button_mode.enabled = 1;
    app->button_mode.icon = UI_BUTTON_ICON_WHEEL_INSIDE;
    app->wheel_outside = 0;

    app->button_draw.label = "Dessiner";
    app->button_draw.enabled = 1;
    app->button_stop.label = "Arr\u00eater";
    app->button_stop.enabled = 0;

    spiro_init(&app->spiro);
    app_sync_params(app);
    app->last_frame_ticks = SDL_GetTicks();
}

void app_layout(App *app)
{
    int inner_w = PANEL_W - 2 * PANEL_PAD;
    int y = SLIDER_FIRST_Y;

    app->slider_R.rect.x = PANEL_PAD;
    app->slider_R.rect.y = y;
    app->slider_R.rect.w = inner_w;
    app->slider_R.rect.h = SLIDER_H;
    y += SLIDER_H + SLIDER_GAP;

    app->slider_r.rect.x = PANEL_PAD;
    app->slider_r.rect.y = y;
    app->slider_r.rect.w = inner_w;
    app->slider_r.rect.h = SLIDER_H;
    y += SLIDER_H + SLIDER_GAP;

    app->slider_d.rect.x = PANEL_PAD;
    app->slider_d.rect.y = y;
    app->slider_d.rect.w = inner_w;
    app->slider_d.rect.h = SLIDER_D_H; /* taller: carries the pen diagram */
    y += SLIDER_D_H + SLIDER_GAP;

    app->slider_speed.rect.x = PANEL_PAD;
    app->slider_speed.rect.y = y;
    app->slider_speed.rect.w = inner_w;
    app->slider_speed.rect.h = SLIDER_H;

    app->button_mode.rect.x = PANEL_PAD;
    app->button_mode.rect.y = MODE_Y;
    app->button_mode.rect.w = inner_w;
    app->button_mode.rect.h = MODE_BUTTON_H;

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
    app->spiro.R = app->slider_R.value;
    app->spiro.r = app->slider_r.value;
    app->spiro.d = app->slider_d.value;
    app->spiro.outer = app->wheel_outside;
}

/* Inside mode: the wheel must fit inside the ring, like on a real
 * spirograph (R >= r + 1). Outside mode (epitrochoid), any wheel size is
 * valid. The slider being dragged yields; the "Grand cercle" /
 * "Roue" labels stay truthful for every reachable configuration. */
static void app_constrain_sliders(App *app)
{
    if (app->wheel_outside) {
        return;
    }
    if (app->slider_r.dragging) {
        if (app->slider_r.value > app->slider_R.value - 1.0) {
            app->slider_r.value = app->slider_R.value - 1.0;
        }
    } else if (app->slider_R.dragging) {
        if (app->slider_R.value < app->slider_r.value + 1.0) {
            app->slider_R.value = app->slider_r.value + 1.0;
        }
    } else if (app->slider_r.value > app->slider_R.value - 1.0) {
        app->slider_r.value = app->slider_R.value - 1.0;
    }
}

void app_handle_event(App *app, const SDL_Event *event)
{
    switch (event->type) {
    case SDL_QUIT:
        app->running = SDL_FALSE;
        break;
    case SDL_KEYUP:
        if (event->key.keysym.sym == SDLK_ESCAPE) {
            app->running = SDL_FALSE;
        }
        break;
    default:
        break;
    }

    ui_slider_event(&app->slider_R, event);
    ui_slider_event(&app->slider_r, event);
    ui_slider_event(&app->slider_d, event);
    ui_slider_event(&app->slider_speed, event);
    app_constrain_sliders(app);

    /* Speed is live: the slider writes straight into the running trace. */
    app->spiro.speed = app->slider_speed.value;

    if (ui_button_event(&app->button_mode, event)) {
        /* Toggle the wheel placement; re-clamp when coming back inside. */
        app->wheel_outside = !app->wheel_outside;
        app_constrain_sliders(app);
    }

    if (ui_button_event(&app->button_draw, event)) {
        app_sync_params(app);
        spiro_start(&app->spiro);
        /* Each new trace starts at its adaptive speed; mirror it into the
         * slider so the handle always shows the truth. */
        app->slider_speed.value = app->spiro.speed;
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
    if (event->type == SDL_MOUSEBUTTONDOWN) {
        app_sync_params(app);
    }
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

    /* The mode button reflects the wheel placement (hypotrochoid vs
     * epitrochoid) and is disabled while a trace is in progress. */
    app->button_mode.label = app->wheel_outside ? "Roule \u00e0 l'ext\u00e9rieur"
                                                 : "Roule \u00e0 l'int\u00e9rieur";
    app->button_mode.icon = app->wheel_outside
                                ? UI_BUTTON_ICON_WHEEL_OUTSIDE
                                : UI_BUTTON_ICON_WHEEL_INSIDE;
    app->button_mode.enabled = !app->spiro.running;

    /* The second button toggles Arr\u00eater / Reprendre; it is only active
     * while an incomplete trace exists. */
    app->button_stop.enabled =
        app->spiro.has_curve && app->spiro.t < app->spiro.t_end;
    app->button_stop.label = app->spiro.running ? "Arr\u00eater" : "Reprendre";

    /* The pen diagram always reflects the current wheel radius. */
    app->slider_d.wheel_radius = app->slider_r.value;

    spiro_update(&app->spiro, dt);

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
    ui_slider_draw(app->renderer, &app->slider_R, &app->theme);
    ui_slider_draw(app->renderer, &app->slider_r, &app->theme);
    ui_slider_draw(app->renderer, &app->slider_d, &app->theme);
    ui_slider_draw(app->renderer, &app->slider_speed, &app->theme);
    ui_button_draw(app->renderer, &app->button_mode, &app->theme);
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
