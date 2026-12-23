/*
 * Widget tests: slider and dial adjustment, button activation
 * (enabled/disabled, inside/outside), and the draw paths.
 */
#include <math.h>

#include "test_util.h"
#include "../src/font.h"
#include "../src/relief.h"
#include "../src/ui.h"

static void send_mouse_down(UiSlider *s, int x, int y)
{
    SDL_Event e;

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    ui_slider_event(s, &e);
}

static void send_mouse_motion(UiSlider *s, int x, int y)
{
    SDL_Event e;

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEMOTION;
    e.motion.x = x;
    e.motion.y = y;
    ui_slider_event(s, &e);
}

static void test_slider_value_mapping(void)
{
    UiSlider s;

    SDL_memset(&s, 0, sizeof(s));
    s.label = "test";
    s.min = 0.0;
    s.max = 100.0;
    s.value = 50.0;
    s.rect.x = 0;
    s.rect.y = 0;
    s.rect.w = 200;
    s.rect.h = 64;

    /* Press at the left edge of the track: value -> min. */
    send_mouse_down(&s, 0, 60);
    CHECK(s.value == 0.0);
    CHECK(s.dragging == 1);

    /* Drag past the right edge: clamped to max. */
    send_mouse_motion(&s, 5000, 60);
    CHECK(s.value == 100.0);

    /* Drag past the left edge: clamped to min. */
    send_mouse_motion(&s, -5000, 60);
    CHECK(s.value == 0.0);

    /* Drag to the middle: value around the midpoint. */
    send_mouse_motion(&s, 100, 60);
    CHECK_F(s.value > 45.0 && s.value < 55.0, "value=%f", s.value);

    /* Release: dragging stops, further motion is ignored. */
    {
        SDL_Event e;

        SDL_memset(&e, 0, sizeof(e));
        e.type = SDL_MOUSEBUTTONUP;
        ui_slider_event(&s, &e);
        CHECK(s.dragging == 0);
        send_mouse_motion(&s, 150, 60);
        CHECK_F(s.value > 45.0 && s.value < 55.0, "value=%f", s.value);
    }
}

static void test_slider_outside_is_ignored(void)
{
    UiSlider s;

    SDL_memset(&s, 0, sizeof(s));
    s.label = "test";
    s.min = 0.0;
    s.max = 100.0;
    s.value = 50.0;
    s.rect.x = 0;
    s.rect.y = 0;
    s.rect.w = 200;
    s.rect.h = 64;

    /* Press on the label row, above the track: ignored. */
    send_mouse_down(&s, 100, 5);
    CHECK(s.dragging == 0);
    CHECK(s.value == 50.0);

    /* Press far outside the rect: no drag starts, value unchanged. */
    send_mouse_down(&s, 500, 500);
    CHECK(s.dragging == 0);
    CHECK(s.value == 50.0);
}

static void test_slider_snapping(void)
{
    UiSlider s;

    SDL_memset(&s, 0, sizeof(s));
    s.label = "test";
    s.min = 0.0;
    s.max = 100.0;
    s.value = 50.0;
    s.step = 1.0; /* Integer snapping. */
    s.rect.x = 0;
    s.rect.y = 0;
    s.rect.w = 200;
    s.rect.h = 64;

    send_mouse_down(&s, 37, 60);
    /* Any position lands on an integer value (snapped). */
    CHECK(s.value == floor(s.value));
    CHECK(s.value >= 0.0 && s.value <= 100.0);

    /* Any drag lands on an integer value. */
    send_mouse_motion(&s, 143, 60);
    CHECK(s.value == floor(s.value));
    CHECK(s.value >= 0.0 && s.value <= 100.0);

    /* Edge clamping still applies after snapping. */
    send_mouse_motion(&s, 5000, 60);
    CHECK(s.value == 100.0);
    send_mouse_motion(&s, -5000, 60);
    CHECK(s.value == 0.0);
}

static void send_dial(UiDial *d, Uint32 type, int x, int y)
{
    SDL_Event e;

    SDL_memset(&e, 0, sizeof(e));
    e.type = type;
    if (type == SDL_MOUSEMOTION) {
        e.motion.x = x;
        e.motion.y = y;
    } else {
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = x;
        e.button.y = y;
    }
    ui_dial_event(d, &e);
}

static void test_dial_vertical_adjustment(void)
{
    UiDial d;
    SDL_Rect up;
    SDL_Rect down;
    int x;

    SDL_memset(&d, 0, sizeof(d));
    d.label = "test";
    d.min = 10;
    d.max = 50;
    d.value = 30;
    d.rect = (SDL_Rect){0, 0, 268, 92};
    up = ui_dial_up_rect(&d);
    down = ui_dial_down_rect(&d);
    x = up.x + up.w / 2;

    /* A tap on the neighbour above or below steps once, on release. */
    send_dial(&d, SDL_MOUSEBUTTONDOWN, x, up.y + 1);
    CHECK(d.value == 30);
    send_dial(&d, SDL_MOUSEBUTTONUP, x, up.y + 1);
    CHECK(d.value == 31);
    send_dial(&d, SDL_MOUSEBUTTONDOWN, x, down.y + 1);
    send_dial(&d, SDL_MOUSEBUTTONUP, x, down.y + 1);
    CHECK(d.value == 30);
    CHECK(d.editing == 0);

    /* The drum also rolls when taken by a neighbour, without stepping. */
    send_dial(&d, SDL_MOUSEBUTTONDOWN, x, down.y + 1);
    send_dial(&d, SDL_MOUSEMOTION, x, down.y - 4);
    send_dial(&d, SDL_MOUSEBUTTONUP, x, down.y - 4);
    CHECK_F(d.value == 35, "value=%d", d.value);
    d.value = 30;

    /* Drag the number: up increases, down decreases, both clamped. */
    send_dial(&d, SDL_MOUSEBUTTONDOWN, x, 46);
    send_dial(&d, SDL_MOUSEMOTION, x, 36);
    CHECK_F(d.value == 40, "value=%d", d.value);
    send_dial(&d, SDL_MOUSEMOTION, x, -500);
    CHECK(d.value == 50);
    send_dial(&d, SDL_MOUSEMOTION, x, 500);
    CHECK(d.value == 10);
    send_dial(&d, SDL_MOUSEBUTTONUP, x, 500);
    send_dial(&d, SDL_MOUSEMOTION, x, 0);
    CHECK(d.value == 10);

    /* A locked dial ignores input, and drops a drag in progress. */
    send_dial(&d, SDL_MOUSEBUTTONDOWN, x, 46);
    d.locked = 1;
    send_dial(&d, SDL_MOUSEMOTION, x, 0);
    send_dial(&d, SDL_MOUSEBUTTONDOWN, x, up.y + 1);
    CHECK(d.value == 10);
    CHECK(d.dragging == 0);
    d.locked = 0;

    /* A press on the pictogram side does nothing. */
    send_dial(&d, SDL_MOUSEBUTTONDOWN, 20, 46);
    CHECK(d.dragging == 0);
    CHECK(d.value == 10);
}

static void test_dial_mouse_wheel(void)
{
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Event e;
    UiDial d;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    SDL_memset(&d, 0, sizeof(d));
    d.max = 100;
    d.value = 50;
    d.rect = (SDL_Rect){100, 100, 268, 92};
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEWHEEL;

    SDL_WarpMouseInWindow(window, 150, 150);
    SDL_PumpEvents();
    e.wheel.y = 3;
    ui_dial_event(&d, &e);
    CHECK(d.value == 51);
    e.wheel.y = -1;
    ui_dial_event(&d, &e);
    CHECK(d.value == 50);

    SDL_WarpMouseInWindow(window, 5, 5); /* outside the card */
    SDL_PumpEvents();
    ui_dial_event(&d, &e);
    CHECK(d.value == 50);

    dss_test_teardown(window, renderer);
}

/* Every circle and wheel the interface allows must fit in its pictogram. */
static void test_gear_pictograms_fit(void)
{
    int misfits = 0;

    for (int ring = 20; ring <= 200; ring++) {
        for (int wheel = 5; wheel <= 100; wheel++) {
            for (int outside = wheel < ring ? 0 : 1; outside <= 1; outside++) {
                float scale = ui_gear_scale(ring, wheel, outside, 42.0f, 42.0f,
                                            2.0f);

                misfits += scale * (float)ring > 42.01f;
                /* Outside, the wheel's whole orbit must fit. */
                if (outside) {
                    misfits += scale * (float)(ring + 2 * wheel) > 42.01f;
                }
            }
        }
    }
    CHECK_F(misfits == 0, "%d", misfits);
}

static void test_button_activation(void)
{
    UiButton b;

    SDL_memset(&b, 0, sizeof(b));
    b.label = "test";
    b.rect.x = 10;
    b.rect.y = 10;
    b.rect.w = 100;
    b.rect.h = 36;
    b.enabled = 1;

    /* Press inside an enabled button: activated. */
    {
        SDL_Event e;

        SDL_memset(&e, 0, sizeof(e));
        e.type = SDL_MOUSEBUTTONDOWN;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = 60;
        e.button.y = 28;
        CHECK(ui_button_event(&b, &e) == 1);
    }

    /* Press outside: not activated. */
    {
        SDL_Event e;

        SDL_memset(&e, 0, sizeof(e));
        e.type = SDL_MOUSEBUTTONDOWN;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = 500;
        e.button.y = 28;
        CHECK(ui_button_event(&b, &e) == 0);
    }

    /* Disabled button: never activated. */
    {
        SDL_Event e;

        b.enabled = 0;
        SDL_memset(&e, 0, sizeof(e));
        e.type = SDL_MOUSEBUTTONDOWN;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = 60;
        e.button.y = 28;
        CHECK(ui_button_event(&b, &e) == 0);
    }
}

static void test_draw_paths(void)
{
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    UiTheme theme;
    UiSlider s;
    UiButton b;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);

    ui_theme_default(&theme);

    SDL_memset(&s, 0, sizeof(s));
    s.label = "Rayon";
    s.min = 0.0;
    s.max = 100.0;
    s.value = 42.0;
    s.rect.x = 10;
    s.rect.y = 10;
    s.rect.w = 200;
    s.rect.h = 48;
    ui_slider_draw(renderer, &s, &theme);

    /* Every dial pictogram, wheel inside and outside. */
    {
        static const UiDialIcon icons[] = {UI_DIAL_ICON_RING,
                                           UI_DIAL_ICON_WHEEL,
                                           UI_DIAL_ICON_PEN};
        UiDial d;
        int i;

        SDL_memset(&d, 0, sizeof(d));
        d.label = "Roue";
        d.max = 100;
        d.value = 40;
        d.unit = "dents";
        d.ring_teeth = 100;
        d.wheel_teeth = 60;
        d.rect = (SDL_Rect){10, 10, 268, 92};
        for (i = 0; i < 6; i++) {
            d.icon = icons[i % 3];
            d.wheel_outside = i >= 3;
            d.dragging = i >= 3;
            d.locked = i == 0;
            ui_dial_draw(renderer, &d, &theme);
        }
        d.value = d.max; /* no neighbour beyond the limit */
        ui_dial_draw(renderer, &d, &theme);
        d.value = d.min;
        ui_dial_draw(renderer, &d, &theme);
    }

    SDL_memset(&b, 0, sizeof(b));
    b.label = "Dessiner";
    b.rect.x = 10;
    b.rect.y = 100;
    b.rect.w = 100;
    b.rect.h = 36;
    b.enabled = 1;
    ui_button_draw(renderer, &b, &theme);
    b.enabled = 0;
    ui_button_draw(renderer, &b, &theme);

    /* The switch, off and on, enabled and not. */
    b.is_switch = 1;
    b.rect.w = 268;
    for (int state = 0; state < 4; state++) {
        b.on = state & 1;
        b.enabled = state >> 1;
        ui_button_draw(renderer, &b, &theme);
    }

    /* Hovered circle/wheel cards: the wheel rolls, inside and outside. */
    {
        UiDial d;

        SDL_memset(&d, 0, sizeof(d));
        d.label = "Roue";
        d.unit = "dents";
        d.max = 100;
        d.value = 60;
        d.ring_teeth = 100;
        d.wheel_teeth = 60;
        d.pen_percent = 67;
        d.rect = (SDL_Rect){10, 10, 268, 128};
        SDL_WarpMouseInWindow(window, 60, 60);
        SDL_PumpEvents();
        for (int i = 0; i < 4; i++) {
            d.icon = i & 1 ? UI_DIAL_ICON_WHEEL : UI_DIAL_ICON_RING;
            d.wheel_outside = i >> 1;
            ui_dial_draw(renderer, &d, &theme);
        }
        SDL_WarpMouseInWindow(window, 0, 0);
        SDL_PumpEvents();
    }

    /* Compact cards: too narrow for the full texts, then cut short too. */
    {
        UiDial d;

        SDL_memset(&d, 0, sizeof(d));
        d.label = "Position du stylo";
        d.short_label = "Stylo";
        d.unit = "% du rayon";
        d.short_unit = "%";
        d.icon = UI_DIAL_ICON_PEN;
        d.compact = 1;
        d.max = 99;
        d.value = 67;
        d.rect = (SDL_Rect){10, 10, 92, 156};
        ui_dial_draw(renderer, &d, &theme);
        d.rect.h = 140;
        ui_dial_draw(renderer, &d, &theme);
    }

    relief_shutdown();
    font_shutdown();
    dss_test_teardown(window, renderer);
}

/* A finger wobbling while it taps still steps by one. */
static void test_touch_tap_is_forgiving(void)
{
    UiDial d;
    SDL_Event e;

    SDL_memset(&d, 0, sizeof(d));
    d.max = 50;
    d.value = 30;
    d.compact = 1;
    d.rect = (SDL_Rect){0, 0, 92, 156};
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.which = SDL_TOUCH_MOUSEID;
    e.button.x = 46;
    e.button.y = ui_dial_up_rect(&d).y + 14;
    ui_dial_event(&d, &e);

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEMOTION;
    e.motion.which = SDL_TOUCH_MOUSEID;
    e.motion.x = 46;
    e.motion.y = ui_dial_up_rect(&d).y + 9;
    ui_dial_event(&d, &e);
    CHECK(d.value == 30);

    e.type = SDL_MOUSEBUTTONUP;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.which = SDL_TOUCH_MOUSEID;
    e.button.x = 46;
    e.button.y = ui_dial_up_rect(&d).y + 9;
    ui_dial_event(&d, &e);
    CHECK_F(d.value == 31, "value=%d", d.value);
}

/* A button stays down while held, then comes back up. */
static void test_pressed_state(void)
{
    UiButton b;
    SDL_Event e;

    SDL_memset(&b, 0, sizeof(b));
    b.rect = (SDL_Rect){0, 0, 100, 36};
    b.enabled = 1;
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = 50;
    e.button.y = 18;
    CHECK(ui_button_event(&b, &e) == 1);
    CHECK(b.held == 1);
    e.type = SDL_MOUSEBUTTONUP;
    CHECK(ui_button_event(&b, &e) == 0);
    CHECK(b.held == 0);
}

int main(void)
{
    test_slider_value_mapping();
    test_slider_outside_is_ignored();
    test_slider_snapping();
    test_dial_vertical_adjustment();
    test_dial_mouse_wheel();
    test_gear_pictograms_fit();
    test_button_activation();
    test_pressed_state();
    test_touch_tap_is_forgiving();
    test_draw_paths();
    return dss_test_result("test_ui");
}
