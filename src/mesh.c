/*
 * Dum Spiro Spero — mesh. See mesh.h for the contract.
 *
 * A small software rasterizer: which triangle is seen is found on 2 x 2
 * samples per pixel, for smooth outlines, then each pixel is lit once per
 * surface it shows.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>

#include "mesh.h"

#define HEADER 12
#define VERTEX_BYTES 14
#define VERSION 2
#define UNIT 400.0f /* file units per centimetre */
#define GLOSS_MAX 0.4f
#define SAMPLES 2 /* per pixel, along each axis */
/* mesh_shadow() works in the samples' room: four planes. */
_Static_assert(SAMPLES * SAMPLES >= 4, "no room for the shadow");
#define NONE 0xffffu
#define STEP_CM 0.3f /* samples further apart show two surfaces */
#define CLEAR 0x00a86e57u /* a skin's shade, for the filtering's sake */
#define LIGHT_X (-0.50f) /* towards the light */
#define LIGHT_Y (-0.62f)
#define LIGHT_Z 0.60f
#define SHADOW_ALPHA 108.0f
#define CLOSE_CM 6.0f /* higher than this, a shadow is all soft */

typedef struct {
    float r;
    float g;
    float b;
} Colour;

static float clamp01(float v)
{
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

SDL_FPoint mesh_cast(float z)
{
    return (SDL_FPoint){0.24f * z, 0.38f * z};
}

/* ---- Loading ----------------------------------------------------------------- */

static Uint16 word(const Uint8 *p)
{
    return (Uint16)(p[0] | (p[1] << 8));
}

static float centimetres(const Uint8 *p)
{
    return (float)(Sint16)word(p) / UNIT;
}

void mesh_release(Mesh *mesh)
{
    free(mesh->grip);
    free(mesh->open);
    free(mesh->sky);
    free(mesh->gloss);
    free(mesh->corner);
    free(mesh->uv);
    free(mesh->triangle);
    free(mesh->skin);
    SDL_memset(mesh, 0, sizeof(*mesh));
}

static int parse(Mesh *mesh, const Uint8 *data, size_t size)
{
    size_t vertices;
    size_t corners;
    size_t triangles;
    const Uint8 *p;

    if (size < HEADER || memcmp(data, "DSSH", 4) != 0 ||
        word(data + 4) != VERSION) {
        return -1;
    }
    vertices = word(data + 6);
    corners = word(data + 8);
    triangles = word(data + 10);
    if (vertices == 0 || corners == 0 || triangles == 0 ||
        size != HEADER + VERTEX_BYTES * vertices + 6 * (corners + triangles)) {
        return -1;
    }
    mesh->grip = malloc(3 * vertices * sizeof(float));
    mesh->open = malloc(3 * vertices * sizeof(float));

    mesh->sky = malloc(vertices * sizeof(float));
    mesh->gloss = malloc(vertices * sizeof(float));
    mesh->corner = malloc(corners * sizeof(Uint16));
    mesh->uv = malloc(2 * corners * sizeof(float));
    mesh->triangle = malloc(3 * triangles * sizeof(Uint16));
    if (mesh->grip == NULL || mesh->open == NULL || mesh->sky == NULL ||
        mesh->gloss == NULL || mesh->corner == NULL || mesh->uv == NULL ||
        mesh->triangle == NULL) {
        return -1;
    }
    p = data + HEADER;
    for (size_t i = 0; i < vertices; i++, p += VERTEX_BYTES) {
        for (int k = 0; k < 3; k++) {
            mesh->grip[3 * i + k] = centimetres(p + 2 * k);
            mesh->open[3 * i + k] = centimetres(p + 6 + 2 * k);
        }
        mesh->sky[i] = (float)p[12] / 255.0f;
        mesh->gloss[i] = (float)p[13] / 255.0f * GLOSS_MAX;
    }
    for (size_t i = 0; i < corners; i++, p += 6) {
        mesh->corner[i] = word(p);
        mesh->uv[2 * i] = (float)word(p + 2) / 16.0f;
        mesh->uv[2 * i + 1] = (float)word(p + 4) / 16.0f;
        if (mesh->corner[i] >= vertices) {
            return -1;
        }
    }
    for (size_t i = 0; i < 3 * triangles; i++, p += 2) {
        mesh->triangle[i] = word(p);
        if (mesh->triangle[i] >= corners) {
            return -1;
        }
    }
    mesh->vertices = (int)vertices;
    mesh->corners = (int)corners;
    mesh->triangles = (int)triangles;
    return 0;
}

static int load_skin(Mesh *mesh, const char *path)
{
    SDL_Surface *picture = IMG_Load(path);
    SDL_Surface *argb;

    if (picture == NULL) {
        return -1;
    }
    argb = SDL_ConvertSurfaceFormat(picture, SDL_PIXELFORMAT_ARGB8888, 0);
    SDL_FreeSurface(picture);
    if (argb == NULL) {
        return -1;
    }
    if (argb->w >= 2 && argb->h >= 2) {
        mesh->skin = malloc((size_t)argb->w * (size_t)argb->h * sizeof(Uint32));
    }
    if (mesh->skin != NULL) {
        for (int y = 0; y < argb->h; y++) {
            memcpy(mesh->skin + (size_t)y * (size_t)argb->w,
                   (const Uint8 *)argb->pixels + (size_t)y * (size_t)argb->pitch,
                   (size_t)argb->w * sizeof(Uint32));
        }
        mesh->skin_w = argb->w;
        mesh->skin_h = argb->h;
    }
    SDL_FreeSurface(argb);
    return mesh->skin != NULL ? 0 : -1;
}

int mesh_load(Mesh *mesh, const char *model_path, const char *skin_path)
{
    size_t size = 0;
    Uint8 *data = SDL_LoadFile(model_path, &size);
    int parsed = data != NULL ? parse(mesh, data, size) : -1;

    SDL_free(data);
    if (parsed != 0 || load_skin(mesh, skin_path) != 0) {
        SDL_Log("cannot load the model '%s' with '%s'", model_path, skin_path);
        mesh_release(mesh);
        return -1;
    }
    return 0;
}

/* ---- Memory ------------------------------------------------------------------ */

void mesh_image_release(MeshImage *image)
{
    free(image->argb);
    free(image->height);
    free(image->depth);
    free(image->face);
    free(image->normal);
    SDL_memset(image, 0, sizeof(*image));
}

static int reserve(MeshImage *image, size_t pixels)
{
    const size_t samples = SAMPLES * SAMPLES * pixels;
    Uint32 *argb;
    float *height;
    float *depth;
    Uint16 *face;

    if (pixels <= image->capacity) {
        return 0;
    }
    argb = realloc(image->argb, pixels * sizeof(*argb));
    if (argb == NULL) {
        return -1;
    }
    image->argb = argb;
    height = realloc(image->height, pixels * sizeof(*height));
    if (height == NULL) {
        return -1;
    }
    image->height = height;
    depth = realloc(image->depth, samples * sizeof(*depth));
    if (depth == NULL) {
        return -1;
    }
    image->depth = depth;
    face = realloc(image->face, samples * sizeof(*face));
    if (face == NULL) {
        return -1;
    }
    image->face = face;
    image->capacity = pixels;
    return 0;
}

/* ---- Visibility -------------------------------------------------------------- */

typedef struct {
    float x[3];
    float y[3];
    float z[3];
} Triangle;

static Triangle corners_of(const Mesh *mesh, const MeshPoint *points, int t)
{
    Triangle tri;

    for (int k = 0; k < 3; k++) {
        const MeshPoint *p = &points[mesh->corner[mesh->triangle[3 * t + k]]];

        tri.x[k] = p->x;
        tri.y[k] = p->y;
        tri.z[k] = p->z;
    }
    return tri;
}

/* Twice the area; positive when the triangle faces the eye. */
static float area_of(const Triangle *t)
{
    return (t->x[1] - t->x[0]) * (t->y[2] - t->y[0]) -
           (t->y[1] - t->y[0]) * (t->x[2] - t->x[0]);
}

/* The three weights of (px, py), times the area: all positive inside. */
static void weights_at(const Triangle *t, float px, float py, float *w)
{
    for (int k = 0; k < 3; k++) {
        int a = (k + 1) % 3;
        int b = (k + 2) % 3;

        w[k] = (t->x[b] - t->x[a]) * (py - t->y[a]) -
               (t->y[b] - t->y[a]) * (px - t->x[a]);
    }
}

/* The pixels a triangle may cover, on a w x h grid. */
typedef struct {
    int x0;
    int y0;
    int x1;
    int y1;
} Span;

static Span span_of(const Triangle *t, int w, int h)
{
    float x0 = SDL_min(t->x[0], SDL_min(t->x[1], t->x[2]));
    float y0 = SDL_min(t->y[0], SDL_min(t->y[1], t->y[2]));
    float x1 = SDL_max(t->x[0], SDL_max(t->x[1], t->x[2]));
    float y1 = SDL_max(t->y[0], SDL_max(t->y[1], t->y[2]));
    Span span;

    span.x0 = (int)SDL_clamp(x0, 0.0f, (float)w);
    span.y0 = (int)SDL_clamp(y0, 0.0f, (float)h);
    span.x1 = (int)SDL_clamp(x1 + 1.0f, 0.0f, (float)w);
    span.y1 = (int)SDL_clamp(y1 + 1.0f, 0.0f, (float)h);
    return span;
}

/* Keeps, for each sample, the highest triangle there and its height. */
static void find_surfaces(MeshImage *image, const Mesh *mesh,
                          const MeshPoint *points, const Uint8 *wanted)
{
    int w = image->w * SAMPLES;
    int h = image->h * SAMPLES;

    for (size_t i = 0; i < (size_t)w * (size_t)h; i++) {
        image->face[i] = NONE;
    }
    for (int n = 0; n < mesh->triangles; n++) {
        Triangle t = corners_of(mesh, points, n);
        float area;
        Span span;

        for (int k = 0; k < 3; k++) {
            t.x[k] *= SAMPLES;
            t.y[k] *= SAMPLES;
        }
        area = area_of(&t);
        if (area <= 0.0f || (wanted != NULL && !wanted[n])) {
            continue; /* seen from behind, or not asked for */
        }
        span = span_of(&t, w, h);
        for (int y = span.y0; y < span.y1; y++) {
            for (int x = span.x0; x < span.x1; x++) {
                size_t i = (size_t)y * (size_t)w + (size_t)x;
                float weight[3];
                float z;

                weights_at(&t, (float)x + 0.5f, (float)y + 0.5f, weight);
                if (weight[0] < 0.0f || weight[1] < 0.0f || weight[2] < 0.0f) {
                    continue;
                }
                z = (weight[0] * t.z[0] + weight[1] * t.z[1] +
                     weight[2] * t.z[2]) /
                    area;
                if (image->face[i] == NONE || z > image->depth[i]) {
                    image->depth[i] = z;
                    image->face[i] = (Uint16)n;
                }
            }
        }
    }
}

/* ---- Light ------------------------------------------------------------------- */

static int find_normals(MeshImage *image, const Mesh *mesh,
                        const MeshPoint *points)
{
    float *normal;

    if (mesh->vertices > image->normals) {
        normal = realloc(image->normal,
                         3 * (size_t)mesh->vertices * sizeof(*normal));
        if (normal == NULL) {
            return -1;
        }
        image->normal = normal;
        image->normals = mesh->vertices;
    }
    normal = image->normal;
    memset(normal, 0, 3 * (size_t)mesh->vertices * sizeof(*normal));
    for (int n = 0; n < mesh->triangles; n++) {
        int v[3];
        const MeshPoint *a;
        const MeshPoint *b;
        const MeshPoint *c;

        for (int k = 0; k < 3; k++) {
            v[k] = mesh->corner[mesh->triangle[3 * n + k]];
        }
        a = &points[v[0]];
        b = &points[v[1]];
        c = &points[v[2]];

        float ux = b->x - a->x;
        float uy = b->y - a->y;
        float uz = b->z - a->z;
        float vx = c->x - a->x;
        float vy = c->y - a->y;
        float vz = c->z - a->z;
        float nx = uy * vz - uz * vy;
        float ny = uz * vx - ux * vz;
        float nz = ux * vy - uy * vx;

        for (int k = 0; k < 3; k++) {
            normal[3 * v[k]] += nx;
            normal[3 * v[k] + 1] += ny;
            normal[3 * v[k] + 2] += nz;
        }
    }
    for (int i = 0; i < mesh->vertices; i++) {
        float *p = &normal[3 * i];
        float length = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);

        if (length > 0.0f) {
            p[0] /= length;
            p[1] /= length;
            p[2] /= length;
        }
    }
    return 0;
}

/* The skin picture at (u, v), in texels. */
static Colour texel(const Mesh *mesh, float u, float v)
{
    float x = SDL_clamp(u - 0.5f, 0.0f, (float)mesh->skin_w - 1.001f);
    float y = SDL_clamp(v - 0.5f, 0.0f, (float)mesh->skin_h - 1.001f);
    int xi = (int)x;
    int yi = (int)y;
    float fx = x - (float)xi;
    float fy = y - (float)yi;
    const Uint32 *row = mesh->skin + (size_t)yi * (size_t)mesh->skin_w + xi;
    const Uint32 around[4] = {row[0], row[1], row[mesh->skin_w],
                              row[mesh->skin_w + 1]};
    const float share[4] = {(1.0f - fx) * (1.0f - fy), fx * (1.0f - fy),
                            (1.0f - fx) * fy, fx * fy};
    Colour c = {0.0f, 0.0f, 0.0f};

    for (int k = 0; k < 4; k++) {
        c.r += share[k] * (float)((around[k] >> 16) & 0xff);
        c.g += share[k] * (float)((around[k] >> 8) & 0xff);
        c.b += share[k] * (float)(around[k] & 0xff);
    }
    return c;
}

/* The colour of triangle `n` at the pixel centred on (px, py). */
static Colour shade(const MeshImage *image, const Mesh *mesh,
                    const MeshPoint *points, int n, float px, float py)
{
    /* Half-way between the light and the eye, for the sheen. */
    const float hx = LIGHT_X * 0.56f;
    const float hy = LIGHT_Y * 0.56f;
    const float hz = 0.89f;
    Triangle t = corners_of(mesh, points, n);
    float weight[3];
    float total;
    float normal[3] = {0.0f, 0.0f, 0.0f};
    float u = 0.0f;
    float v = 0.0f;
    float sky = 0.0f;
    float gloss = 0.0f;

    weights_at(&t, px, py, weight);
    for (int k = 0; k < 3; k++) { /* the centre may be just outside */
        weight[k] = SDL_max(weight[k], 0.0f);
    }
    total = weight[0] + weight[1] + weight[2];
    for (int k = 0; k < 3; k++) {
        int corner = mesh->triangle[3 * n + k];
        int vertex = mesh->corner[corner];
        float w = total > 0.0f ? weight[k] / total : 1.0f / 3.0f;

        normal[0] += w * image->normal[3 * vertex];
        normal[1] += w * image->normal[3 * vertex + 1];
        normal[2] += w * image->normal[3 * vertex + 2];
        u += w * mesh->uv[2 * corner];
        v += w * mesh->uv[2 * corner + 1];
        sky += w * mesh->sky[vertex];
        gloss += w * mesh->gloss[vertex];
    }

    float length = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] +
                         normal[2] * normal[2]);
    float scale = length > 0.0f ? 1.0f / length : 0.0f;
    float nx = normal[0] * scale;
    float ny = normal[1] * scale;
    float nz = normal[2] * scale;
    float facing = nx * LIGHT_X + ny * LIGHT_Y + nz * LIGHT_Z;
    float light = 0.50f + 0.66f * clamp01((facing + 0.35f) / 1.35f);
    float sheen = clamp01(nx * hx + ny * hy + nz * hz);
    Colour skin = texel(mesh, u, v);
    float warm;
    float bounce;

    light *= 0.45f + 0.55f * sky;
    light *= 1.0f - 0.10f * (1.0f - clamp01(nz * 2.2f));
    /* Light seeps through skin: its shadows turn red. */
    warm = clamp01(1.0f - light);
    sheen *= sheen;
    sheen *= sheen;
    sheen *= sheen;
    sheen *= sheen; /* ^16 */
    sheen *= gloss * 255.0f * sky;
    /* The wooden table sends a little warmth back up. */
    bounce = clamp01(nx * 0.7f + ny * 0.6f) * sky;

    skin.r = skin.r * light * (1.0f + 0.16f * warm) + sheen + 30.0f * bounce;
    skin.g = skin.g * light * (1.0f - 0.06f * warm) + sheen + 14.0f * bounce;
    skin.b = skin.b * light * (1.0f - 0.10f * warm) + sheen + 4.0f * bounce;
    return skin;
}

/* One pixel from its samples: a surface, or two where one passes before
 * another, over nothing or not. */
static void colour_pixel(MeshImage *image, const Mesh *mesh,
                         const MeshPoint *points, int x, int y, float step)
{
    size_t out = (size_t)y * (size_t)image->w + (size_t)x;
    size_t at[SAMPLES * SAMPLES];
    size_t front = 0;
    size_t behind = 0;
    int covered = 0;
    int near = 0;
    Colour c;

    for (int j = 0; j < SAMPLES; j++) {
        for (int i = 0; i < SAMPLES; i++) {
            size_t s = (size_t)(y * SAMPLES + j) * (size_t)image->w * SAMPLES +
                       (size_t)(x * SAMPLES + i);

            if (image->face[s] == NONE) {
                continue;
            }
            if (covered == 0 || image->depth[s] > image->depth[front]) {
                front = s;
            }
            at[covered++] = s;
        }
    }
    if (covered == 0) {
        image->argb[out] = CLEAR;
        image->height[out] = 0.0f;
        return;
    }
    for (int k = 0; k < covered; k++) {
        if (image->depth[front] - image->depth[at[k]] <= step) {
            near++;
        } else {
            behind = at[k];
        }
    }
    c = shade(image, mesh, points, image->face[front], (float)x + 0.5f,
              (float)y + 0.5f);
    if (near < covered) {
        Colour other = shade(image, mesh, points, image->face[behind],
                             (float)x + 0.5f, (float)y + 0.5f);
        float share = (float)near / (float)covered;

        c.r = other.r + share * (c.r - other.r);
        c.g = other.g + share * (c.g - other.g);
        c.b = other.b + share * (c.b - other.b);
    }
    image->argb[out] =
        ((Uint32)(255 * covered / (SAMPLES * SAMPLES)) << 24) |
        ((Uint32)SDL_min(c.r, 255.0f) << 16) |
        ((Uint32)SDL_min(c.g, 255.0f) << 8) | (Uint32)SDL_min(c.b, 255.0f);
    image->height[out] = image->depth[front];
}

int mesh_draw(MeshImage *image, const Mesh *mesh, const MeshPoint *points,
              int w, int h, float cm, const Uint8 *wanted)
{
    if (w <= 0 || h <= 0 || mesh->triangles <= 0 ||
        reserve(image, (size_t)w * (size_t)h) != 0 ||
        find_normals(image, mesh, points) != 0) {
        return -1;
    }
    image->w = w;
    image->h = h;
    find_surfaces(image, mesh, points, wanted);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            colour_pixel(image, mesh, points, x, y, STEP_CM * cm);
        }
    }
    return 0;
}

/* ---- Shadow ------------------------------------------------------------------ */

/* The mean of `from` over `reach` pixels each side, along one line. */
static void blur_line(const float *from, float *to, int length, size_t stride,
                      int reach)
{
    float share = 1.0f / (float)(2 * reach + 1);
    float sum = 0.0f;

    for (int k = 0; k < SDL_min(reach, length); k++) {
        sum += from[(size_t)k * stride];
    }
    for (int k = 0; k < length; k++) {
        if (k + reach < length) {
            sum += from[(size_t)(k + reach) * stride];
        }
        to[(size_t)k * stride] = sum * share;
        if (k - reach >= 0) {
            sum -= from[(size_t)(k - reach) * stride];
        }
    }
}

static void blur(const float *from, float *to, float *work, int w, int h,
                 int reach)
{
    for (int y = 0; y < h; y++) {
        size_t line = (size_t)y * (size_t)w;

        blur_line(from + line, work + line, w, 1, reach);
    }
    for (int x = 0; x < w; x++) {
        blur_line(work + x, to + x, h, (size_t)w, reach);
    }
}

/* Marks in `cover` what the triangles hide from the light, and in `close` how
 * near the table they are there. */
static void cast_triangles(const Mesh *mesh, const MeshPoint *points, int w,
                           int h, int step, float cm, float *cover,
                           float *close)
{
    for (int n = 0; n < mesh->triangles; n++) {
        Triangle t = corners_of(mesh, points, n);
        float closeness = clamp01(
            1.0f - (t.z[0] + t.z[1] + t.z[2]) / (3.0f * CLOSE_CM * cm));
        float area;
        Span span;

        for (int k = 0; k < 3; k++) {
            SDL_FPoint off = mesh_cast(t.z[k]);

            t.x[k] = (t.x[k] + off.x) / (float)step;
            t.y[k] = (t.y[k] + off.y) / (float)step;
        }
        area = area_of(&t);
        span = span_of(&t, w, h);
        for (int y = span.y0; y < span.y1; y++) {
            for (int x = span.x0; x < span.x1; x++) {
                size_t i = (size_t)y * (size_t)w + (size_t)x;
                float weight[3];

                weights_at(&t, (float)x + 0.5f, (float)y + 0.5f, weight);
                /* Either side of the surface casts. */
                if (area == 0.0f || weight[0] * area < 0.0f ||
                    weight[1] * area < 0.0f || weight[2] * area < 0.0f) {
                    continue;
                }
                cover[i] = 1.0f;
                close[i] = SDL_max(close[i], closeness);
            }
        }
    }
}

int mesh_shadow(MeshImage *image, const Mesh *mesh, const MeshPoint *points,
                int w, int h, int step, float cm)
{
    size_t pixels;
    float *cover;
    float *close;
    float *sharp;
    float *work;

    if (w <= 0 || h <= 0 || step <= 0 ||
        reserve(image, (size_t)w * (size_t)h) != 0) {
        return -1;
    }
    image->w = w;
    image->h = h;
    pixels = (size_t)w * (size_t)h;
    /* Four planes, in the room of the samples. */
    cover = image->depth;
    close = cover + pixels;
    sharp = close + pixels;
    work = sharp + pixels;
    memset(cover, 0, 2 * pixels * sizeof(*cover));
    cast_triangles(mesh, points, w, h, step, cm, cover, close);
    blur(cover, sharp, work, w, h, SDL_max((int)(0.12f * cm / (float)step), 1));
    int reach = SDL_max((int)(0.6f * cm / (float)step), 2);
    blur(cover, cover, work, w, h, reach);
    blur(close, close, work, w, h, reach);
    for (size_t i = 0; i < pixels; i++) {
        float near = cover[i] > 1e-4f ? clamp01(close[i] / cover[i]) : 0.0f;
        float dark = cover[i] + near * (sharp[i] - cover[i]);
        float alpha = SHADOW_ALPHA * clamp01(dark) * (0.7f + 0.3f * near);

        image->argb[i] = ((Uint32)alpha << 24) | 0x140a04u;
    }
    return 0;
}
