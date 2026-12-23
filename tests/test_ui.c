/*
 * Widget tests: slider value mapping and drag behaviour, button activation
 * (enabled/disabled, inside/outside), and the draw paths.
 */
#include <math.h>

#include "test_util.h"
#include "../src/font.h"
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
    s.rect.h = 108; /* pen-slider height (SLIDER_H + diagram strip) */
    s.icon = UI_SLIDER_ICON_PEN;
    s.wheel_radius = 30.0; /* ratio 1.4: pen just outside the wheel */
    ui_slider_draw(renderer, &s, &theme);

    /* Very long arm (ratio 40): the clamp path. */
    s.value = 200.0;
    s.wheel_radius = 5.0;
    ui_slider_draw(renderer, &s, &theme);

    /* Pen at the wheel centre, degenerate guard (r = 0). */
    s.value = 0.0;
    s.wheel_radius = 0.0;
    ui_slider_draw(renderer, &s, &theme);

    /* Plain slider (no diagram). */
    SDL_memset(&s, 0, sizeof(s));
    s.label = "Rayon";
    s.min = 0.0;
    s.max = 100.0;
    s.value = 42.0;
    s.rect.x = 10;
    s.rect.y = 10;
    s.rect.w = 200;
    s.rect.h = 64;
    ui_slider_draw(renderer, &s, &theme);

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

    /* Mode buttons with the wheel diagram: inside and outside, hovered
     * (animated path, mouse warped onto the button) and at rest. */
    b.icon = UI_BUTTON_ICON_WHEEL_INSIDE;
    b.enabled = 1;
    b.rect.h = 140;
    SDL_WarpMouseInWindow(window, b.rect.x + b.rect.w / 2,
                          b.rect.y + b.rect.h / 2);
    ui_button_draw(renderer, &b, &theme);
    b.icon = UI_BUTTON_ICON_WHEEL_OUTSIDE;
    ui_button_draw(renderer, &b, &theme);
    SDL_WarpMouseInWindow(window, 0, 0); /* leave: resting pose */
    ui_button_draw(renderer, &b, &theme);
    b.enabled = 0;
    ui_button_draw(renderer, &b, &theme);

    font_shutdown();
    dss_test_teardown(window, renderer);
}

int main(void)
{
    test_slider_value_mapping();
    test_slider_outside_is_ignored();
    test_slider_snapping();
    test_button_activation();
    test_draw_paths();
    return dss_test_result("test_ui");
}
