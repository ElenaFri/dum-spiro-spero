/*
 * Relief tests: the rendered pixels are outlined and lit as expected (from the
 * top left), and textures survive reuse and release.
 */
#include <math.h>
#include <stdlib.h>

#include "test_util.h"
#include "../src/relief.h"

#define SIZE 100

static Uint32 pixels[SIZE * SIZE];

static void clear(SDL_Renderer *renderer)
{
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
}

static void read_back(SDL_Renderer *renderer)
{
    CHECK(SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888,
                               pixels, SIZE * (int)sizeof(Uint32)) == 0);
}

/* The red channel at (x, y): the tests draw in greys on black. */
static int level(int x, int y)
{
    return (int)((pixels[y * SIZE + x] >> 16) & 0xff);
}

static const SDL_Color GREY = {128, 128, 128, 255};
static const SDL_FRect SQUARE = {20.0f, 20.0f, 60.0f, 60.0f};

static void test_slab_is_lit_from_the_top_left(SDL_Renderer *renderer)
{
    clear(renderer);
    relief_slab(renderer, SQUARE, 12.0f, 4.0f, GREY);
    read_back(renderer);
    CHECK(level(21, 21) == 0); /* rounded corner */
    CHECK(level(10, 50) == 0);
    CHECK_F(abs(level(50, 50) - 128) < 10, "face=%d", level(50, 50));
    CHECK(level(50, 20) > level(50, 50) + 30); /* top edge */
    CHECK(level(20, 50) > level(50, 50) + 30); /* left edge */
    CHECK(level(50, 79) < level(50, 50) - 30); /* bottom edge */
    CHECK(level(79, 50) < level(50, 50) - 30); /* right edge */

    /* A recess is the other way round, with its rim's shadow inside. */
    clear(renderer);
    relief_slab(renderer, SQUARE, 12.0f, -4.0f, GREY);
    read_back(renderer);
    CHECK(level(50, 20) < level(50, 50) - 30);
    CHECK(level(50, 79) > level(50, 50) + 20);
}

static void test_drum_and_ball(SDL_Renderer *renderer)
{
    clear(renderer);
    relief_drum(renderer, SQUARE, 6.0f, GREY);
    read_back(renderer);
    CHECK(level(50, 23) < level(50, 50) - 30);
    CHECK(level(50, 76) < level(50, 50) - 30);

    clear(renderer);
    relief_ball(renderer, 50.0f, 50.0f, 30.0f, GREY);
    read_back(renderer);
    CHECK(level(40, 37) > level(60, 63) + 60); /* highlight, then shade */
    CHECK(level(23, 23) == 0);
}

static void test_shadow_fades(SDL_Renderer *renderer)
{
    SDL_SetRenderDrawColor(renderer, 200, 200, 200, 255);
    SDL_RenderClear(renderer);
    relief_shadow(renderer, SQUARE, 6.0f, 8.0f, 160);
    read_back(renderer);
    CHECK(level(50, 50) < level(50, 20));
    CHECK(level(50, 20) < level(50, 14));
    CHECK(level(50, 5) == 200);
}

/* Walking around a circle at the teeth's height, the gear comes and goes. */
static int crossings(float radius)
{
    int changes = 0;
    int was = -1;

    for (int i = 0; i <= 720; i++) {
        float a = 6.2831853f * (float)i / 720.0f;
        int on = level((int)(50.0f + radius * cosf(a)),
                       (int)(50.0f + radius * sinf(a))) > 60;

        changes += was >= 0 && on != was;
        was = on;
    }
    return changes;
}

static void test_gears_have_teeth(SDL_Renderer *renderer)
{
    clear(renderer);
    relief_gear(renderer, 50.0f, 50.0f, 40.0f, 0.0f, 0, 0.0f, GREY);
    read_back(renderer);
    CHECK_F(crossings(40.0f) > 40, "%d", crossings(40.0f));
    CHECK(crossings(30.0f) == 0);

    clear(renderer); /* a ring, teeth inside */
    relief_gear(renderer, 50.0f, 50.0f, 40.0f, 30.0f, 1, 0.5f, GREY);
    read_back(renderer);
    CHECK(level(50, 50) == 0);
    CHECK(level(50 + 35, 50) > 60);
    CHECK_F(crossings(30.0f) > 30, "%d", crossings(30.0f));
}

/* More shapes than the cache holds, then the first one again. */
static void test_cache_turnover_and_release(SDL_Renderer *renderer)
{
    for (int i = 0; i < 300; i++) {
        SDL_FRect r = {0.0f, 0.0f, (float)(4 + i % 90), (float)(4 + i / 90)};

        relief_slab(renderer, r, 2.0f, 1.0f, GREY);
    }
    for (int twice = 0; twice < 2; twice++) {
        clear(renderer);
        relief_chevron(renderer, 50.0f, 50.0f, 10.0f, 5.0f, -1, GREY);
        read_back(renderer);
        CHECK(level(50, 45) > 60); /* the tip, on top */
        CHECK(level(50, 55) == 0);
        relief_shutdown();
    }
    /* Nothing to draw, and nothing to crash on. */
    relief_slab(renderer, (SDL_FRect){0.0f, 0.0f, 0.0f, 10.0f}, 2.0f, 1.0f,
                GREY);
    relief_shutdown();
}

int main(void)
{
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Texture *target;

    if (dss_test_setup(&window, &renderer) != 0) {
        return 1;
    }
    target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                               SDL_TEXTUREACCESS_TARGET, SIZE, SIZE);
    CHECK(target != NULL);
    CHECK(SDL_SetRenderTarget(renderer, target) == 0);

    test_slab_is_lit_from_the_top_left(renderer);
    test_drum_and_ball(renderer);
    test_shadow_fades(renderer);
    test_gears_have_teeth(renderer);
    test_cache_turnover_and_release(renderer);

    SDL_DestroyTexture(target);
    dss_test_teardown(window, renderer);
    return dss_test_result("test_relief");
}
