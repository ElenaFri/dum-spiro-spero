/*
 * Dum Spiro Spero — application entry point.
 *
 * Platform shell only: SDL/video initialisation and the main-loop driver.
 * All application logic lives in app.c (unit-tested). The same code builds
 * natively (Linux) and to WebAssembly (Emscripten).
 *
 * Env var DSS_AUTOQUIT_MS (optional, native): exit automatically after this
 * many milliseconds. Used by the smoke test.
 */
#include <stdlib.h>

#include <SDL2/SDL.h>
#include <curv2d/curv2d.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "app.h"
#include "font.h"

#define APP_TITLE "Dum Spiro Spero"
#define WINDOW_DEFAULT_W 1280
#define WINDOW_DEFAULT_H 720
#define FRAME_MS 15 /* at most this often, natively */

int main(int argc, char *argv[])
{
    App app;

    (void)argc;
    (void)argv;

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return EXIT_FAILURE;
    }

    /* Startup banner: diagnostics only, compiled out of production (NDEBUG is
     * defined for Release builds; error paths below always log, in every
     * configuration). */
#ifndef NDEBUG
    {
        SDL_version sdl_version;

        SDL_GetVersion(&sdl_version);
        SDL_Log("%s starting (libcurv2d %s, SDL2 %d.%d.%d)",
                APP_TITLE, curv2d_version_string(),
                sdl_version.major, sdl_version.minor, sdl_version.patch);
    }
#endif

    app.window = SDL_CreateWindow(APP_TITLE,
                                  SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  WINDOW_DEFAULT_W, WINDOW_DEFAULT_H,
                                  SDL_WINDOW_RESIZABLE);
    if (app.window == NULL) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        SDL_Quit();
        return EXIT_FAILURE;
    }
    /* Below 720x600 the panel turns compact; it fits from this size up. */
    SDL_SetWindowMinimumSize(app.window, 360, 520);

    app.renderer = SDL_CreateRenderer(app.window, -1, 0);
    if (app.renderer == NULL) {
        SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
        SDL_DestroyWindow(app.window);
        SDL_Quit();
        return EXIT_FAILURE;
    }

#ifndef __EMSCRIPTEN__
    SDL_RenderSetVSync(app.renderer, 1); /* if the driver can */
#endif

    if (font_init(app.renderer) != 0) {
        SDL_Log("Interface font unavailable; aborting.");
        SDL_DestroyRenderer(app.renderer);
        SDL_DestroyWindow(app.window);
        SDL_Quit();
        return EXIT_FAILURE;
    }

    app_init(&app, app.window, app.renderer);

#ifdef __EMSCRIPTEN__
    /* Simulate an infinite loop: this call does not return. The loop runs
     * until the app quits, at which point app_frame() tears everything down
     * and cancels the loop (main never regains control on the web). */
    emscripten_set_main_loop_arg(app_frame, &app, 0, 1);
#else
    while (app.running) {
        Uint32 started = SDL_GetTicks();
        Uint32 spent;

        app_frame(&app);
        /* Without vsync (or with the window hidden), do not spin. */
        spent = SDL_GetTicks() - started;
        if (spent < FRAME_MS) {
            SDL_Delay(FRAME_MS - spent);
        }
    }
    app_teardown(&app);
#endif

    return EXIT_SUCCESS;
}
