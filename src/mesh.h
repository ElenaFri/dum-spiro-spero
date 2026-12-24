/*
 * Dum Spiro Spero — mesh: the 3D model of the hand and arm (assets/models/,
 * made by tools/make_hand_model.py), seen from above, with its skin, lit like
 * the rest of the scene, from the top left.
 *
 * The model comes in two shapes, gripping the pen and open; whoever draws it
 * decides where each vertex goes and hands those places over.
 */
#ifndef DSS_MESH_H
#define DSS_MESH_H

#include <SDL2/SDL.h>

/* Where a vertex is: x, y on screen and z above the table, towards the eye;
 * all in pixels. */
typedef struct {
    float x;
    float y;
    float z;
} MeshPoint;

/* The model; zero-initialise, then release. */
typedef struct {
    int vertices;
    int corners; /* A vertex with its place in the skin picture. */
    int triangles;

    /* Per vertex, 3 values in centimetres from the ball of the pen: right,
     * down the screen, up. */
    float *grip;
    float *open; /* What the open hand adds. */
    /* Per vertex. */
    float *sky;   /* The share of the surrounding light reaching it. */
    float *gloss;

    Uint16 *corner;   /* The vertex of each corner. */
    float  *uv;       /* 2 per corner, in texels. */
    Uint16 *triangle; /* 3 corners each. */

    Uint32 *skin; /* ARGB. */
    int     skin_w;
    int     skin_h;
} Mesh;

/* What was drawn, and the buffers to draw it; zero-initialise, then
 * release. */
typedef struct {
    int     w;
    int     h;
    Uint32 *argb;
    float  *height; /* Of the surface seen at each pixel. */

    float  *depth; /* Work: of 2 x 2 samples per pixel... */
    Uint16 *face;  /* ...and the triangle seen there. */
    float  *normal;
    size_t  capacity; /* In pixels. */
    int     normals;  /* In vertices. */
} MeshImage;

/* Returns 0, or -1 (logged) with `mesh` left empty. */
int  mesh_load(Mesh *mesh, const char *model_path, const char *skin_path);
void mesh_release(Mesh *mesh);

/* Draws the model, its vertices at `points`, into image->argb, w x h; `cm` is
 * pixels per centimetre. Only the triangles marked in `wanted` are drawn (all
 * if it is NULL), lit as parts of the whole. Returns 0, or -1 out of memory. */
int mesh_draw(MeshImage *image, const Mesh *mesh, const MeshPoint *points,
              int w, int h, float cm, const Uint8 *wanted);

/* The soft shadow it casts on the table, into image->argb, w x h pixels each
 * `step` screen pixels wide. Returns 0, or -1 out of memory. */
int mesh_shadow(MeshImage *image, const Mesh *mesh, const MeshPoint *points,
                int w, int h, int step, float cm);

/* Where a point at height z casts its shadow, relative to where it is seen. */
SDL_FPoint mesh_cast(float z);

void mesh_image_release(MeshImage *image);

#endif /* DSS_MESH_H */
