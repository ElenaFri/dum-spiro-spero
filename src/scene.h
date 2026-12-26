/*
 * Dum Spiro Spero — the drawing scene: a wooden table with its front edge, a
 * sheet of paper, the ballpoint ink of the trace and the hand writing it.
 *
 * The table, paper and pen are photographs (assets/images/, see CREDITS.md);
 * the ink is computed, since it is the curve itself, and so is the hand, which
 * moves (hand.h).
 */
#ifndef DSS_SCENE_H
#define DSS_SCENE_H

#include <SDL2/SDL.h>

#include "hand.h"
#include "spiro.h"

/* Cached resources; zero-initialise, then release before the renderer. */
typedef struct {
    int          loaded;  /* The pictures were loaded (or failed to). */
    SDL_Texture *wood;
    SDL_Texture *paper;
    SDL_Texture *pen;
    SDL_Texture *pen_shadow;
    Hand         hand;
    SDL_FPoint  *line;    /* Trace on the sheet, from its corner. */
    SDL_Vertex  *vertices;
    int         *indices;
    size_t       capacity; /* In trace points. */

    /* Incremental projection of the trace onto the sheet: line[0..laid-1] are
     * already placed for this trace and sheet (the fixed-grid points keep
     * their place), so each frame only projects the points revealed since and
     * the moving pen. */
    size_t       laid;
    unsigned     laid_trace;
    int          laid_w;
    int          laid_h;

    /* The sheet with the ink already laid on it, kept between frames. */
    SDL_Texture *written;
    int          written_w;
    int          written_h;
    unsigned     inked_trace; /* Which one it shows... */
    size_t       inked;       /* ...and up to which point. */
    unsigned     sheets;      /* Times it started again from blank paper. */

    /* The spirograph ring never moves or spins, so it is rasterised once into
     * this texture and only blitted while the wheels are shown. Rebuilt when
     * its geometry (the fields below, the source of its scale) changes. */
    SDL_Texture *ring;
    int          ring_side;   /* The square texture's side, in pixels. */
    double       ring_R;
    double       ring_r;
    double       ring_d;
    int          ring_outer;
    int          ring_short;  /* min(sheet.w, sheet.h) the scale came from. */
} Scene;

void scene_release(Scene *scene);

/* The renderer lost what had been drawn into textures. */
void scene_forget_ink(Scene *scene);

/* Height of the table's edge and floor, at the bottom of `table`. */
int scene_edge_height(SDL_Rect table);

/* The sheet of paper for a canvas: A4 proportions, landscape or portrait
 * according to the room left above the `reserved_below` pixels, with a strip
 * free on its right for the pen. */
SDL_Rect scene_paper_rect(SDL_Rect canvas, int reserved_below);

/* Moves the hand on: it fetches the pen when a line is to be drawn, and puts
 * it back once the line is complete. */
void scene_update(Scene *scene, const Spiro *spiro, double dt_seconds);

/* The pen is on the paper: the trace may advance. */
int scene_pen_ready(const Scene *scene);

/* Draws the table over `table` and, in its free part `canvas`,
 * the paper and the trace's ink. The hand holds the pen on the line while the
 * trace is incomplete (paused included); otherwise the pen lies beside the
 * sheet. When `show_wheels` is set, the spirograph mechanism (ring, wheel and
 * arm) is drawn translucent over the sheet. */
void scene_draw(Scene *scene, SDL_Renderer *renderer, SDL_Rect table,
                SDL_Rect canvas, const Spiro *spiro, int show_wheels);

#endif /* DSS_SCENE_H */
