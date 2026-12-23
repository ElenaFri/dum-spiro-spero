/*
 * Dum Spiro Spero — the drawing scene: a wooden table with its front edge, a
 * sheet of paper, the ballpoint ink of the trace and the pen writing it.
 *
 * The table, paper and pen are photographs (assets/images/, see CREDITS.md);
 * only the ink is computed, since it is the curve itself.
 */
#ifndef DSS_SCENE_H
#define DSS_SCENE_H

#include <SDL2/SDL.h>

#include "spiro.h"

/* Cached resources; zero-initialise, then release before the renderer. */
typedef struct {
    int          loaded;  /* The pictures were loaded (or failed to). */
    SDL_Texture *wood;
    SDL_Texture *paper;
    SDL_Texture *pen;
    SDL_Texture *pen_shadow;
    SDL_FPoint  *line;    /* Trace in screen coordinates. */
    SDL_Vertex  *vertices;
    int         *indices;
    size_t       capacity; /* In trace points. */
} Scene;

void scene_release(Scene *scene);

/* Height of the table's edge and floor, at the bottom of `table`. */
int scene_edge_height(SDL_Rect table);

/* The sheet of paper for a canvas: A4 proportions, landscape or portrait
 * according to the room left above the `reserved_below` pixels, with a strip
 * free on its right for the pen. */
SDL_Rect scene_paper_rect(SDL_Rect canvas, int reserved_below);

/* Draws the table over `table` and, in its free part `canvas`,
 * the paper and the trace's ink. The pen writes while the trace is incomplete
 * (paused included); otherwise it lies beside the sheet. Needs font_init()
 * for the credit. */
void scene_draw(Scene *scene, SDL_Renderer *renderer, SDL_Rect table,
                SDL_Rect canvas, const Spiro *spiro);

#endif /* DSS_SCENE_H */
