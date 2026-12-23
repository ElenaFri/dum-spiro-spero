/*
 * Dum Spiro Spero — application entry point.
 *
 * Sober first interface: a left panel with the spirograph parameters
 * (R, r, d) and the "Dessiner" / "Arrêter" buttons; the curve unrolls in the
 * centre-right canvas. The same code builds natively (Linux) and to
 * WebAssembly (Emscripten); only the main-loop driver differs.
 *
 * Env var DSS_AUTOQUIT_MS (optional): exit automatically after this many
 * milliseconds. Useful for smoke tests on both targets.
 */

#include <stdlib.h>

#include <SDL2/SDL.h>
#include <curv2d/curv2d.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "font.h"
#include "spiro.h"
#include "ui.h"

#define APP_TITLE "Dum Spiro Spero"
#define WINDOW_DEFAULT_W 1280
#define WINDOW_DEFAULT_H 720

/* Left panel layout. */
#define PANEL_W 300
#define PANEL_PAD 16
#define TITLE_Y PANEL_PAD
#define SLIDER_FIRST_Y 64
#define SLIDER_H 64
#define SLIDER_GAP 12
#define BUTTONS_Y (SLIDER_FIRST_Y + 3 * (SLIDER_H + SLIDER_GAP))
#define BUTTON_H 36

typedef struct App {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_bool running;
    Uint32 autoquit_deadline; /* 0: auto-quit disabled */

    UiTheme theme;
    UiSlider slider_R;
    UiSlider slider_r;
    UiSlider slider_d;
    UiButton button_draw;
    UiButton button_stop;
    Spiro spiro;
    Uint32 last_frame_ticks;
} App;

static void app_layout(App *app)
{
    int inner_w = PANEL_W - 2 * PANEL_PAD;
    int y = SLIDER_FIRST_Y;

    app->slider_R.rect.x = PANEL_PAD;
    app->slider_R.rect.y = y;
    app->slider_R.rect.w = inner_w;
    app->slider_R.rect.h = SLIDER_H;
    y += SLIDER_H + SLIDER_GAP;

    app->slider_r.rect.x = PANEL_PAD;
    app->slider_r.rect.y = y;
    app->slider_r.rect.w = inner_w;
    app->slider_r.rect.h = SLIDER_H;
    y += SLIDER_H + SLIDER_GAP;

    app->slider_d.rect.x = PANEL_PAD;
    app->slider_d.rect.y = y;
    app->slider_d.rect.w = inner_w;
    app->slider_d.rect.h = SLIDER_H;

    app->button_draw.rect.x = PANEL_PAD;
    app->button_draw.rect.y = BUTTONS_Y;
    app->button_draw.rect.w = (inner_w - 10) / 2;
    app->button_draw.rect.h = BUTTON_H;

    app->button_stop.rect.x = PANEL_PAD + (inner_w - 10) / 2 + 10;
    app->button_stop.rect.y = BUTTONS_Y;
    app->button_stop.rect.w = (inner_w - 10) / 2;
    app->button_stop.rect.h = BUTTON_H;
}

/* Pushes the current slider values into the spirograph model. */
static void app_sync_params(App *app)
{
    app->spiro.R = app->slider_R.value;
    app->spiro.r = app->slider_r.value;
    app->spiro.d = app->slider_d.value;
}

static void app_handle_event(App *app, const SDL_Event *event)
{
    switch (event->type) {
    case SDL_QUIT:
        app->running = SDL_FALSE;
        break;
    case SDL_KEYUP:
        if (event->key.keysym.sym == SDLK_ESCAPE) {
            app->running = SDL_FALSE;
        }
        break;
    default:
        break;
    }

    ui_slider_event(&app->slider_R, event);
    ui_slider_event(&app->slider_r, event);
    ui_slider_event(&app->slider_d, event);

    if (ui_button_event(&app->button_draw, event)) {
        app_sync_params(app);
        spiro_start(&app->spiro);
    }
    if (ui_button_event(&app->button_stop, event)) {
        spiro_stop(&app->spiro);
    }

    /* Parameter changes take effect on the next "Dessiner". */
    if (event->type == SDL_MOUSEBUTTONDOWN) {
        app_sync_params(app);
    }
}

/* One iteration of the main loop. */
static void app_frame(void *arg)
{
    App *app = arg;
    SDL_Event event;
    Uint32 now;
    double dt;
    int w = 0;
    int h = 0;
    SDL_Rect panel;
    SDL_Rect canvas;

    while (SDL_PollEvent(&event)) {
        app_handle_event(app, &event);
    }

    now = SDL_GetTicks();
    dt = (double)(now - app->last_frame_ticks) / 1000.0;
    if (dt > 0.1) {
        dt = 0.1;
    }
    app->last_frame_ticks = now;

    if (app->autoquit_deadline != 0 && now >= app->autoquit_deadline) {
        app->running = SDL_FALSE;
    }

    /* "Arrêter" is only active while a trace is running. */
    app->button_stop.enabled = app->spiro.running;

    spiro_update(&app->spiro, dt);

    SDL_GetRendererOutputSize(app->renderer, &w, &h);
    panel.x = 0;
    panel.y = 0;
    panel.w = PANEL_W;
    panel.h = h;
    canvas.x = PANEL_W;
    canvas.y = 0;
    canvas.w = w - PANEL_W;
    canvas.h = h;
    app_layout(app);

    /* Background. */
    SDL_SetRenderDrawColor(app->renderer, app->theme.bg.r, app->theme.bg.g,
                           app->theme.bg.b, app->theme.bg.a);
    SDL_RenderClear(app->renderer);

    /* Curve (before the panel, so the panel stays on top). */
    SDL_SetRenderDrawColor(app->renderer, app->theme.curve.r,
                           app->theme.curve.g, app->theme.curve.b,
                           app->theme.curve.a);
    spiro_draw(&app->spiro, app->renderer, canvas);

    /* Left panel. */
    SDL_SetRenderDrawColor(app->renderer, app->theme.panel.r,
                           app->theme.panel.g, app->theme.panel.b,
                           app->theme.panel.a);
    SDL_RenderFillRect(app->renderer, &panel);
    SDL_SetRenderDrawColor(app->renderer, app->theme.border.r,
                           app->theme.border.g, app->theme.border.b,
                           app->theme.border.a);
    SDL_RenderDrawLine(app->renderer, PANEL_W, 0, PANEL_W, h);

    font_draw(app->renderer, "Spirographe", app->theme.accent, PANEL_PAD,
              TITLE_Y);
    ui_slider_draw(app->renderer, &app->slider_R, &app->theme);
    ui_slider_draw(app->renderer, &app->slider_r, &app->theme);
    ui_slider_draw(app->renderer, &app->slider_d, &app->theme);
    ui_button_draw(app->renderer, &app->button_draw, &app->theme);
    ui_button_draw(app->renderer, &app->button_stop, &app->theme);

    SDL_RenderPresent(app->renderer);

    if (!app->running) {
#ifdef __EMSCRIPTEN__
        emscripten_cancel_main_loop();
#endif
    }
}

static void app_shutdown(App *app)
{
    spiro_shutdown(&app->spiro);
    font_shutdown();
    SDL_DestroyRenderer(app->renderer);
    SDL_DestroyWindow(app->window);
    SDL_Quit();
}

int main(int argc, char *argv[])
{
    App app;
    SDL_version sdl_version;
    const char *autoquit_ms;

    (void)argc;
    (void)argv;

    SDL_memset(&app, 0, sizeof(app));
    app.running = SDL_TRUE;

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return EXIT_FAILURE;
    }

    SDL_GetVersion(&sdl_version);
    SDL_Log("%s starting (libcurv2d %s, SDL2 %d.%d.%d)",
            APP_TITLE, curv2d_version_string(),
            sdl_version.major, sdl_version.minor, sdl_version.patch);

    autoquit_ms = SDL_getenv("DSS_AUTOQUIT_MS");
    if (autoquit_ms != NULL && autoquit_ms[0] != '\0') {
        app.autoquit_deadline =
            SDL_GetTicks() + (Uint32)SDL_strtoul(autoquit_ms, NULL, 10);
    }

    app.window = SDL_CreateWindow(APP_TITLE,
                                  SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  WINDOW_DEFAULT_W, WINDOW_DEFAULT_H,
                                  SDL_WINDOW_RESIZABLE);
    if (app.window == NULL) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        SDL_Quit();
        return EXIT_FAILURE;
    }

    app.renderer = SDL_CreateRenderer(app.window, -1, 0);
    if (app.renderer == NULL) {
        SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
        app_shutdown(&app);
        return EXIT_FAILURE;
    }

    if (font_init(app.renderer) != 0) {
        SDL_Log("Interface font unavailable; aborting.");
        app_shutdown(&app);
        return EXIT_FAILURE;
    }

    ui_theme_default(&app.theme);

    app.slider_R.label = "Rayon fixe R";
    app.slider_R.min = 20.0;
    app.slider_R.max = 200.0;
    app.slider_R.value = 100.0;

    app.slider_r.label = "Rayon roulant r";
    app.slider_r.min = 5.0;
    app.slider_r.max = 100.0;
    app.slider_r.value = 60.0;

    app.slider_d.label = "Distance du stylo d";
    app.slider_d.min = 0.0;
    app.slider_d.max = 200.0;
    app.slider_d.value = 60.0;

    app.button_draw.label = "Dessiner";
    app.button_draw.enabled = 1;
    app.button_stop.label = "Arr\u00eater";
    app.button_stop.enabled = 0;

    spiro_init(&app.spiro);
    app_sync_params(&app);
    app.last_frame_ticks = SDL_GetTicks();

#ifdef __EMSCRIPTEN__
    /* Hand the loop to the browser; execution resumes below after
     * emscripten_cancel_main_loop() (i.e. once the app quits). */
    emscripten_set_main_loop_arg(app_frame, &app, 0, 0);
#else
    while (app.running) {
        app_frame(&app);
    }
#endif

    app_shutdown(&app);
    return EXIT_SUCCESS;
}
