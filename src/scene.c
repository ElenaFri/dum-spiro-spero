/*
 * Dum Spiro Spero — the drawing scene. See scene.h for the contract.
 */
#include <math.h>
#include <stdlib.h>

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>

#include "font.h"
#include "scene.h"

#ifndef DSS_ASSET_DIR
#define DSS_ASSET_DIR "assets"
#endif

#define EDGE_MAX 56        /* table edge and floor, at the bottom */
#define EDGE_MIN 28
#define LIP_H 3            /* lit rim of the tabletop */
#define CREDIT_H 18        /* line kept free for the credit */
#define SHADOW_STEPS 9     /* softness of the sheet's shadow */
#define A4_RATIO 1.41421356f
#define FIT_MARGIN 0.90    /* share of the sheet's short side used */

/* pen.png lies flat with its ball on the right: where the ball is, and the
 * pen's length from it, in pixels. pen_shadow.png has the same geometry. */
#define PEN_TIP_X 653.1f
#define PEN_TIP_Y 20.0f
#define PEN_LENGTH 646.4f
#define PEN_ANGLE 180.0    /* tip -> end in the picture; degrees, clockwise */
#define PEN_WRITE_ANGLE -38.0
#define PEN_ON_SHEET 0.48f /* length / long side of the sheet, as on A4 */
#define PEN_STRIP_MAX 72   /* table kept free right of the sheet for the pen */
#define PEN_STRIP_MIN 30
#define PEN_REST_ANGLE -84.0 /* lying almost upright, tip towards the edge */

#define INK_HALF_W 1.0f
#define INK_FEATHER 0.9f   /* soft rim, in pixels: anti-aliasing */
static const SDL_Color INK = {16, 26, 98, 250}; /* dark ballpoint blue */

/* ---- Noise ------------------------------------------------------------------ */

static float lattice(int x, int y)
{
    Uint32 h = (Uint32)x * 374761393u + (Uint32)y * 668265263u;

    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}

/* Smooth value noise in [0, 1]. */
static float noise(float x, float y)
{
    int xi = (int)floorf(x);
    int yi = (int)floorf(y);
    float fx = x - (float)xi;
    float fy = y - (float)yi;
    float top;
    float bottom;

    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    top = lattice(xi, yi) + fx * (lattice(xi + 1, yi) - lattice(xi, yi));
    bottom = lattice(xi, yi + 1) +
             fx * (lattice(xi + 1, yi + 1) - lattice(xi, yi + 1));
    return top + fy * (bottom - top);
}

/* ---- Pictures --------------------------------------------------------------- */

static SDL_Texture *load(SDL_Renderer *renderer, const char *path)
{
    SDL_Texture *texture = IMG_LoadTexture(renderer, path);

    if (texture == NULL) {
        SDL_Log("IMG_LoadTexture('%s') failed: %s", path, IMG_GetError());
    } else { /* smooth when scaled and rotated (the default is jagged) */
        SDL_SetTextureScaleMode(texture, SDL_ScaleModeLinear);
    }
    return texture;
}

void scene_release(Scene *scene)
{
    if (scene->loaded) {
        SDL_DestroyTexture(scene->wood); /* NULL-safe in SDL */
        SDL_DestroyTexture(scene->paper);
        SDL_DestroyTexture(scene->pen);
        SDL_DestroyTexture(scene->pen_shadow);
    }
    free(scene->line);
    free(scene->vertices);
    free(scene->indices);
    SDL_memset(scene, 0, sizeof(*scene));
}

int scene_edge_height(SDL_Rect table)
{
    return SDL_clamp(table.h / 12, EDGE_MIN, EDGE_MAX);
}

static int pen_strip(SDL_Rect canvas)
{
    return SDL_clamp(canvas.w / 10, PEN_STRIP_MIN, PEN_STRIP_MAX);
}

SDL_Rect scene_paper_rect(SDL_Rect canvas, int reserved_below)
{
    /* Leave some table around, and room for the pen on the right. */
    int strip = pen_strip(canvas);
    float room_w = SDL_max(0.90f * (float)canvas.w - (float)strip, 1.0f);
    float room_h = 0.88f * (float)(canvas.h - reserved_below);
    float w;
    float h;
    SDL_Rect sheet;

    if (room_w >= room_h) { /* landscape */
        h = SDL_min(room_h, room_w / A4_RATIO);
        w = h * A4_RATIO;
    } else {
        w = SDL_min(room_w, room_h / A4_RATIO);
        h = w * A4_RATIO;
    }
    sheet.w = SDL_max((int)w, 1);
    sheet.h = SDL_max((int)h, 1);
    sheet.x = canvas.x + SDL_max(0, (canvas.w - strip - sheet.w) / 2);
    sheet.y = canvas.y + (canvas.h - reserved_below - sheet.h) / 2;
    return sheet;
}

/* ---- Ink -------------------------------------------------------------------- */

static int reserve_line(Scene *scene, size_t count)
{
    SDL_FPoint *line;
    SDL_Vertex *vertices;
    int *indices;

    if (count <= scene->capacity) {
        return 0;
    }
    line = (SDL_FPoint *)realloc(scene->line, count * sizeof(*line));
    if (line != NULL) {
        scene->line = line;
    }
    vertices = (SDL_Vertex *)realloc(scene->vertices,
                                     4 * count * sizeof(*vertices));
    if (vertices != NULL) {
        scene->vertices = vertices;
    }
    indices = (int *)realloc(scene->indices, 18 * count * sizeof(*indices));
    if (indices != NULL) {
        scene->indices = indices;
    }
    if (line == NULL || vertices == NULL || indices == NULL) {
        return -1;
    }
    scene->capacity = count;
    return 0;
}

/* Unit normal of segment a-b; keeps *normal when the segment is too short. */
static void segment_normal(SDL_FPoint a, SDL_FPoint b, SDL_FPoint *normal)
{
    float dx = b.x - a.x;
    float dy = b.y - a.y;
    float length = sqrtf(dx * dx + dy * dy);

    if (length > 1e-4f) {
        normal->x = -dy / length;
        normal->y = dx / length;
    }
}

/* One continuous anti-aliased strip: consecutive segments share their
 * vertices, so only real crossings of the trace darken, like ink. Pressure
 * varies with the trace parameter, so it stays put as the line grows. */
static void draw_ink(Scene *scene, SDL_Renderer *renderer, size_t count,
                     double t)
{
    const SDL_FPoint *line = scene->line;
    SDL_FPoint before = {0.0f, 1.0f};
    int used = 0;

    for (size_t i = 0; i < count; i++) {
        float at = (float)(t * (double)i / (double)(count - 1));
        float half = INK_HALF_W * (0.85f + 0.30f * noise(at * 5.0f, 3.5f));
        Uint8 alpha = (Uint8)(INK.a - 35.0f * noise(at * 11.0f, 0.5f));
        SDL_FPoint after = before;
        SDL_FPoint normal;
        float length;

        if (i + 1 < count) {
            segment_normal(line[i], line[i + 1], &after);
        }
        normal.x = before.x + after.x;
        normal.y = before.y + after.y;
        length = sqrtf(normal.x * normal.x + normal.y * normal.y);
        if (i == 0 || length < 0.5f) { /* start, or a cusp */
            normal = after;
        } else {
            normal.x /= length;
            normal.y /= length;
        }
        before = after;

        for (int side = 0; side < 4; side++) {
            static const float rim[4] = {-1.0f, 0.0f, 0.0f, 1.0f};
            static const float core[4] = {-1.0f, -1.0f, 1.0f, 1.0f};
            float offset = core[side] * half + rim[side] * INK_FEATHER;
            SDL_Vertex *vertex = &scene->vertices[4 * i + (size_t)side];

            vertex->position.x = line[i].x + normal.x * offset;
            vertex->position.y = line[i].y + normal.y * offset;
            vertex->color = INK;
            vertex->color.a = rim[side] == 0.0f ? alpha : 0;
            vertex->tex_coord.x = 0.0f;
            vertex->tex_coord.y = 0.0f;
        }
        if (i + 1 < count) {
            for (int band = 0; band < 3; band++) {
                int a = (int)(4 * i) + band;
                const int quad[6] = {a, a + 1, a + 4, a + 1, a + 5, a + 4};

                for (int k = 0; k < 6; k++) {
                    scene->indices[used++] = quad[k];
                }
            }
        }
    }
    SDL_RenderGeometry(renderer, NULL, scene->vertices, (int)(4 * count),
                       scene->indices, used);
}

/* ---- Pen -------------------------------------------------------------------- */

/* The photographed ballpoint, its ball on `tip` and its end towards `angle`
 * (degrees, clockwise on screen), over its soft shadow. */
static void draw_pen(const Scene *scene, SDL_Renderer *renderer,
                     SDL_FPoint tip, int long_side, double angle,
                     SDL_FPoint shadow_shift, double shadow_turn,
                     Uint8 shadow_alpha)
{
    float scale = PEN_ON_SHEET * (float)long_side / PEN_LENGTH;
    SDL_FPoint pivot = {PEN_TIP_X * scale, PEN_TIP_Y * scale};
    SDL_FRect dst = {tip.x - pivot.x, tip.y - pivot.y, 0.0f, 0.0f};
    SDL_FRect shade;
    int w = 0;
    int h = 0;

    if (scene->pen == NULL ||
        SDL_QueryTexture(scene->pen, NULL, NULL, &w, &h) != 0) {
        return;
    }
    dst.w = (float)w * scale;
    dst.h = (float)h * scale;
    if (scene->pen_shadow != NULL) {
        shade = dst;
        shade.x += shadow_shift.x;
        shade.y += shadow_shift.y;
        SDL_SetTextureAlphaMod(scene->pen_shadow, shadow_alpha);
        SDL_RenderCopyExF(renderer, scene->pen_shadow, NULL, &shade,
                          angle - PEN_ANGLE + shadow_turn, &pivot,
                          SDL_FLIP_NONE);
    }
    SDL_RenderCopyExF(renderer, scene->pen, NULL, &dst, angle - PEN_ANGLE,
                      &pivot, SDL_FLIP_NONE);
}

/* Before and after a drawing, the pen lies on the table beside the sheet. */
static void draw_resting_pen(const Scene *scene, SDL_Renderer *renderer,
                             SDL_Rect sheet, int strip)
{
    int long_side = SDL_max(sheet.w, sheet.h);
    double angle = PEN_REST_ANGLE * 3.14159265358979323846 / 180.0;
    float half = 0.5f * PEN_ON_SHEET * (float)long_side;
    SDL_FPoint tip = {
        (float)(sheet.x + sheet.w + strip / 2) - half * (float)cos(angle),
        (float)sheet.y + 0.55f * (float)sheet.h - half * (float)sin(angle)};

    draw_pen(scene, renderer, tip, long_side, PEN_REST_ANGLE,
             (SDL_FPoint){3.0f, 4.0f}, 0.0, 150);
}

/* ---- Scene ------------------------------------------------------------------ */

/* Covers `area` with the wood picture at its own size, repeating it (the
 * texture is seamless), starting `offset` pixels down the picture. */
static void tile_wood(SDL_Renderer *renderer, SDL_Texture *wood, SDL_Rect area,
                      int offset)
{
    int w = 0;
    int h = 0;

    if (SDL_QueryTexture(wood, NULL, NULL, &w, &h) != 0 || w <= 0 || h <= 0) {
        return;
    }
    for (int y = 0; y < area.h;) {
        int from_y = (offset + y) % h;
        int part_h = SDL_min(h - from_y, area.h - y);

        for (int x = 0; x < area.w; x += w) {
            SDL_Rect src = {0, from_y, SDL_min(w, area.w - x), part_h};
            SDL_Rect dst = {area.x + x, area.y + y, src.w, src.h};

            SDL_RenderCopy(renderer, wood, &src, &dst);
        }
        y += part_h;
    }
}

static void fill(SDL_Renderer *renderer, SDL_Rect area, Uint8 r, Uint8 g,
                 Uint8 b, Uint8 a)
{
    SDL_SetRenderDrawColor(renderer, r, g, b, a);
    SDL_RenderFillRect(renderer, &area);
}

/* Tabletop, its lit rim, its darker front face, then the floor. */
static void draw_table(const Scene *scene, SDL_Renderer *renderer,
                       SDL_Rect canvas)
{
    int edge = scene_edge_height(canvas);
    int face_h = edge * 3 / 5; /* lip + front face; the floor shows below */
    int top_h = canvas.h - edge;
    SDL_Rect top = {canvas.x, canvas.y, canvas.w, top_h};
    SDL_Rect face = {canvas.x, canvas.y + top_h, canvas.w, face_h};
    SDL_Rect lip = {canvas.x, face.y, canvas.w, LIP_H};
    SDL_Rect floor_area = {canvas.x, face.y + face_h, canvas.w,
                           edge - face_h};

    fill(renderer, floor_area, 26, 19, 15, 255);
    if (scene->wood == NULL) {
        fill(renderer, top, 120, 78, 46, 255);
        return;
    }
    tile_wood(renderer, scene->wood, top, 0);
    SDL_SetTextureColorMod(scene->wood, 150, 140, 132);
    tile_wood(renderer, scene->wood, face, 300);
    SDL_SetTextureColorMod(scene->wood, 255, 255, 255);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    fill(renderer, lip, 255, 225, 180, 90);
    floor_area.h = 6; /* shadow right under the tabletop */
    fill(renderer, floor_area, 0, 0, 0, 150);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
}

static void draw_sheet(const Scene *scene, SDL_Renderer *renderer,
                       SDL_Rect sheet)
{
    int w = 0;
    int h = 0;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    for (int i = 1; i <= SHADOW_STEPS; i++) { /* offset down and right */
        SDL_Rect shade = {sheet.x - i + 5, sheet.y - i + 7, sheet.w + 2 * i - 2,
                          sheet.h + 2 * i - 2};

        fill(renderer, shade, 20, 10, 0, 16);
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    if (scene->paper == NULL ||
        SDL_QueryTexture(scene->paper, NULL, NULL, &w, &h) != 0) {
        fill(renderer, sheet, 244, 243, 240, 255);
        return;
    }
    /* Largest part of the picture with the sheet's proportions. */
    SDL_Rect src = {0, 0, w, h};

    if (sheet.w * h < sheet.h * w) {
        src.w = h * sheet.w / sheet.h;
    } else {
        src.h = w * sheet.h / sheet.w;
    }
    SDL_RenderCopy(renderer, scene->paper, &src, &sheet);
}

static void draw_trace(Scene *scene, SDL_Renderer *renderer, SDL_Rect sheet,
                       const Spiro *spiro)
{
    const curv2d_point_t *points = NULL;
    size_t count = spiro_sample(spiro, &points);
    int short_side = SDL_min(sheet.w, sheet.h);
    double scale = FIT_MARGIN * 0.5 * (double)short_side / spiro_extent(spiro);
    double cx = (double)sheet.x + (double)sheet.w / 2.0;
    double cy = (double)sheet.y + (double)sheet.h / 2.0;

    if (count < 2 || reserve_line(scene, count) != 0) {
        return;
    }
    for (size_t i = 0; i < count; i++) {
        scene->line[i].x = (float)(cx + points[i].x * scale);
        scene->line[i].y = (float)(cy - points[i].y * scale);
    }

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    draw_ink(scene, renderer, count, spiro->t);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    if (spiro->t < spiro->t_end) { /* writing, or paused */
        draw_pen(scene, renderer, scene->line[count - 1],
                 SDL_max(sheet.w, sheet.h), PEN_WRITE_ANGLE,
                 (SDL_FPoint){0.0f, 0.0f}, 11.0, 100);
    }
}

/* Attribution required by the pen picture's licence. */
static void draw_credit(SDL_Renderer *renderer, SDL_Rect canvas)
{
    const char *credit =
        "Photo du stylo : RostroMofi, CC BY-SA 4.0 (retouch\u00e9e)";
    SDL_Color color = {150, 130, 112, 255};
    int w = 0;
    int h = 0;

    font_measure_small(credit, color, &w, &h);
    if (w + 8 > canvas.w) { /* beside the panel on a small phone */
        credit = "Stylo : RostroMofi, CC BY-SA 4.0 (retouch\u00e9e)";
        font_measure_small(credit, color, &w, &h);
    }
    font_draw_small(renderer, credit, color, canvas.x + canvas.w - w - 8,
                    canvas.y + canvas.h - h - 1);
}

void scene_draw(Scene *scene, SDL_Renderer *renderer, SDL_Rect table,
                SDL_Rect canvas, const Spiro *spiro)
{
    SDL_Rect sheet;
    int reserved;

    if (table.w <= 0 || table.h <= EDGE_MAX) {
        return;
    }
    if (!scene->loaded) {
        scene->wood = load(renderer, DSS_ASSET_DIR "/images/wood.jpg");
        scene->paper = load(renderer, DSS_ASSET_DIR "/images/paper.jpg");
        scene->pen = load(renderer, DSS_ASSET_DIR "/images/pen.png");
        scene->pen_shadow =
            load(renderer, DSS_ASSET_DIR "/images/pen_shadow.png");
        scene->loaded = 1;
    }
    /* Keep clear of the table edge when the canvas reaches it, otherwise
     * (panel underneath) just of the credit. */
    reserved = canvas.y + canvas.h == table.y + table.h
                   ? scene_edge_height(table)
                   : CREDIT_H;
    sheet = scene_paper_rect(canvas, reserved);

    SDL_RenderSetClipRect(renderer, &table);
    draw_table(scene, renderer, table);
    if (canvas.w > 0) { /* room beside the panel */
        draw_sheet(scene, renderer, sheet);
        if (spiro->has_curve) {
            draw_trace(scene, renderer, sheet, spiro);
        }
        if (!spiro->has_curve || spiro->t >= spiro->t_end) {
            draw_resting_pen(scene, renderer, sheet, pen_strip(canvas));
        }
        draw_credit(renderer, canvas);
    }
    SDL_RenderSetClipRect(renderer, NULL);
}
