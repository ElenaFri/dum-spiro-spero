/*
 * Dum Spiro Spero — UI widgets (buttons, dials, sliders) on SDL2, drawn as
 * small solid objects (see relief.h).
 *
 * Immediate-mode flavour: the application owns the widget structs, lays them
 * out each frame, forwards events to them and draws them. Hover states are
 * derived from the current mouse position at draw time.
 */
#ifndef DSS_UI_H
#define DSS_UI_H

#include <SDL2/SDL.h>

/* ---- Theme ------------------------------------------------------------------ */

/* Colours taken from the scene: walnut panel, ivory pieces, ballpoint ink. */
typedef struct {
    SDL_Color panel;     /* Side panel, slightly see-through. */
    SDL_Color title;     /* Text written directly on the panel. */
    SDL_Color widget;    /* Ivory: the face of the pieces. */
    SDL_Color hover;     /* The same, lighter: hovered, and the keys. */
    SDL_Color side;      /* Their thickness, and the recesses. */
    SDL_Color idle;      /* Face of a button that cannot be pushed. */
    SDL_Color pale;      /* Uncoloured plastic of the pictograms. */
    SDL_Color knob;      /* Balls of the switch and the slider. */
    SDL_Color text;      /* Text on the pieces. */
    SDL_Color dim;       /* Secondary or disabled. */
    SDL_Color faint;     /* Barely there: an arrow at its limit. */
    SDL_Color accent;    /* Ink blue. */
    SDL_Color on_accent; /* Text on ink blue. */
} UiTheme;

void ui_theme_default(UiTheme *theme);

/* ---- Buttons ---------------------------------------------------------------- */

/* A push button, or (is_switch) a row with its label on the left and an on/off
 * switch on the right; a click anywhere on the row activates it. */
typedef struct {
    const char *label;  /* Static string. */
    SDL_Rect    rect;   /* Layout, set by the application each frame. */
    int         enabled;
    int         is_switch;
    int         on;     /* Switch position. */
    int         primary; /* The main action: filled with the accent. */
    int         held;       /* Internal: the pointer is still down. */
    Uint32      pressed_at; /* Internal: when it last went down. */
} UiButton;

/* Returns 1 when the button is activated (left press inside, enabled). */
int ui_button_event(UiButton *button, const SDL_Event *event);

void ui_button_draw(SDL_Renderer *renderer, const UiButton *button,
                    const UiTheme *theme);

/* ---- Dials ------------------------------------------------------------------ */

/* A card with a pictogram on the left, the label under it, and on the right a
 * large integer on a drum, between two keys: drag it up/down, click it and type (Enter or a click
 * elsewhere validates, Escape cancels), click the keys, or use the mouse
 * wheel over the card. A caption gives the allowed range and unit; a key's
 * arrow is faded once its limit is reached.
 * Hovering a circle/wheel card makes the wheel of its pictogram roll.
 * A touch never opens the typing field: no keyboard would appear. */
typedef enum {
    UI_DIAL_ICON_RING = 0, /* Ring + wheel, the ring filled. */
    UI_DIAL_ICON_WHEEL,    /* Ring + wheel, the wheel filled. */
    UI_DIAL_ICON_PEN       /* The wheel with the pen inside it; the value is
                            * the pen's distance in % of the radius. */
} UiDialIcon;

typedef struct {
    const char *label;  /* Static string. */
    const char *unit;   /* Static string, shown after the range. */
    int         min;
    int         max;
    int         value;
    SDL_Rect    rect;   /* Layout, set by the application each frame. */
    UiDialIcon  icon;
    int         wheel_outside; /* Ring/wheel pictogram: where the wheel is... */
    int         ring_teeth;    /* ...and the two sizes, drawn to scale. */
    int         wheel_teeth;
    int         pen_percent;   /* Pen shown on the rolling wheel. */
    int         locked;        /* Greyed out and not adjustable. */
    int         compact;       /* Narrow card: everything stacked. */
    const char *short_label;   /* Used when `label` overflows a compact */
    const char *short_unit;    /* card, likewise for `unit`; may be NULL. */
    int         dragging;      /* Internal: the number is being held. */
    int         moved;         /* Internal: held and dragged, not clicked. */
    int         drag_y;        /* Internal: pointer y at drag start. */
    int         drag_value;    /* Internal: value at drag start. */
    int         key;           /* Internal: step of the last key pushed. */
    int         key_held;      /* Internal: the pointer is still on it. */
    Uint32      key_at;        /* Internal: when it went down. */
    int         editing;       /* A value is being typed. */
    char        typed[8];      /* Internal: digits typed so far. */
} UiDial;

/* Sets the value, clamped to [min, max]. */
void ui_dial_set(UiDial *dial, int value);

void ui_dial_event(UiDial *dial, const SDL_Event *event);

/* Applies a number being typed, if any, and closes the field. */
void ui_dial_validate(UiDial *dial);

void ui_dial_draw(SDL_Renderer *renderer, const UiDial *dial,
                  const UiTheme *theme);

/* Pixels per tooth for a circle + wheel pictogram. Both radii use this one
 * factor, so their proportion is true. No radius exceeds max_radius; when the
 * wheel is outside, ring + wheel_weight * wheel also stays within span. */
float ui_gear_scale(int ring_teeth, int wheel_teeth, int outside,
                    float max_radius, float span, float wheel_weight);

/* Hit areas of the arrows (exposed for layout-independent tests). */
SDL_Rect ui_dial_up_rect(const UiDial *dial);
SDL_Rect ui_dial_down_rect(const UiDial *dial);

/* ---- Sliders ---------------------------------------------------------------- */

typedef struct {
    const char *label;  /* Static string. */
    double      min;
    double      max;
    double      value;
    double      step;    /* Snap granularity; 0 = continuous. */
    int         decimals; /* Digits shown for the value (0 = integer). */
    SDL_Rect    rect;    /* Layout, set by the application each frame. */
    int         dragging; /* Internal. */
} UiSlider;

/* Handles press/drag/release on the slider track. */
void ui_slider_event(UiSlider *slider, const SDL_Event *event);

void ui_slider_draw(SDL_Renderer *renderer, const UiSlider *slider,
                    const UiTheme *theme);

#endif /* DSS_UI_H */
