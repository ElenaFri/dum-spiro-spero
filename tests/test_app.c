/*
 * Application integration tests: drive the App with synthetic SDL events
 * (headless renderer) — layout invariants, Dessiner/Arr\u00eater workflow,
 * parameter sync, quit paths, and a full frame render.
 */
#include "test_util.h"
#include "../src/app.h"
#include "../src/font.h"

#define TWO_PI_LOCAL 6.28318530717958647692

static void click(App *app, const SDL_Rect *rect)
{
    SDL_Event e;

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = rect->x + rect->w / 2;
    e.button.y = rect->y + rect->h / 2;
    app_handle_event(app, &e);
}

static void test_layout_invariants(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app);

    /* Sliders fill the panel inner width, stacked below the title. The pen
     * slider is taller (its diagram) and the mode button follows it. */
    CHECK(app.slider_R.rect.x == PANEL_PAD);
    CHECK(app.slider_R.rect.w == PANEL_W - 2 * PANEL_PAD);
    CHECK(app.slider_r.rect.y == app.slider_R.rect.y + SLIDER_H + SLIDER_GAP);
    CHECK(app.slider_d.rect.y == app.slider_r.rect.y + SLIDER_H + SLIDER_GAP);
    CHECK(app.slider_d.rect.h == SLIDER_D_H);
    CHECK(app.slider_speed.rect.y ==
          app.slider_d.rect.y + SLIDER_D_H + SLIDER_GAP);
    CHECK(app.button_mode.rect.y == MODE_Y);

    /* Buttons sit side by side under the sliders, non-overlapping. */
    CHECK(app.button_draw.rect.y == BUTTONS_Y);
    CHECK(app.button_stop.rect.x ==
          app.button_draw.rect.x + app.button_draw.rect.w + 10);
    CHECK(app.button_draw.rect.x + app.button_draw.rect.w <=
          app.button_stop.rect.x);

    /* The mode button is tall: animated diagram above its label. */
    CHECK(app.button_mode.rect.y == MODE_Y);
    CHECK(app.button_mode.rect.h == MODE_BUTTON_H);
    CHECK(app.button_draw.rect.y >=
          app.button_mode.rect.y + app.button_mode.rect.h);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

static void test_draw_stop_workflow(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app);

    /* Initially idle: no trace, the toggle button is disabled. */
    CHECK(app.spiro.running == 0);
    CHECK(app.button_stop.enabled == 0);

    /* Clicking the toggle while idle does nothing. */
    click(&app, &app.button_stop.rect);
    CHECK(app.spiro.running == 0);

    /* Dessiner starts the trace. */
    click(&app, &app.button_draw.rect);
    CHECK(app.spiro.running == 1);
    CHECK(app.spiro.has_curve == 1);

    /* A frame updates the toggle state (Arr\u00eater, enabled). */
    app_frame(&app);
    CHECK(app.button_stop.enabled == 1);
    CHECK(SDL_strcmp(app.button_stop.label, "Arr\u00eater") == 0);

    /* The toggle freezes the trace and becomes Reprendre. */
    click(&app, &app.button_stop.rect);
    CHECK(app.spiro.running == 0);
    app_frame(&app);
    CHECK(SDL_strcmp(app.button_stop.label, "Reprendre") == 0);
    CHECK(app.button_stop.enabled == 1);

    /* And resumes it. */
    click(&app, &app.button_stop.rect);
    CHECK(app.spiro.running == 1);
    app_frame(&app);
    CHECK(SDL_strcmp(app.button_stop.label, "Arr\u00eater") == 0);

    /* Completing the trace disables the toggle. */
    spiro_update(&app.spiro, 1e6);
    CHECK(app.spiro.running == 0);
    app_frame(&app);
    CHECK(app.button_stop.enabled == 0);

    /* Dessiner restarts from scratch with the current parameters. */
    app.slider_R.value = 150.0;
    click(&app, &app.button_draw.rect); /* also syncs params */
    CHECK(app.spiro.running == 1);
    CHECK(app.spiro.R == 150.0);
    CHECK(app.spiro.active_R == 150.0);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

static void test_quit_paths(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Event e;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);

    /* ESC quits. */
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_KEYUP;
    e.key.keysym.sym = SDLK_ESCAPE;
    app_handle_event(&app, &e);
    CHECK(app.running == SDL_FALSE);

    /* SDL_QUIT quits. */
    app_init(&app, window, renderer);
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_QUIT;
    app_handle_event(&app, &e);
    CHECK(app.running == SDL_FALSE);

    /* Auto-quit deadline: simulate by rewinding the deadline to the past
     * is not possible through the API; instead run frames until the
     * deadline passes (deadline is 0 -> never; set via env in other tests).
     * Here, just ensure a frame does not quit a running app. */
    app_init(&app, window, renderer);
    app_frame(&app);
    CHECK(app.running == SDL_TRUE);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

static void test_wheel_fits_inside_ring(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Event e;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app);

    /* Press on the far right of the Roue int\u00e9rieure track: raw value 100,
     * clamped to R - 1 = 99 (the wheel must fit inside the ring). */
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = app.slider_r.rect.x + app.slider_r.rect.w - 1;
    e.button.y = app.slider_r.rect.y + app.slider_r.rect.h - 10;
    app_handle_event(&app, &e);
    CHECK_F(app.slider_r.value == 99.0, "r=%f", app.slider_r.value);

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONUP;
    app_handle_event(&app, &e);

    /* Press on the far left of the Grand cercle track: raw value 20, clamped
     * back up to r + 1 = 100. */
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = app.slider_R.rect.x;
    e.button.y = app.slider_R.rect.y + app.slider_R.rect.h - 10;
    app_handle_event(&app, &e);
    CHECK_F(app.slider_R.value == 100.0, "R=%f", app.slider_R.value);

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONUP;
    app_handle_event(&app, &e);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

static void test_wheel_inside_outside_modes(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Event e;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app);

    /* Outside mode: the wheel may exceed the ring (no constraint). */
    click(&app, &app.button_mode.rect);
    CHECK(app.wheel_outside == 1);
    app_frame(&app);
    CHECK(SDL_strcmp(app.button_mode.label,
                    "Roule \u00e0 l'ext\u00e9rieur") == 0);

    /* A wheel larger than the ring is legitimate outside: raw value kept. */
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = app.slider_r.rect.x + app.slider_r.rect.w - 1;
    e.button.y = app.slider_r.rect.y + app.slider_r.rect.h - 10;
    app_handle_event(&app, &e);
    CHECK_F(app.slider_r.value == 100.0, "r=%f", app.slider_r.value);
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONUP;
    app_handle_event(&app, &e);

    /* Dessiner with outside mode creates an epitrochoid trace. */
    click(&app, &app.button_draw.rect);
    CHECK(app.spiro.running == 1);
    CHECK(app.spiro.outer == 1);
    CHECK(app.spiro.active_outer == 1);
    app_frame(&app);

    /* While drawing, the mode button is disabled and ignores clicks. */
    app_frame(&app);
    CHECK(app.button_mode.enabled == 0);
    click(&app, &app.button_mode.rect);
    CHECK(app.wheel_outside == 1);

    /* Stopping the trace re-enables the mode button. */
    click(&app, &app.button_stop.rect);
    app_frame(&app);
    CHECK(app.button_mode.enabled == 1);

    /* Back inside: the wheel-in-ring constraint is re-applied. */
    app.slider_R.value = 50.0;
    click(&app, &app.button_mode.rect);
    CHECK(app.wheel_outside == 0);
    CHECK_F(app.slider_r.value == 49.0, "r=%f", app.slider_r.value);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

static void test_speed_slider_is_live(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Event e;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app);

    CHECK_F(app.slider_speed.value == 3.0, "defaut=%f", app.slider_speed.value);

    /* Dessiner starts the trace at its adaptive speed, mirrored into the
     * slider (default 6*pi / 10s). */
    click(&app, &app.button_draw.rect);
    CHECK(app.spiro.running == 1);
    CHECK_F(fabs(app.spiro.speed - 3.0 * TWO_PI_LOCAL / 10.0) < 1e-9,
            "speed=%f", app.spiro.speed);
    CHECK_F(app.slider_speed.value == app.spiro.speed,
            "slider=%f speed=%f", app.slider_speed.value, app.spiro.speed);

    /* Moving the speed slider applies immediately to the running trace. */
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = app.slider_speed.rect.x + app.slider_speed.rect.w - 1;
    e.button.y = app.slider_speed.rect.y + app.slider_speed.rect.h - 10;
    app_handle_event(&app, &e);
    CHECK_F(app.slider_speed.value == 30.0, "slider=%f", app.slider_speed.value);
    CHECK_F(app.spiro.speed == 30.0, "speed=%f", app.spiro.speed);

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONUP;
    app_handle_event(&app, &e);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

int main(void)
{
    test_layout_invariants();
    test_draw_stop_workflow();
    test_wheel_fits_inside_ring();
    test_wheel_inside_outside_modes();
    test_speed_slider_is_live();
    test_quit_paths();
    return dss_test_result("test_app");
}
