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

/* The full sidebar needs a window this large. Smaller ones (phones) get the
 * compact panel: at the bottom in portrait, on the left in landscape. */
#define WIDE_MIN_W 720
#define WIDE_MIN_H 600

/* Sidebar, top to bottom (also asserted by the tests). */
#define PANEL_W 300
#define PANEL_PAD 16
#define PANEL_GAP 4          /* tightened to fit the extra switch row */
#define TITLE_Y 12
#define CARD_H 128          /* parameter cards (dials) */
#define MODE_H 36           /* inside/outside switch */
#define WHEELS_H MODE_H     /* show-the-wheels switch */
#define SPEED_H 44
#define BUTTON_H 36
#define RING_Y 40
#define WHEEL_Y (RING_Y + CARD_H + PANEL_GAP)
#define PEN_Y (WHEEL_Y + CARD_H + PANEL_GAP)
#define MODE_Y (PEN_Y + CARD_H + PANEL_GAP)
#define WHEELS_Y (MODE_Y + MODE_H + PANEL_GAP)
#define SPEED_Y (WHEELS_Y + WHEELS_H + PANEL_GAP)
#define BUTTONS_Y (SPEED_Y + SPEED_H + PANEL_GAP)

/* Compact panel: the three dials side by side, then switch, speed, buttons.
 * Controls are sized for fingers. A screen too short for it (a phone held
 * sideways, under its browser bars) gets the TIGHT_ sizes, which drop the
 * ranges under the numbers. */
#define COMPACT_PAD 8
#define COMPACT_GAP 6
#define COMPACT_CARD_H 156
#define COMPACT_MODE_H 36
#define COMPACT_SPEED_H SPEED_H
#define COMPACT_BUTTON_H 40
#define COMPACT_H (2 * COMPACT_PAD + COMPACT_CARD_H + 2 * COMPACT_MODE_H + \
                   COMPACT_SPEED_H + COMPACT_BUTTON_H + 4 * COMPACT_GAP)
#define TIGHT_PAD 4
#define TIGHT_GAP 4
#define TIGHT_CARD_H 140
#define TIGHT_BUTTON_H BUTTON_H
/* The tightest screens drop the wheels switch (and the range captions): one
 * switch row, three gaps. */
#define TIGHT_H (2 * TIGHT_PAD + TIGHT_CARD_H + COMPACT_MODE_H + \
                 COMPACT_SPEED_H + TIGHT_BUTTON_H + 3 * TIGHT_GAP)

typedef enum {
    APP_LAYOUT_WIDE,   /* sidebar */
    APP_LAYOUT_SIDE,   /* compact panel on the left */
    APP_LAYOUT_BOTTOM  /* compact panel under the drawing */
} AppLayout;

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
    UiButton button_wheels; /* Switch: show the ring and wheel on the sheet. */
    int show_wheels;       /* Draw the spirograph mechanism over the trace. */
    UiSlider slider_speed; /* Trace speed, adjustable on the fly. */
    int speed_chosen;      /* The user set the speed: keep it. */
    UiButton button_draw;
    UiButton button_stop;
    int wheel_outside;     /* 0: hypotrochoid (inside), 1: epitrochoid. */
    Spiro spiro;
    Scene scene;           /* Table, paper, ink and pen. */
    Uint32 last_frame_ticks;
    AppLayout layout;      /* Chosen by app_layout() from the window size. */
    int last_w;            /* Window size the layout was last built for: */
    int last_h;            /* app_frame() only re-lays-out when it changes. */
    SDL_Rect panel;
    SDL_Rect canvas;       /* The part of the window left to the drawing. */
} App;

/* Initialises the application state against already-created SDL objects
 * (the caller owns SDL; the window and renderer are adopted by the App). */
void app_init(App *app, SDL_Window *window, SDL_Renderer *renderer);

/* Arranges the panel, the drawing area and the widgets for a w x h window. */
void app_layout(App *app, int w, int h);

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
