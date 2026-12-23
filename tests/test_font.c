/*
 * Font module tests: init/measure/draw and the texture cache (hits, distinct
 * colors, reused buffers).
 */
#include "test_util.h"
#include "../src/font.h"

static void test_measure_and_cache(void)
{
    SDL_Color white = {255, 255, 255, 255};
    int w1 = 0;
    int h1 = 0;
    int w2 = 0;
    int h2 = 0;

    font_measure("Dum Spiro Spero", white, &w1, &h1);
    CHECK(w1 > 0);
    CHECK(h1 > 0);

    /* Same string/color: cached entry, identical size. */
    font_measure("Dum Spiro Spero", white, &w2, &h2);
    CHECK(w1 == w2);
    CHECK(h1 == h2);

    /* A different color is a distinct cache entry, same metrics. */
    font_measure("Dum Spiro Spero", (SDL_Color){255, 0, 0, 255}, &w2, &h2);
    CHECK(w1 == w2);
    CHECK(h1 == h2);
}

/* The cache must follow the CONTENT of a string, not its address: numeric
 * values are formatted into a reused buffer. */
static void test_reused_buffer_is_not_stale(void)
{
    SDL_Color white = {255, 255, 255, 255};
    char buffer[16];
    int narrow = 0;
    int wide = 0;

    SDL_strlcpy(buffer, "1", sizeof(buffer));
    font_measure(buffer, white, &narrow, NULL);
    SDL_strlcpy(buffer, "1000", sizeof(buffer));
    font_measure(buffer, white, &wide, NULL);
    CHECK_F(wide > narrow, "narrow=%d wide=%d", narrow, wide);
}

static void test_draw(void)
{
    SDL_Color white = {255, 255, 255, 255};

    CHECK(font_draw(NULL, "test", white, 0, 0) == -1); /* NULL renderer */
}

int main(void)
{
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;

    if (dss_test_setup(&window, &renderer) != 0) {
        return 1;
    }

    CHECK(font_init(renderer) == 0);


    test_measure_and_cache();
    test_reused_buffer_is_not_stale();

    /* Actual drawing on a real (software) renderer. */
    {
        SDL_Color white = {255, 255, 255, 255};

        CHECK(font_draw(renderer, "Dessiner", white, 10, 10) == 0);
    }

    test_draw();

    font_shutdown();
    dss_test_teardown(window, renderer);
    return dss_test_result("test_font");
}
