/*
 * Dum Spiro Spero — font rendering (SDL2_ttf with a small texture cache).
 *
 * The UI font is bundled with the application (assets/fonts/) and opened in
 * three sizes: regular, large (parameter values) and small (captions).
 * Rendered strings are cached, keyed by (content, color, size), in a small
 * fixed-size table with round-robin eviction.
 */
#ifndef DSS_FONT_H
#define DSS_FONT_H

#include <SDL2/SDL.h>

#define DSS_FONT_SIZE 16
#define DSS_FONT_LARGE_SIZE 36
#define DSS_FONT_SMALL_SIZE 12

/* Initialises SDL2_ttf and opens the bundled UI font. Textures are created
 * against `renderer` (and reused across frames).
 * Returns 0 on success, -1 on failure (error logged). */
int font_init(SDL_Renderer *renderer);

/* Releases all cached textures, the font handles and SDL2_ttf. */
void font_shutdown(void);

/* Draws `text` with the UI font at (x, y), top-left anchored.
 * Returns 0 on success, -1 on failure. */
int font_draw(SDL_Renderer *renderer, const char *text, SDL_Color color,
              int x, int y);

/* Writes the size the text would occupy to *w / *h (either may be NULL). */
void font_measure(const char *text, SDL_Color color, int *w, int *h);

/* Same as font_draw / font_measure, with the large font. */
int font_draw_large(SDL_Renderer *renderer, const char *text, SDL_Color color,
                    int x, int y);
void font_measure_large(const char *text, SDL_Color color, int *w, int *h);

/* Large font, stretched into `dst`: digits seen at a slant on a cylinder. */
int font_draw_large_in(SDL_Renderer *renderer, const char *text,
                       SDL_Color color, const SDL_FRect *dst);

/* Same, with the small font. */
int font_draw_small(SDL_Renderer *renderer, const char *text, SDL_Color color,
                    int x, int y);
void font_measure_small(const char *text, SDL_Color color, int *w, int *h);


#endif /* DSS_FONT_H */
