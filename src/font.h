/*
 * Dum Spiro Spero — font rendering (SDL2_ttf with a small texture cache).
 *
 * The UI font is bundled with the application (assets/fonts/). Strings are
 * rendered once into textures and cached; the cache is keyed by
 * (text, color) and uses a small fixed-size table with round-robin eviction.
 * UI strings are static, so the hit rate is effectively 100%.
 */
#ifndef DSS_FONT_H
#define DSS_FONT_H

#include <SDL2/SDL.h>

#define DSS_FONT_SIZE 16

/* Initialises SDL2_ttf and opens the bundled UI font. Textures are created
 * against `renderer` (and reused across frames).
 * Returns 0 on success, -1 on failure (error logged). */
int font_init(SDL_Renderer *renderer);

/* Releases all cached textures, the font handle and SDL2_ttf. */
void font_shutdown(void);

/* Draws `text` with the UI font at (x, y), top-left anchored.
 * Returns 0 on success, -1 on failure. */
int font_draw(SDL_Renderer *renderer, const char *text, SDL_Color color,
              int x, int y);

/* Writes the size the text would occupy to *w / *h (either may be NULL). */
void font_measure(const char *text, SDL_Color color, int *w, int *h);

/* Line-to-line spacing of the UI font. */
int font_line_skip(void);

#endif /* DSS_FONT_H */
