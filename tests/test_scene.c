/*
 * Scene tests: the sheet fits the table, and the rendered pixels show wood,
 * paper and blue ink that stays on the sheet.
 */
#include <stdlib.h>

#include "test_util.h"
#include "../src/font.h"
#include "../src/scene.h"

#define W 800
#define H 600

static Uint32 pixels[W * H];

static SDL_Color pixel_at(int x, int y)
{
    Uint32 p = pixels[y * W + x];
    SDL_Color c = {(Uint8)(p >> 16), (Uint8)(p >> 8), (Uint8)p, 255};

    return c;
}

static int is_ink(SDL_Color c)
{
    return c.b > c.r + 40 && c.b > c.g + 25;
}

/* Renders the scene and returns how many pixels the pen changes on the sheet
 * and beside it, by comparing with a rendering without the pen. */
static void find_pen(Scene *scene, SDL_Renderer *renderer, const Spiro *spiro,
                     int *on_sheet, int *beside)
{
    static Uint32 without[W * H];
    SDL_Rect canvas = {0, 0, W, H};
    SDL_Rect sheet = scene_paper_rect(canvas, scene_edge_height(canvas));
    SDL_Texture *pen = scene->pen;

    scene->pen = NULL;
    scene_draw(scene, renderer, canvas, canvas, spiro);
    CHECK(SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888,
                               without, W * (int)sizeof(Uint32)) == 0);
    scene->pen = pen;
    scene_draw(scene, renderer, canvas, canvas, spiro);
    CHECK(SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888,
                               pixels, W * (int)sizeof(Uint32)) == 0);

    *on_sheet = 0;
    *beside = 0;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            SDL_Point p = {x, y};

            if (pixels[y * W + x] != without[y * W + x]) {
                if (SDL_PointInRect(&p, &sheet)) {
                    *on_sheet += 1;
                } else if (x >= sheet.x + sheet.w) {
                    *beside += 1;
                }
            }
        }
    }
}

/* Renders the scene without the pen (its cap is blue too) and counts the
 * ink-blue pixels on and off the sheet. */
static void render(Scene *scene, SDL_Renderer *renderer, const Spiro *spiro,
                   int *on_sheet, int *off_sheet)
{
    SDL_Rect canvas = {0, 0, W, H};
    SDL_Rect sheet = scene_paper_rect(canvas, scene_edge_height(canvas));
    SDL_Texture *pen = scene->pen;
    int was_loaded = scene->loaded;

    if (!was_loaded) { /* load the pictures first */
        scene_draw(scene, renderer, canvas, canvas, spiro);
        pen = scene->pen;
    }
    scene->pen = NULL;
    scene_draw(scene, renderer, canvas, canvas, spiro);
    CHECK(SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888,
                               pixels, W * (int)sizeof(Uint32)) == 0);
    scene->pen = pen;
    *on_sheet = 0;
    *off_sheet = 0;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            SDL_Point p = {x, y};

            if (is_ink(pixel_at(x, y))) {
                *(SDL_PointInRect(&p, &sheet) ? on_sheet : off_sheet) += 1;
            }
        }
    }
}

static void test_sheet_fits_the_table(void)
{
    static const int sizes[][2] = {{980, 720}, {420, 600}, {1600, 600},
                                   {600, 1200}, {60, 100}};

    for (size_t i = 0; i < SDL_arraysize(sizes); i++) {
        SDL_Rect canvas = {300, 0, sizes[i][0], sizes[i][1]};
        SDL_Rect s = scene_paper_rect(canvas, 56);

        CHECK(s.x >= canvas.x && s.x + s.w <= canvas.x + canvas.w);
        CHECK(s.y >= canvas.y && s.y + s.h <= canvas.y + canvas.h - 56);
        if (canvas.w >= 300) { /* room for the pen on the right */
            CHECK(canvas.x + canvas.w - (s.x + s.w) >=
                  SDL_clamp(canvas.w / 10, 30, 72));
            CHECK_F(abs(SDL_max(s.w, s.h) * 1000 / SDL_min(s.w, s.h) - 1414) < 8,
                    "%dx%d", s.w, s.h);
        }
    }
}

static void test_wood_paper_and_ink(void)
{
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Rect canvas = {0, 0, W, H};
    SDL_Rect sheet = scene_paper_rect(canvas, scene_edge_height(canvas));
    Scene scene;
    Spiro spiro;
    SDL_Color c;
    int on = 0;
    int off = 0;
    int done = 0;
    int sheet_pixels = 0;
    int beside = 0;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    SDL_memset(&scene, 0, sizeof(scene));
    spiro_init(&spiro);
    CHECK(font_init(renderer) == 0);

    /* Blank sheet on the table. */
    render(&scene, renderer, &spiro, &on, &off);
    CHECK(scene.wood != NULL && scene.paper != NULL && scene.pen != NULL &&
          scene.pen_shadow != NULL);
    CHECK(on == 0 && off == 0);
    c = pixel_at(sheet.x + sheet.w / 2, sheet.y + sheet.h / 2);
    CHECK_F(c.r > 230 && c.g > 230 && c.b > 220, "paper %d %d %d", c.r, c.g,
            c.b);
    c = pixel_at(4, 60);
    CHECK_F(c.r > c.g && c.g > c.b, "wood %d %d %d", c.r, c.g, c.b);
    c = pixel_at(4, H - 4);
    CHECK_F(c.r < 80, "floor %d %d %d", c.r, c.g, c.b);

    /* Before drawing, the pen lies beside the sheet, not on it. */
    find_pen(&scene, renderer, &spiro, &sheet_pixels, &beside);
    CHECK_F(beside > 500 && sheet_pixels == 0, "sheet=%d beside=%d",
            sheet_pixels, beside);

    /* Halfway: ink and pen, the line still unfinished. */
    CHECK(spiro_start(&spiro) == 0);
    spiro_update(&spiro, spiro.t_end / spiro.speed / 2.0);
    scene_update(&scene, &spiro, 10.0); /* the hand arrives */
    CHECK(scene_pen_ready(&scene));
    render(&scene, renderer, &spiro, &on, &off);
    CHECK_F(on > 200, "%d", on);
    find_pen(&scene, renderer, &spiro, &sheet_pixels, &beside);
    CHECK_F(sheet_pixels > 500, "writing: %d", sheet_pixels);

    spiro_stop(&spiro); /* paused: the pen stays on the line */
    scene_update(&scene, &spiro, 10.0);
    find_pen(&scene, renderer, &spiro, &sheet_pixels, &beside);
    CHECK_F(sheet_pixels > 500, "paused: %d", sheet_pixels);
    CHECK(spiro_resume(&spiro) == 1);

    /* Complete: more ink, all of it on the sheet. */
    spiro_update(&spiro, 1e6);
    scene_update(&scene, &spiro, 10.0); /* the pen is put back */
    CHECK(!scene_pen_ready(&scene));
    render(&scene, renderer, &spiro, &done, &off);
    CHECK_F(done > on, "%d then %d", on, done);
    CHECK_F(off == 0, "%d", off);
    find_pen(&scene, renderer, &spiro, &sheet_pixels, &beside);
    CHECK_F(beside > 500 && sheet_pixels == 0, "done: sheet=%d beside=%d",
            sheet_pixels, beside);

    /* A tiny canvas, or none, is harmless. */
    scene_draw(&scene, renderer, canvas, (SDL_Rect){W, 0, 0, H}, &spiro);
    scene_draw(&scene, renderer, (SDL_Rect){0, 0, 0, H},
               (SDL_Rect){0, 0, 0, H}, &spiro);
    scene_draw(&scene, renderer, canvas, (SDL_Rect){0, 0, 90, 120}, &spiro);

    scene_release(&scene);
    CHECK(scene.wood == NULL);
    spiro_shutdown(&spiro);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

/* Draws the table with the hand out of the way and reads it back. */
static void draw_bare(Scene *scene, SDL_Renderer *renderer,
                      const Spiro *spiro, Uint32 *into)
{
    SDL_Rect canvas = {0, 0, W, H};

    scene_draw(scene, renderer, canvas, canvas, spiro);
    CHECK(SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888,
                               into, W * (int)sizeof(Uint32)) == 0);
}

static int ink_in(const Uint32 *frame)
{
    SDL_Rect canvas = {0, 0, W, H};
    SDL_Rect sheet = scene_paper_rect(canvas, scene_edge_height(canvas));
    int count = 0;

    for (int y = sheet.y; y < sheet.y + sheet.h; y++) {
        for (int x = sheet.x; x < sheet.x + sheet.w; x++) {
            Uint32 p = frame[y * W + x];
            SDL_Color c = {(Uint8)(p >> 16), (Uint8)(p >> 8), (Uint8)p, 255};

            count += is_ink(c);
        }
    }
    return count;
}

static int differences(const Uint32 *a, const Uint32 *b)
{
    int count = 0;

    for (int i = 0; i < W * H; i++) {
        count += a[i] != b[i];
    }
    return count;
}

/* The ink is kept from a frame to the next: it must look as if it had all
 * been laid at once, and leave with its trace. */
static void test_the_ink_is_kept(void)
{
    static Uint32 bit_by_bit[W * H];
    static Uint32 at_once[W * H];
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    Scene scene;
    Spiro spiro;
    int whole;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    SDL_memset(&scene, 0, sizeof(scene));
    spiro_init(&spiro);
    CHECK(font_init(renderer) == 0);

    for (int i = 0; i < 3; i++) { /* blank paper is laid once */
        draw_bare(&scene, renderer, &spiro, bit_by_bit);
    }
    CHECK_F(scene.sheets == 1, "%u", scene.sheets);

    CHECK(spiro_start(&spiro) == 0);
    for (int i = 0; i < 60; i++) { /* from less than a step on */
        spiro_update(&spiro, i == 0 ? 0.001 : 0.13);
        draw_bare(&scene, renderer, &spiro, bit_by_bit);
    }
    CHECK(scene.written != NULL && scene.inked > 100);
    CHECK_F(scene.sheets == 2, "one trace, one sheet: %u", scene.sheets);
    whole = ink_in(bit_by_bit);
    CHECK_F(whole > 500, "%d", whole);
    scene_forget_ink(&scene); /* as when the renderer loses its textures */
    draw_bare(&scene, renderer, &spiro, at_once);
    CHECK_F(differences(bit_by_bit, at_once) < 40, "%d pixels",
            differences(bit_by_bit, at_once));

    /* A new trace starts on blank paper. Barely begun, nothing of it is
     * settled yet, and still it shows. */
    CHECK(spiro_start(&spiro) == 0);
    spiro.speed = 1.0;
    spiro_update(&spiro, 0.03);
    draw_bare(&scene, renderer, &spiro, bit_by_bit);
    CHECK_F(ink_in(bit_by_bit) > 0 && ink_in(bit_by_bit) < whole / 4, "%d",
            ink_in(bit_by_bit));

    /* So does one already further on than what the sheet shows. */
    spiro_update(&spiro, 1e6);
    draw_bare(&scene, renderer, &spiro, bit_by_bit);
    spiro.d = 90.0;
    CHECK(spiro_start(&spiro) == 0);
    spiro_update(&spiro, 1e6);
    draw_bare(&scene, renderer, &spiro, bit_by_bit);
    scene_forget_ink(&scene);
    draw_bare(&scene, renderer, &spiro, at_once);
    CHECK_F(differences(bit_by_bit, at_once) < 40, "%d pixels",
            differences(bit_by_bit, at_once));

    scene_release(&scene);
    CHECK(scene.written == NULL);
    spiro_shutdown(&spiro);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

int main(void)
{
    test_sheet_fits_the_table();
    test_wood_paper_and_ink();
    test_the_ink_is_kept();
    return dss_test_result("test_scene");
}
