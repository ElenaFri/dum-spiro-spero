/*
 * Dum Spiro Spero — test utilities: assertions and a headless SDL harness
 * (dummy video driver, hidden window, software renderer).
 */
#ifndef DSS_TEST_UTIL_H
#define DSS_TEST_UTIL_H

#include <stdio.h>

#include <SDL2/SDL.h>

static int dss_test_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            dss_test_failures++;                                             \
        }                                                                    \
    } while (0)

#define CHECK_F(cond, fmt, ...)                                              \
    do {                                                                    \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s -> " fmt "\n", __FILE__,        \
                    __LINE__, #cond, __VA_ARGS__);                          \
            dss_test_failures++;                                            \
        }                                                                   \
    } while (0)

/* Prints the summary and returns the process exit code. */
static int dss_test_result(const char *name)
{
    if (dss_test_failures == 0) {
        printf("%s: all checks passed\n", name);
        return 0;
    }
    printf("%s: %d check(s) failed\n", name, dss_test_failures);
    return 1;
}

/* Creates a headless window + software renderer (SDL dummy video driver).
 * Returns 0 on success. */
static inline int dss_test_setup(SDL_Window **window, SDL_Renderer **renderer)
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return -1;
    }
    *window = SDL_CreateWindow("dss-test", 0, 0, 800, 600, SDL_WINDOW_HIDDEN);
    if (*window == NULL) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return -1;
    }
    *renderer = SDL_CreateRenderer(*window, -1, SDL_RENDERER_SOFTWARE);
    if (*renderer == NULL) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(*window);
        *window = NULL;
        SDL_Quit();
        return -1;
    }
    return 0;
}

static inline void dss_test_teardown(SDL_Window *window, SDL_Renderer *renderer)
{
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
}

#endif /* DSS_TEST_UTIL_H */
