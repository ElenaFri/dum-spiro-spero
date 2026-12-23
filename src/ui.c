/*
 * Dum Spiro Spero — UI widgets (buttons, dials, sliders) on SDL2.
 * See ui.h for the contract.
 */
#include <math.h>
#include <stdio.h>

#include <SDL2/SDL.h>

#include "font.h"
#include "relief.h"
#include "ui.h"

#define UI_TWO_PI 6.28318530717958647692

#define PRESS_MS 120 /* so that a quick tap still shows the key going down */

/* Thickness: how much of a piece's side shows under its face. */
#define CARD_DEPTH 4
#define PLATE_DEPTH 3 /* switch and slider rows */
#define BUTTON_DEPTH 4
#define KEY_DEPTH 3

#define SLIDER_TRACK_H 10
#define SLIDER_PAD 10 /* inside the slider's card */
#define SLIDER_HANDLE_W 10
#define SLIDER_HANDLE_H 20
#define KNOB_R 10.0f

#define ICON_ORBIT_MS 4000 /* one turn of the rolling wheel around the circle */

#define SWITCH_W 46
#define SWITCH_H 24
#define SWITCH_MARGIN 12

/* Dial card: pictogram and label on the left, number column on the right. */
#define DIAL_ART_W 164        /* width of the pictogram + label column */
#define DIAL_ART_CY 46        /* pictogram centre, from the card's top */
#define DIAL_LABEL_Y 87       /* label top, from the card's top */
#define DIAL_CAPTION_Y 105    /* range and unit, from the card's top */
#define DIAL_ARROW_H 22       /* height of each arrow hit area */
#define DIAL_KEY_W 64
#define DIAL_WINDOW_W 84      /* the opening the drum shows through */
#define DIAL_NEIGHBOURS_H 70  /* a window this tall shows the next values */
#define DIAL_PEN_WHEEL_R 36.0f
/* Compact card: label, pictogram, number between its arrows, range. */
#define COMPACT_ART_CY 36
#define COMPACT_ART_R 14.0f
#define COMPACT_PEN_WHEEL_R 16.0f
#define COMPACT_NUMBER_Y 54
#define COMPACT_NUMBER_H 86
#define COMPACT_ARROW_H 26
#define COMPACT_CAPTION_Y 136
#define COMPACT_TEXT_MARGIN 6   /* label and range: kept off the borders */
#define DIAL_GEAR_R 38.0f       /* largest radius drawn */
#define DIAL_GEAR_SPAN 38.0f    /* outside: ring + 2 wheel radii (full orbit) */
#define DIAL_RING_RIM 4.5f      /* width of the ring beyond its teeth */
#define COMPACT_RING_RIM 3.0f
#define DIAL_CLICK_SLOP 3       /* px of movement that turn a click into a drag */
#define GEAR_MIN_PX 2.0f        /* keeps the tiniest wheels visible */

static const SDL_Color CAST = {20, 10, 4, 75};       /* shadow of a gear */
static const SDL_Color LIT = {255, 255, 255, 255};   /* edge of engravings */

void ui_theme_default(UiTheme *t)
{
    t->panel = (SDL_Color){48, 31, 20, 208};
    t->title = (SDL_Color){244, 237, 223, 255};
    t->widget = (SDL_Color){236, 230, 217, 255};
    t->hover = (SDL_Color){249, 245, 236, 255};
    t->side = (SDL_Color){166, 148, 122, 255};
    t->idle = (SDL_Color){212, 204, 190, 255};
    t->pale = (SDL_Color){205, 191, 165, 255};
    t->knob = (SDL_Color){226, 219, 205, 255};
    t->text = (SDL_Color){22, 34, 92, 255};
    t->dim = (SDL_Color){112, 100, 88, 255};
    t->faint = (SDL_Color){196, 187, 171, 255};
    t->accent = (SDL_Color){42, 72, 164, 255};
    t->on_accent = (SDL_Color){250, 247, 238, 255};
}

static int point_in_rect(int x, int y, const SDL_Rect *rect)
{
    return x >= rect->x && x < rect->x + rect->w &&
           y >= rect->y && y < rect->y + rect->h;
}

static SDL_FRect to_frect(SDL_Rect r)
{
    return (SDL_FRect){(float)r.x, (float)r.y, (float)r.w, (float)r.h};
}

/* A solid piece filling `rect`: its face, with its side showing below, on its
 * shadow. Pressed, it sinks until the side all but disappears. Returns the
 * face, where the labels go. */
static SDL_Rect draw_block(SDL_Renderer *renderer, SDL_Rect rect, float radius,
                           int depth, int pressed, SDL_Color face,
                           SDL_Color side)
{
    int travel = pressed ? depth - 1 : 0;
    SDL_Rect top = {rect.x, rect.y + travel, rect.w, rect.h - depth};
    SDL_Rect body = {rect.x, rect.y + travel, rect.w, rect.h - travel};
    SDL_FRect cast = to_frect(body);

    cast.x += 2.0f;
    cast.y += (float)(depth - travel);
    relief_shadow(renderer, cast, radius, 4.0f, 120);
    relief_slab(renderer, to_frect(body), radius, 2.0f, side);
    relief_slab(renderer, to_frect(top), radius, 2.5f, face);
    return top;
}

/* A ball resting just above a surface. */
static void draw_ball(SDL_Renderer *renderer, float cx, float cy,
                      float radius, SDL_Color color)
{
    SDL_FRect cast = {cx - radius + 1.5f, cy - radius + 2.5f, 2.0f * radius,
                      2.0f * radius};

    relief_shadow(renderer, cast, radius, 2.0f, 130);
    relief_ball(renderer, cx, cy, radius, color);
}

/* A hole or a groove cut into a piece. */
static void draw_recess(SDL_Renderer *renderer, float cx, float cy,
                        float radius, SDL_Color color)
{
    SDL_FRect hole = {cx - radius, cy - radius, 2.0f * radius, 2.0f * radius};

    relief_slab(renderer, hole, radius, -1.5f, color);
}

typedef int (*FontDraw)(SDL_Renderer *, const char *, SDL_Color, int, int);

/* Text stamped into a light surface: a lit edge under each letter. */
static void engrave(SDL_Renderer *renderer, FontDraw draw, const char *text,
                    SDL_Color color, int x, int y)
{
    draw(renderer, text, LIT, x, y + 1);
    draw(renderer, text, color, x, y);
}

static int just_pressed(int held, Uint32 at)
{
    return held || (at != 0 && SDL_GetTicks() - at < PRESS_MS);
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
    if (event->type == SDL_MOUSEBUTTONUP) {
        button->held = 0;
    }
    if (event->type == SDL_MOUSEBUTTONDOWN &&
        event->button.button == SDL_BUTTON_LEFT &&
        button->enabled &&
        point_in_rect(event->button.x, event->button.y, &button->rect)) {
        button->held = 1;
        button->pressed_at = SDL_GetTicks();
        return 1;
    }
    return 0;
}

float ui_gear_scale(int ring_teeth, int wheel_teeth, int outside,
                    float max_radius, float span, float wheel_weight)
{
    int ring = SDL_max(ring_teeth, 1);
    int wheel = SDL_max(wheel_teeth, 1);
    float scale = max_radius / (float)SDL_max(ring, wheel);

    if (outside) {
        scale = SDL_min(scale,
                        span / ((float)ring + wheel_weight * (float)wheel));
    }
    return scale;
}

/* A ball sliding in a recessed track, at the right of the row's face. */
static void button_draw_switch(SDL_Renderer *renderer, const UiButton *button,
                               const UiTheme *theme, SDL_Rect face)
{
    float radius = SWITCH_H / 2.0f;
    SDL_FRect track = {
        (float)(face.x + face.w - SWITCH_MARGIN - SWITCH_W),
        (float)face.y + (float)(face.h - SWITCH_H) / 2.0f, SWITCH_W,
        SWITCH_H};
    SDL_Color fill = !button->enabled ? theme->faint
                     : button->on     ? theme->accent
                                      : theme->dim;

    relief_slab(renderer, track, radius, -3.0f, fill);
    draw_ball(renderer,
              button->on ? track.x + track.w - radius : track.x + radius,
              track.y + radius, radius - 1.5f, theme->knob);
}

void ui_button_draw(SDL_Renderer *renderer, const UiButton *button,
                    const UiTheme *theme)
{
    int hovered = button->enabled && button_hovered(button);
    int pressed = !button->is_switch && button->enabled &&
                  just_pressed(button->held, button->pressed_at);
    int primary = button->primary && button->enabled;
    int depth = button->is_switch ? PLATE_DEPTH : BUTTON_DEPTH;
    SDL_Color fill = hovered ? theme->hover : theme->widget;
    SDL_Color side = theme->side;
    SDL_Color label_color = button->enabled ? theme->text : theme->dim;
    SDL_Rect face;
    int label_w = 0;
    int label_h = 0;
    int label_x;
    int label_y;

    if (primary) {
        fill = theme->accent;
        side = (SDL_Color){(Uint8)(fill.r / 2), (Uint8)(fill.g / 2),
                           (Uint8)(fill.b / 2), 255};
        label_color = theme->on_accent;
        if (hovered) { /* a little brighter under the pointer */
            fill.r = (Uint8)(fill.r + 14);
            fill.g = (Uint8)(fill.g + 18);
            fill.b = (Uint8)(fill.b + 30);
        }
    } else if (!button->enabled && !button->is_switch) {
        fill = theme->idle;
        depth = 2; /* it has nowhere to go */
    }
    face = draw_block(renderer, button->rect, 9.0f, depth, pressed, fill, side);

    font_measure(button->label, label_color, &label_w, &label_h);
    label_x = face.x + (face.w - label_w) / 2;
    label_y = face.y + (face.h - label_h) / 2;
    if (button->is_switch) {
        label_x = face.x + SWITCH_MARGIN;
        button_draw_switch(renderer, button, theme, face);
    }
    if (primary) { /* on a dark face, the shadow is above the letters */
        font_draw(renderer, button->label, side, label_x, label_y - 1);
        font_draw(renderer, button->label, label_color, label_x, label_y);
    } else {
        engrave(renderer, font_draw, button->label, label_color, label_x,
                label_y);
    }
}

/* ---- Dials -------------------------------------------------------------------- */

void ui_dial_set(UiDial *dial, int value)
{
    if (value < dial->min) {
        value = dial->min;
    }
    if (value > dial->max) {
        value = dial->max;
    }
    dial->value = value;
}

/* Where the number and its arrows are: right of the pictogram, or across the
 * card under it when compact. */
static SDL_Rect dial_number_rect(const UiDial *dial)
{
    SDL_Rect column = dial->rect;

    if (dial->compact) {
        column.y += COMPACT_NUMBER_Y;
        column.h = COMPACT_NUMBER_H;
        return column;
    }
    column.x += DIAL_ART_W;
    column.w -= DIAL_ART_W;
    return column;
}

SDL_Rect ui_dial_up_rect(const UiDial *dial)
{
    SDL_Rect up = dial_number_rect(dial);

    up.h = dial->compact ? COMPACT_ARROW_H : DIAL_ARROW_H;
    return up;
}

SDL_Rect ui_dial_down_rect(const UiDial *dial)
{
    SDL_Rect down = dial_number_rect(dial);

    /* In the sidebar the key sits above the card's side, so it reaches higher. */
    int arrow = dial->compact ? COMPACT_ARROW_H : DIAL_ARROW_H + CARD_DEPTH;

    down.y += down.h - arrow;
    down.h = arrow;
    return down;
}

static void dial_stop_typing(UiDial *dial)
{
    if (dial->editing) {
        dial->editing = 0;
        dial->typed[0] = '\0';
        SDL_StopTextInput();
    }
}

void ui_dial_validate(UiDial *dial)
{
    if (dial->editing && dial->typed[0] != '\0') {
        ui_dial_set(dial, SDL_atoi(dial->typed));
    }
    dial_stop_typing(dial);
}

/* Appends digits. One that would exceed the maximum is refused; the minimum
 * can only be checked on validation ("1" is a fine start for "150"). */
static void dial_type(UiDial *dial, const char *text)
{
    for (; *text != '\0'; text++) {
        if (*text >= '0' && *text <= '9') {
            int number = SDL_atoi(dial->typed) * 10 + (*text - '0');

            if (number <= dial->max) {
                snprintf(dial->typed, sizeof(dial->typed), "%d", number);
            }
        }
    }
}

static void dial_key(UiDial *dial, SDL_Keycode key)
{
    size_t length = SDL_strlen(dial->typed);

    if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
        ui_dial_validate(dial);
    } else if (key == SDLK_ESCAPE) {
        dial_stop_typing(dial);
    } else if (key == SDLK_BACKSPACE && length > 0) {
        dial->typed[length - 1] = '\0';
    }
}

/* One of the two keys goes down, and the value moves by its step. */
static void dial_push(UiDial *dial, int step)
{
    ui_dial_set(dial, dial->value + step);
    dial->key = step;
    dial->key_held = 1;
    dial->key_at = SDL_GetTicks();
}

static void dial_press(UiDial *dial, int x, int y)
{
    SDL_Rect column = dial_number_rect(dial);
    SDL_Rect up = ui_dial_up_rect(dial);
    SDL_Rect down = ui_dial_down_rect(dial);

    if (point_in_rect(x, y, &up)) {
        dial_push(dial, 1);
    } else if (point_in_rect(x, y, &down)) {
        dial_push(dial, -1);
    } else if (point_in_rect(x, y, &column)) {
        dial->dragging = 1;
        dial->moved = 0;
        dial->drag_y = y;
        dial->drag_value = dial->value;
    }
}

void ui_dial_event(UiDial *dial, const SDL_Event *event)
{
    if (event->type == SDL_MOUSEBUTTONUP) {
        dial->key_held = 0;
    }
    if (dial->locked) {
        dial->dragging = 0;
        dial_stop_typing(dial);
        return;
    }
    switch (event->type) {
    case SDL_MOUSEBUTTONDOWN:
        ui_dial_validate(dial);
        if (event->button.button == SDL_BUTTON_LEFT) {
            dial_press(dial, event->button.x, event->button.y);
        }
        break;
    case SDL_MOUSEMOTION:
        if (dial->dragging) {
            /* One unit per pixel; dragging up increases. */
            int delta = dial->drag_y - event->motion.y;

            if (delta >= DIAL_CLICK_SLOP || delta <= -DIAL_CLICK_SLOP) {
                dial->moved = 1;
            }
            if (dial->moved) {
                ui_dial_set(dial, dial->drag_value + delta);
            }
        }
        break;
    case SDL_MOUSEBUTTONUP:
        if (dial->dragging && !dial->moved &&
            event->button.which != SDL_TOUCH_MOUSEID) {
            dial->editing = 1; /* a plain click on the number */
            dial->typed[0] = '\0';
            SDL_StartTextInput();
        }
        dial->dragging = 0;
        break;
    case SDL_TEXTINPUT:
        if (dial->editing) {
            dial_type(dial, event->text.text);
        }
        break;
    case SDL_KEYDOWN:
        if (dial->editing) {
            dial_key(dial, event->key.keysym.sym);
        }
        break;
    case SDL_MOUSEWHEEL: {
        int mx = 0;
        int my = 0;

        SDL_GetMouseState(&mx, &my);
        if (point_in_rect(mx, my, &dial->rect)) {
            ui_dial_validate(dial);
            ui_dial_set(dial, dial->value + (event->wheel.y > 0) -
                                  (event->wheel.y < 0));
        }
        break;
    }
    default:
        break;
    }
}

/* A toothed ring and wheel (inside or outside) to scale, one of the two in
 * ink blue. At rest the wheel sits on the right; while the card is hovered it
 * rolls, with its true rotation shown by the pen it carries. */
static void dial_draw_gears(SDL_Renderer *renderer, const UiDial *dial,
                            const UiTheme *theme, float cx, float cy)
{
    int inside = !dial->wheel_outside;
    float room = dial->compact ? COMPACT_ART_R : DIAL_GEAR_R;
    float rim = dial->compact ? COMPACT_RING_RIM : DIAL_RING_RIM;
    float scale = ui_gear_scale(dial->ring_teeth, dial->wheel_teeth, !inside,
                                room, dial->compact ? room : DIAL_GEAR_SPAN,
                                2.0f);
    float ring_r = scale * (float)dial->ring_teeth;
    float wheel_r = SDL_max(scale * (float)dial->wheel_teeth, GEAR_MIN_PX);
    float orbit = inside ? ring_r - wheel_r : ring_r + wheel_r;
    /* The ring's teeth face the wheel. */
    float outer = inside ? ring_r + rim : ring_r;
    float inner = inside ? ring_r : SDL_max(ring_r - rim, 0.0f);
    float theta = 0.0f;
    float phi = 0.0f;
    float wx;
    float wy;
    int rolling;
    int mx = 0;
    int my = 0;
    int wheel_filled = dial->icon == UI_DIAL_ICON_WHEEL;
    SDL_Color ring_color = wheel_filled ? theme->pale : theme->accent;
    SDL_Color wheel_color = wheel_filled ? theme->accent : theme->pale;

    SDL_GetMouseState(&mx, &my);
    rolling = !dial->locked && point_in_rect(mx, my, &dial->rect);
    if (rolling) {
        theta = (float)UI_TWO_PI * (float)(SDL_GetTicks() % ICON_ORBIT_MS) /
                (float)ICON_ORBIT_MS;
        phi = theta * (inside ? -orbit : orbit) / wheel_r;
    }
    /* Screen y grows downwards: subtract the sines, so the wheel turns the
     * same way as the curve on the canvas. */
    wx = cx + orbit * cosf(theta);
    wy = cy - orbit * sinf(theta);

    relief_gear(renderer, cx + 1.5f, cy + 2.5f, outer, inner, inside, 0.0f,
                CAST);
    relief_gear(renderer, cx, cy, outer, inner, inside, 0.0f, ring_color);
    relief_gear(renderer, wx + 1.5f, wy + 2.5f, wheel_r, 0.0f, 0, -phi, CAST);
    relief_gear(renderer, wx, wy, wheel_r, 0.0f, 0, -phi, wheel_color);

    if (rolling) {
        SDL_Color mark = wheel_filled ? theme->knob : theme->accent;
        float hole = wheel_r * (float)dial->pen_percent / 100.0f;
        float arm = inside ? hole : -hole;
        float pen_x = wx + arm * cosf(phi);
        float pen_y = wy - arm * sinf(phi);

        SDL_SetRenderDrawColor(renderer, mark.r, mark.g, mark.b, mark.a);
        SDL_RenderDrawLineF(renderer, wx, wy, pen_x, pen_y);
        relief_ball(renderer, pen_x, pen_y, 2.5f, mark);
    } else if (wheel_r >= 6.0f) {
        draw_recess(renderer, wx, wy, 2.5f, theme->side);
    }
}

/* The wheel and its pen, a ball set at `value` percent of the radius in a
 * groove: always inside the wheel, like the holes of a real spirograph. */
static void dial_draw_pen(SDL_Renderer *renderer, const UiDial *dial,
                          const UiTheme *theme, float cx, float cy)
{
    static const SDL_FPoint holes[] = { /* in radii, from the centre */
        {-0.52f, -0.42f}, {-0.48f, 0.12f}, {-0.10f, 0.45f}};
    float radius = dial->compact ? COMPACT_PEN_WHEEL_R : DIAL_PEN_WHEEL_R;
    float ball = dial->compact ? 3.5f : 5.0f;
    float pen_x = cx + (radius - 3.0f) * (float)dial->value / 100.0f;
    SDL_FRect groove = {cx - ball * 0.7f, cy - ball * 0.7f,
                        radius - 2.0f + ball * 0.7f, ball * 1.4f};

    relief_gear(renderer, cx + 1.5f, cy + 2.5f, radius, 0.0f, 0, 0.0f, CAST);
    relief_gear(renderer, cx, cy, radius, 0.0f, 0, 0.0f, theme->pale);
    relief_slab(renderer, groove, ball * 0.7f, -2.0f, theme->side);
    for (size_t i = 0; i < SDL_arraysize(holes); i++) {
        draw_recess(renderer, cx + holes[i].x * radius,
                    cy + holes[i].y * radius, ball * 0.45f, theme->side);
    }
    draw_ball(renderer, pen_x, cy, ball, theme->accent);
}

/* A raised key with its chevron, pointing up (step 1) or down (-1). */
static void dial_draw_key(SDL_Renderer *renderer, const UiDial *dial,
                          const UiTheme *theme, SDL_Rect key, int step)
{
    int possible = !dial->locked && (step > 0 ? dial->value < dial->max
                                              : dial->value > dial->min);
    /* A key that reaches its limit while held still moves. */
    int pressed = !dial->locked && dial->key == step &&
                  just_pressed(dial->key_held, dial->key_at);
    SDL_Rect face = draw_block(renderer, key, 7.0f, KEY_DEPTH, pressed,
                               theme->hover, theme->side);
    float cx = (float)face.x + (float)face.w / 2.0f;
    float cy = (float)face.y + (float)face.h / 2.0f;

    relief_chevron(renderer, cx, cy + 1.0f, 8.0f, 3.0f, -step, LIT);
    relief_chevron(renderer, cx, cy, 8.0f, 3.0f, -step,
                   possible ? theme->text : theme->faint);
}

/* A smaller, fainter number, seen at a slant higher or lower on the drum. */
static void dial_draw_neighbour(SDL_Renderer *renderer, int value,
                                SDL_Color color, float cx, float cy)
{
    char number[16];
    int w = 0;
    int h = 0;

    snprintf(number, sizeof(number), "%d", value);
    font_measure_large(number, color, &w, &h);
    SDL_FRect dst = {cx - (float)w * 0.35f, cy - (float)h * 0.25f,
                     (float)w * 0.7f, (float)h * 0.5f};

    font_draw_large_in(renderer, number, color, &dst);
}

/* The number on its drum, seen through a window between the two keys. */
static void dial_draw_number(SDL_Renderer *renderer, const UiDial *dial,
                             const UiTheme *theme, SDL_Color color)
{
    SDL_Rect column = dial_number_rect(dial);
    int width = dial->compact ? column.w - 10
                              : SDL_min(column.w - 12, DIAL_WINDOW_W);
    /* Between the keys as drawn, which are slimmer than their hit areas. */
    SDL_Rect window = {column.x + (column.w - width) / 2,
                       column.y + (dial->compact ? 22 : 24), width,
                       dial->compact ? 39 : 77};
    SDL_FRect drum = to_frect(window);
    float cx = (float)window.x + (float)window.w / 2.0f;
    float cy = (float)window.y + (float)window.h / 2.0f;
    char number[16];
    int w = 0;
    int h = 0;

    relief_slab(renderer, drum, 8.0f, -2.5f, theme->side);
    drum.x += 3.0f;
    drum.y += 3.0f;
    drum.w -= 6.0f;
    drum.h -= 5.0f;
    relief_drum(renderer, drum, 6.0f, theme->hover);

    /* While typing: the digits so far, or the current value faded until the
     * first one; underlined either way. */
    if (dial->editing && dial->typed[0] != '\0') {
        snprintf(number, sizeof(number), "%s", dial->typed);
    } else {
        snprintf(number, sizeof(number), "%d", dial->value);
        if (dial->editing) {
            color = theme->dim;
        }
    }
    font_measure_large(number, color, &w, &h);
    font_draw_large(renderer, number, color, (int)(cx - (float)w / 2.0f),
                    (int)(cy - (float)h / 2.0f));

    if (dial->editing) {
        SDL_Rect cursor = {window.x + 14, (int)cy + 17, window.w - 28, 2};

        SDL_SetRenderDrawColor(renderer, theme->accent.r, theme->accent.g,
                               theme->accent.b, theme->accent.a);
        SDL_RenderFillRect(renderer, &cursor);
    } else if (window.h >= DIAL_NEIGHBOURS_H) {
        float offset = 0.36f * (float)window.h;

        /* Laid out like the keys: more above, less below. */
        if (dial->value < dial->max) {
            dial_draw_neighbour(renderer, dial->value + 1, theme->side, cx,
                                cy - offset);
        }
        if (dial->value > dial->min) {
            dial_draw_neighbour(renderer, dial->value - 1, theme->side, cx,
                                cy + offset);
        }
    }
}

void ui_dial_draw(SDL_Renderer *renderer, const UiDial *dial,
                  const UiTheme *theme)
{
    int art_w = dial->compact ? dial->rect.w : DIAL_ART_W;
    float art_cx = (float)dial->rect.x + (float)art_w / 2.0f;
    float art_cy = (float)(dial->rect.y +
                           (dial->compact ? COMPACT_ART_CY : DIAL_ART_CY));
    SDL_Rect column = dial_number_rect(dial);
    UiTheme colors = *theme;
    int key_w = SDL_min(column.w - 16, DIAL_KEY_W);
    int key_x = column.x + (column.w - key_w) / 2;
    char caption[48];
    int w = 0;
    int h = 0;

    if (dial->locked) {
        colors.text = theme->dim;
        colors.accent = theme->dim;
    }

    draw_block(renderer, dial->rect, 11.0f, CARD_DEPTH, 0, theme->widget,
               theme->side);

    if (dial->icon == UI_DIAL_ICON_PEN) {
        dial_draw_pen(renderer, dial, &colors, art_cx, art_cy);
    } else {
        dial_draw_gears(renderer, dial, &colors, art_cx, art_cy);
    }

    if (dial->compact) {
        const char *label = dial->label;

        font_measure_small(label, colors.text, &w, &h);
        if (w > dial->rect.w - COMPACT_TEXT_MARGIN &&
            dial->short_label != NULL) {
            label = dial->short_label;
            font_measure_small(label, colors.text, &w, &h);
        }
        engrave(renderer, font_draw_small, label, colors.text,
                dial->rect.x + (art_w - w) / 2, dial->rect.y + 3);
    } else {
        font_measure(dial->label, colors.text, &w, &h);
        engrave(renderer, font_draw, dial->label, colors.text,
                dial->rect.x + (art_w - w) / 2, dial->rect.y + DIAL_LABEL_Y);
    }

    snprintf(caption, sizeof(caption), "%d \u00e0 %d %s", dial->min, dial->max,
             dial->unit != NULL ? dial->unit : "");
    font_measure_small(caption, theme->dim, &w, &h);
    if (dial->compact && w > dial->rect.w - COMPACT_TEXT_MARGIN &&
        dial->short_unit != NULL) {
        snprintf(caption, sizeof(caption), "%d \u00e0 %d %s", dial->min,
                 dial->max, dial->short_unit);
        font_measure_small(caption, theme->dim, &w, &h);
    }
    /* A card cut short for a low screen has no room for the range. */
    if (!dial->compact || dial->rect.h > COMPACT_NUMBER_Y + COMPACT_NUMBER_H) {
        font_draw_small(renderer, caption, theme->dim,
                        dial->rect.x + (art_w - w) / 2,
                        dial->rect.y + (dial->compact ? COMPACT_CAPTION_Y
                                                      : DIAL_CAPTION_Y));
    }

    dial_draw_number(renderer, dial, theme,
                     dial->dragging || dial->editing ? colors.accent
                                                     : colors.text);

    /* The keys sit inside their hit areas. */
    dial_draw_key(renderer, dial, theme,
                  (SDL_Rect){key_x, column.y + (dial->compact ? 0 : 4), key_w,
                             dial->compact ? 20 : 18},
                  1);
    dial_draw_key(renderer, dial, theme,
                  (SDL_Rect){key_x, column.y + (dial->compact ? 63 : 103),
                             key_w, dial->compact ? 19 : 18},
                  -1);
}

/* ---- Sliders ------------------------------------------------------------------ */

/* The track occupies the bottom strip of the slider rect. */
static SDL_Rect slider_track_rect(const UiSlider *slider)
{
    SDL_Rect track = slider->rect;

    track.x += SLIDER_PAD;
    track.w -= 2 * SLIDER_PAD;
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

    /* Optional snapping. */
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
            point_in_rect(event->button.x, event->button.y, &slider->rect) &&
            event->button.y >= slider_handle_rect(slider).y) {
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

void ui_slider_draw(SDL_Renderer *renderer, const UiSlider *slider,
                    const UiTheme *theme)
{
    char value[32];
    SDL_Rect track = slider_track_rect(slider);
    SDL_Rect handle = slider_handle_rect(slider);
    SDL_FRect groove = {(float)track.x - 2.0f, (float)track.y + 1.0f,
                        (float)track.w + 4.0f, 8.0f};
    float knob_x = (float)handle.x + (float)handle.w / 2.0f;
    int value_w = 0;
    int value_h = 0;

    draw_block(renderer, slider->rect, 9.0f, PLATE_DEPTH, 0, theme->widget,
               theme->side);

    /* Label on the left, current value on the right. */
    engrave(renderer, font_draw, slider->label, theme->text,
            slider->rect.x + SLIDER_PAD, slider->rect.y + 2);
    snprintf(value, sizeof(value), "%.*f", slider->decimals, slider->value);
    for (char *c = value; *c != '\0'; c++) {
        if (*c == '.') {
            *c = ','; /* French interface */
        }
    }
    font_measure(value, theme->dim, &value_w, &value_h);
    engrave(renderer, font_draw, value, theme->dim,
            slider->rect.x + slider->rect.w - SLIDER_PAD - value_w,
            slider->rect.y + 2);

    /* A groove, inked up to the knob. */
    relief_slab(renderer, groove, 4.0f, -2.5f, theme->faint);
    groove.x += 1.0f;
    groove.y += 1.0f;
    groove.w = knob_x - groove.x;
    groove.h -= 2.0f;
    relief_slab(renderer, groove, 3.0f, 1.5f, theme->accent);

    draw_ball(renderer, knob_x, (float)handle.y + (float)handle.h / 2.0f,
              slider->dragging ? KNOB_R + 1.0f : KNOB_R, theme->knob);
}
