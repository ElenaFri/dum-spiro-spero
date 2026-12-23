/*
 * Dum Spiro Spero — relief. See relief.h for the contract.
 *
 * Every shape is a signed distance to its edge (negative inside): it gives
 * anti-aliased outlines, and its slope tells which way an edge faces, hence
 * how that edge catches the light.
 */
#include <math.h>
#include <string.h>

#include <SDL2/SDL.h>

#include "relief.h"

#define RELIEF_TAU 6.28318530717958647692f
#define CACHE_CAP 192
#define LIGHT_X (-0.6f)    /* towards the light, on screen */
#define LIGHT_Y (-0.8f)
#define TOOTH_PITCH 5.0f   /* px of circumference per tooth */
#define TOOTH_DEPTH 2.4f
#define GEAR_BEVEL 2.0f
#define TURN_STEPS 8       /* cached positions of a wheel between two teeth */
#define CHEVRON_STROKE 2.4f

typedef enum {
    KIND_SLAB,
    KIND_SHADOW,
    KIND_DRUM,
    KIND_BALL,
    KIND_GEAR,
    KIND_CHEVRON
} Kind;

/* What a texture is computed from. Lengths are in quarter pixels; only 32-bit
 * fields, so that two shapes can be compared with memcmp. */
typedef struct {
    Sint32 kind;
    Sint32 w;
    Sint32 h;
    Sint32 radius; /* slab, drum, shadow: corners; gear: outer */
    Sint32 extra;  /* slab: bevel; shadow: blur; gear: inner radius */
    Sint32 teeth;  /* gear: count, negative on the inner edge */
    Sint32 turn;   /* gear: step within a tooth; chevron: direction */
    Uint32 color;
} Shape;

typedef struct {
    Shape        shape;
    SDL_Texture *texture; /* NULL: free slot. */
    Uint32       used;    /* When last drawn: the oldest one is replaced. */
} Entry;

static Entry g_cache[CACHE_CAP];
static Uint32 g_clock;

static Sint32 quarters(float length)
{
    return (Sint32)lroundf(length * 4.0f);
}

static float pixels_of(Sint32 length)
{
    return (float)length / 4.0f;
}

static float clamp_f(float value, float low, float high)
{
    return value < low ? low : value > high ? high : value;
}

static float round_box(float x, float y, float half_w, float half_h,
                       float radius)
{
    float r = SDL_min(radius, SDL_min(half_w, half_h));
    float qx = fabsf(x) - half_w + r;
    float qy = fabsf(y) - half_h + r;
    float ox = SDL_max(qx, 0.0f);
    float oy = SDL_max(qy, 0.0f);

    return sqrtf(ox * ox + oy * oy) + SDL_min(SDL_max(qx, qy), 0.0f) - r;
}

static float segment(float x, float y, float ax, float ay, float bx, float by)
{
    float dx = bx - ax;
    float dy = by - ay;
    float t = clamp_f(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy),
                      0.0f, 1.0f);

    return hypotf(x - ax - t * dx, y - ay - t * dy);
}

/* Signed distance to the edge from (x, y), relative to the shape's centre. */
static float distance(const Shape *shape, float x, float y)
{
    float half_w = pixels_of(shape->w) / 2.0f;
    float half_h = pixels_of(shape->h) / 2.0f;

    if (shape->kind == KIND_GEAR) {
        int count = SDL_abs(shape->teeth);
        float outer = pixels_of(shape->radius);
        float inner = pixels_of(shape->extra);
        float from_centre = sqrtf(x * x + y * y);
        float turn = RELIEF_TAU * (float)shape->turn /
                     (float)(count * TURN_STEPS);
        float pitch_radius = shape->teeth > 0 ? outer : inner;
        float depth = SDL_min(TOOTH_DEPTH, pitch_radius / 4.0f);
        float wave = cosf((float)count * (atan2f(y, x) - turn));
        float tooth = 0.5f * depth * clamp_f(2.0f * wave, -1.0f, 1.0f);
        float d;

        if (shape->teeth > 0) {
            outer += tooth;
        } else {
            inner += tooth;
        }
        d = from_centre - outer;
        return inner > 0.0f ? SDL_max(d, inner - from_centre) : d;
    }
    if (shape->kind == KIND_CHEVRON) {
        float tip = (float)shape->turn * half_h;

        return SDL_min(segment(x, y, -half_w, -tip, 0.0f, tip),
                       segment(x, y, 0.0f, tip, half_w, -tip)) -
               CHEVRON_STROKE / 2.0f;
    }
    return round_box(x, y, half_w, half_h, pixels_of(shape->radius));
}

/* How much the face's slope and its bevel brighten (> 0) or darken a point. */
static float edge_light(const Shape *shape, float x, float y, float d)
{
    float bevel = shape->kind == KIND_GEAR ? GEAR_BEVEL
                                           : pixels_of(shape->extra);
    float width = fabsf(bevel);
    float light = -0.05f * y / (pixels_of(shape->h) / 2.0f);

    if (width > 0.0f && d > -width) {
        float gx = distance(shape, x + 0.5f, y) - distance(shape, x - 0.5f, y);
        float gy = distance(shape, x, y + 0.5f) - distance(shape, x, y - 0.5f);
        float norm = sqrtf(gx * gx + gy * gy);

        if (norm > 0.0f) {
            float facing = (gx * LIGHT_X + gy * LIGHT_Y) / norm;
            float slope = clamp_f(1.0f + d / width, 0.0f, 1.0f);

            light += (bevel > 0.0f ? 0.65f : -0.45f) * slope * facing;
        }
    }
    if (bevel < 0.0f) { /* the rim casts its shadow into the recess */
        float below = distance(shape, x - 1.0f, y - 3.0f);

        light -= 0.28f * clamp_f((below + 3.0f) / 4.0f, 0.0f, 1.0f);
    }
    return light;
}

/* The ARGB value of the point (x, y). */
static Uint32 shade(const Shape *shape, float x, float y)
{
    float r = (float)((shape->color >> 24) & 0xff);
    float g = (float)((shape->color >> 16) & 0xff);
    float b = (float)((shape->color >> 8) & 0xff);
    float a = (float)(shape->color & 0xff);
    float d = distance(shape, x, y);
    float coverage = clamp_f(0.5f - d, 0.0f, 1.0f);
    float light = 0.0f;
    float shine = 0.0f;
    float target;

    if (shape->kind == KIND_SHADOW) {
        float t = clamp_f(0.5f - d / (2.0f * pixels_of(shape->extra)),
                          0.0f, 1.0f);

        coverage = t * t * (3.0f - 2.0f * t);
    } else if (coverage <= 0.0f) {
        return 0;
    } else if (a < 255.0f) {
        /* A cast shape stays flat. */
    } else if (shape->kind == KIND_BALL) {
        float radius = pixels_of(shape->w) / 2.0f;
        float nx = x / radius;
        float ny = y / radius;
        float nz = sqrtf(SDL_max(0.0f, 1.0f - nx * nx - ny * ny));
        float diffuse =
            SDL_max(0.0f, -0.43f * nx - 0.57f * ny + 0.70f * nz);
        float gloss =
            SDL_max(0.0f, -0.23f * nx - 0.31f * ny + 0.92f * nz);

        light = -0.45f + 0.65f * diffuse;
        shine = 0.85f * powf(gloss, 28.0f);
    } else if (shape->kind == KIND_DRUM) {
        float v = 0.94f * y / (pixels_of(shape->h) / 2.0f);

        light = -0.6f * (1.0f - sqrtf(SDL_max(0.0f, 1.0f - v * v)));
    } else if (shape->kind != KIND_CHEVRON) {
        light = edge_light(shape, x, y, d);
    }

    light = clamp_f(light, -1.0f, 1.0f);
    target = light > 0.0f ? 255.0f : 0.0f;
    r += (target - r) * fabsf(light);
    g += (target - g) * fabsf(light);
    b += (target - b) * fabsf(light);
    r += (255.0f - r) * shine;
    g += (255.0f - g) * shine;
    b += (255.0f - b) * shine;
    a *= coverage;
    return ((Uint32)(a + 0.5f) << 24) | ((Uint32)(r + 0.5f) << 16) |
           ((Uint32)(g + 0.5f) << 8) | (Uint32)(b + 0.5f);
}

static SDL_Texture *compute(SDL_Renderer *renderer, const Shape *shape, int w,
                            int h)
{
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(
        0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_Texture *texture;

    if (surface == NULL) {
        SDL_Log("SDL_CreateRGBSurfaceWithFormat failed: %s", SDL_GetError());
        return NULL;
    }
    for (int y = 0; y < h; y++) {
        Uint32 *row =
            (Uint32 *)((Uint8 *)surface->pixels + y * surface->pitch);

        for (int x = 0; x < w; x++) {
            row[x] = shade(shape, (float)x + 0.5f - (float)w / 2.0f,
                           (float)y + 0.5f - (float)h / 2.0f);
        }
    }
    texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    if (texture == NULL) {
        SDL_Log("SDL_CreateTextureFromSurface failed: %s", SDL_GetError());
        return NULL;
    }
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture, SDL_ScaleModeLinear);
    return texture;
}

/* Draws a shape centred on (cx, cy). */
static void put(SDL_Renderer *renderer, const Shape *shape, float cx, float cy)
{
    /* Room around the nominal size for what sticks out of it. */
    int margin = shape->kind == KIND_SHADOW
                     ? (int)ceilf(pixels_of(shape->extra)) + 1
                     : 2;
    int w = (int)ceilf(pixels_of(shape->w)) + 2 * margin;
    int h = (int)ceilf(pixels_of(shape->h)) + 2 * margin;
    SDL_FRect dst = {cx - (float)w / 2.0f, cy - (float)h / 2.0f, (float)w,
                     (float)h};
    Entry *oldest = &g_cache[0];
    SDL_Texture *texture;

    if (shape->w <= 0 || shape->h <= 0) {
        return;
    }
    for (int i = 0; i < CACHE_CAP; i++) {
        Entry *entry = &g_cache[i];

        if (entry->texture != NULL &&
            memcmp(&entry->shape, shape, sizeof(*shape)) == 0) {
            entry->used = ++g_clock;
            SDL_RenderCopyF(renderer, entry->texture, NULL, &dst);
            return;
        }
        if (entry->used < oldest->used) {
            oldest = entry;
        }
    }
    texture = compute(renderer, shape, w, h);
    if (texture == NULL) {
        return;
    }
    if (oldest->texture != NULL) {
        SDL_DestroyTexture(oldest->texture);
    }
    oldest->shape = *shape;
    oldest->texture = texture;
    oldest->used = ++g_clock;
    SDL_RenderCopyF(renderer, texture, NULL, &dst);
}

static Shape shape_of(Kind kind, float w, float h, SDL_Color color)
{
    Shape shape;

    memset(&shape, 0, sizeof(shape));
    shape.kind = (Sint32)kind;
    shape.w = quarters(w);
    shape.h = quarters(h);
    shape.color = ((Uint32)color.r << 24) | ((Uint32)color.g << 16) |
                  ((Uint32)color.b << 8) | color.a;
    return shape;
}

static void put_rect(SDL_Renderer *renderer, const Shape *shape,
                     SDL_FRect rect)
{
    put(renderer, shape, rect.x + rect.w / 2.0f, rect.y + rect.h / 2.0f);
}

void relief_slab(SDL_Renderer *renderer, SDL_FRect rect, float radius,
                 float bevel, SDL_Color color)
{
    Shape shape = shape_of(KIND_SLAB, rect.w, rect.h, color);

    shape.radius = quarters(radius);
    shape.extra = quarters(bevel);
    put_rect(renderer, &shape, rect);
}

void relief_shadow(SDL_Renderer *renderer, SDL_FRect rect, float radius,
                   float blur, Uint8 alpha)
{
    Shape shape = shape_of(KIND_SHADOW, rect.w, rect.h,
                           (SDL_Color){20, 10, 4, alpha});

    shape.radius = quarters(radius);
    shape.extra = quarters(SDL_max(blur, 0.5f));
    put_rect(renderer, &shape, rect);
}

void relief_drum(SDL_Renderer *renderer, SDL_FRect rect, float radius,
                 SDL_Color color)
{
    Shape shape = shape_of(KIND_DRUM, rect.w, rect.h, color);

    shape.radius = quarters(radius);
    put_rect(renderer, &shape, rect);
}

void relief_ball(SDL_Renderer *renderer, float cx, float cy, float radius,
                 SDL_Color color)
{
    Shape shape = shape_of(KIND_BALL, 2.0f * radius, 2.0f * radius, color);

    shape.radius = quarters(radius);
    put(renderer, &shape, cx, cy);
}

void relief_gear(SDL_Renderer *renderer, float cx, float cy, float outer,
                 float inner, int teeth_inside, float turn, SDL_Color color)
{
    Shape shape = shape_of(KIND_GEAR, 2.0f * outer, 2.0f * outer, color);
    float pitch_radius = teeth_inside ? inner : outer;
    int count = SDL_max(
        8, (int)lroundf(RELIEF_TAU * pitch_radius / TOOTH_PITCH));
    float tooth = RELIEF_TAU / (float)count;
    float within = fmodf(turn, tooth);

    if (within < 0.0f) {
        within += tooth;
    }
    shape.radius = quarters(outer);
    shape.extra = quarters(inner);
    shape.teeth = teeth_inside ? -count : count;
    shape.turn = (Sint32)(within / tooth * TURN_STEPS) % TURN_STEPS;
    put(renderer, &shape, cx, cy);
}

void relief_chevron(SDL_Renderer *renderer, float cx, float cy, float half_w,
                    float half_h, int direction, SDL_Color color)
{
    Shape shape =
        shape_of(KIND_CHEVRON, 2.0f * half_w, 2.0f * half_h, color);

    shape.turn = direction < 0 ? -1 : 1;
    put(renderer, &shape, cx, cy);
}

void relief_shutdown(void)
{
    for (int i = 0; i < CACHE_CAP; i++) {
        if (g_cache[i].texture != NULL) {
            SDL_DestroyTexture(g_cache[i].texture);
        }
    }
    memset(g_cache, 0, sizeof(g_cache));
    g_clock = 0;
}
