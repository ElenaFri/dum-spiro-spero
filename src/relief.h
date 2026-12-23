/*
 * Dum Spiro Spero — relief: the small solid objects of the panel (slabs,
 * recesses, balls, gears), computed rather than drawn, so they stay sharp at
 * every size.
 *
 * One light, from the top left, like the shadows of the sheet and the pen.
 * Each shape is computed once into a texture, then reused. An opaque colour is
 * lit; a translucent one stays flat (to cast a shape's shadow).
 */
#ifndef DSS_RELIEF_H
#define DSS_RELIEF_H

#include <SDL2/SDL.h>

/* A rounded slab filling `rect`; a radius of half the short side makes a pill
 * or a disc. bevel > 0: its edges round off over that width (raised);
 * bevel < 0: it is a recess, shaded by its own rim. */
void relief_slab(SDL_Renderer *renderer, SDL_FRect rect, float radius,
                 float bevel, SDL_Color color);

/* The soft shadow of such a slab; `blur` is half the width of its penumbra. */
void relief_shadow(SDL_Renderer *renderer, SDL_FRect rect, float radius,
                   float blur, Uint8 alpha);

/* A window onto a lying cylinder: it turns away at the top and bottom. */
void relief_drum(SDL_Renderer *renderer, SDL_FRect rect, float radius,
                 SDL_Color color);

/* A polished ball. */
void relief_ball(SDL_Renderer *renderer, float cx, float cy, float radius,
                 SDL_Color color);

/* A toothed wheel (inner = 0) or ring between the two radii. The teeth are on
 * the outer edge, or on the inner one; `turn` rotates them (radians,
 * clockwise on screen). */
void relief_gear(SDL_Renderer *renderer, float cx, float cy, float outer,
                 float inner, int teeth_inside, float turn, SDL_Color color);

/* A rounded chevron stroke, pointing up (direction -1) or down (+1). */
void relief_chevron(SDL_Renderer *renderer, float cx, float cy, float half_w,
                    float half_h, int direction, SDL_Color color);

/* Releases the textures; call it before destroying the renderer. */
void relief_shutdown(void);

#endif /* DSS_RELIEF_H */
