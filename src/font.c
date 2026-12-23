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

typedef struct {
    const char  *text;   /* Static string, owned by the caller. */
    SDL_Color    color;
    SDL_Texture *texture;
    int          w;
    int          h;
} FontCacheEntry;

static TTF_Font        *g_font;
static SDL_Renderer    *g_renderer;
static FontCacheEntry  g_cache[FONT_CACHE_CAP];
static int             g_cache_next; /* round-robin write cursor */

static Uint32 color_key(SDL_Color c)
{
    return ((Uint32)c.r << 24) | ((Uint32)c.g << 16) | ((Uint32)c.b << 8) | c.a;
}

static SDL_Texture *font_render(const char *text, SDL_Color color,
                                int *out_w, int *out_h)
{
    SDL_Surface *surface;
    SDL_Texture *texture;

    surface = TTF_RenderUTF8_Blended(g_font, text, color);
    if (surface == NULL) {
        SDL_Log("TTF_RenderUTF8_Blended failed: %s", TTF_GetError());
        return NULL;
    }
    texture = SDL_CreateTextureFromSurface(g_renderer, surface);
    if (texture == NULL) {
        SDL_Log("SDL_CreateTextureFromSurface failed: %s", SDL_GetError());
    }
    if (out_w != NULL) {
        *out_w = surface->w;
    }
    if (out_h != NULL) {
        *out_h = surface->h;
    }
    SDL_FreeSurface(surface);
    return texture;
}

static FontCacheEntry *cache_lookup(const char *text, SDL_Color color)
{
    Uint32 key = color_key(color);
    int i;

    for (i = 0; i < FONT_CACHE_CAP && g_cache[i].text != NULL; i++) {
        if (g_cache[i].text == text && color_key(g_cache[i].color) == key) {
            return &g_cache[i];
        }
    }
    return NULL;
}

static FontCacheEntry *cache_store(const char *text, SDL_Color color,
                                   SDL_Texture *texture, int w, int h)
{
    FontCacheEntry *entry = &g_cache[g_cache_next];

    if (entry->texture != NULL) {
        SDL_DestroyTexture(entry->texture);
    }
    entry->text = text;
    entry->color = color;
    entry->texture = texture;
    entry->w = w;
    entry->h = h;
    g_cache_next = (g_cache_next + 1) % FONT_CACHE_CAP;
    return entry;
}

int font_init(SDL_Renderer *renderer)
{
    g_renderer = renderer;
    if (TTF_Init() != 0) {
        SDL_Log("TTF_Init failed: %s", TTF_GetError());
        return -1;
    }
    g_font = TTF_OpenFont(DSS_FONT_PATH, DSS_FONT_SIZE);
    if (g_font == NULL) {
        SDL_Log("TTF_OpenFont('%s') failed: %s", DSS_FONT_PATH, TTF_GetError());
        return -1;
    }
    return 0;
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
    TTF_Quit();
}

int font_draw(SDL_Renderer *renderer, const char *text, SDL_Color color,
              int x, int y)
{
    FontCacheEntry *entry = cache_lookup(text, color);
    SDL_Rect dst;

    if (entry == NULL) {
        SDL_Texture *texture = font_render(text, color, &dst.w, &dst.h);
        if (texture == NULL) {
            return -1;
        }
        entry = cache_store(text, color, texture, dst.w, dst.h);
    }
    dst.x = x;
    dst.y = y;
    dst.w = entry->w;
    dst.h = entry->h;
    return SDL_RenderCopy(renderer, entry->texture, NULL, &dst);
}

void font_measure(const char *text, SDL_Color color, int *out_w, int *out_h)
{
    FontCacheEntry *entry = cache_lookup(text, color);
    int w = 0;
    int h = 0;

    if (entry == NULL) {
        SDL_Texture *texture = font_render(text, color, &w, &h);
        if (texture == NULL) {
            if (out_w != NULL) {
                *out_w = 0;
            }
            if (out_h != NULL) {
                *out_h = 0;
            }
            return;
        }
        entry = cache_store(text, color, texture, w, h);
    }
    if (out_w != NULL) {
        *out_w = entry->w;
    }
    if (out_h != NULL) {
        *out_h = entry->h;
    }
}

int font_line_skip(void)
{
    return TTF_FontLineSkip(g_font);
}
