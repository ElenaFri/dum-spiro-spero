/*
 * Dum Spiro Spero — application core: UI state, layout, event routing, frame.
 *
 * Extracted from main.c so the application logic is unit-testable headlessly
 * (SDL dummy video driver): tests drive App with synthetic SDL events.
 */
#ifndef DSS_APP_H
#define DSS_APP_H

#include <SDL2/SDL.h>

#include "scene.h"
#include "spiro.h"
#include "ui.h"

/* Left panel layout constants, top to bottom (also asserted by the tests). */
#define PANEL_W 300
#define PANEL_PAD 16
#define PANEL_GAP 8
#define TITLE_Y 12
#define CARD_H 128          /* parameter cards (dials) */
#define MODE_H 40           /* inside/outside switch */
#define SPEED_H 48
#define BUTTON_H 36
#define RING_Y 40
#define WHEEL_Y (RING_Y + CARD_H + PANEL_GAP)
#define PEN_Y (WHEEL_Y + CARD_H + PANEL_GAP)
#define MODE_Y (PEN_Y + CARD_H + PANEL_GAP)
#define SPEED_Y (MODE_Y + MODE_H + PANEL_GAP)
#define BUTTONS_Y (SPEED_Y + SPEED_H + PANEL_GAP)

typedef struct App {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_bool running;
    Uint32 autoquit_deadline; /* 0: auto-quit disabled */

    UiTheme theme;
    UiDial dial_R;         /* Grand cercle. */
    UiDial dial_r;         /* Roue. */
    UiDial dial_d;         /* Position du stylo. */
    UiButton button_mode;  /* Switch: roule \u00e0 l'int\u00e9rieur / ext\u00e9rieur. */
    UiSlider slider_speed; /* Trace speed, adjustable on the fly. */
    int speed_chosen;      /* The user set the speed: keep it. */
    UiButton button_draw;
    UiButton button_stop;
    int wheel_outside;     /* 0: hypotrochoid (inside), 1: epitrochoid. */
    Spiro spiro;
    Scene scene;           /* Table, paper, ink and pen. */
    Uint32 last_frame_ticks;
} App;

/* Initialises the application state against already-created SDL objects
 * (the caller owns SDL; the window and renderer are adopted by the App). */
void app_init(App *app, SDL_Window *window, SDL_Renderer *renderer);

/* Computes the widget layout. */
void app_layout(App *app);

/* Pushes the current parameter values into the spirograph model. */
void app_sync_params(App *app);

/* Routes one event to the widgets and the spirograph model. */
void app_handle_event(App *app, const SDL_Event *event);

/* One iteration of the main loop (update + render). */
void app_frame(void *arg);

/* Releases the application-owned resources (curve and scene); call before
 * destroying the renderer. */
void app_dispose(App *app);

/* Full teardown for the executable path: dispose, font, renderer, window,
 * SDL_Quit. Not used by the tests (they own their SDL objects). */
void app_teardown(App *app);

#endif /* DSS_APP_H */
