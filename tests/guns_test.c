/* Tries the rules of src/guns.c with made-up light guns and mice.  It needs neither a gun nor Windows:
 *
 *     gcc -Isrc tests/guns_test.c -o build/guns_test && build/guns_test
 */
#include "../src/guns.c"
#include <math.h>
#include <stdlib.h>

/* ---- made-up hardware ---- */
#define GUN1 "\\\\?\\HID#VID_2341&PID_8042&MI_02#8&1a2b3c4d&0&0000#{378de44c-56ef-11d1-bc8c-00a0c91405dd}"
#define GUN1_ELSEWHERE "\\\\?\\HID#VID_2341&PID_8042&MI_02#9&77777777&0&0000#{378de44c-56ef-11d1-bc8c-00a0c91405dd}"
#define GUN1_THIRD "\\\\?\\HID#VID_2341&PID_8042&MI_02#9&88888888&0&0000#{378de44c-56ef-11d1-bc8c-00a0c91405dd}"
#define GUN1_TWIN "\\\\?\\HID#VID_2341&PID_8042&MI_02#8&2b3c4d5e&0&0000#{378de44c-56ef-11d1-bc8c-00a0c91405dd}"
#define GUN1_KEYS "\\\\?\\HID#VID_2341&PID_8042&MI_03#9&77777777&1&0000#{378de44c-56ef-11d1-bc8c-00a0c91405dd}"
#define GUN2 "\\\\?\\HID#VID_2341&PID_8043&MI_02#8&5a6b7c8d&0&0000#{378de44c-56ef-11d1-bc8c-00a0c91405dd}"
#define MOUSE1 "\\\\?\\HID#VID_045E&PID_0040#7&11111111&0&0000#{378de44c-56ef-11d1-bc8c-00a0c91405dd}"
#define MOUSE2 "\\\\?\\HID#VID_046D&PID_C077&MI_01&Col01#7&22222222&0&0000#{378de44c-56ef-11d1-bc8c-00a0c91405dd}"
#define BLUETOOTH "\\\\?\\HID#{00001812-0000-1000-8000-00805f9b34fb}_Dev_VID&02046d_PID&b023_REV&0011_d8e2df4a1b2c#9&1c7c5a5&0&0000#{378de44c-56ef-11d1-bc8c-00a0c91405dd}"
static const void *id(int n) { return (const void *)(size_t)(0x10000 + n); }
static gun_rect screen = { 0, 0, 1920, 1080 }; static gun_view view; static gun_pointer pointer; static gun_player out[2];

static const char *part = ""; static int checks, wrong;
#define CHECK(yes) do { checks++; if (!(yes)) { wrong++; printf("  WRONG  %s, line %d: %s\n", part, __LINE__, #yes); } } while (0)
#define NEAR(a, b) CHECK(fabs((a) - (b)) < 0.51)

/* the game is started: nothing is known except what is in LuckyWild.ini */
static void start(void)
{
    memset(all, 0, sizeof all); memset(picked, 0, sizeof picked); memset(aim, 0, sizeof aim); memset(out, 0, sizeof out);
    count = 0; has[0] = has[1] = last = mouse = picking = -1; front = true; left_handed = unsaved = pointer_known = false; pointer_down = pointer_held = 0;
}
static void show(int aspect_w, int aspect_h)        /* the game fills a screen of this size, at 16:9 or 4:3 */
{
    bool wide = aspect_w == 16; double w = screen.h * aspect_w / aspect_h;
    view = (gun_view){ screen, { screen.x + (screen.w - w) / 2, screen.y, w, screen.h }, wide ? LW_WIDE : 0, true, wide ? -LW_WIDE : 0, LW_VIS_W - 1 + (wide ? LW_WIDE : 0), 48, 175 };
    pointer = (gun_pointer){ screen.x + screen.w / 2, screen.y + screen.h / 2, 0, true };
}
static void picture(void) { guns_read(&view, &pointer, out); }
static void at(int n, int x, int y) { guns_point(id(n), x, y, screen); }
/* a light gun that nobody has picked moves the Windows pointer */
static void at_pointer(int n, int x, int y) { at(n, x, y); pointer.x = screen.x + floor(x * screen.w / 65536); pointer.y = screen.y + floor(y * screen.h / 65536); }
static void pull(int n) { guns_press(id(n), GUN_TRIGGER, 0); guns_press(id(n), 0, GUN_TRIGGER); }
static void plugs(int n, const char *path, const char *name) { guns_plugged(id(n), path); guns_named(id(n), name); }
static void plug(int n, const char *path) { plugs(n, path, n == 1 ? "GUN4IR P1" : n == 2 ? "GUN4IR P2" : "Mouse"); }
static void two_guns(void) { start(); show(16, 9); plug(1, GUN1); plug(2, GUN2); guns_pick(); pull(1); pull(2); picture(); }
static gun_info info(int n) { gun_info g[DEVICES], none = { .player = -2 }; int k = guns_list(g, DEVICES); for (int i = 0; i < k; i++) if (!strcmp(g[i].name, all[known(id(n))].name)) return g[i]; return none; }

/* ---- what has to be right ---- */
static void corners(void)
{
    static const gun_rect screens[] = { { 0, 0, 1920, 1080 }, { 0, 0, 3840, 2160 }, { 0, 0, 1280, 720 }, { -1920, 200, 1920, 1080 } };
    for (int s = 0; s < 4; s++) for (int wide = 0; wide < 2; wide++) for (int own = 0; own < 2; own++) {
        part = own ? "corners, two guns of their own" : "corners, one gun through the Windows pointer"; screen = screens[s];
        two_guns(); show(wide ? 16 : 4, wide ? 9 : 3); if (!own) guns_forget();
        double left = wide ? -48 : 0, right = wide ? 335 : 287;
        struct { int x, y; double gx, gy; } t[] = { { 0, 0, left, 48 }, { 65535, 0, right, 48 }, { 65535, 65535, right, 175 }, { 32768, 32768, 144, 112 }, { 32768, 65535, 144, 175 }, { 0, 32768, left, 112 }, { 2000, 65535, left + (wide ? 11.7 : 0), 175 } };
        for (int i = 0; i < 7; i++) {
            at_pointer(2, t[i].x, t[i].y); if (own) at(1, 65535 - t[i].x, t[i].y);
            picture(); CHECK(out[LUCKY].aims && out[WILD].aims == own);
            int p = own ? WILD : LUCKY; NEAR(out[p].x, t[i].gx); NEAR(out[p].y, t[i].gy);
        }
        /* the edges of the 4:3 picture itself are an eighth of a 16:9 screen away from its edges */
        if (!wide) { at_pointer(2, 8192, 32768); picture(); NEAR(out[own].x, 0); at_pointer(2, 8192 + 49152 / 4, 32768); picture(); NEAR(out[own].x, 72); at_pointer(2, 57340, 32768); picture(); NEAR(out[own].x, 287); }
        if (own) { at(1, 20000, 30000); at(2, 50000, 40000); picture(); CHECK(out[LUCKY].x < 110 && out[WILD].x > 180 && out[LUCKY].y < out[WILD].y); }
    }
    screen = screens[0];
}

static void past_the_edge(void)
{
    for (int own = 0; own < 2; own++) {
        part = own ? "past the edge, two guns" : "past the edge, one gun"; two_guns(); if (!own) guns_forget();
        int p = own ? WILD : LUCKY;
        at_pointer(2, 40000, 30000); picture(); double x = out[p].x, y = out[p].y; CHECK(!out[p].trigger);
        at_pointer(2, 0, 65535); if (own) guns_press(id(2), GUN_TRIGGER, 0); else { guns_press(id(2), GUN_TRIGGER, 0); pointer.down = GUN_TRIGGER; }
        for (int i = 0; i < 5; i++) { picture(); CHECK(out[p].aims && out[p].x == x && out[p].y == y && out[p].trigger && !out[p].moved); }       /* it goes on firing */
        CHECK(info(2).past && !info(1).past);
        guns_press(id(2), 0, GUN_TRIGGER); pointer.down = 0; picture(); CHECK(!out[p].trigger && out[p].x == x);
        at_pointer(2, 10000, 30000); picture(); CHECK(out[p].x < x - 50 && !info(2).past);
        /* 32767 as the highest value becomes 65534.  And close to the corner, but on the screen, is a place like any other */
        at_pointer(2, 40000, 30000); picture(); at_pointer(2, 0, 65534); picture(); CHECK(out[p].x == x);
        at_pointer(2, 200, 65535); picture(); CHECK(out[p].x < -40); at_pointer(2, 0, 65000); picture(); CHECK(out[p].x < -40);
        at_pointer(2, 65535, 65535); picture(); CHECK(out[p].x > 330); at_pointer(2, 0, 0); picture(); CHECK(out[p].x < -40);
    }
    part = "past the edge, one gun, and a button of the mouse"; two_guns(); guns_forget(); plug(3, MOUSE1); at_pointer(1, 40000, 30000); picture(); double x = out[LUCKY].x; at_pointer(1, 0, 65535); picture(); guns_press(id(3), GUN_RIGHT, 0); pointer.down = GUN_RIGHT; picture(); CHECK(out[LUCKY].x == x && out[LUCKY].gas);
    guns_move(id(3), 5, 0); pointer.x = 5; picture(); CHECK(out[LUCKY].x < -40);       /* but if the mouse is moved, the pointer counts */
    part = "the first shot of all is past the edge"; start(); show(16, 9); plug(1, GUN1); plug(2, GUN2); guns_pick(); at(1, 0, 65535); pull(1); pull(2); picture();
    CHECK(!info(1).placed); CHECK(!out[WILD].aims); at(1, 32768, 32768); picture(); NEAR(out[LUCKY].x, 144);
    part = "an ordinary mouse may go into the corner"; start(); show(16, 9); plug(3, MOUSE1); guns_move(id(3), -5000, 5000); pointer.x = 0; pointer.y = 1079; picture(); CHECK(out[LUCKY].x < -40 && out[LUCKY].y == 175);
}

static void as_ever(void)
{
    part = "nobody has picked a gun"; start(); show(16, 9); plug(1, GUN1); plug(3, MOUSE1);
    pointer.x = 480; pointer.y = 540; picture(); NEAR(out[LUCKY].x, 48); NEAR(out[LUCKY].y, 112); CHECK(out[LUCKY].aims && !out[WILD].aims && !out[LUCKY].moved);
    pointer.x = 481; picture(); CHECK(out[LUCKY].moved); picture(); CHECK(!out[LUCKY].moved);
    guns_move(id(3), 300, 0); guns_press(id(3), GUN_TRIGGER, 0); picture(); NEAR(out[LUCKY].x, 48); CHECK(!out[LUCKY].trigger);      /* only the pointer and its buttons count */
    pointer.down = GUN_TRIGGER; picture(); CHECK(out[LUCKY].trigger && !out[LUCKY].gas && !out[LUCKY].start && !out[WILD].trigger);
    pointer.down = GUN_RIGHT; picture(); CHECK(out[LUCKY].gas && !out[LUCKY].trigger); pointer.down = GUN_MIDDLE; picture(); CHECK(out[LUCKY].start && !out[WILD].start);
    show(4, 3); pointer.down = GUN_TRIGGER; pointer.fires_anywhere = false; pointer.x = 100; picture(); CHECK(!out[LUCKY].trigger && out[LUCKY].x == 0);       /* in a window, beside the picture */
    pointer.x = 960; picture(); CHECK(out[LUCKY].trigger);
    part = "the window goes to another place, and the pointer with it"; picture(); view.window.x += 200; view.picture.x += 200; pointer.x += 200; picture(); CHECK(!out[LUCKY].moved); picture(); CHECK(!out[LUCKY].moved); pointer.x++; picture(); CHECK(out[LUCKY].moved);      /* a controller goes on aiming */
}

static void picking_guns(void)
{
    part = "picking"; start(); show(16, 9); plug(1, GUN1); plug(2, GUN2); plug(3, MOUSE1); CHECK(guns_picking() == -1);
    guns_pick(); CHECK(guns_picking() == LUCKY); at(1, 100, 100); guns_press(id(1), GUN_RIGHT, 0); CHECK(guns_picking() == LUCKY);        /* only the trigger counts */
    pull(1); CHECK(guns_picking() == WILD && !guns_has(LUCKY)); pull(1); CHECK(guns_picking() == WILD);                                    /* the same gun again */
    CHECK(!guns_new()); pull(2); CHECK(guns_picking() == -1 && guns_has(LUCKY) && guns_has(WILD)); CHECK(guns_new() && !guns_new());
    CHECK(!strcmp(guns_picked(LUCKY), "GUN4IR P1") && !strcmp(guns_picked(WILD), "GUN4IR P2")); CHECK(info(1).player == LUCKY && info(2).player == WILD);
    pull(3); CHECK(info(3).player == -1 && guns_has(LUCKY));       /* later shots pick nothing */
    guns_unplugged(id(1)); CHECK(info(3).player == LUCKY && info(2).player == WILD); plug(1, GUN1); pull(1); CHECK(info(3).player == -1 && info(1).player == LUCKY);       /* without his gun, Lucky has the mouse */
    part = "picking, the other way round"; guns_pick(); pull(2); pull(1); CHECK(info(2).player == LUCKY && info(1).player == WILD);
    part = "picking, given up at once"; guns_pick(); guns_pick_end(); CHECK(guns_picking() == -1 && info(2).player == LUCKY && info(1).player == WILD);
    part = "picking, only one gun"; guns_pick(); pull(1); guns_pick_end(); CHECK(guns_has(LUCKY) && !guns_picked(WILD)); CHECK(info(1).player == LUCKY && info(2).player == -1);
    part = "picking, past the edge"; guns_pick(); at(2, 0, 65535); pull(2); pull(1); CHECK(info(2).player == LUCKY && info(1).player == WILD);
    part = "picking, with the first thing that it sends"; plug(1, GUN1); guns_plugged(id(7), MOUSE2); guns_pick(); pull(1); pull(7); CHECK(guns_new() && !strcmp(guns_picked(WILD), MOUSE2)); guns_named(id(7), "Logitech"); CHECK(guns_new() && !strcmp(guns_picked(WILD), "Logitech"));
    part = "forgetting"; guns_forget(); CHECK(!guns_picked(LUCKY) && !guns_picked(WILD) && !guns_has(LUCKY) && !guns_has(WILD) && guns_new()); guns_move(id(7), 1, 0); pointer.x = 480; picture(); NEAR(out[LUCKY].x, 48); CHECK(!out[WILD].aims);
    part = "what comes from no device cannot be found again"; guns_plugged(NULL, ""); guns_pick(); guns_press(NULL, GUN_TRIGGER, 0); CHECK(guns_picking() == LUCKY);
}

static void save(const char *file) { FILE *f = fopen(file, "w"); guns_save(f); fclose(f); }
static void load(const char *file)      /* as load_settings in main.c */
{
    char line[1200]; FILE *f = fopen(file, "r");
    while (fgets(line, sizeof line, f)) { char *eq = strchr(line, '='); if (!eq || line[0] == ';') continue; *eq = 0; line[strcspn(line, "\r\n")] = 0; eq[1 + strcspn(eq + 1, "\r\n")] = 0; guns_load(line, eq + 1); }
    fclose(f);
}

static void restart(const char *file)
{
    part = "restart"; two_guns(); save(file); start(); load(file); show(16, 9);
    CHECK(!guns_has(LUCKY) && !guns_has(WILD) && !strcmp(guns_picked(LUCKY), "GUN4IR P1")); picture(); NEAR(out[LUCKY].x, 144);           /* not there yet: the pointer */
    plugs(12, GUN2, "GUN4IR P2"); CHECK(!guns_has(LUCKY) && guns_has(WILD)); plugs(11, GUN1, "GUN4IR P1"); CHECK(guns_has(LUCKY) && guns_has(WILD));      /* Windows lists them in any order, with new handles */
    at(11, 10000, 30000); at(12, 50000, 30000); picture(); CHECK(out[LUCKY].x < 50 && out[WILD].x > 200);
    part = "restart, nobody had picked"; start(); save(file); load(file); plug(1, GUN1); CHECK(!guns_has(LUCKY) && !guns_picked(LUCKY));
    part = "restart, in other USB ports"; two_guns(); save(file); start(); load(file); show(16, 9); plugs(5, GUN1_ELSEWHERE, "GUN4IR P1"); plug(2, GUN2); CHECK(guns_has(LUCKY) && guns_has(WILD)); CHECK(!strcmp(all[has[LUCKY]].path, GUN1_ELSEWHERE));
    part = "restart, a broken file"; start(); guns_load("gun_lucky", "nonsense"); guns_load("gun_wild", ""); CHECK(!guns_load("gun_luckyx", "a") && !guns_load("volume", "a")); plug(1, GUN1); CHECK(!guns_has(LUCKY) && !strcmp(guns_picked(LUCKY), "nonsense") && !guns_picked(WILD));
    remove(file);
}

static void unplugging(void)
{
    part = "unplugging Wild's gun"; two_guns(); at(1, 10000, 30000); at(2, 50000, 30000); guns_press(id(2), GUN_TRIGGER, 0); picture(); CHECK(out[WILD].trigger);
    guns_unplugged(id(2)); picture(); CHECK(!out[WILD].aims && !out[WILD].trigger && guns_has(LUCKY) && !guns_has(WILD) && guns_picked(WILD)); CHECK(out[LUCKY].aims && out[LUCKY].x < 50);
    plugs(22, GUN2, "GUN4IR P2"); picture(); CHECK(guns_has(WILD) && !out[WILD].trigger); at(22, 30000, 30000); picture(); CHECK(out[WILD].aims && fabs(out[WILD].x - 127.8) < 1);      /* back, with a new handle, and no button stays down */
    part = "unplugging Lucky's gun: the mouse is his, and Wild's gun does not disturb it"; plug(3, MOUSE1); guns_unplugged(id(1)); pointer.x = 960; pointer.y = 540; picture();
    guns_move(id(3), -480, 0); at(22, 60000, 60000); pointer.x = 1757; pointer.y = 988; picture(); NEAR(out[LUCKY].x, 48); CHECK(out[WILD].x > 290);
    guns_press(id(22), GUN_TRIGGER | GUN_RIGHT, 0); pointer.down = GUN_TRIGGER | GUN_RIGHT; picture(); CHECK(!out[LUCKY].trigger && !out[LUCKY].gas && out[WILD].trigger);
    guns_press(id(3), GUN_TRIGGER, 0); picture(); CHECK(out[LUCKY].trigger);
    plugs(31, GUN1, "GUN4IR P1"); at(31, 32768, 32768); picture(); NEAR(out[LUCKY].x, 144); CHECK(!out[LUCKY].trigger);
    part = "Lucky has neither gun nor mouse: Wild's gun is not his"; two_guns(); at(1, 10000, 30000); guns_press(id(1), GUN_RIGHT, 0); picture(); double x = out[LUCKY].x; CHECK(out[LUCKY].gas); guns_unplugged(id(1)); at(2, 50000, 50000); guns_press(id(2), GUN_TRIGGER | GUN_MIDDLE, 0); picture(); CHECK(!out[LUCKY].gas && !out[LUCKY].trigger && !out[LUCKY].start && (!out[LUCKY].aims || out[LUCKY].x == x) && out[WILD].trigger);
    part = "unplugging both: the pointer"; plug(31, GUN1); guns_unplugged(id(2)); plug(22, GUN2); plug(3, MOUSE1); guns_move(id(3), 1, 0); guns_unplugged(id(31)); guns_unplugged(id(22)); pointer.x = 480; pointer.down = 0; picture(); NEAR(out[LUCKY].x, 48); pointer.down = GUN_TRIGGER; picture(); CHECK(out[LUCKY].trigger && !out[WILD].aims);
    part = "unplugged without a word, and plugged in again"; two_guns(); guns_press(id(1), GUN_TRIGGER, 0); plugs(41, GUN1, "GUN4IR P1"); picture(); CHECK(!out[LUCKY].trigger); at(41, 1000, 30000); picture(); CHECK(out[LUCKY].x < -40 && !guns_known(id(1)));
}

static void other_port(void)
{
    part = "another USB port"; two_guns(); guns_unplugged(id(1)); CHECK(!guns_has(LUCKY)); plugs(5, GUN1_ELSEWHERE, "GUN4IR P1"); CHECK(guns_has(LUCKY) && guns_has(WILD)); at(5, 10000, 30000); picture(); CHECK(out[LUCKY].x < 50);
    plugs(6, GUN1_THIRD, "GUN4IR P1"); CHECK(has[LUCKY] == known(id(5)));           /* a second one of this kind does not take it away */
    plugs(1, GUN1, "GUN4IR P1"); CHECK(has[LUCKY] == known(id(1)));                /* but the real one does */
    part = "another USB port, two of this kind: nobody can know which one"; start(); guns_load("gun_lucky", GUN1); plugs(5, GUN1_ELSEWHERE, "a"); CHECK(guns_has(LUCKY)); plugs(6, GUN1_THIRD, "b"); CHECK(!guns_has(LUCKY)); at(5, 10, 10); at(6, 10, 10); CHECK(!guns_has(LUCKY));
    for (int order = 0; order < 2; order++) { start(); guns_load("gun_lucky", GUN1); guns_load("gun_wild", GUN1_TWIN); plugs(5, order ? GUN1_ELSEWHERE : GUN1_THIRD, "a"); plugs(6, order ? GUN1_THIRD : GUN1_ELSEWHERE, "b"); CHECK(!guns_has(LUCKY) && !guns_has(WILD)); }
    part = "two of the same kind, moved one after the other"; start(); show(16, 9); plug(1, GUN1); plug(2, GUN1_TWIN); guns_pick(); pull(1); pull(2); guns_unplugged(id(2)); plugs(5, GUN1_ELSEWHERE, "b"); CHECK(has[WILD] == known(id(5)) && has[LUCKY] == known(id(1)));
    guns_unplugged(id(1)); CHECK(!guns_has(LUCKY) && has[WILD] == known(id(5))); at(5, 50000, 30000); guns_press(id(5), GUN_TRIGGER, 0); picture(); CHECK(!out[LUCKY].trigger && out[WILD].trigger); plugs(6, GUN1_THIRD, "a"); CHECK(has[LUCKY] == known(id(6)) && has[WILD] == known(id(5)));
    part = "another USB port, a gun of several parts"; start(); guns_load("gun_lucky", GUN1); plugs(7, GUN1_KEYS, "keys"); plugs(5, GUN1_ELSEWHERE, "gun"); CHECK(has[LUCKY] == known(id(5)));
    part = "the gun of the other player is never taken"; start(); guns_load("gun_lucky", GUN1); guns_load("gun_wild", GUN1_ELSEWHERE); plugs(5, GUN1_ELSEWHERE, "b"); CHECK(!guns_has(LUCKY) && guns_has(WILD)); plugs(6, GUN1_THIRD, "a"); CHECK(has[LUCKY] == known(id(6)) && has[WILD] == known(id(5)));
    part = "the same gun for both, written into the file by hand"; start(); guns_load("gun_lucky", GUN1); guns_load("gun_wild", GUN1); plug(1, GUN1); CHECK(guns_has(LUCKY) && !guns_has(WILD));
    part = "another USB port, Wild's gun"; two_guns(); guns_unplugged(id(2)); plugs(5, "\\\\?\\HID#VID_2341&PID_8043&MI_02#9&1&0&0000#{378de44c}", "b"); CHECK(has[WILD] == known(id(5)) && has[LUCKY] == known(id(1)));
    part = "another kind of gun is not taken"; start(); guns_load("gun_lucky", GUN1); plug(2, GUN2); plug(3, MOUSE1); CHECK(!guns_has(LUCKY));
    part = "a Bluetooth mouse has no USB ID"; start(); guns_load("gun_lucky", BLUETOOTH); plug(3, MOUSE2); CHECK(!guns_has(LUCKY)); plugs(4, BLUETOOTH, "b"); CHECK(guns_has(LUCKY));
    part = "small and capital letters"; start(); guns_load("gun_lucky", "\\\\?\\hid#vid_2341&pid_8042&mi_02#8&1a2b3c4d&0&0000#{378de44c-56ef-11d1-bc8c-00a0c91405dd}"); plug(1, GUN1); CHECK(guns_has(LUCKY));
}

static void other_window(void)
{
    part = "another window in front"; two_guns(); at(1, 20000, 30000); at(2, 50000, 30000); guns_press(id(1), GUN_TRIGGER | GUN_RIGHT, 0); guns_press(id(2), GUN_MIDDLE, 0); picture(); CHECK(out[LUCKY].trigger && out[LUCKY].gas && out[WILD].start);
    double x = out[LUCKY].x; guns_front(false); picture(); CHECK(!out[LUCKY].trigger && !out[LUCKY].gas && !out[WILD].start);
    at(1, 60000, 60000); guns_press(id(1), GUN_TRIGGER, 0); guns_press(id(2), 0, GUN_MIDDLE); picture(); CHECK(!out[LUCKY].trigger && out[LUCKY].x == x);
    guns_pick(); pull(1); CHECK(guns_picking() == LUCKY); guns_pick_end();
    guns_front(true); picture(); CHECK(!out[LUCKY].trigger && !out[LUCKY].gas && !out[WILD].start);        /* still held: it has to be pulled again */
    guns_press(id(1), 0, GUN_TRIGGER); picture(); CHECK(!out[LUCKY].trigger); guns_press(id(1), GUN_TRIGGER, 0); picture(); CHECK(out[LUCKY].trigger);
    part = "another window in front, the pointer"; two_guns(); guns_forget(); pointer.down = GUN_TRIGGER | GUN_RIGHT; picture(); CHECK(out[LUCKY].trigger && out[LUCKY].gas); guns_front(false); pointer.down = 0; picture(); CHECK(!out[LUCKY].trigger);
    guns_front(true); pointer.down = GUN_TRIGGER; picture(); picture(); CHECK(!out[LUCKY].trigger); pointer.down = 0; picture(); pointer.down = GUN_TRIGGER; picture(); CHECK(out[LUCKY].trigger);
    part = "the click that brings the game to the front"; guns_front(false); pointer.down = 0; picture(); pointer_down = 0; guns_front(true); pointer.down = GUN_TRIGGER; picture(); CHECK(out[LUCKY].trigger);      /* as ever, if nothing was held before */
}

static void buttons(void)
{
    part = "buttons"; two_guns(); plug(3, MOUSE1);
    guns_press(id(1), GUN_RIGHT, 0); picture(); CHECK(out[LUCKY].gas && !out[LUCKY].trigger && !out[WILD].gas); guns_press(id(1), 0, GUN_RIGHT); picture(); CHECK(!out[LUCKY].gas);
    guns_press(id(2), GUN_RIGHT, 0); picture(); CHECK(!out[LUCKY].gas && !out[WILD].gas); guns_press(id(2), 0, GUN_RIGHT);           /* Wild does not drive */
    guns_press(id(3), GUN_RIGHT, 0); picture(); CHECK(out[LUCKY].gas); guns_press(id(3), 0, GUN_RIGHT);                             /* the mouse does */
    guns_press(id(1), GUN_MIDDLE, 0); picture(); CHECK(out[LUCKY].start && !out[WILD].start); guns_press(id(1), 0, GUN_MIDDLE); guns_press(id(2), GUN_MIDDLE, 0); picture(); CHECK(!out[LUCKY].start && out[WILD].start); guns_press(id(2), 0, GUN_MIDDLE);
    guns_press(id(2), GUN_TRIGGER, 0); picture(); CHECK(!out[LUCKY].trigger && out[WILD].trigger); guns_press(id(1), GUN_TRIGGER, 0); guns_press(id(2), 0, GUN_TRIGGER); picture(); CHECK(out[LUCKY].trigger && !out[WILD].trigger);
    guns_press(id(1), 0, GUN_TRIGGER); picture(); guns_press(id(1), GUN_TRIGGER, 0); picture(); CHECK(out[LUCKY].trigger && !out[LUCKY].start && !out[LUCKY].gas);
    part = "only one gun is picked"; start(); show(16, 9); plug(1, GUN1); guns_pick(); pull(1); guns_pick_end(); at(1, 20000, 30000); guns_press(id(1), GUN_RIGHT, 0); picture(); CHECK(out[LUCKY].aims && out[LUCKY].gas && !out[WILD].aims); guns_press(id(1), GUN_TRIGGER, GUN_RIGHT); picture(); CHECK(out[LUCKY].trigger && !out[LUCKY].gas);
    part = "Windows will not say when it is let go"; guns_let_go(); picture(); CHECK(!out[LUCKY].trigger && !info(1).down); guns_press(id(1), 0, GUN_TRIGGER); guns_press(id(1), GUN_TRIGGER, 0); picture(); CHECK(out[LUCKY].trigger);
    two_guns(); part = "shorter than a picture"; guns_press(id(1), 0, GUN_TRIGGER); picture(); pull(1); picture(); CHECK(out[LUCKY].trigger && (info(1).down & GUN_TRIGGER)); picture(); CHECK(!out[LUCKY].trigger && !(info(1).down & GUN_TRIGGER));
    part = "still down from the menu"; guns_press(id(1), GUN_TRIGGER, 0); pointer.down = GUN_TRIGGER; guns_hold(GUN_TRIGGER); picture(); picture(); CHECK(!out[LUCKY].trigger); guns_press(id(1), 0, GUN_TRIGGER); picture(); guns_press(id(1), GUN_TRIGGER, 0); picture(); CHECK(out[LUCKY].trigger);
    guns_forget(); guns_hold(GUN_TRIGGER); picture(); CHECK(!out[LUCKY].trigger); pointer.down = 0; picture(); pointer.down = GUN_TRIGGER; picture(); CHECK(out[LUCKY].trigger);
}

static void two_mice(void)
{
    part = "two ordinary mice"; start(); show(16, 9); plug(3, MOUSE1); plugs(4, MOUSE2, "Logitech"); pointer.x = 960; pointer.y = 540; picture(); guns_move(id(3), -100, 0); guns_move(id(4), 100, 50); CHECK(info(3).x == 860 && info(4).x == 1060 && info(4).y == 590 && !info(3).gun);     /* both begin at the pointer */
    guns_pick(); pull(3); pull(4); picture(); NEAR(out[LUCKY].x, 124); NEAR(out[WILD].x, 164); NEAR(out[WILD].y, 122.4);
    pointer.x = 5; pointer.y = 5; picture(); NEAR(out[LUCKY].x, 124); CHECK(!out[LUCKY].moved);          /* both move the pointer: it does not count any more */
    guns_move(id(3), 200, 0); picture(); NEAR(out[LUCKY].x, 164); NEAR(out[WILD].x, 164); CHECK(out[LUCKY].moved && !out[WILD].moved);
    guns_press(id(4), GUN_TRIGGER, 0); pointer.down = GUN_TRIGGER; picture(); CHECK(!out[LUCKY].trigger && out[WILD].trigger); guns_press(id(4), 0, GUN_TRIGGER); pointer.down = 0;
    for (int i = 0; i < 20; i++) { guns_move(id(4), 500, -300); picture(); } CHECK(out[WILD].x == 335 && out[WILD].y == 48);
    guns_move(id(4), -50, 50); picture(); NEAR(out[WILD].x, 325); NEAR(out[WILD].y, 58.4);          /* no long way back */
    show(4, 3); picture(); guns_move(id(4), 9000, 0); picture(); CHECK(out[WILD].x == 287); guns_move(id(4), -50, 0); picture(); NEAR(out[WILD].x, 277);
    view.playing = false; guns_move(id(4), 9000, 9000); picture(); CHECK(info(4).x == 1919 && info(4).y == 1079); guns_move(id(4), -9000, -9000); CHECK(info(4).x == 0 && info(4).y == 0);       /* in the Gun test: the whole window */
    part = "a mouse begins where the pointer is"; start(); show(16, 9); plug(3, MOUSE1); pointer.x = 500; pointer.y = 300; picture(); guns_move(id(3), 10, 10); CHECK(info(3).x == 510 && info(3).y == 310);
    part = "two ordinary mice, 4K"; screen = (gun_rect){ 0, 0, 3840, 2160 }; start(); show(16, 9); plug(3, MOUSE1); plug(4, MOUSE2); picture(); guns_pick(); pull(3); pull(4); guns_move(id(3), 9000, 9000); guns_move(id(4), -9000, -9000); picture(); CHECK(out[LUCKY].x == 335 && out[LUCKY].y == 175 && out[WILD].x == -48 && out[WILD].y == 48); screen = (gun_rect){ 0, 0, 1920, 1080 };
    part = "two ordinary mice, another window"; guns_front(false); guns_move(id(3), -500, 0); guns_press(id(3), GUN_TRIGGER, 0); picture(); CHECK(out[LUCKY].x == 335 && !out[LUCKY].trigger);
    part = "left-handed"; start(); show(16, 9); guns_left_handed(true); plug(3, MOUSE1); plug(1, GUN1); at(1, 10, 10); guns_press(id(3), GUN_RIGHT, 0); guns_press(id(1), GUN_RIGHT, 0); CHECK(info(3).down == GUN_TRIGGER && info(1).down == GUN_RIGHT);
    guns_plugged(NULL, ""); guns_named(NULL, "Touchpad"); guns_press(NULL, GUN_TRIGGER, 0); gun_info g[3]; CHECK(guns_list(g, 3) == 3 && g[2].down == GUN_TRIGGER);
}

static bool is_gun1(const void *d) { return d == id(1); }
static void listing(void)
{
    part = "the list"; start(); show(16, 9); plug(1, GUN1); plug(3, MOUSE1); gun_info g[DEVICES]; CHECK(guns_list(g, DEVICES) == 0); guns_press(id(1), GUN_4, 0); CHECK(guns_list(g, DEVICES) == 1 && g[0].down == GUN_4 && !g[0].placed && !strcmp(g[0].usb, "USB 2341:8042") && g[0].player == LUCKY);
    guns_unplugged(id(1)); CHECK(guns_list(g, DEVICES) == 0); plug(1, GUN1); CHECK(guns_list(g, DEVICES) == 0); at(1, 9, 9); CHECK(guns_list(g, DEVICES) == 1 && g[0].gun && g[0].down == 0);
    part = "names"; const char *path; guns_plugged(id(8), BLUETOOTH); CHECK(!guns_nameless(&path) && !path); guns_move(id(8), 1, 1); CHECK(guns_nameless(&path) == id(8) && !strcmp(path, BLUETOOTH)); guns_named(id(8), "M\xc3\xbcller \x01 3"); CHECK(!guns_nameless(&path) && !path);      /* asked only once, and only if it has sent something */
    CHECK(guns_list(g, DEVICES) == 2 && !strcmp(g[1].name, "M?ller ? 3") && !g[1].usb[0]); guns_named(id(8), ""); CHECK(guns_list(g, DEVICES) == 2 && !strcmp(g[1].name, "Mouse"));
    part = "looking what is still plugged in"; guns_still_here(is_gun1); CHECK(guns_known(id(1)) && !guns_known(id(8)));
    part = "more than there is room for"; for (int i = 100; i < 200; i++) { char p[40]; snprintf(p, sizeof p, "mouse %d", i); plugs(i, p, p); } CHECK(guns_known(id(1)) && count == DEVICES); for (int i = 100; i < 200; i++) guns_unplugged(id(i)); plugs(300, "late", "late"); CHECK(guns_known(id(300)));
}

int main(int argc, char **argv)
{
    (void)argc; char file[1000]; snprintf(file, sizeof file, "%.900s.ini", argv[0]);
    corners(); past_the_edge(); as_ever(); picking_guns(); restart(file); unplugging(); other_port(); other_window(); buttons(); two_mice(); listing();
    printf("%d checks, %d wrong\n", checks, wrong);
    return wrong != 0;
}
