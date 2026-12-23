/*
 * Dum Spiro Spero — application core: UI state, layout, event routing, frame.
 *
 * Extracted from main.c so the application logic is unit-testable headlessly
 * (SDL dummy video driver): tests drive App with synthetic SDL events.
 */
#ifndef DSS_APP_H
#define DSS_APP_H

#include <SDL2/SDL.h>

#include "spiro.h"
#include "ui.h"

/* Left panel layout constants (also asserted by the layout test). */
#define PANEL_W 300
#define PANEL_PAD 16
#define TITLE_Y PANEL_PAD
#define SLIDER_FIRST_Y 64
#define SLIDER_H 64
#define SLIDER_GAP 12
#define PEN_DIAGRAM_H 44 /* ui.c: pen diagram strip height */
#define SLIDER_D_H (SLIDER_H + PEN_DIAGRAM_H) /* pen slider carries its diagram */
#define MODE_Y (SLIDER_FIRST_Y + 3 * (SLIDER_H + SLIDER_GAP) + SLIDER_D_H + SLIDER_GAP)
#define MODE_BUTTON_H 140 /* Tall: animated diagram above the label. */
#define BUTTONS_Y (MODE_Y + MODE_BUTTON_H + SLIDER_GAP)
#define BUTTON_H 36

typedef struct App {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_bool running;
    Uint32 autoquit_deadline; /* 0: auto-quit disabled */

    UiTheme theme;
    UiSlider slider_R;
    UiSlider slider_r;
    UiSlider slider_d;
    UiSlider slider_speed; /* Trace speed, adjustable on the fly. */
    UiButton button_mode;  /* Roule \u00e0 l'int\u00e9rieur / ext\u00e9rieur. */
    UiButton button_draw;
    UiButton button_stop;
    int wheel_outside;     /* 0: hypotrochoid (inside), 1: epitrochoid. */
    Spiro spiro;
    Uint32 last_frame_ticks;
} App;

/* Initialises the application state against already-created SDL objects
 * (the caller owns SDL; the window and renderer are adopted by the App). */
void app_init(App *app, SDL_Window *window, SDL_Renderer *renderer);

/* Computes the widget layout for the current window size. */
void app_layout(App *app);

/* Pushes the current slider values into the spirograph model. */
void app_sync_params(App *app);

/* Routes one event to the widgets and the spirograph model. */
void app_handle_event(App *app, const SDL_Event *event);

/* One iteration of the main loop (update + render). */
void app_frame(void *arg);

/* Releases the application-owned resources (the spirograph curve). */
void app_dispose(App *app);

/* Full teardown for the executable path: dispose, font, renderer, window,
 * SDL_Quit. Not used by the tests (they own their SDL objects). */
void app_teardown(App *app);

#endif /* DSS_APP_H */
