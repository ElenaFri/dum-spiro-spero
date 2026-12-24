/*
 * Dum Spiro Spero — the drawing scene. See scene.h for the contract.
 */
#include <math.h>
#include <stdlib.h>

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>

#include "scene.h"

#ifndef DSS_ASSET_DIR
#define DSS_ASSET_DIR "assets"
#endif

#define EDGE_MAX 56        /* table edge and floor, at the bottom */
#define EDGE_MIN 28
#define LIP_H 3            /* lit rim of the tabletop */
#define SHADOW_STEPS 9     /* softness of the sheet's shadow */
#define A4_RATIO 1.41421356f
#define FIT_MARGIN 0.90    /* share of the sheet's short side used */

/* pen.png (made by tools/make_pen.py) lies flat with its ball on the right:
 * where the ball is, and the pen's length from it, in pixels. pen_shadow.png
 * has the same geometry. */
#define PEN_TIP_X 651.0f
#define PEN_TIP_Y 28.5f
#define PEN_LENGTH 644.0f
#define PEN_ANGLE 180.0    /* tip -> end in the picture; degrees, clockwise */
#define PEN_ON_SHEET 0.48f /* length / long side of the sheet, as on A4 */
#define SHEET_CM 29.7f     /* the long side of an A4 sheet */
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
    hand_release(&scene->hand);
    scene_forget_ink(scene);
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
    count = SDL_max(count, 2 * scene->capacity); /* it grows every frame */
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

/* The ink from point `from` to point `to` of the `count` of the trace, moved
 * by `at`: one continuous anti-aliased strip, consecutive segments sharing
 * their vertices, so only real crossings of the trace darken, like ink.
 * Pieces drawn one after the other fit exactly. Pressure varies with the trace
 * parameter (`step` per point, `t` at the last), so it stays put as the line
 * grows. */
static void draw_ink(Scene *scene, SDL_Renderer *renderer, size_t from,
                     size_t to, size_t count, double step, double t,
                     SDL_FPoint at)
{
    const SDL_FPoint *line = scene->line;
    SDL_FPoint before = {0.0f, 1.0f};
    int used = 0;

    if (to <= from) {
        return;
    }
    if (from > 0) {
        segment_normal(line[from - 1], line[from], &before);
    }
    for (size_t i = from; i <= to; i++) {
        float along = (float)SDL_min((double)i * step, t);
        float half = INK_HALF_W * (0.85f + 0.30f * noise(along * 5.0f, 3.5f));
        Uint8 alpha = (Uint8)(INK.a - 35.0f * noise(along * 11.0f, 0.5f));
        SDL_FPoint after = before;
        SDL_FPoint normal;
        float length;
        size_t first = 4 * (i - from);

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
            SDL_Vertex *vertex = &scene->vertices[first + (size_t)side];

            vertex->position.x = at.x + line[i].x + normal.x * offset;
            vertex->position.y = at.y + line[i].y + normal.y * offset;
            vertex->color = INK;
            vertex->color.a = rim[side] == 0.0f ? alpha : 0;
            vertex->tex_coord.x = 0.0f;
            vertex->tex_coord.y = 0.0f;
        }
        if (i < to) {
            for (int band = 0; band < 3; band++) {
                int a = (int)first + band;
                const int quad[6] = {a, a + 1, a + 4, a + 1, a + 5, a + 4};

                for (int k = 0; k < 6; k++) {
                    scene->indices[used++] = quad[k];
                }
            }
        }
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(renderer, NULL, scene->vertices,
                       (int)(4 * (to - from + 1)), scene->indices, used);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
}

/* ---- Pen and hand ----------------------------------------------------------- */

/* The photographed ballpoint, its ball on `tip`, `length` pixels of it seen
 * towards `angle` (degrees, clockwise); or its soft shadow. */
static void draw_pen(const Scene *scene, SDL_Renderer *renderer,
                     SDL_Texture *picture, SDL_FPoint tip, float length,
                     float thickness, double angle)
{
    float along = length / PEN_LENGTH;
    float across = thickness / PEN_LENGTH;
    SDL_FPoint pivot = {PEN_TIP_X * along, PEN_TIP_Y * across};
    SDL_FRect dst = {tip.x - pivot.x, tip.y - pivot.y, 0.0f, 0.0f};
    int w = 0;
    int h = 0;

    if (scene->pen == NULL || picture == NULL ||
        SDL_QueryTexture(picture, NULL, NULL, &w, &h) != 0) {
        return;
    }
    dst.w = (float)w * along;
    dst.h = (float)h * across;
    SDL_RenderCopyExF(renderer, picture, NULL, &dst, angle - PEN_ANGLE,
                      &pivot, SDL_FLIP_NONE);
}

/* Where the pen lies, on the table beside the sheet. */
static HandPose resting_pose(SDL_Rect sheet, int strip)
{
    double angle = PEN_REST_ANGLE * 3.14159265358979323846 / 180.0;
    float half = 0.5f * PEN_ON_SHEET * (float)SDL_max(sheet.w, sheet.h);
    HandPose rest = {
        {(float)(sheet.x + sheet.w + strip / 2) - half * (float)cos(angle),
         (float)sheet.y + 0.55f * (float)sheet.h - half * (float)sin(angle)},
        (float)PEN_REST_ANGLE, 0.0f, 0.0f, 0.0f};

    return rest;
}

/* The pen and its shadow. Raised, it looks shorter and its end casts further:
 * the shadow leaves the ball at a slant. */
static void draw_held_pen(const Scene *scene, SDL_Renderer *renderer,
                          const HandPose *pen, float length, float cm,
                          int shadow)
{
    float seen = length * hand_pen_foreshortening(pen->raise);
    float radians = pen->angle * 3.14159265f / 180.0f;
    /* The end of the pen above the table, and the shadow it casts. */
    float end_z = (pen->raise * 0.62f * 14.3f + pen->lift * 2.2f) * cm;
    SDL_FPoint low = mesh_cast(pen->lift * 2.2f * cm);
    SDL_FPoint high = mesh_cast(end_z);
    float flat = 1.0f - pen->raise;
    SDL_FPoint tip = {pen->tip.x + low.x + 3.0f * flat,
                      pen->tip.y + low.y + 4.0f * flat};
    float ex = cosf(radians) * seen + high.x - low.x;
    float ey = sinf(radians) * seen + high.y - low.y;

    if (!shadow) {
        draw_pen(scene, renderer, scene->pen, pen->tip, seen, length,
                 (double)pen->angle);
    } else if (scene->pen_shadow != NULL) {
        SDL_SetTextureAlphaMod(scene->pen_shadow,
                               (Uint8)(34.0f + 116.0f * flat));
        draw_pen(scene, renderer, scene->pen_shadow, tip, hypotf(ex, ey),
                 length, (double)(atan2f(ey, ex) * 180.0f / 3.14159265f));
    }
}

/* Before and after a drawing the pen lies beside the sheet; in between, the
 * hand brings it to the end of the line and back. */
static void draw_writer(Scene *scene, SDL_Renderer *renderer, SDL_Rect table,
                        SDL_Rect sheet, int strip, SDL_FPoint line_end)
{
    float long_side = (float)SDL_max(sheet.w, sheet.h);
    float length = PEN_ON_SHEET * long_side;
    float cm = long_side / SHEET_CM;
    HandPose rest = resting_pose(sheet, strip);
    HandPose hand = hand_pose(&scene->hand, &rest, line_end, sheet, table);
    HandPose pen = hand_holds_pen(&scene->hand) ? hand : rest;

    hand_shape(&scene->hand, renderer, &hand, &pen, cm, length, table);
    hand_draw_shadow(&scene->hand, renderer);
    draw_held_pen(scene, renderer, &pen, length, cm, 1);
    hand_draw(&scene->hand, renderer);
    draw_held_pen(scene, renderer, &pen, length, cm, 0);
    hand_draw_front(&scene->hand, renderer);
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

static void draw_sheet_shadow(SDL_Renderer *renderer, SDL_Rect sheet)
{
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    for (int i = 1; i <= SHADOW_STEPS; i++) { /* offset down and right */
        SDL_Rect shade = {sheet.x - i + 5, sheet.y - i + 7, sheet.w + 2 * i - 2,
                          sheet.h + 2 * i - 2};

        fill(renderer, shade, 20, 10, 0, 16);
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
}

/* The sheet of paper itself. */
static void draw_paper(const Scene *scene, SDL_Renderer *renderer,
                       SDL_Rect sheet)
{
    int w = 0;
    int h = 0;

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

/* The trace on a sheet of this size, from its corner. Returns the number of
 * points. */
static size_t lay_out_trace(Scene *scene, SDL_Rect sheet, const Spiro *spiro)
{
    const curv2d_point_t *points = NULL;
    size_t count = spiro->has_curve ? spiro_sample(spiro, &points) : 0;
    int short_side = SDL_min(sheet.w, sheet.h);
    double scale;
    size_t stable;

    if (count < 2 || reserve_line(scene, count) != 0) {
        return 0;
    }
    /* scale is fixed for a trace (its own frozen extent) and a sheet, so the
     * placed points stay put between frames. */
    scale = FIT_MARGIN * 0.5 * (double)short_side / spiro_extent(spiro);

    /* Re-place from scratch when the trace or the sheet changed; otherwise
     * keep the fixed-grid prefix already laid. */
    if (scene->laid_trace != spiro->trace || scene->laid_w != sheet.w ||
        scene->laid_h != sheet.h) {
        scene->laid = 0;
        scene->laid_trace = spiro->trace;
        scene->laid_w = sheet.w;
        scene->laid_h = sheet.h;
    }
    stable = count - 1; /* every point but the moving pen is on the fixed grid */
    if (scene->laid > stable) {
        scene->laid = 0; /* defensive: the trace somehow shrank */
    }
    for (size_t i = scene->laid; i < stable; i++) {
        scene->line[i].x = (float)(0.5 * sheet.w + points[i].x * scale);
        scene->line[i].y = (float)(0.5 * sheet.h - points[i].y * scale);
    }
    scene->laid = stable;
    /* The pen moves every frame: place it last, after the settled grid. */
    scene->line[stable].x = (float)(0.5 * sheet.w + points[stable].x * scale);
    scene->line[stable].y = (float)(0.5 * sheet.h - points[stable].y * scale);
    return count;
}

void scene_forget_ink(Scene *scene)
{
    SDL_DestroyTexture(scene->written); /* NULL-safe in SDL */
    scene->written = NULL;
}

/* The texture keeping the written sheet, blank paper when it must start over;
 * NULL if the renderer cannot draw into textures. */
static SDL_Texture *written_sheet(Scene *scene, SDL_Renderer *renderer,
                                  SDL_Rect sheet, unsigned trace,
                                  size_t count)
{
    SDL_Rect all = {0, 0, sheet.w, sheet.h};
    /* Another trace, or less of one than the sheet shows. */
    int blank = scene->inked_trace != trace ||
                (scene->inked > 0 && scene->inked >= count);

    if (scene->written == NULL || sheet.w != scene->written_w ||
        sheet.h != scene->written_h) {
        scene_forget_ink(scene);
        scene->written = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                           SDL_TEXTUREACCESS_TARGET, sheet.w,
                                           sheet.h);
        if (scene->written == NULL) {
            return NULL;
        }
        SDL_SetTextureBlendMode(scene->written, SDL_BLENDMODE_NONE);
        scene->written_w = sheet.w;
        scene->written_h = sheet.h;
        blank = 1;
    }
    if (blank) {
        if (SDL_SetRenderTarget(renderer, scene->written) != 0) {
            scene_forget_ink(scene);
            return NULL;
        }
        draw_paper(scene, renderer, all);
        SDL_SetRenderTarget(renderer, NULL);
        scene->inked_trace = trace;
        scene->inked = 0;
        scene->sheets++;
    }
    return scene->written;
}

/* The sheet and its ink; `end` receives the point the trace has reached. What
 * is settled of the line is laid once, on the kept sheet; only its last two
 * segments, which still move, are drawn each frame. */
static void draw_written_sheet(Scene *scene, SDL_Renderer *renderer,
                               SDL_Rect sheet, const Spiro *spiro,
                               SDL_FPoint *end)
{
    size_t count = lay_out_trace(scene, sheet, spiro);
    double step = count > 0 ? spiro_step(spiro) : 0.0;
    SDL_Texture *written =
        written_sheet(scene, renderer, sheet, spiro->trace, count);
    SDL_FPoint corner = {(float)sheet.x, (float)sheet.y};
    size_t from = 0;

    if (written == NULL) {
        draw_paper(scene, renderer, sheet);
    } else {
        /* The last point follows the pen, and the normal of the one before it
         * depends on it. */
        if (count > 3 && count - 3 > scene->inked &&
            SDL_SetRenderTarget(renderer, written) == 0) {
            draw_ink(scene, renderer, scene->inked, count - 3, count, step,
                     spiro->t, (SDL_FPoint){0.0f, 0.0f});
            SDL_SetRenderTarget(renderer, NULL);
            scene->inked = count - 3;
        }
        SDL_RenderCopy(renderer, written, NULL, &sheet);
        from = scene->inked;
    }
    if (count > 0) {
        draw_ink(scene, renderer, from, count - 1, count, step, spiro->t,
                 corner);
        end->x = corner.x + scene->line[count - 1].x;
        end->y = corner.y + scene->line[count - 1].y;
    }
}

void scene_update(Scene *scene, const Spiro *spiro, double dt_seconds)
{
    int incomplete = spiro->has_curve && spiro->t < spiro->t_end;

    hand_update(&scene->hand, incomplete, spiro->t, dt_seconds);
}

int scene_pen_ready(const Scene *scene)
{
    return hand_ready(&scene->hand);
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
        hand_load(&scene->hand); /* not while a line waits */
        scene->loaded = 1;
    }
    /* Keep clear of the table edge when the canvas reaches it (the panel may
     * be underneath). */
    reserved = canvas.y + canvas.h == table.y + table.h
                   ? scene_edge_height(table)
                   : 0;
    sheet = scene_paper_rect(canvas, reserved);

    SDL_RenderSetClipRect(renderer, &table);
    draw_table(scene, renderer, table);
    if (canvas.w > 0) { /* room beside the panel */
        SDL_FPoint end = {(float)sheet.x, (float)sheet.y};

        draw_sheet_shadow(renderer, sheet);
        draw_written_sheet(scene, renderer, sheet, spiro, &end);
        draw_writer(scene, renderer, table, sheet, pen_strip(canvas), end);
    }
    SDL_RenderSetClipRect(renderer, NULL);
}
