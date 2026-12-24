/*
 * Mesh tests: outlines, lighting from the top left, which surface is in front,
 * the shadow, and loading the model of the hand.
 */
#include <stdio.h>

#include "test_util.h"
#include "../src/mesh.h"

#define SIZE 100
#define CM 10.0f

#ifndef DSS_ASSET_DIR
#define DSS_ASSET_DIR "assets"
#endif

/* Two texels of skin: a warm one and a greenish one. */
static Uint32 SKIN[4] = {0xffc89678u, 0xff60b478u, 0xffc89678u, 0xff60b478u};
static float SKY[8] = {1, 1, 1, 1, 1, 1, 1, 1};
static float GLOSS[8];
static Uint16 CORNER[8] = {0, 1, 2, 3, 4, 5, 6, 7};
/* Vertices 0 to 3 are warm, 4 to 7 greenish. */
static float UV[16] = {0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
                       1.5f, 0.5f, 1.5f, 0.5f, 1.5f, 0.5f, 1.5f, 0.5f};

static Mesh mesh_of(int vertices, Uint16 *triangle, int triangles)
{
    Mesh mesh;

    SDL_zero(mesh);
    mesh.vertices = vertices;
    mesh.corners = vertices;
    mesh.triangles = triangles;
    mesh.sky = SKY;
    mesh.gloss = GLOSS;
    mesh.corner = CORNER;
    mesh.uv = UV;
    mesh.triangle = triangle;
    mesh.skin = SKIN;
    mesh.skin_w = 2;
    mesh.skin_h = 2;
    return mesh;
}

static int alpha_at(const MeshImage *image, int x, int y)
{
    return (int)(image->argb[y * image->w + x] >> 24);
}

static int red_at(const MeshImage *image, int x, int y)
{
    return (int)((image->argb[y * image->w + x] >> 16) & 0xff);
}

static int green_at(const MeshImage *image, int x, int y)
{
    return (int)((image->argb[y * image->w + x] >> 8) & 0xff);
}

static void test_a_pyramid_is_lit_from_the_top_left(void)
{
    static const MeshPoint points[5] = {{10.5f, 10.0f, 0.0f},
                                        {90.0f, 10.0f, 0.0f},
                                        {90.0f, 90.0f, 0.0f},
                                        {10.5f, 90.0f, 0.0f},
                                        {50.0f, 50.0f, 40.0f}};
    static Uint16 faces[12] = {0, 1, 4, 1, 2, 4, 2, 3, 4, 3, 0, 4};
    Mesh mesh = mesh_of(5, faces, 4);
    MeshImage image;

    SDL_zero(image);
    CHECK(mesh_draw(&image, &mesh, points, SIZE, SIZE, CM, NULL) == 0);
    CHECK(alpha_at(&image, 50, 50) == 255 && alpha_at(&image, 4, 50) == 0);
    CHECK_F(alpha_at(&image, 10, 50) > 90 && alpha_at(&image, 10, 50) < 170,
            "a half covered pixel: %d", alpha_at(&image, 10, 50));
    CHECK_F(red_at(&image, 50, 25) > red_at(&image, 50, 75) + 10, "%d %d",
            red_at(&image, 50, 25), red_at(&image, 50, 75));
    CHECK(image.height[50 * SIZE + 50] > 35.0f);
    CHECK(image.height[15 * SIZE + 50] < 10.0f);
    mesh_image_release(&image);
    CHECK(image.argb == NULL);
}

static void test_the_higher_surface_is_in_front(void)
{
    /* The greenish square is above, and listed first. */
    static const MeshPoint points[8] = {
        {10.0f, 10.0f, 5.0f},  {70.0f, 10.0f, 5.0f},  {70.0f, 70.0f, 5.0f},
        {10.0f, 70.0f, 5.0f},  {40.0f, 40.0f, 40.0f}, {90.0f, 40.0f, 40.0f},
        {90.0f, 90.0f, 40.0f}, {40.0f, 90.0f, 40.0f}};
    static Uint16 faces[12] = {4, 5, 6, 4, 6, 7, 0, 1, 2, 0, 2, 3};
    Mesh mesh = mesh_of(8, faces, 4);
    MeshImage image;

    SDL_zero(image);
    CHECK(mesh_draw(&image, &mesh, points, SIZE, SIZE, CM, NULL) == 0);
    CHECK(red_at(&image, 20, 20) > green_at(&image, 20, 20));
    CHECK(green_at(&image, 55, 55) > red_at(&image, 55, 55));
    CHECK(image.height[55 * SIZE + 55] == 40.0f);
    mesh_image_release(&image);
}

static void test_backs_are_not_seen(void)
{
    static const MeshPoint points[3] = {
        {10.0f, 10.0f, 0.0f}, {50.0f, 90.0f, 0.0f}, {90.0f, 10.0f, 0.0f}};
    static Uint16 face[3] = {0, 1, 2};
    Mesh mesh = mesh_of(3, face, 1);
    MeshImage image;

    SDL_zero(image);
    CHECK(mesh_draw(&image, &mesh, points, SIZE, SIZE, CM, NULL) == 0);
    CHECK(alpha_at(&image, 50, 30) == 0);
    /* They still hide the light. */
    CHECK(mesh_shadow(&image, &mesh, points, SIZE, SIZE, 1, CM) == 0);
    CHECK(alpha_at(&image, 50, 30) > 60);
    mesh_image_release(&image);
}

/* Only the triangles asked for are drawn. */
static void test_a_part_of_the_model(void)
{
    static const MeshPoint points[6] = {
        {10.0f, 10.0f, 0.0f}, {40.0f, 10.0f, 0.0f}, {10.0f, 40.0f, 0.0f},
        {60.0f, 60.0f, 0.0f}, {90.0f, 60.0f, 0.0f}, {60.0f, 90.0f, 0.0f}};
    static Uint16 faces[6] = {0, 1, 2, 3, 4, 5};
    static const Uint8 second[2] = {0, 1};
    Mesh mesh = mesh_of(6, faces, 2);
    MeshImage image;

    SDL_zero(image);
    CHECK(mesh_draw(&image, &mesh, points, SIZE, SIZE, CM, second) == 0);
    CHECK(alpha_at(&image, 20, 20) == 0 && alpha_at(&image, 70, 70) == 255);
    mesh_image_release(&image);
}

static void test_shadow_falls_down_and_right(void)
{
    static const MeshPoint points[4] = {{20.0f, 20.0f, 40.0f},
                                        {40.0f, 20.0f, 40.0f},
                                        {40.0f, 40.0f, 40.0f},
                                        {20.0f, 40.0f, 40.0f}};
    static Uint16 faces[6] = {0, 1, 2, 0, 2, 3};
    Mesh mesh = mesh_of(4, faces, 2);
    MeshImage image;
    SDL_FPoint off = mesh_cast(40.0f);

    SDL_zero(image);
    CHECK(off.x > 0.0f && off.y > off.x);
    CHECK(mesh_shadow(&image, &mesh, points, SIZE, SIZE, 1, CM) == 0);
    CHECK_F(alpha_at(&image, (int)(30.0f + off.x), (int)(30.0f + off.y)) > 60,
            "%d",
            alpha_at(&image, (int)(30.0f + off.x), (int)(30.0f + off.y)));
    CHECK(alpha_at(&image, 8, 8) == 0);
    mesh_image_release(&image);
}

static void test_nothing_to_draw(void)
{
    static const MeshPoint point = {0.0f, 0.0f, 0.0f};
    Mesh empty;
    MeshImage image;

    SDL_zero(empty);
    SDL_zero(image);
    CHECK(mesh_draw(&image, &empty, &point, SIZE, SIZE, CM, NULL) == -1);
    CHECK(mesh_draw(&image, &empty, &point, 0, SIZE, CM, NULL) == -1);
    CHECK(mesh_shadow(&image, &empty, &point, 0, SIZE, 1, CM) == -1);
    mesh_image_release(&image);
}

static int load_bytes(const Uint8 *bytes, size_t size)
{
    static const char *path = "test_mesh_bad.bin";
    SDL_RWops *file = SDL_RWFromFile(path, "wb");
    Mesh mesh;
    int result;

    CHECK(file != NULL);
    if (file == NULL) {
        return 0;
    }
    SDL_RWwrite(file, bytes, 1, size);
    SDL_RWclose(file);
    SDL_zero(mesh);
    result = mesh_load(&mesh, path, DSS_ASSET_DIR "/models/hand_skin.jpg");
    CHECK(mesh.triangles == 0 && mesh.grip == NULL);
    remove(path);
    return result;
}

static void test_loading(void)
{
    /* One vertex, one corner, one triangle, pointing at a second corner. */
    Uint8 bytes[12 + 14 + 6 + 6] = {'D', 'S', 'S', 'H', 2, 0, 1, 0, 1, 0, 1};
    Mesh mesh;
    int inside = 1;

    CHECK(load_bytes((const Uint8 *)"not a model", 11) == -1);
    CHECK(load_bytes(bytes, sizeof(bytes) - 1) == -1);
    bytes[12 + 14 + 6] = 1;
    CHECK(load_bytes(bytes, sizeof(bytes)) == -1);
    bytes[12 + 14 + 6] = 0;
    bytes[4] = 1; /* an older file */
    CHECK(load_bytes(bytes, sizeof(bytes)) == -1);

    SDL_zero(mesh);
    CHECK(mesh_load(&mesh, "no such file", "nor this one") == -1);
    CHECK(mesh_load(&mesh, DSS_ASSET_DIR "/models/hand.bin",
                    "no such file") == -1);
    CHECK(mesh.grip == NULL);

    CHECK(mesh_load(&mesh, DSS_ASSET_DIR "/models/hand.bin",
                    DSS_ASSET_DIR "/models/hand_skin.jpg") == 0);
    CHECK(mesh.triangles > 10000 && mesh.skin_w > 1000);
    for (int i = 0; i < mesh.corners; i++) {
        inside &= mesh.uv[2 * i] >= 0.0f &&
                  mesh.uv[2 * i] <= (float)mesh.skin_w &&
                  mesh.uv[2 * i + 1] >= 0.0f &&
                  mesh.uv[2 * i + 1] <= (float)mesh.skin_h;
    }
    CHECK(inside);
    mesh_release(&mesh);
    CHECK(mesh.skin == NULL);
}

int main(void)
{
    test_a_pyramid_is_lit_from_the_top_left();
    test_the_higher_surface_is_in_front();
    test_backs_are_not_seen();
    test_a_part_of_the_model();
    test_shadow_falls_down_and_right();
    test_nothing_to_draw();
    test_loading();
    return dss_test_result("test_mesh");
}
