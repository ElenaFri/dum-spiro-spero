/*
 * Dum Spiro Spero — the hand. See hand.h for the contract.
 */
#include <math.h>
#include <stdlib.h>

#include <SDL2/SDL.h>

#include "hand.h"

#ifndef DSS_ASSET_DIR
#define DSS_ASSET_DIR "assets"
#endif

#define FETCH_S 0.55
#define CARRY_S 0.55
#define PUT_DOWN_S 0.7
#define LEAVE_S 0.6

#define RADIANS 0.017453292519943295f
#define WRITE_ANGLE (-62.0f) /* the pen on screen, the model's reference */
#define ARM_ANGLE 42.0f      /* the forearm on screen, at that pose */
#define ELBOW 1.7f           /* distance, in long sides of the sheet */
#define SWAY_MAX 11.0f       /* degrees */
#define PEN_RADIUS_CM 0.48f    /* of the pen pictured (tools/make_pen.py) */
#define PEN_RISE 0.626f      /* height per cm along the raised pen */
#define LIFT_CM 2.2f         /* height of the lifted hand */
#define SHADOW_STEP 3        /* model pixels per shadow pixel */
#define SHADOW_MARGIN_CM 1.5f
#define MODEL_CM_MAX 18.0f   /* finer than this, the pictures are enlarged */
#define OPEN_STEPS 8         /* shapes from closed to open */
#define ARM_CUT_CM 13.0f     /* along the forearm: beyond, no finger moves */
#define SEAM_CM 0.5f         /* what the pictures of hand and arm share */

/* ---- Choreography ------------------------------------------------------------ */

static float ease(float p)
{
    return p * p * (3.0f - 2.0f * p);
}

static float clamp01(float p)
{
    return SDL_clamp(p, 0.0f, 1.0f);
}

static double duration(HandPhase phase)
{
    switch (phase) {
    case HAND_FETCH:
        return FETCH_S;
    case HAND_CARRY:
        return CARRY_S;
    case HAND_PUT_DOWN:
        return PUT_DOWN_S;
    default:
        return LEAVE_S;
    }
}

static void begin(Hand *hand, HandPhase phase)
{
    hand->phase = phase;
    hand->progress = 0.0f;
}

/* Takes the pen (or keeps it) to the line from wherever it is now. */
static void carry_from_here(Hand *hand)
{
    hand->from = hand->pose;
    hand->from_line = 1;
    begin(hand, HAND_CARRY);
}

void hand_update(Hand *hand, int incomplete, double t, double dt_seconds)
{
    int restarted = incomplete && t < hand->last_t;

    hand->last_t = t;
    if (restarted && hand->phase == HAND_WRITE) {
        carry_from_here(hand);
    }
    while (dt_seconds > 0.0) {
        double left;

        /* What the trace asks for. */
        if (hand->phase == HAND_AWAY) {
            if (!incomplete) {
                return;
            }
            begin(hand, HAND_FETCH);
        } else if (hand->phase == HAND_WRITE) {
            if (incomplete) {
                return;
            }
            begin(hand, HAND_PUT_DOWN);
        } else if (hand->phase == HAND_PUT_DOWN && incomplete) {
            carry_from_here(hand);
        } else if (hand->phase == HAND_LEAVE && incomplete) {
            hand->phase = HAND_FETCH; /* turns back where it is */
            hand->progress = 1.0f - hand->progress;
        }

        left = (1.0 - (double)hand->progress) * duration(hand->phase);
        if (dt_seconds < left) {
            hand->progress += (float)(dt_seconds / duration(hand->phase));
            return;
        }
        dt_seconds -= left;
        switch (hand->phase) {
        case HAND_FETCH:
            hand->from_line = 0;
            begin(hand, HAND_CARRY);
            break;
        case HAND_CARRY:
            begin(hand, HAND_WRITE);
            break;
        case HAND_PUT_DOWN:
            begin(hand, HAND_LEAVE);
            break;
        default:
            begin(hand, HAND_AWAY);
            break;
        }
    }
}

int hand_ready(const Hand *hand)
{
    return hand->phase == HAND_WRITE;
}

int hand_holds_pen(const Hand *hand)
{
    return hand->phase == HAND_CARRY || hand->phase == HAND_WRITE ||
           hand->phase == HAND_PUT_DOWN;
}

float hand_pen_foreshortening(float raise)
{
    return 1.0f - 0.22f * raise;
}

/* The forearm turns a little around an elbow far off, bottom right. */
static float writing_angle(SDL_FPoint tip, SDL_Rect sheet)
{
    float reach = ELBOW * (float)SDL_max(sheet.w, sheet.h);
    float cx = (float)sheet.x + (float)sheet.w / 2.0f;
    float cy = (float)sheet.y + (float)sheet.h / 2.0f;
    float elbow_x = cx + reach * cosf(ARM_ANGLE * RADIANS);
    float elbow_y = cy + reach * sinf(ARM_ANGLE * RADIANS);
    float sway = (atan2f(elbow_y - tip.y, elbow_x - tip.x) -
                  ARM_ANGLE * RADIANS) /
                 RADIANS;

    return WRITE_ANGLE + SDL_clamp(sway, -SWAY_MAX, SWAY_MAX);
}

/* The resting pose, slid along the forearm until the hand is off the table. */
static HandPose away_from(const HandPose *rest, SDL_Rect sheet, SDL_Rect table)
{
    HandPose away = *rest;
    /* How far the hand reaches left of the pen's ball, and above it. */
    float long_side = (float)SDL_max(sheet.w, sheet.h);
    float left = 0.12f * long_side;
    float above = 0.25f * long_side;
    float heading = (ARM_ANGLE + rest->angle - WRITE_ANGLE) * RADIANS;
    float dx = SDL_max(cosf(heading), 0.1f);
    float dy = SDL_max(sinf(heading), 0.1f);
    float to_right = ((float)(table.x + table.w) + left - rest->tip.x) / dx;
    float to_bottom = ((float)(table.y + table.h) + above - rest->tip.y) / dy;
    float distance = SDL_max(SDL_min(to_right, to_bottom), 0.0f);

    away.tip.x += distance * dx;
    away.tip.y += distance * dy;
    away.lift = 1.0f;
    away.open = 1.0f;
    return away;
}

static HandPose between(const HandPose *a, const HandPose *b, float p)
{
    HandPose pose;

    pose.tip.x = a->tip.x + p * (b->tip.x - a->tip.x);
    pose.tip.y = a->tip.y + p * (b->tip.y - a->tip.y);
    pose.angle = a->angle + p * (b->angle - a->angle);
    pose.raise = a->raise + p * (b->raise - a->raise);
    pose.lift = a->lift + p * (b->lift - a->lift);
    pose.open = a->open + p * (b->open - a->open);
    return pose;
}

HandPose hand_pose(Hand *hand, const HandPose *rest, SDL_FPoint line_end,
                   SDL_Rect sheet, SDL_Rect table)
{
    float angle = hand->steady ? WRITE_ANGLE : writing_angle(line_end, sheet);
    HandPose line = {line_end, angle, 1.0f, 0.0f, 0.0f};
    HandPose away = away_from(rest, sheet, table);
    float progress = clamp01(hand->progress);
    float p = ease(progress);
    /* Between two places, the pen leaves the paper in an arc. */
    float arc = sinf(3.14159265f * p);
    HandPose pose;

    switch (hand->phase) {
    case HAND_FETCH:
        pose = between(&away, rest, p);
        /* Open on the way, closing on the pen at the very end. */
        pose.open = 1.0f - ease(clamp01((progress - 0.65f) / 0.35f));
        break;
    case HAND_CARRY:
        pose = between(hand->from_line ? &hand->from : rest, &line, p);
        break;
    case HAND_WRITE:
        pose = line;
        break;
    case HAND_PUT_DOWN:
        pose = between(&line, rest, p);
        break;
    case HAND_LEAVE:
        pose = between(rest, &away, p);
        pose.open = ease(clamp01(progress / 0.3f));
        break;
    default:
        pose = away;
        break;
    }
    if (hand_holds_pen(hand) && hand->phase != HAND_WRITE) {
        pose.lift = SDL_max(pose.lift, arc);
        pose.tip.y -= 0.04f * (float)SDL_max(sheet.w, sheet.h) * arc;
    }
    hand->pose = pose;
    return pose;
}

/* ---- Model -------------------------------------------------------------------- */

/* The arm is drawn apart from the hand, under it, a little of each over the
 * other. */
static void split_model(Hand *hand)
{
    const Mesh *model = &hand->model;
    float ex = cosf(ARM_ANGLE * RADIANS);
    float ey = sinf(ARM_ANGLE * RADIANS);

    for (int t = 0; t < model->triangles; t++) {
        float nearest = 1e9f;
        float furthest = -1e9f;

        for (int k = 0; k < 3; k++) {
            int v = model->corner[model->triangle[3 * t + k]];
            float along =
                model->grip[3 * v] * ex + model->grip[3 * v + 1] * ey;

            nearest = SDL_min(nearest, along);
            furthest = SDL_max(furthest, along);
        }
        hand->in_hand[t] = nearest < ARM_CUT_CM + SEAM_CM;
        hand->in_arm[t] = furthest > ARM_CUT_CM - SEAM_CM;
    }
}

/* Loads the model the first time. Returns whether there is one. */
static int ready_model(Hand *hand)
{
    if (!hand->loaded) {
        hand->loaded = 1;
        if (mesh_load(&hand->model, DSS_ASSET_DIR "/models/hand.bin",
                      DSS_ASSET_DIR "/models/hand_skin.jpg") == 0) {
            hand->points = malloc((size_t)hand->model.vertices *
                                  sizeof(*hand->points));
            hand->in_hand = malloc((size_t)hand->model.triangles);
            hand->in_arm = malloc((size_t)hand->model.triangles);
            if (hand->points != NULL && hand->in_hand != NULL &&
                hand->in_arm != NULL) {
                split_model(hand);
            } else {
                free(hand->points);
                hand->points = NULL;
            }
        }
    }
    return hand->points != NULL;
}

void hand_load(Hand *hand)
{
    ready_model(hand);
}

/* Every vertex, the hand `open` (0 to 1), in pixels from the ball of the pen,
 * `cm` of them per centimetre. */
static void articulate(Hand *hand, float open, float cm)
{
    const Mesh *model = &hand->model;

    for (int i = 0; i < model->vertices; i++) {
        const float *grip = &model->grip[3 * i];
        const float *apart = &model->open[3 * i];
        float z = grip[2] + open * apart[2];

        hand->points[i] = (MeshPoint){(grip[0] + open * apart[0]) * cm,
                                      (grip[1] + open * apart[1]) * cm,
                                      SDL_max(z, 0.1f) * cm};
    }
}

static void shift(MeshPoint *points, int count, float dx, float dy)
{
    for (int i = 0; i < count; i++) {
        points[i].x += dx;
        points[i].y += dy;
    }
}

/* The box of the wanted triangles (all if NULL), or of their shadows, no
 * further than `reach` from the ball. */
static SDL_Rect bounds(const Hand *hand, const Uint8 *wanted, float margin,
                       int shadow, int reach)
{
    const Mesh *model = &hand->model;
    const SDL_Rect within = {-reach, -reach, 2 * reach, 2 * reach};
    float x0 = 1e9f;
    float y0 = 1e9f;
    float x1 = -1e9f;
    float y1 = -1e9f;
    SDL_Rect box;
    SDL_Rect seen = {0, 0, 0, 0};

    for (int t = 0; t < model->triangles; t++) {
        if (wanted != NULL && !wanted[t]) {
            continue;
        }
        for (int k = 0; k < 3; k++) {
            const MeshPoint *p =
                &hand->points[model->corner[model->triangle[3 * t + k]]];
            SDL_FPoint off = {0.0f, 0.0f};

            if (shadow) {
                off = mesh_cast(p->z);
            }
            x0 = SDL_min(x0, p->x + off.x);
            y0 = SDL_min(y0, p->y + off.y);
            x1 = SDL_max(x1, p->x + off.x);
            y1 = SDL_max(y1, p->y + off.y);
        }
    }
    box.x = (int)floorf(x0 - margin);
    box.y = (int)floorf(y0 - margin);
    box.w = (int)ceilf(x1 + margin) - box.x;
    box.h = (int)ceilf(y1 + margin) - box.y;
    SDL_IntersectRect(&box, &within, &seen);
    return seen;
}

/* ---- Pictures ----------------------------------------------------------------- */

static int reserve_pixels(Hand *hand, size_t count)
{
    Uint32 *pixels;

    if (count <= hand->pixel_capacity) {
        return 0;
    }
    pixels = realloc(hand->pixels, count * sizeof(*pixels));
    if (pixels == NULL) {
        return -1;
    }
    hand->pixels = pixels;
    hand->pixel_capacity = count;
    return 0;
}

/* Fills a layer with `area`, in texels from the ball. */
static void upload(SDL_Renderer *renderer, HandLayer *layer,
                   const Uint32 *pixels, SDL_Rect area, int step)
{
    SDL_Rect used = {0, 0, area.w, area.h};

    if (layer->texture == NULL || area.w > layer->texture_w ||
        area.h > layer->texture_h) {
        layer->texture_w = SDL_max(area.w + 16, layer->texture_w);
        layer->texture_h = SDL_max(area.h + 16, layer->texture_h);
        SDL_DestroyTexture(layer->texture);
        layer->texture = SDL_CreateTexture(
            renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC,
            layer->texture_w, layer->texture_h);
        if (layer->texture == NULL) {
            SDL_Log("SDL_CreateTexture failed: %s", SDL_GetError());
            layer->w = 0;
            return;
        }
        SDL_SetTextureBlendMode(layer->texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(layer->texture, SDL_ScaleModeLinear);
    }
    SDL_UpdateTexture(layer->texture, &used, pixels,
                      area.w * (int)sizeof(*pixels));
    layer->x = area.x;
    layer->y = area.y;
    layer->w = area.w;
    layer->h = area.h;
    layer->step = step;
}

/* Draws some of the posed model into a layer. */
static void picture(Hand *hand, SDL_Renderer *renderer, MeshImage *image,
                    HandLayer *layer, const Uint8 *wanted, float cm)
{
    SDL_Rect box = bounds(hand, wanted, 2.0f, 0, hand->reach);
    int count = hand->model.vertices;

    layer->w = 0;
    if (SDL_RectEmpty(&box)) {
        return;
    }
    shift(hand->points, count, (float)-box.x, (float)-box.y);
    if (mesh_draw(image, &hand->model, hand->points, box.w, box.h, cm,
                  wanted) == 0) {
        upload(renderer, layer, image->argb, box, 1);
    }
    shift(hand->points, count, (float)box.x, (float)box.y);
}

/* The shadow of the whole posed model, coarser since it is soft. */
static void cast_shadow(Hand *hand, SDL_Renderer *renderer, float cm)
{
    SDL_Rect box = bounds(hand, NULL, SHADOW_MARGIN_CM * cm, 1, hand->reach);
    int count = hand->model.vertices;
    SDL_Rect texels;

    hand->shadow.w = 0;
    texels.x = (int)floorf((float)box.x / SHADOW_STEP);
    texels.y = (int)floorf((float)box.y / SHADOW_STEP);
    texels.w = (box.w + SHADOW_STEP - 1) / SHADOW_STEP + 1;
    texels.h = (box.h + SHADOW_STEP - 1) / SHADOW_STEP + 1;
    if (SDL_RectEmpty(&box)) {
        return;
    }
    shift(hand->points, count, (float)(-texels.x * SHADOW_STEP),
          (float)(-texels.y * SHADOW_STEP));
    if (mesh_shadow(&hand->image, &hand->model, hand->points, texels.w,
                    texels.h, SHADOW_STEP, cm) == 0) {
        upload(renderer, &hand->shadow, hand->image.argb, texels,
               SHADOW_STEP);
    }
    shift(hand->points, count, (float)(texels.x * SHADOW_STEP),
          (float)(texels.y * SHADOW_STEP));
}

/* The pictures for a size and an opening; nothing to do if they are already
 * those. */
static void make_pictures(Hand *hand, SDL_Renderer *renderer, float cm,
                          int reach, int opening)
{
    float model_cm = SDL_min(cm, MODEL_CM_MAX);
    int resized = cm != hand->cm || reach != hand->reach;

    if (!resized && opening == hand->opening) {
        return;
    }
    hand->cm = cm;
    hand->reach = reach;
    hand->opening = opening;
    hand->zoom = cm / model_cm;
    if (resized) { /* the arm does not change shape */
        MeshImage arm = {0};

        articulate(hand, 0.0f, model_cm);
        picture(hand, renderer, &arm, &hand->arm, hand->in_arm, model_cm);
        mesh_image_release(&arm);
    }
    articulate(hand, (float)opening / OPEN_STEPS, model_cm);
    cast_shadow(hand, renderer, model_cm); /* before the hand: same image */
    picture(hand, renderer, &hand->image, &hand->skin, hand->in_hand,
            model_cm);
    hand->cut_made = 0;
    hand->drawn++;
}

/* Cuts out of the hand what passes over the pen (`front`), and the pen's shade
 * on what passes under it (`shade`). `pen` is told from the hand: its ball and
 * its length in the pictures' pixels, its angle and lift added to the hand's. */
static void cut_at_the_pen(Hand *hand, SDL_Renderer *renderer,
                           const HandPose *pen, float pen_length)
{
    const SDL_Rect picture = {hand->skin.x, hand->skin.y, hand->skin.w,
                              hand->skin.h};
    const Uint32 *skin = hand->image.argb;
    float cm = hand->cm / hand->zoom;
    float shortened = hand_pen_foreshortening(pen->raise);
    float seen = pen_length * shortened;
    float ax = cosf((WRITE_ANGLE + pen->angle) * RADIANS);
    float ay = sinf((WRITE_ANGLE + pen->angle) * RADIANS);
    float half = PEN_RADIUS_CM * cm + 1.0f;
    float around = half + 0.4f * cm;
    SDL_Rect band;
    SDL_Rect cut;
    Uint32 *front;
    Uint32 *shade;

    hand->front.w = 0;
    hand->shade.w = 0;
    band.x = (int)floorf(pen->tip.x + SDL_min(0.0f, ax * seen) - around);
    band.y = (int)floorf(pen->tip.y + SDL_min(0.0f, ay * seen) - around);
    band.w = (int)ceilf(fabsf(ax * seen) + 2.0f * around) + 1;
    band.h = (int)ceilf(fabsf(ay * seen) + 2.0f * around) + 1;
    if (!SDL_IntersectRect(&band, &picture, &cut) ||
        reserve_pixels(hand, 2 * (size_t)cut.w * (size_t)cut.h) != 0) {
        return;
    }
    front = hand->pixels;
    shade = front + (size_t)cut.w * (size_t)cut.h;
    for (int y = 0; y < cut.h; y++) {
        for (int x = 0; x < cut.w; x++) {
            size_t o = (size_t)y * (size_t)cut.w + (size_t)x;
            size_t i = (size_t)(y + cut.y - picture.y) * (size_t)picture.w +
                       (size_t)(x + cut.x - picture.x);
            float px = (float)(x + cut.x) + 0.5f - pen->tip.x;
            float py = (float)(y + cut.y) + 0.5f - pen->tip.y;
            float along = px * ax + py * ay;
            float aside = fabsf(py * ax - px * ay);
            float above;
            float pen_z;

            /* Clear, but of the same colour: filtering must not darken the
             * edges of what is shown. */
            front[o] = skin[i] & 0x00ffffffu;
            shade[o] = 0;
            if ((skin[i] >> 24) == 0 || along < 0.0f || along > seen ||
                aside > around) {
                continue;
            }
            pen_z = (1.0f - pen->raise) * PEN_RADIUS_CM * cm +
                    pen->raise * PEN_RISE * along / shortened +
                    pen->lift * LIFT_CM * cm;
            above = clamp01((hand->image.height[i] - pen_z) / (0.35f * cm) +
                            0.5f);
            if (aside <= half && above > 0.0f) {
                Uint32 alpha = (Uint32)((float)(skin[i] >> 24) * above);

                front[o] |= alpha << 24;
            }
            if (above < 1.0f) {
                float dim = 0.22f * (1.0f - above) *
                            clamp01((around - aside) / (0.4f * cm));

                shade[o] = (Uint32)((float)(skin[i] >> 24) * dim) << 24;
            }
        }
    }
    upload(renderer, &hand->front, front, cut, 1);
    upload(renderer, &hand->shade, shade, cut, 1);
}

static int same_pen(const HandPose *a, const HandPose *b)
{
    return fabsf(a->tip.x - b->tip.x) < 0.25f &&
           fabsf(a->tip.y - b->tip.y) < 0.25f &&
           fabsf(a->angle - b->angle) < 0.1f &&
           fabsf(a->raise - b->raise) < 0.01f &&
           fabsf(a->lift - b->lift) < 0.01f;
}

void hand_shape(Hand *hand, SDL_Renderer *renderer, const HandPose *pose,
                const HandPose *pen, float cm, float pen_length,
                SDL_Rect table)
{
    float zoom = SDL_max(cm / MODEL_CM_MAX, 1.0f);
    /* Whatever of the arm can be in the window. */
    int reach = (int)ceilf(hypotf((float)table.w, (float)table.h) / zoom);
    HandPose held = *pen;
    float cos_turn;
    float sin_turn;
    float dx;
    float dy;
    SDL_RendererInfo info;

    if (cm <= 0.0f || !ready_model(hand)) {
        return;
    }
    hand->steady = SDL_GetRendererInfo(renderer, &info) == 0 &&
                   (info.flags & SDL_RENDERER_SOFTWARE) != 0;
    if (hand->phase == HAND_AWAY) {
        /* Ahead of time, once the window keeps its size: the hand will come
         * in open. */
        if (cm == hand->seen_cm) {
            make_pictures(hand, renderer, cm, reach, OPEN_STEPS);
        }
        hand->seen_cm = cm;
        return;
    }
    make_pictures(hand, renderer, cm, reach,
                  (int)lroundf(clamp01(pose->open) * OPEN_STEPS));
    hand->tip = pose->tip;
    hand->turn = pose->angle - WRITE_ANGLE;
    hand->lift = pose->lift;

    /* The pen as the hand sees it. */
    cos_turn = cosf(hand->turn * RADIANS);
    sin_turn = sinf(hand->turn * RADIANS);
    dx = (pen->tip.x - pose->tip.x) / zoom;
    dy = (pen->tip.y - pose->tip.y) / zoom;
    held.tip.x = dx * cos_turn + dy * sin_turn;
    held.tip.y = dy * cos_turn - dx * sin_turn;
    held.angle = pen->angle - pose->angle;
    held.lift = pen->lift - pose->lift;
    if (!hand->cut_made || !same_pen(&held, &hand->cut)) {
        cut_at_the_pen(hand, renderer, &held, pen_length / zoom);
        hand->cut = held;
        hand->cut_made = 1;
    }
}

/* A layer, moved by `off` and turned with the hand around the ball. */
static void draw_layer(const Hand *hand, SDL_Renderer *renderer,
                       const HandLayer *layer, SDL_FPoint off)
{
    float scale = hand->zoom * (float)layer->step;
    SDL_Rect used = {0, 0, layer->w, layer->h};
    SDL_FPoint pivot = {(float)-layer->x * scale, (float)-layer->y * scale};
    SDL_FRect place = {hand->tip.x + off.x - pivot.x,
                       hand->tip.y + off.y - pivot.y, (float)layer->w * scale,
                       (float)layer->h * scale};

    if (layer->texture == NULL || layer->w <= 0) {
        return;
    }
    if (hand->turn == 0.0f) {
        SDL_RenderCopyF(renderer, layer->texture, &used, &place);
    } else {
        SDL_RenderCopyExF(renderer, layer->texture, &used, &place,
                          (double)hand->turn, &pivot, SDL_FLIP_NONE);
    }
}

void hand_draw_shadow(const Hand *hand, SDL_Renderer *renderer)
{
    if (hand->phase != HAND_AWAY && hand->shadow.texture != NULL) {
        /* Lifted, it casts further and fainter. */
        SDL_SetTextureAlphaMod(hand->shadow.texture,
                               (Uint8)(255.0f * (1.0f - 0.35f * hand->lift)));
        draw_layer(hand, renderer, &hand->shadow,
                   mesh_cast(hand->lift * LIFT_CM * hand->cm));
    }
}

void hand_draw(const Hand *hand, SDL_Renderer *renderer)
{
    const SDL_FPoint here = {0.0f, 0.0f};

    if (hand->phase != HAND_AWAY) {
        draw_layer(hand, renderer, &hand->arm, here);
        draw_layer(hand, renderer, &hand->skin, here);
        draw_layer(hand, renderer, &hand->shade, here);
    }
}

void hand_draw_front(const Hand *hand, SDL_Renderer *renderer)
{
    if (hand->phase != HAND_AWAY) {
        draw_layer(hand, renderer, &hand->front, (SDL_FPoint){0.0f, 0.0f});
    }
}

void hand_release(Hand *hand)
{
    HandLayer *layers[] = {&hand->shadow, &hand->arm, &hand->skin,
                           &hand->shade, &hand->front};

    for (size_t i = 0; i < SDL_arraysize(layers); i++) {
        SDL_DestroyTexture(layers[i]->texture); /* NULL-safe in SDL */
    }
    mesh_release(&hand->model);
    mesh_image_release(&hand->image);
    free(hand->points);
    free(hand->in_hand);
    free(hand->in_arm);
    free(hand->pixels);
    SDL_memset(hand, 0, sizeof(*hand));
}
