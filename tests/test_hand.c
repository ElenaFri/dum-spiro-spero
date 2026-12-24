/*
 * Hand tests: the order of the movements, whoever holds the pen, where the
 * pose lies at each end of them, and the hand as it appears on screen.
 */
#include <math.h>

#include "test_util.h"
#include "../src/hand.h"

#define W 800
#define H 600
#define CM 18.0f /* pixels per centimetre, as fine as the model gets */

static const SDL_Rect SHEET = {100, 90, 594, 420};
static const SDL_Rect TABLE = {0, 0, W, H};
static const HandPose REST = {{730.0f, 420.0f}, -84.0f, 0.0f, 0.0f, 0.0f};
static const SDL_FPoint END = {300.0f, 250.0f};

static Uint32 pixels[W * H];

static HandPose pose_of(Hand *hand)
{
    return hand_pose(hand, &REST, END, SHEET, TABLE);
}

static int near(float a, float b)
{
    return fabsf(a - b) < 0.5f;
}

static void test_a_whole_drawing(void)
{
    Hand hand;
    HandPose pose;

    SDL_zero(hand);
    hand_update(&hand, 0, 0.0, 5.0); /* nothing to draw */
    CHECK(hand.phase == HAND_AWAY && !hand_holds_pen(&hand));
    pose = pose_of(&hand);
    CHECK(pose.tip.x > (float)TABLE.w || pose.tip.y > (float)TABLE.h);

    hand_update(&hand, 1, 0.0, 0.1); /* comes, empty, fingers open */
    CHECK(hand.phase == HAND_FETCH && !hand_holds_pen(&hand));
    CHECK(pose_of(&hand).open == 1.0f);
    hand_update(&hand, 1, 0.0, 0.44); /* closes them on the pen */
    CHECK(pose_of(&hand).open < 0.05f);
    hand_update(&hand, 1, 0.0, 0.02); /* and takes it */
    CHECK(hand.phase == HAND_CARRY && hand_holds_pen(&hand));
    CHECK(!hand_ready(&hand));
    hand_update(&hand, 1, 0.0, 0.26);
    pose = pose_of(&hand);
    CHECK(pose.lift > 0.5f); /* in the air between the two */
    CHECK(pose.raise > 0.2f && pose.raise < 0.8f);
    hand_update(&hand, 1, 0.0, 1.0);
    CHECK(hand_ready(&hand));
    pose = pose_of(&hand);
    CHECK(near(pose.tip.x, END.x) && near(pose.tip.y, END.y));
    CHECK(pose.raise == 1.0f && pose.lift == 0.0f && pose.open == 0.0f);

    hand_update(&hand, 0, 9.0, 0.35); /* complete: puts it back */
    CHECK(hand.phase == HAND_PUT_DOWN && hand_holds_pen(&hand));
    hand_update(&hand, 0, 9.0, 0.3501);
    CHECK(hand.phase == HAND_LEAVE && !hand_holds_pen(&hand));
    pose = pose_of(&hand);
    CHECK(near(pose.tip.x, REST.tip.x) && near(pose.tip.y, REST.tip.y));
    hand_update(&hand, 0, 9.0, 0.3); /* lets go of it */
    CHECK(pose_of(&hand).open == 1.0f);
    hand_update(&hand, 0, 9.0, 5.0);
    CHECK(hand.phase == HAND_AWAY);
}

/* "Dessiner" again, before the hand has finished with the last drawing. */
static void test_a_new_drawing_at_any_time(void)
{
    Hand hand;
    HandPose before;
    HandPose after;

    /* While writing: straight from the line to the new start. */
    SDL_zero(hand);
    hand_update(&hand, 1, 0.0, 5.0);
    hand_update(&hand, 1, 4.0, 0.1);
    before = pose_of(&hand);
    hand_update(&hand, 1, 0.0, 0.001);
    CHECK(hand.phase == HAND_CARRY && hand.from_line);
    after = pose_of(&hand);
    CHECK(near(before.tip.x, after.tip.x) && near(before.tip.y, after.tip.y));

    /* While putting the pen back: it keeps it. */
    SDL_zero(hand);
    hand_update(&hand, 1, 0.0, 5.0);
    hand_update(&hand, 0, 9.0, 0.3);
    hand_update(&hand, 1, 0.0, 0.01);
    CHECK(hand.phase == HAND_CARRY && hand_holds_pen(&hand));

    /* While leaving: it turns back from where it is. */
    SDL_zero(hand);
    hand_update(&hand, 1, 0.0, 5.0);
    hand_update(&hand, 0, 9.0, 0.9);
    CHECK(hand.phase == HAND_LEAVE);
    before = pose_of(&hand);
    hand_update(&hand, 1, 0.0, 0.0001);
    CHECK(hand.phase == HAND_FETCH);
    after = pose_of(&hand);
    CHECK(near(before.tip.x, after.tip.x) && near(before.tip.y, after.tip.y));
}

/* Draws the hand on white, round a plain blue pen, and reads it back. */
static void render(Hand *hand, SDL_Renderer *renderer, const HandPose *pose,
                   float cm)
{
    float radians = pose->angle * 0.0174532925f;
    float seen = 14.3f * cm * hand_pen_foreshortening(pose->raise);

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderClear(renderer);
    hand_shape(hand, renderer, pose, pose, cm, 14.3f * cm, TABLE);
    hand_draw_shadow(hand, renderer);
    hand_draw(hand, renderer);
    SDL_SetRenderDrawColor(renderer, 0, 0, 255, 255);
    for (int i = -3; i <= 3; i++) {
        SDL_RenderDrawLineF(renderer, pose->tip.x + (float)i, pose->tip.y,
                            pose->tip.x + (float)i + seen * cosf(radians),
                            pose->tip.y + seen * sinf(radians));
    }
    hand_draw_front(hand, renderer);
    CHECK(SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888,
                               pixels, W * (int)sizeof(Uint32)) == 0);
}

static int is_skin(int x, int y)
{
    Uint32 p = pixels[y * W + x];
    int r = (int)((p >> 16) & 0xff);
    int g = (int)((p >> 8) & 0xff);
    int b = (int)(p & 0xff);

    return r > 60 && r > g + 15 && g >= b;
}

/* The point of the screen `x`, `y` centimetres from the ball of the pen. */
static int skin_at(const HandPose *pose, float x, float y)
{
    return is_skin((int)(pose->tip.x + x * CM), (int)(pose->tip.y + y * CM));
}

/* The point of the pen `d` centimetres from its ball, as seen. */
static Uint32 on_pen(const HandPose *pose, float d)
{
    float radians = pose->angle * 0.0174532925f;
    int x = (int)(pose->tip.x + d * CM * cosf(radians));
    int y = (int)(pose->tip.y + d * CM * sinf(radians));

    return pixels[y * W + x] & 0x00ffffffu;
}

static int count_skin(void)
{
    int count = 0;

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            count += is_skin(x, y);
        }
    }
    return count;
}

/* Skin along the bottom and right edges of the window: the arm goes on. */
static int skin_at_the_edges(void)
{
    int count = 0;

    for (int x = 0; x < W; x++) {
        count += is_skin(x, H - 1);
    }
    for (int y = 0; y < H; y++) {
        count += is_skin(W - 1, y);
    }
    return count;
}

/* How many pixels differ from those kept in `before`. */
static int changed(const Uint32 *before)
{
    int count = 0;

    for (int i = 0; i < W * H; i++) {
        count += pixels[i] != before[i];
    }
    return count;
}

static void test_the_hand_on_screen(SDL_Renderer *renderer)
{
    static Uint32 kept[W * H];
    Hand hand;
    HandPose pose;
    int still;
    int blue = 0;
    int covered = 0;

    SDL_zero(hand);
    pose = pose_of(&hand);
    render(&hand, renderer, &pose, CM);
    CHECK(count_skin() == 0); /* away */

    hand_update(&hand, 1, 0.0, 5.0);
    pose = pose_of(&hand);
    render(&hand, renderer, &pose, CM);
    CHECK(skin_at(&pose, 7.0f, 0.0f));   /* the back of the hand */
    CHECK(skin_at(&pose, 1.3f, -2.7f));  /* the thumb */
    CHECK(skin_at(&pose, 4.7f, -4.3f));  /* the forefinger */
    CHECK(!skin_at(&pose, -2.0f, 1.0f)); /* paper beside */
    CHECK(skin_at(&pose, 17.0f, 13.5f)); /* the forearm goes on */
    still = count_skin();
    CHECK_F(still > 12000, "%d", still);

    /* The pen passes under some fingers and over nothing further up. */
    for (float d = 1.0f; d < 6.0f; d += 0.25f) {
        covered += on_pen(&pose, d) != 0x0000ffu;
        blue += on_pen(&pose, d) == 0x0000ffu;
    }
    CHECK_F(covered >= 3 && blue >= 3, "%d under fingers, %d seen", covered,
            blue);
    CHECK(on_pen(&pose, 10.0f) == 0x0000ffu);

    /* Its shade falls on the skin, and the hand casts one on the table. */
    SDL_memcpy(kept, pixels, sizeof(kept));
    {
        int w = hand.shade.w;

        CHECK(w > 0);
        hand.shade.w = 0;
        render(&hand, renderer, &pose, CM);
        CHECK(changed(kept) > 50);
        hand.shade.w = w;
        w = hand.shadow.w;
        CHECK(w > 0);
        hand.shadow.w = 0;
        render(&hand, renderer, &pose, CM);
        CHECK(changed(kept) > 2000);
        hand.shadow.w = w;
    }

    /* On a large screen the pictures are coarser, the hand just as big. */
    render(&hand, renderer, &pose, 2.0f * CM);
    CHECK(hand.zoom == 2.0f);
    CHECK(skin_at(&pose, 14.0f, 0.0f)); /* twice as far from the ball */
    render(&hand, renderer, &pose, CM);
    CHECK(hand.zoom == 1.0f);

    /* Partly off the table, then wholly, is harmless. */
    {
        SDL_Rect corner = {0, 0, 280, 230};
        SDL_Rect nowhere = {0, 0, 0, 0};

        hand_shape(&hand, renderer, &pose, &pose, CM, 14.3f * CM, corner);
        hand_shape(&hand, renderer, &pose, &pose, CM, 14.3f * CM, nowhere);
        hand_draw(&hand, renderer);
    }

    hand_release(&hand);
    CHECK(hand.skin.texture == NULL && hand.model.grip == NULL);
    CHECK(hand.phase == HAND_AWAY);
}

/* Writing only moves and turns pictures: nothing is drawn anew, and the arm is
 * never cut short at the window's edge. */
static void test_the_hand_stays_in_one_piece(SDL_Renderer *renderer)
{
    Hand hand;
    HandPose pose;
    int drawn;
    int skin;

    SDL_zero(hand);
    hand_update(&hand, 1, 0.0, 5.0);
    pose = pose_of(&hand);
    render(&hand, renderer, &pose, CM);
    drawn = hand.drawn;
    skin = count_skin();
    CHECK(skin_at_the_edges() > 30);

    /* Paused: nothing changes. */
    for (int i = 0; i < 60; i++) {
        hand_update(&hand, 1, 1.0, 1.0 / 60.0);
        render(&hand, renderer, &pose, CM);
    }
    CHECK(hand.drawn == drawn && count_skin() == skin);

    /* Without a GPU the forearm keeps its angle (turning costs too much). */
    CHECK(hand.steady);
    CHECK(hand_pose(&hand, &REST, (SDL_FPoint){120.0f, 110.0f}, SHEET, TABLE)
              .angle == pose_of(&hand).angle);

    /* The pen goes up and left, the hand turning with it. */
    for (int i = 0; i < 20; i++) {
        SDL_FPoint end = {END.x - (float)i * 7.0f, END.y - (float)i * 4.0f};

        pose = hand_pose(&hand, &REST, end, SHEET, TABLE);
        pose.angle += (float)(i - 10);
        render(&hand, renderer, &pose, CM);
        CHECK(skin_at(&pose, 7.0f, 0.0f));
        CHECK_F(skin_at_the_edges() > 30, "step %d: %d", i,
                skin_at_the_edges());
    }
    CHECK(hand.drawn == drawn);
    hand_release(&hand);
}

/* The pictures are made before the hand is wanted, then once per step of its
 * fingers. */
static void test_the_fingers_close_in_a_few_steps(SDL_Renderer *renderer)
{
    Hand hand;
    HandPose pose;
    int frames = 0;

    SDL_zero(hand);
    pose = pose_of(&hand);
    render(&hand, renderer, &pose, CM);
    CHECK(hand.drawn == 0); /* the window may still be changing */
    render(&hand, renderer, &pose, CM);
    CHECK(hand.drawn == 1 && count_skin() == 0);

    while (hand.phase != HAND_WRITE && frames < 200) {
        hand_update(&hand, 1, 0.0, 1.0 / 60.0);
        pose = pose_of(&hand);
        render(&hand, renderer, &pose, CM);
        frames++;
    }
    CHECK_F(hand.drawn >= 3 && hand.drawn <= 9, "%d in %d frames", hand.drawn,
            frames);
    hand_release(&hand);
}

int main(void)
{
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;

    test_a_whole_drawing();
    test_a_new_drawing_at_any_time();
    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
    } else {
        test_the_hand_on_screen(renderer);
        test_the_hand_stays_in_one_piece(renderer);
        test_the_fingers_close_in_a_few_steps(renderer);
        dss_test_teardown(window, renderer);
    }
    return dss_test_result("test_hand");
}
