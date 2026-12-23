/*
 * Dum Spiro Spero — sober UI widgets (buttons, sliders) on SDL2.
 *
 * Immediate-mode flavour: the application owns the widget structs, lays them
 * out each frame, forwards events to them and draws them. Hover states are
 * derived from the current mouse position at draw time.
 */
#ifndef DSS_UI_H
#define DSS_UI_H

#include <SDL2/SDL.h>

/* ---- Theme ------------------------------------------------------------------ */

typedef struct {
    SDL_Color bg;     /* Application background. */
    SDL_Color panel; /* Side panel background. */
    SDL_Color border;
    SDL_Color text;
    SDL_Color dim;    /* Disabled / secondary text. */
    SDL_Color widget; /* Widget fill. */
    SDL_Color hover;  /* Widget fill, hovered. */
    SDL_Color accent; /* Amber accent (matches the favicon). */
    SDL_Color curve;  /* Curve stroke. */
} UiTheme;

void ui_theme_default(UiTheme *theme);

/* ---- Buttons ---------------------------------------------------------------- */

/* Small pictogram drawn on the left of a button (SDL primitives, no assets). */
typedef enum {
    UI_BUTTON_ICON_NONE = 0,
    UI_BUTTON_ICON_WHEEL_INSIDE,  /* Wheel rolling inside the fixed circle. */
    UI_BUTTON_ICON_WHEEL_OUTSIDE  /* Wheel rolling outside the fixed circle. */
} UiButtonIcon;

typedef struct {
    const char *label;  /* Static string. */
    SDL_Rect    rect;   /* Layout, set by the application each frame. */
    int         enabled;
    UiButtonIcon icon;  /* Optional pictogram on the left. */
} UiButton;

/* Returns 1 when the button is activated (left press inside, enabled). */
int ui_button_event(UiButton *button, const SDL_Event *event);

void ui_button_draw(SDL_Renderer *renderer, const UiButton *button,
                    const UiTheme *theme);

/* ---- Sliders ---------------------------------------------------------------- */

typedef enum {
    UI_SLIDER_ICON_NONE = 0,
    UI_SLIDER_ICON_PEN /* Wheel + pen dot at the current distance. */
} UiSliderIcon;

typedef struct {
    const char *label;  /* Static string. */
    double      min;
    double      max;
    double      value;
    double      step;    /* Snap granularity; 0 = continuous. */
    int         decimals; /* Digits shown for the value (0 = integer). */
    SDL_Rect    rect;    /* Layout, set by the application each frame. */
    int         dragging; /* Internal. */
    UiSliderIcon icon;   /* Optional illustrative diagram. */
    double      wheel_radius; /* Pen diagram: the wheel's radius (r). */
} UiSlider;

/* Handles press/drag/release on the slider track. */
void ui_slider_event(UiSlider *slider, const SDL_Event *event);

void ui_slider_draw(SDL_Renderer *renderer, const UiSlider *slider,
                    const UiTheme *theme);

#endif /* DSS_UI_H */
