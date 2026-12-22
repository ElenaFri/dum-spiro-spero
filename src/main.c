/*
 * Dum Spiro Spero — application entry point.
 *
 * Minimal SDL2 skeleton: opens a window, clears the rendering surface and
 * handles the quit event. The same code builds natively (Linux) and to
 * WebAssembly (Emscripten); only the main-loop driving mechanism differs.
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

#define APP_TITLE "Dum Spiro Spero"
#define WINDOW_DEFAULT_W 1280
#define WINDOW_DEFAULT_H 720

/* Background clear colour (dark slate). */
#define CLEAR_R 16
#define CLEAR_G 18
#define CLEAR_B 26

typedef struct App {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_bool running;
    Uint32 autoquit_deadline; /* 0: auto-quit disabled */
} App;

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
}

/* One iteration of the main loop: drain events, clear, present. */
static void app_frame(void *arg)
{
    App *app = arg;
    SDL_Event event;

    while (SDL_PollEvent(&event)) {
        app_handle_event(app, &event);
    }

    if (app->autoquit_deadline != 0 && SDL_GetTicks() >= app->autoquit_deadline) {
        app->running = SDL_FALSE;
    }

    SDL_SetRenderDrawColor(app->renderer, CLEAR_R, CLEAR_G, CLEAR_B, 255);
    SDL_RenderClear(app->renderer);
    SDL_RenderPresent(app->renderer);

    if (!app->running) {
#ifdef __EMSCRIPTEN__
        emscripten_cancel_main_loop();
#endif
    }
}

static void app_shutdown(App *app)
{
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
