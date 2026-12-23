/*
 * Dum Spiro Spero — sober UI widgets (buttons, dials, sliders) on SDL2.
 * See ui.h for the contract.
 */
#include <math.h>
#include <stdio.h>

#include <SDL2/SDL.h>

#include "font.h"
#include "ui.h"

#define UI_TWO_PI 6.28318530717958647692

#define SLIDER_TRACK_H 10
#define SLIDER_PAD 10 /* inside the slider's card */
#define SLIDER_HANDLE_W 10
#define SLIDER_HANDLE_H 20

#define ICON_SEGMENTS 48
#define ICON_ORBIT_MS 4000 /* one turn of the rolling wheel around the circle */

#define SWITCH_W 46
#define SWITCH_H 24
#define SWITCH_MARGIN 12

/* Dial card: pictogram and label on the left, number column on the right. */
#define DIAL_ART_W 164        /* width of the pictogram + label column */
#define DIAL_ART_CY 46        /* pictogram centre, from the card's top */
#define DIAL_LABEL_Y 90       /* label top, from the card's top */
#define DIAL_CAPTION_Y 109     /* range and unit, from the card's top */
#define DIAL_ARROW_H 22       /* height of each arrow hit area */
#define DIAL_ARROW_HALF_W 9.0f
#define DIAL_ARROW_HALF_H 4.0f
#define DIAL_PEN_WHEEL_R 36.0f
/* Compact card: label, pictogram, number between its arrows, range. */
#define COMPACT_ART_CY 38
#define COMPACT_ART_R 17.0f
#define COMPACT_NUMBER_Y 54
#define COMPACT_NUMBER_H 86
#define COMPACT_ARROW_H 26
#define COMPACT_CAPTION_Y 139
#define COMPACT_TEXT_MARGIN 6   /* label and range: kept off the borders */
#define DIAL_GEAR_R 42.0f       /* largest radius drawn */
#define DIAL_GEAR_SPAN 42.0f    /* outside: ring + 2 wheel radii (full orbit) */
#define DIAL_CLICK_SLOP 3       /* px of movement that turn a click into a drag */
#define GEAR_MIN_PX 2.0f        /* keeps the tiniest wheels visible */

void ui_theme_default(UiTheme *t)
{
    t->panel = (SDL_Color){48, 31, 20, 208};
    t->border = (SDL_Color){94, 68, 48, 255};
    t->title = (SDL_Color){244, 237, 223, 255};
    t->widget = (SDL_Color){243, 239, 230, 255};
    t->hover = (SDL_Color){255, 253, 247, 255};
    t->text = (SDL_Color){22, 34, 92, 255};
    t->dim = (SDL_Color){112, 100, 88, 255};
    t->faint = (SDL_Color){206, 198, 184, 255};
    t->accent = (SDL_Color){34, 60, 150, 255};
    t->on_accent = (SDL_Color){250, 247, 238, 255};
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

/* ---- Dials -------------------------------------------------------------------- */

static void ui_fill_circle(SDL_Renderer *renderer, float cx, float cy,
                           float radius, SDL_Color color)
{
    float dy;

    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    for (dy = -radius; dy <= radius; dy += 1.0f) {
        float half = sqrtf(radius * radius - dy * dy);

        SDL_RenderDrawLineF(renderer, cx - half, cy + dy, cx + half, cy + dy);
    }
}

/* A pill-shaped switch with a round knob, right-aligned in the button. */
static void button_draw_switch(SDL_Renderer *renderer, const UiButton *button,
                               const UiTheme *theme)
{
    float radius = SWITCH_H / 2.0f;
    float left = (float)(button->rect.x + button->rect.w - SWITCH_MARGIN -
                         SWITCH_W);
    float right = left + SWITCH_W;
    float cy = (float)button->rect.y + (float)button->rect.h / 2.0f;
    SDL_Color track = !button->enabled ? theme->faint
                      : button->on     ? theme->accent
                                       : theme->dim;
    SDL_Color knob = theme->hover;
    SDL_FRect middle = {left + radius, cy - radius, SWITCH_W - 2.0f * radius,
                        SWITCH_H};

    ui_fill_circle(renderer, left + radius, cy, radius, track);
    ui_fill_circle(renderer, right - radius, cy, radius, track);
    SDL_SetRenderDrawColor(renderer, track.r, track.g, track.b, track.a);
    SDL_RenderFillRectF(renderer, &middle);
    ui_fill_circle(renderer, button->on ? right - radius : left + radius, cy,
                   radius - 3.0f, knob);
}

void ui_button_draw(SDL_Renderer *renderer, const UiButton *button,
                    const UiTheme *theme)
{
    int hovered = button->enabled && button_hovered(button);
    SDL_Color fill = hovered ? theme->hover : theme->widget;
    SDL_Color label_color = button->enabled ? theme->text : theme->dim;
    int label_w = 0;
    int label_h = 0;
    int label_x;

    if (button->primary && button->enabled) {
        fill = theme->accent;
        label_color = theme->on_accent;
        if (hovered) { /* a little brighter under the pointer */
            fill.r = (Uint8)(fill.r + 18);
            fill.g = (Uint8)(fill.g + 24);
            fill.b = (Uint8)(fill.b + 40);
        }
    }
    SDL_SetRenderDrawColor(renderer, fill.r, fill.g, fill.b, fill.a);
    SDL_RenderFillRect(renderer, &button->rect);
    SDL_SetRenderDrawColor(renderer, theme->border.r, theme->border.g,
                            theme->border.b, theme->border.a);
    SDL_RenderDrawRect(renderer, &button->rect);

    font_measure(button->label, label_color, &label_w, &label_h);
    label_x = button->rect.x + (button->rect.w - label_w) / 2;
    if (button->is_switch) {
        label_x = button->rect.x + SWITCH_MARGIN;
        button_draw_switch(renderer, button, theme);
    }
    font_draw(renderer, button->label, label_color, label_x,
              button->rect.y + (button->rect.h - label_h) / 2);
}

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

    int arrow = dial->compact ? COMPACT_ARROW_H : DIAL_ARROW_H;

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

static void dial_press(UiDial *dial, int x, int y)
{
    SDL_Rect column = dial_number_rect(dial);
    SDL_Rect up = ui_dial_up_rect(dial);
    SDL_Rect down = ui_dial_down_rect(dial);

    if (point_in_rect(x, y, &up)) {
        ui_dial_set(dial, dial->value + 1);
    } else if (point_in_rect(x, y, &down)) {
        ui_dial_set(dial, dial->value - 1);
    } else if (point_in_rect(x, y, &column)) {
        dial->dragging = 1;
        dial->moved = 0;
        dial->drag_y = y;
        dial->drag_value = dial->value;
    }
}

void ui_dial_event(UiDial *dial, const SDL_Event *event)
{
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

/* Ring + wheel (inside or outside) to scale, with one of the two filled. At
 * rest the wheel sits on the right; while the card is hovered it rolls, with
 * its true rotation shown by the pen it carries. */
static void dial_draw_gears(SDL_Renderer *renderer, const UiDial *dial,
                            const UiTheme *theme, float cx, float cy)
{
    int inside = !dial->wheel_outside;
    float room = dial->compact ? COMPACT_ART_R : DIAL_GEAR_R;
    float scale = ui_gear_scale(dial->ring_teeth, dial->wheel_teeth, !inside,
                                room, dial->compact ? room : DIAL_GEAR_SPAN,
                                2.0f);
    float ring_r = scale * (float)dial->ring_teeth;
    float wheel_r = SDL_max(scale * (float)dial->wheel_teeth, GEAR_MIN_PX);
    float orbit = inside ? ring_r - wheel_r : ring_r + wheel_r;
    float theta = 0.0f;
    float wx;
    float wy;
    int rolling;
    int mx = 0;
    int my = 0;
    int wheel_filled = dial->icon == UI_DIAL_ICON_WHEEL;

    SDL_GetMouseState(&mx, &my);
    rolling = !dial->locked && point_in_rect(mx, my, &dial->rect);
    if (rolling) {
        theta = (float)UI_TWO_PI * (float)(SDL_GetTicks() % ICON_ORBIT_MS) /
                (float)ICON_ORBIT_MS;
    }
    /* Screen y grows downwards: subtract the sines, so the wheel turns the
     * same way as the curve on the canvas. */
    wx = cx + orbit * cosf(theta);
    wy = cy - orbit * sinf(theta);

    if (wheel_filled) {
        ui_draw_circle(renderer, cx, cy, ring_r, theme->text);
        ui_fill_circle(renderer, wx, wy, wheel_r, theme->accent);
    } else {
        ui_fill_circle(renderer, cx, cy, ring_r, theme->accent);
        ui_fill_circle(renderer, wx, wy, wheel_r, theme->widget);
        ui_draw_circle(renderer, wx, wy, wheel_r, theme->text);
    }

    if (rolling) {
        SDL_Color mark = wheel_filled ? theme->widget : theme->text;
        float phi = theta * (inside ? -orbit : orbit) / wheel_r;
        float hole = wheel_r * (float)dial->pen_percent / 100.0f;
        float arm = inside ? hole : -hole;
        float pen_x = wx + arm * cosf(phi);
        float pen_y = wy - arm * sinf(phi);

        SDL_SetRenderDrawColor(renderer, mark.r, mark.g, mark.b, mark.a);
        SDL_RenderDrawLineF(renderer, wx, wy, pen_x, pen_y);
        ui_fill_circle(renderer, pen_x, pen_y, 2.0f, mark);
    }
}

/* The wheel and its pen, at `value` percent of the radius: always inside the
 * wheel, like the holes of a real spirograph. */
static void dial_draw_pen(SDL_Renderer *renderer, const UiDial *dial,
                          const UiTheme *theme, float cx, float cy)
{
    float radius = dial->compact ? COMPACT_ART_R : DIAL_PEN_WHEEL_R;
    float pen_x = cx + radius * (float)dial->value / 100.0f;

    ui_draw_circle(renderer, cx, cy, radius, theme->text);
    ui_fill_circle(renderer, cx, cy, 2.0f, theme->dim);
    SDL_SetRenderDrawColor(renderer, theme->dim.r, theme->dim.g,
                           theme->dim.b, theme->dim.a);
    SDL_RenderDrawLineF(renderer, cx, cy, pen_x, cy);
    ui_fill_circle(renderer, pen_x, cy, 4.0f, theme->accent);
}

/* A small chevron pointing up (direction -1) or down (+1). */
static void dial_draw_arrow(SDL_Renderer *renderer, const SDL_Rect *area,
                            float direction, SDL_Color color)
{
    float cx = (float)area->x + (float)area->w / 2.0f;
    float cy = (float)area->y + (float)area->h / 2.0f;
    float tip = cy + direction * DIAL_ARROW_HALF_H;
    float base = cy - direction * DIAL_ARROW_HALF_H;

    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderDrawLineF(renderer, cx - DIAL_ARROW_HALF_W, base, cx, tip);
    SDL_RenderDrawLineF(renderer, cx, tip, cx + DIAL_ARROW_HALF_W, base);
}

void ui_dial_draw(SDL_Renderer *renderer, const UiDial *dial,
                  const UiTheme *theme)
{
    int art_w = dial->compact ? dial->rect.w : DIAL_ART_W;
    float art_cx = (float)dial->rect.x + (float)art_w / 2.0f;
    float art_cy = (float)(dial->rect.y +
                           (dial->compact ? COMPACT_ART_CY : DIAL_ART_CY));
    SDL_Rect column = dial_number_rect(dial);
    SDL_Rect up = ui_dial_up_rect(dial);
    SDL_Rect down = ui_dial_down_rect(dial);
    UiTheme colors = *theme;
    SDL_Color number_color;
    char number[16];
    char caption[48];
    int w = 0;
    int h = 0;

    if (dial->locked) {
        colors.text = theme->dim;
        colors.accent = theme->dim;
    }
    number_color = dial->dragging || dial->editing ? colors.accent
                                                   : colors.text;

    SDL_SetRenderDrawColor(renderer, theme->widget.r, theme->widget.g,
                           theme->widget.b, theme->widget.a);
    SDL_RenderFillRect(renderer, &dial->rect);
    SDL_SetRenderDrawColor(renderer, theme->border.r, theme->border.g,
                           theme->border.b, theme->border.a);
    SDL_RenderDrawRect(renderer, &dial->rect);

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
        font_draw_small(renderer, label, colors.text,
                        dial->rect.x + (art_w - w) / 2, dial->rect.y + 3);
    } else {
        font_measure(dial->label, colors.text, &w, &h);
        font_draw(renderer, dial->label, colors.text,
                  dial->rect.x + (art_w - w) / 2,
                  dial->rect.y + DIAL_LABEL_Y);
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

    /* While typing: the digits so far, or the current value faded until the
     * first one; underlined either way. */
    if (dial->editing && dial->typed[0] != '\0') {
        snprintf(number, sizeof(number), "%s", dial->typed);
    } else {
        snprintf(number, sizeof(number), "%d", dial->value);
        if (dial->editing) {
            number_color = theme->dim;
        }
    }
    font_measure_large(number, number_color, &w, &h);
    font_draw_large(renderer, number, number_color,
                    column.x + (column.w - w) / 2,
                    column.y + (column.h - h) / 2);
    if (dial->editing) {
        SDL_Rect cursor = {column.x + 22, column.y + column.h / 2 + 22,
                           column.w - 44, 2};

        SDL_SetRenderDrawColor(renderer, theme->accent.r, theme->accent.g,
                               theme->accent.b, theme->accent.a);
        SDL_RenderFillRect(renderer, &cursor);
    }
    if (!dial->locked) {
        dial_draw_arrow(renderer, &up, -1.0f,
                        dial->value < dial->max ? theme->dim : theme->faint);
        dial_draw_arrow(renderer, &down, 1.0f,
                        dial->value > dial->min ? theme->dim : theme->faint);
    }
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

    SDL_SetRenderDrawColor(renderer, theme->widget.r, theme->widget.g,
                           theme->widget.b, theme->widget.a);
    SDL_RenderFillRect(renderer, &slider->rect);
    SDL_SetRenderDrawColor(renderer, theme->border.r, theme->border.g,
                           theme->border.b, theme->border.a);
    SDL_RenderDrawRect(renderer, &slider->rect);

    /* Label on the left, current value on the right. */
    font_draw(renderer, slider->label, theme->text,
              slider->rect.x + SLIDER_PAD, slider->rect.y + 2);
    snprintf(value, sizeof(value), "%.*f", slider->decimals, slider->value);
    for (char *c = value; *c != '\0'; c++) {
        if (*c == '.') {
            *c = ','; /* French interface */
        }
    }
    {
        int value_w = 0;
        int value_h = 0;

        font_measure(value, theme->dim, &value_w, &value_h);
        font_draw(renderer, value, theme->dim,
                  slider->rect.x + slider->rect.w - SLIDER_PAD - value_w,
                  slider->rect.y + 2);
    }

    SDL_SetRenderDrawColor(renderer, theme->faint.r, theme->faint.g,
                           theme->faint.b, theme->faint.a);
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
