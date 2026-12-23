/*
 * Dum Spiro Spero — font rendering (SDL2_ttf with a small texture cache).
 * See font.h for the contract.
 */
#include <string.h>

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>

#include "font.h"

#ifndef DSS_FONT_PATH
#define DSS_FONT_PATH "assets/fonts/OpenSans-Regular.ttf"
#endif

#define FONT_CACHE_CAP 128
#define FONT_TEXT_MAX 64

typedef struct {
    char         text[FONT_TEXT_MAX]; /* Copy: callers may reuse buffers. */
    TTF_Font    *font;
    SDL_Color    color;
    SDL_Texture *texture; /* NULL: free slot. */
    int          w;
    int          h;
} FontCacheEntry;

static TTF_Font        *g_font;
static TTF_Font        *g_font_large;
static TTF_Font        *g_font_small;
static SDL_Renderer    *g_renderer;
static FontCacheEntry  g_cache[FONT_CACHE_CAP];
static int             g_cache_next; /* round-robin write cursor */

static Uint32 color_key(SDL_Color c)
{
    return ((Uint32)c.r << 24) | ((Uint32)c.g << 16) | ((Uint32)c.b << 8) | c.a;
}

/* Returns the cached rendering of (font, text, color), creating it on a miss.
 * NULL on rendering failure (error logged). */
static const FontCacheEntry *cache_get(TTF_Font *font, const char *text,
                                       SDL_Color color)
{
    Uint32 key = color_key(color);
    FontCacheEntry *entry;
    SDL_Surface *surface;
    SDL_Texture *texture;
    int i;

    for (i = 0; i < FONT_CACHE_CAP; i++) {
        entry = &g_cache[i];
        if (entry->texture != NULL && entry->font == font &&
            color_key(entry->color) == key && strcmp(entry->text, text) == 0) {
            return entry;
        }
    }

    surface = TTF_RenderUTF8_Blended(font, text, color);
    if (surface == NULL) {
        SDL_Log("TTF_RenderUTF8_Blended failed: %s", TTF_GetError());
        return NULL;
    }
    texture = SDL_CreateTextureFromSurface(g_renderer, surface);
    if (texture == NULL) {
        SDL_Log("SDL_CreateTextureFromSurface failed: %s", SDL_GetError());
        SDL_FreeSurface(surface);
        return NULL;
    }

    SDL_SetTextureScaleMode(texture, SDL_ScaleModeLinear);
    entry = &g_cache[g_cache_next];
    g_cache_next = (g_cache_next + 1) % FONT_CACHE_CAP;
    if (entry->texture != NULL) {
        SDL_DestroyTexture(entry->texture);
    }
    SDL_strlcpy(entry->text, text, sizeof(entry->text));
    entry->font = font;
    entry->color = color;
    entry->texture = texture;
    entry->w = surface->w;
    entry->h = surface->h;
    SDL_FreeSurface(surface);
    return entry;
}

static int draw_with(TTF_Font *font, SDL_Renderer *renderer, const char *text,
                     SDL_Color color, int x, int y)
{
    const FontCacheEntry *entry = cache_get(font, text, color);
    SDL_Rect dst;

    if (entry == NULL) {
        return -1;
    }
    dst.x = x;
    dst.y = y;
    dst.w = entry->w;
    dst.h = entry->h;
    return SDL_RenderCopy(renderer, entry->texture, NULL, &dst);
}

static void measure_with(TTF_Font *font, const char *text, SDL_Color color,
                         int *out_w, int *out_h)
{
    const FontCacheEntry *entry = cache_get(font, text, color);

    if (out_w != NULL) {
        *out_w = entry != NULL ? entry->w : 0;
    }
    if (out_h != NULL) {
        *out_h = entry != NULL ? entry->h : 0;
    }
}

static TTF_Font *open_font(int size)
{
    TTF_Font *font = TTF_OpenFont(DSS_FONT_PATH, size);

    if (font == NULL) {
        SDL_Log("TTF_OpenFont('%s') failed: %s", DSS_FONT_PATH, TTF_GetError());
    }
    return font;
}

int font_init(SDL_Renderer *renderer)
{
    g_renderer = renderer;
    if (TTF_Init() != 0) {
        SDL_Log("TTF_Init failed: %s", TTF_GetError());
        return -1;
    }
    g_font = open_font(DSS_FONT_SIZE);
    g_font_large = open_font(DSS_FONT_LARGE_SIZE);
    g_font_small = open_font(DSS_FONT_SMALL_SIZE);
    return g_font != NULL && g_font_large != NULL && g_font_small != NULL ? 0
                                                                          : -1;
}

void font_shutdown(void)
{
    int i;

    for (i = 0; i < FONT_CACHE_CAP; i++) {
        if (g_cache[i].texture != NULL) {
            SDL_DestroyTexture(g_cache[i].texture);
        }
    }
    memset(g_cache, 0, sizeof(g_cache));
    g_cache_next = 0;
    if (g_font != NULL) {
        TTF_CloseFont(g_font);
        g_font = NULL;
    }
    if (g_font_large != NULL) {
        TTF_CloseFont(g_font_large);
        g_font_large = NULL;
    }
    if (g_font_small != NULL) {
        TTF_CloseFont(g_font_small);
        g_font_small = NULL;
    }
    TTF_Quit();
}

int font_draw(SDL_Renderer *renderer, const char *text, SDL_Color color,
              int x, int y)
{
    return draw_with(g_font, renderer, text, color, x, y);
}

void font_measure(const char *text, SDL_Color color, int *out_w, int *out_h)
{
    measure_with(g_font, text, color, out_w, out_h);
}

int font_draw_large(SDL_Renderer *renderer, const char *text, SDL_Color color,
                    int x, int y)
{
    return draw_with(g_font_large, renderer, text, color, x, y);
}

void font_measure_large(const char *text, SDL_Color color, int *out_w,
                        int *out_h)
{
    measure_with(g_font_large, text, color, out_w, out_h);
}

int font_draw_large_in(SDL_Renderer *renderer, const char *text,
                       SDL_Color color, const SDL_FRect *dst)
{
    const FontCacheEntry *entry = cache_get(g_font_large, text, color);

    return entry != NULL
               ? SDL_RenderCopyF(renderer, entry->texture, NULL, dst)
               : -1;
}

int font_draw_small(SDL_Renderer *renderer, const char *text, SDL_Color color,
                    int x, int y)
{
    return draw_with(g_font_small, renderer, text, color, x, y);
}

void font_measure_small(const char *text, SDL_Color color, int *out_w,
                        int *out_h)
{
    measure_with(g_font_small, text, color, out_w, out_h);
}
