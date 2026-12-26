/*
 * Application integration tests: drive the App with synthetic SDL events
 * (headless renderer) — layout invariants, Dessiner/Arr\u00eater workflow,
 * parameter sync, quit paths, and a full frame render.
 */
#include "test_util.h"
#include "../src/app.h"
#include "../src/font.h"

static void click(App *app, const SDL_Rect *rect)
{
    SDL_Event e;

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = rect->x + rect->w / 2;
    e.button.y = rect->y + rect->h / 2;
    app_handle_event(app, &e);
}

static void press(App *app, SDL_Rect arrow);
static void send_key(App *app, SDL_Keycode key);
static void send_text(App *app, const char *text);

/* Drags the number of a dial by dy pixels (negative: up, increases). */
static void drag(App *app, const UiDial *dial, int dy)
{
    SDL_Event e;
    int x = dial->rect.x + dial->rect.w - 40;
    int y = dial->rect.y + dial->rect.h / 2;

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    app_handle_event(app, &e);

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEMOTION;
    e.motion.x = x;
    e.motion.y = y + dy;
    app_handle_event(app, &e);

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONUP;
    e.button.x = x;
    e.button.y = y + dy;
    app_handle_event(app, &e);
}

static void test_layout_invariants(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app, 800, 600);

    /* Top to bottom: ring, wheel, pen, mode, wheels, speed, then the buttons. */
    CHECK(app.dial_R.rect.x == PANEL_PAD);
    CHECK(app.dial_R.rect.w == PANEL_W - 2 * PANEL_PAD);
    CHECK(app.dial_R.rect.y + app.dial_R.rect.h < app.dial_r.rect.y);
    CHECK(app.dial_r.rect.y + app.dial_r.rect.h < app.dial_d.rect.y);
    CHECK(app.dial_d.rect.y + app.dial_d.rect.h < app.button_mode.rect.y);
    CHECK(app.button_mode.rect.y + app.button_mode.rect.h <
          app.button_wheels.rect.y);
    CHECK(app.button_wheels.rect.y + app.button_wheels.rect.h <
          app.slider_speed.rect.y);
    CHECK(app.slider_speed.rect.y + app.slider_speed.rect.h <
          app.button_draw.rect.y);
    CHECK(app.button_draw.rect.y + app.button_draw.rect.h <= 600);

    /* Buttons sit side by side under the sliders, non-overlapping. */
    CHECK(app.button_draw.rect.y == BUTTONS_Y);
    CHECK(app.button_stop.rect.x ==
          app.button_draw.rect.x + app.button_draw.rect.w + 10);
    CHECK(app.button_draw.rect.x + app.button_draw.rect.w <=
          app.button_stop.rect.x);


    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

/* The panel is translucent: the table's grain shows through it. */
static void test_wood_shows_through_the_panel(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    Uint32 pixel = 0;
    Uint32 first = 0;
    int differing = 0;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_frame(&app);

    for (int y = 40; y < 500; y += 7) { /* the panel's left margin */
        SDL_Rect one = {6, y, 1, 1};

        CHECK(SDL_RenderReadPixels(renderer, &one, SDL_PIXELFORMAT_ARGB8888,
                                   &pixel, sizeof(pixel)) == 0);
        if (y == 40) {
            first = pixel;
        }
        differing += pixel != first;
        /* Still a dark brown, whatever lies under it. */
        CHECK(((pixel >> 16) & 0xff) < 100);
        CHECK(((pixel >> 16) & 0xff) >= (pixel & 0xff));
    }
    CHECK_F(differing > 20, "%d", differing);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

/* Phones and tablets, both ways up, and a desktop window: everything stays on
 * screen, nothing overlaps, and there is room left to draw. */
static void test_layout_fits_every_screen(void)
{
    static const struct {
        int w;
        int h;
        AppLayout layout;
    } screens[] = {
        {1280, 720, APP_LAYOUT_WIDE},  {768, 1024, APP_LAYOUT_WIDE},
        {390, 740, APP_LAYOUT_BOTTOM}, {360, 560, APP_LAYOUT_BOTTOM},
        {320, 568, APP_LAYOUT_BOTTOM}, {844, 390, APP_LAYOUT_SIDE},
        {667, 320, APP_LAYOUT_SIDE},   {568, 320, APP_LAYOUT_SIDE},
        {740, 280, APP_LAYOUT_SIDE}, /* sideways, under the browser bars */
    };
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);

    for (size_t i = 0; i < SDL_arraysize(screens); i++) {
        int w = screens[i].w;
        int h = screens[i].h;
        SDL_Rect screen = {0, 0, w, h};
        SDL_Rect widgets[8];
        SDL_Rect both;
        int wrong = 0;

        app_layout(&app, w, h);
        CHECK_F(app.layout == screens[i].layout, "%dx%d", w, h);
        widgets[0] = app.dial_R.rect;
        widgets[1] = app.dial_r.rect;
        widgets[2] = app.dial_d.rect;
        widgets[3] = app.button_mode.rect;
        widgets[4] = app.button_wheels.rect;
        widgets[5] = app.slider_speed.rect;
        widgets[6] = app.button_draw.rect;
        widgets[7] = app.button_stop.rect;
        for (int a = 0; a < 8; a++) {
            SDL_Rect inside;

            if (SDL_RectEmpty(&widgets[a])) {
                continue; /* the wheels switch is dropped on tight screens */
            }
            SDL_IntersectRect(&widgets[a], &app.panel, &inside);
            wrong += !SDL_RectEquals(&inside, &widgets[a]); /* in the panel */
            wrong += widgets[a].w < 90 || widgets[a].h < 36; /* big enough */
            for (int b = a + 1; b < 8; b++) {
                wrong += SDL_IntersectRect(&widgets[a], &widgets[b], &both);
            }
        }
        wrong += SDL_IntersectRect(&app.panel, &app.canvas, &both);
        SDL_IntersectRect(&app.panel, &screen, &both);
        wrong += !SDL_RectEquals(&both, &app.panel); /* panel on screen */
        wrong += app.canvas.w < 200 || app.canvas.h < 200;
        CHECK_F(wrong == 0, "%dx%d: %d", w, h, wrong);
    }

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

/* On a phone: tapping the neighbours steps, and touching a number does not open a typing
 * field that no keyboard would serve. */
static void test_touch_on_a_phone(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Event e;
    SDL_Rect number;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app, 390, 740);
    CHECK(app.dial_R.compact == 1);

    press(&app, ui_dial_up_rect(&app.dial_r));
    CHECK_F(app.dial_r.value == 61, "r=%d", app.dial_r.value);
    press(&app, ui_dial_down_rect(&app.dial_d));
    CHECK_F(app.dial_d.value == 66, "d=%d", app.dial_d.value);

    number = app.dial_R.rect;
    number.y += number.h / 2 + 10;
    number.h = 2;
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.which = SDL_TOUCH_MOUSEID;
    e.button.x = number.x + number.w / 2;
    e.button.y = number.y;
    app_handle_event(&app, &e);
    e.type = SDL_MOUSEBUTTONUP;
    app_handle_event(&app, &e);
    CHECK(app.dial_R.editing == 0);
    CHECK(app.dial_R.value == 100);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

static void test_draw_stop_workflow(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app, 800, 600);

    /* Initially idle: no trace, the toggle button is disabled. */
    CHECK(app.spiro.running == 0);
    CHECK(app.button_stop.enabled == 0);

    /* Before any drawing it reads Arr\u00eater, not Reprendre. */
    app_frame(&app);
    CHECK(SDL_strcmp(app.button_stop.label, "Arr\u00eater") == 0);

    /* Clicking the toggle while idle does nothing. */
    click(&app, &app.button_stop.rect);
    CHECK(app.spiro.running == 0);

    /* Dessiner starts the trace. */
    click(&app, &app.button_draw.rect);
    CHECK(app.spiro.running == 1);
    CHECK(app.spiro.has_curve == 1);

    /* A frame updates the toggle state (Arr\u00eater, enabled). */
    app_frame(&app);
    CHECK(app.button_stop.enabled == 1);
    CHECK(SDL_strcmp(app.button_stop.label, "Arr\u00eater") == 0);

    /* The toggle freezes the trace and becomes Reprendre. */
    click(&app, &app.button_stop.rect);
    CHECK(app.spiro.running == 0);
    app_frame(&app);
    CHECK(SDL_strcmp(app.button_stop.label, "Reprendre") == 0);
    CHECK(app.button_stop.enabled == 1);

    /* And resumes it. */
    click(&app, &app.button_stop.rect);
    CHECK(app.spiro.running == 1);
    app_frame(&app);
    CHECK(SDL_strcmp(app.button_stop.label, "Arr\u00eater") == 0);

    /* Completing the trace disables the toggle. */
    spiro_update(&app.spiro, 1e6);
    CHECK(app.spiro.running == 0);
    app_frame(&app);
    CHECK(app.button_stop.enabled == 0);

    /* Dessiner restarts from scratch with the current parameters. */
    app.dial_R.value = 150;
    click(&app, &app.button_draw.rect); /* also syncs params */
    CHECK(app.spiro.running == 1);
    CHECK(app.spiro.R == 150.0);
    CHECK(app.spiro.active_R == 150.0);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

/* "Dessiner": the hand first fetches the pen, then the line grows. */
static void test_line_waits_for_the_hand(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    int frames = 0;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_frame(&app);
    click(&app, &app.button_draw.rect);
    while (app.spiro.t <= 0.0 && frames < 100) {
        app.last_frame_ticks = SDL_GetTicks() - 100; /* a tenth of a second */
        app_frame(&app);
        frames++;
    }
    CHECK_F(frames >= 10 && frames <= 13, "%d", frames);
    CHECK(scene_pen_ready(&app.scene));

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

static void test_quit_paths(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Event e;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);

    /* ESC quits. */
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_KEYDOWN;
    e.key.keysym.sym = SDLK_ESCAPE;
    app_handle_event(&app, &e);
    CHECK(app.running == SDL_FALSE);

    /* SDL_QUIT quits. */
    app_init(&app, window, renderer);
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_QUIT;
    app_handle_event(&app, &e);
    CHECK(app.running == SDL_FALSE);

    /* A frame does not quit a running app... */
    app_init(&app, window, renderer);
    app_frame(&app);
    CHECK(app.running == SDL_TRUE);

    /* ...unless the auto-quit delay (DSS_AUTOQUIT_MS) has elapsed. */
    SDL_setenv("DSS_AUTOQUIT_MS", "1", 1);
    app_init(&app, window, renderer);
    SDL_Delay(5);
    app_frame(&app);
    CHECK(app.running == SDL_FALSE);
    SDL_setenv("DSS_AUTOQUIT_MS", "", 1);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

static void test_wheel_fits_inside_ring(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app, 800, 600);

    /* The wheel stops just short of the ring. */
    drag(&app, &app.dial_r, -500);
    CHECK_F(app.dial_r.value == 99, "r=%d", app.dial_r.value);

    /* The ring cannot shrink below the wheel. */
    drag(&app, &app.dial_R, 500);
    CHECK_F(app.dial_R.value == 100, "R=%d", app.dial_R.value);

    /* The pen stays off the centre and inside the wheel: 10 to 99 % of its
     * radius. */
    drag(&app, &app.dial_d, 500);
    CHECK_F(app.dial_d.value == 10, "d=%d", app.dial_d.value);
    drag(&app, &app.dial_d, 0);
    send_text(&app, "3");
    send_key(&app, SDLK_RETURN);
    CHECK_F(app.dial_d.value == 10, "d=%d", app.dial_d.value);
    drag(&app, &app.dial_d, -500);
    CHECK_F(app.dial_d.value == 99, "d=%d", app.dial_d.value);

    /* It keeps its relative position when the wheel shrinks. */
    drag(&app, &app.dial_r, 500);
    CHECK(app.dial_r.value == 5);
    CHECK(app.dial_d.value == 99);
    CHECK_F(fabs(app.spiro.d - 4.95) < 1e-9, "d=%f", app.spiro.d);

    /* The displayed ranges follow the constraints. */
    CHECK(app.dial_R.min == 20);
    CHECK(app.dial_R.max == 200);
    CHECK(app.dial_r.min == 5);
    CHECK(app.dial_r.max == 99);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

static void test_wheel_inside_outside_modes(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app, 800, 600);

    /* Outside mode: the wheel may exceed the ring (no constraint). */
    click(&app, &app.button_mode.rect);
    CHECK(app.wheel_outside == 1);
    CHECK(app.button_mode.on == 1);
    app_frame(&app);
    CHECK(SDL_strcmp(app.button_mode.label,
                    "Roule \u00e0 l'ext\u00e9rieur") == 0);

    /* A wheel larger than the ring is legitimate outside. */
    app.dial_R.value = 50;
    drag(&app, &app.dial_r, -500);
    CHECK_F(app.dial_r.value == 100, "r=%d", app.dial_r.value);
    CHECK(app.dial_r.wheel_outside == 1);

    /* Dessiner with outside mode creates an epitrochoid trace. */
    click(&app, &app.button_draw.rect);
    CHECK(app.spiro.running == 1);
    CHECK(app.spiro.outer == 1);
    CHECK(app.spiro.active_outer == 1);
    app_frame(&app);

    /* While drawing, the mode button is disabled and ignores clicks. */
    app_frame(&app);
    CHECK(app.button_mode.enabled == 0);
    click(&app, &app.button_mode.rect);
    CHECK(app.wheel_outside == 1);

    /* Stopping the trace re-enables the mode button. */
    click(&app, &app.button_stop.rect);
    app_frame(&app);
    CHECK(app.button_mode.enabled == 1);

    /* Back inside: the wheel-in-ring constraint is re-applied. */
    click(&app, &app.button_mode.rect);
    CHECK(app.wheel_outside == 0);
    CHECK_F(app.dial_r.value == 49, "r=%d", app.dial_r.value);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

static void test_speed_slider_is_live(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Event e;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app, 800, 600);

    CHECK_F(app.slider_speed.value == 3.0, "defaut=%f", app.slider_speed.value);

    /* Untouched slider: the trace gets its adaptive speed (6*pi / 10 s),
     * rounded to the slider's 0.5 steps and shown as such. */
    click(&app, &app.button_draw.rect);
    CHECK(app.spiro.running == 1);
    CHECK_F(app.spiro.speed == 2.0, "speed=%f", app.spiro.speed);
    CHECK(app.slider_speed.value == 2.0);

    /* Moving the speed slider applies immediately to the running trace. */
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = app.slider_speed.rect.x + app.slider_speed.rect.w - 1;
    e.button.y = app.slider_speed.rect.y + app.slider_speed.rect.h - 10;
    app_handle_event(&app, &e);
    CHECK_F(app.slider_speed.value == 30.0, "slider=%f", app.slider_speed.value);
    CHECK_F(app.spiro.speed == 30.0, "speed=%f", app.spiro.speed);

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONUP;
    app_handle_event(&app, &e);

    /* Once chosen, the speed survives the next Dessiner. */
    click(&app, &app.button_draw.rect);
    CHECK_F(app.spiro.speed == 30.0, "speed=%f", app.spiro.speed);
    CHECK(app.slider_speed.value == 30.0);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

static void send_key(App *app, SDL_Keycode key)
{
    SDL_Event e;

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_KEYDOWN;
    e.key.keysym.sym = key;
    app_handle_event(app, &e);
}

static void send_text(App *app, const char *text)
{
    SDL_Event e;

    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_TEXTINPUT;
    SDL_strlcpy(e.text.text, text, sizeof(e.text.text));
    app_handle_event(app, &e);
}

static void test_typing_a_value(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app, 800, 600);

    /* A click without movement opens the field; Enter validates. */
    drag(&app, &app.dial_R, 0);
    CHECK(app.dial_R.editing == 1);
    CHECK(app.dial_R.value == 100);
    send_text(&app, "1");
    send_text(&app, "5");
    send_text(&app, "x0"); /* letters are ignored */
    app_frame(&app);
    send_key(&app, SDLK_RETURN);
    CHECK(app.dial_R.editing == 0);
    CHECK_F(app.dial_R.value == 150, "R=%d", app.dial_R.value);
    CHECK(app.dial_r.ring_teeth == 150);

    /* A digit that would exceed the maximum is refused. */
    drag(&app, &app.dial_R, 0);
    send_text(&app, "999");
    CHECK(SDL_strcmp(app.dial_R.typed, "99") == 0);
    send_key(&app, SDLK_BACKSPACE);
    send_key(&app, SDLK_BACKSPACE);
    send_text(&app, "1"); /* below the minimum: raised on validation */
    send_key(&app, SDLK_KP_ENTER);
    CHECK_F(app.dial_R.value == app.dial_R.min, "R=%d", app.dial_R.value);

    /* Escape cancels the typing without quitting. */
    drag(&app, &app.dial_d, 0);
    send_text(&app, "12");
    send_key(&app, SDLK_ESCAPE);
    CHECK(app.dial_d.editing == 0);
    CHECK(app.dial_d.value == 67);
    CHECK(app.running == SDL_TRUE);

    /* Validating an empty field changes nothing. */
    drag(&app, &app.dial_d, 0);
    send_key(&app, SDLK_RETURN);
    CHECK(app.dial_d.value == 67);

    /* A click elsewhere validates, before that click takes effect. */
    drag(&app, &app.dial_d, 0);
    send_text(&app, "25");
    click(&app, &app.button_draw.rect);
    CHECK(app.dial_d.editing == 0);
    CHECK(app.dial_d.value == 25);
    CHECK_F(app.spiro.active_d == 60 * 25 / 100.0, "d=%f", app.spiro.active_d);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

/* Taps one of a dial's step areas (up or down). */
static void press(App *app, SDL_Rect arrow)
{
    SDL_Event e;

    click(app, &arrow);
    SDL_memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEBUTTONUP;
    e.button.x = arrow.x + arrow.w / 2;
    e.button.y = arrow.y + arrow.h / 2;
    app_handle_event(app, &e);
}

/* Every circle/wheel pair, in both modes: the displayed ranges are the exact
 * ones, and the steps stop there without moving the other size. */
static void test_ranges_for_every_pair(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Event idle;
    int wrong = 0;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app, 800, 600);
    SDL_memset(&idle, 0, sizeof(idle));
    idle.type = SDL_MOUSEMOTION;

    for (int outside = 0; outside <= 1; outside++) {
        for (int ring = 20; ring <= 200; ring++) {
            for (int wheel = 5; wheel <= 100; wheel++) {
                if (!outside && wheel >= ring) {
                    continue;
                }
                int ring_min = outside || wheel < 20 ? 20 : wheel + 1;
                int wheel_max = outside || ring > 100 ? 100 : ring - 1;

                app.wheel_outside = outside;
                app.dial_R.value = ring;
                app.dial_r.value = wheel;
                app_handle_event(&app, &idle);
                wrong += app.dial_R.min != ring_min || app.dial_R.max != 200;
                wrong += app.dial_r.min != 5 || app.dial_r.max != wheel_max;
                wrong += app.dial_R.value != ring || app.dial_r.value != wheel;

                /* One step beyond each end of each range. */
                app.dial_r.value = wheel_max;
                app_handle_event(&app, &idle);
                press(&app, ui_dial_up_rect(&app.dial_r));
                wrong += app.dial_r.value != wheel_max ||
                         app.dial_R.value != ring;
                app.dial_r.value = 5;
                app_handle_event(&app, &idle);
                press(&app, ui_dial_down_rect(&app.dial_r));
                wrong += app.dial_r.value != 5 || app.dial_R.value != ring;
                app.dial_r.value = wheel;
                app_handle_event(&app, &idle);
                app.dial_R.value = app.dial_R.min;
                app_handle_event(&app, &idle);
                int lowest = app.dial_R.value;
                press(&app, ui_dial_down_rect(&app.dial_R));
                wrong += app.dial_R.value != lowest ||
                         app.dial_r.value != wheel;
            }
        }
    }
    CHECK_F(wrong == 0, "%d", wrong);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

/* A number still being typed is applied before the other size changes. */
static void test_typing_then_changing_the_other_size(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app, 800, 600);

    /* Wheel typed, then circle step: the circle must respect the new wheel. */
    drag(&app, &app.dial_r, 0);
    send_text(&app, "99");
    press(&app, ui_dial_down_rect(&app.dial_R));
    CHECK_F(app.dial_r.value == 99, "r=%d", app.dial_r.value);
    CHECK_F(app.dial_R.value == 100, "R=%d", app.dial_R.value);

    /* Circle typed, then wheel step. */
    drag(&app, &app.dial_R, 0);
    send_text(&app, "150");
    press(&app, ui_dial_up_rect(&app.dial_r));
    CHECK_F(app.dial_R.value == 150, "R=%d", app.dial_R.value);
    CHECK_F(app.dial_r.value == 100, "r=%d", app.dial_r.value);

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

static void test_settings_locked_while_drawing(void)
{
    App app;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;

    if (dss_test_setup(&window, &renderer) != 0) {
        dss_test_failures++;
        return;
    }
    CHECK(font_init(renderer) == 0);
    app_init(&app, window, renderer);
    app_layout(&app, 800, 600);

    /* No frame needed: the lock applies as soon as the trace starts. */
    click(&app, &app.button_draw.rect);
    drag(&app, &app.dial_R, -10);
    drag(&app, &app.dial_r, -10);
    drag(&app, &app.dial_d, -10);
    click(&app, &app.button_mode.rect);
    CHECK(app.dial_R.value == 100);
    CHECK(app.dial_r.value == 60);
    CHECK(app.dial_d.value == 67);
    CHECK(app.wheel_outside == 0);
    app_frame(&app);

    /* Paused: everything is adjustable again. */
    click(&app, &app.button_stop.rect);
    drag(&app, &app.dial_R, -10);
    CHECK_F(app.dial_R.value == 110, "R=%d", app.dial_R.value);
    CHECK(app.spiro.active_R == 100.0); /* the paused trace is unchanged */

    app_dispose(&app);
    font_shutdown();
    dss_test_teardown(window, renderer);
}

int main(void)
{
    test_layout_invariants();
    test_wood_shows_through_the_panel();
    test_layout_fits_every_screen();
    test_touch_on_a_phone();
    test_draw_stop_workflow();
    test_line_waits_for_the_hand();
    test_wheel_fits_inside_ring();
    test_wheel_inside_outside_modes();
    test_speed_slider_is_live();
    test_settings_locked_while_drawing();
    test_typing_a_value();
    test_ranges_for_every_pair();
    test_typing_then_changing_the_other_size();
    test_quit_paths();
    return dss_test_result("test_app");
}
