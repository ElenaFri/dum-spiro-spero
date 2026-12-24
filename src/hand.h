/*
 * Dum Spiro Spero — the hand that draws: it comes in, takes the ballpoint
 * lying beside the sheet, writes, puts it back and leaves.
 *
 * It is a 3D model of a right arm (mesh.h). The model is drawn into pictures
 * once, and those are then moved and turned around the ball of the pen: nothing
 * in the hand bends while it writes, so writing costs next to nothing. Its
 * fingers only open and close, to take and to leave the pen. The arm reaches
 * beyond the window.
 */
#ifndef DSS_HAND_H
#define DSS_HAND_H

#include <SDL2/SDL.h>

#include "mesh.h"

typedef enum {
    HAND_AWAY = 0, /* Out of sight; the pen lies beside the sheet. */
    HAND_FETCH,    /* Coming for the pen. */
    HAND_CARRY,    /* Taking it to the line. */
    HAND_WRITE,    /* On the line (moving or paused). */
    HAND_PUT_DOWN, /* Taking the pen back. */
    HAND_LEAVE     /* Going, empty. */
} HandPhase;

/* Where the pen is, and so the hand around it. */
typedef struct {
    SDL_FPoint tip;   /* The ball of the pen, on screen. */
    float      angle; /* Tip -> end of the pen on screen; degrees, clockwise. */
    float      raise; /* 0: the pen flat on the table, 1: held to write. */
    float      lift;  /* 0 on the paper or table, 1 well above. */
    float      open;  /* 0: fingers closed on the pen, 1: open. */
} HandPose;

/* A picture of part of the model, placed from the ball of the pen. */
typedef struct {
    SDL_Texture *texture;
    int          texture_w;
    int          texture_h;
    int          w; /* The part in use; 0: nothing. */
    int          h;
    int          x; /* Its corner from the ball, in texels... */
    int          y;
    int          step; /* ...each `step` pixels of the model wide. */
} HandLayer;

/* Zero-initialise (away), then release before the renderer. */
typedef struct {
    HandPhase phase;
    float     progress;  /* Of the current movement, 0 to 1. */
    int       from_line; /* HAND_CARRY starts from `from`, not from rest. */
    HandPose  from;
    HandPose  pose;      /* The last one computed. */
    double    last_t;    /* Trace parameter, to notice a restart. */
    int       steady;    /* No GPU: turning pictures costs too much, so the
                            forearm keeps its angle while writing. */

    int        loaded;  /* The model was loaded (or failed to). */
    Mesh       model;
    MeshPoint *points;  /* Its vertices, posed. */
    Uint8     *in_hand; /* Which triangles make the hand, which opens... */
    Uint8     *in_arm;  /* ...and which the arm, which does not. */
    MeshImage  image;   /* The hand itself, as last drawn. */
    Uint32    *pixels;  /* To cut out what the pen needs. */
    size_t     pixel_capacity;
    HandLayer  shadow;
    HandLayer  arm;
    HandLayer  skin;  /* The hand, over the arm. */
    HandLayer  shade; /* The pen's shade on it. */
    HandLayer  front; /* Its parts that pass over the pen. */

    /* What the pictures were made for. */
    float    cm;      /* Screen pixels per centimetre... */
    float    seen_cm; /* ...and that of the last frame, while away. */
    int      reach;   /* How far from the ball they go, in model pixels. */
    int      opening; /* How open the hand is, in eighths. */
    int      drawn;   /* Times the hand was drawn anew. */
    HandPose cut;     /* The pen in `shade` and `front`, told from the hand. */
    int      cut_made;

    /* Where they go in this frame. */
    SDL_FPoint tip;
    float      turn; /* Degrees. */
    float      lift;
    float      zoom; /* Screen pixels per pixel of the model. */
} Hand;

/* Moves the choreography on. `incomplete` tells whether a line is still to be
 * finished, `t` how far it is. */
void hand_update(Hand *hand, int incomplete, double t, double dt_seconds);

/* The pen is on the line: the trace may advance. */
int hand_ready(const Hand *hand);

/* The pen is in the hand, not lying on the table. */
int hand_holds_pen(const Hand *hand);

/* The pose for this frame, between the pen lying at `rest` and the point
 * `line_end` of the trace on `sheet`. Out of sight means beyond `table`. */
HandPose hand_pose(Hand *hand, const HandPose *rest, SDL_FPoint line_end,
                   SDL_Rect sheet, SDL_Rect table);

/* How long the pen looks, of its true length: raised, it is foreshortened. */
float hand_pen_foreshortening(float raise);

/* Reads the model ahead of time (hand_shape() does it otherwise). */
void hand_load(Hand *hand);

/* Prepares the hand for this pose, at `cm` pixels per centimetre, round a pen
 * of `pen_length` pixels, which is where `pen` says (in the hand, or lying
 * still while the hand comes and goes). Then draw, in this order: the shadow,
 * the hand, the pen, what passes in front of it. Nothing is drawn when away,
 * but the pictures are made ahead of time. */
void hand_shape(Hand *hand, SDL_Renderer *renderer, const HandPose *pose,
                const HandPose *pen, float cm, float pen_length,
                SDL_Rect table);
void hand_draw_shadow(const Hand *hand, SDL_Renderer *renderer);
void hand_draw(const Hand *hand, SDL_Renderer *renderer);
void hand_draw_front(const Hand *hand, SDL_Renderer *renderer);

void hand_release(Hand *hand);

#endif /* DSS_HAND_H */
