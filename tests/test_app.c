/*
 * Application integration tests: drive the App with synthetic SDL events
 * (headless renderer) — layout invariants, Dessiner/Arr\u00eater workflow,
 * parameter sync, quit paths, and a full frame render.
 */
#include "test_util.h"
#include "../src/app.h"
#include "../src/font.h"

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

    /* Sliders fill the panel inner width, stacked below the title. */
    CHECK(app.slider_R.rect.x == PANEL_PAD);
    CHECK(app.slider_R.rect.w == PANEL_W - 2 * PANEL_PAD);
    CHECK(app.slider_r.rect.y == app.slider_R.rect.y + SLIDER_H + SLIDER_GAP);
    CHECK(app.slider_d.rect.y == app.slider_r.rect.y + SLIDER_H + SLIDER_GAP);

    /* Buttons sit side by side under the sliders, non-overlapping. */
    CHECK(app.button_draw.rect.y == BUTTONS_Y);
    CHECK(app.button_stop.rect.x ==
          app.button_draw.rect.x + app.button_draw.rect.w + 10);
    CHECK(app.button_draw.rect.x + app.button_draw.rect.w <=
          app.button_stop.rect.x);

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

    /* Initially idle: no trace, Arr\u00eater disabled. */
    CHECK(app.spiro.running == 0);

    /* Clicking Arr\u00eater while idle does nothing. */
    click(&app, &app.button_stop.rect);
    CHECK(app.spiro.running == 0);

    /* Dessiner starts the trace. */
    click(&app, &app.button_draw.rect);
    CHECK(app.spiro.running == 1);
    CHECK(app.spiro.has_curve == 1);

    /* A frame updates the UI state (Arr\u00eater becomes enabled) and renders. */
    app_frame(&app);
    CHECK(app.button_stop.enabled == 1);

    /* Arr\u00eater freezes the trace. */
    click(&app, &app.button_stop.rect);
    CHECK(app.spiro.running == 0);

    /* Dessiner restarts from scratch with the current parameters. */
    app.slider_R.value = 150.0;
    click(&app, &app.button_draw.rect); /* also syncs params */
    CHECK(app.spiro.running == 1);
    CHECK(app.spiro.R == 150.0);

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

int main(void)
{
    test_layout_invariants();
    test_draw_stop_workflow();
    test_quit_paths();
    return dss_test_result("test_app");
}
