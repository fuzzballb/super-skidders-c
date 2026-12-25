// Super Skidders, the native version: window, input, loading and the main loop
#include "base.h"
#include "pak.c"
#include "gl.c"
#include "track.c"
#include "sim.c"
#include "render.c"
#include "view.c"
#include "audio.c"
#include "ui.c"
#include <xinput.h>

#ifndef USE_INTEL
// asks laptops with two graphics chips for the faster one
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
#endif

static HWND win;
static HDC dc;
static bool running = true, fullscreen, showFps, vsync = true;

// ── settings
static void prefs_save(void) {
    char f[MAX_PATH + 20];
    if (getenv("SKID_TEST")) return;
    sprintf(f, "%s\\settings.txt", save_dir);
    FILE *q = fopen(f, "w");
    if (!q) return;
    fprintf(q, "graphics %d\nsound %d\nweapons %d\ncaravans %d\ndifficulty %d\ncamera %d\nfullscreen %d\ncar %d\n", qPref, sound_on, opt.weapons, opt.caravans, opt.diff, camMode, fullscreen, ui.car);
    for (int i = 0; i < NLEVEL; i++) if (isfinite(opt.records[i])) fprintf(q, "record%d %.0f\n", i + 1, opt.records[i]);
    fclose(q);
}
static void prefs_load(void) {
    char f[MAX_PATH + 20], k[40];
    double v;
    opt.diff = 2;
    for (int i = 0; i < NLEVEL; i++) opt.records[i] = INFINITY;
    if (getenv("SKID_TEST")) return;
    sprintf(f, "%s\\settings.txt", save_dir);
    FILE *q = fopen(f, "r");
    if (!q) return;
    while (fscanf(q, "%39s %lf", k, &v) == 2) {
        int n = (int)v;
        if (!strcmp(k, "graphics")) qPref = (int)clampd(n, -1, COUNT(QUALITY) - 1);
        else if (!strcmp(k, "sound")) sound_on = n != 0;
        else if (!strcmp(k, "weapons")) opt.weapons = n != 0;
        else if (!strcmp(k, "caravans")) opt.caravans = n != 0;
        else if (!strcmp(k, "difficulty")) opt.diff = (int)clampd(n, 0, 2);
        else if (!strcmp(k, "camera")) camMode = (int)clampd(n, 0, 2);
        else if (!strcmp(k, "fullscreen")) fullscreen = n != 0;
        else if (!strcmp(k, "car")) ui.car = (int)clampd(n, 0, nCarType - 1);
        else if (!strncmp(k, "record", 6) && k[6] >= '1' && k[6] <= '0' + NLEVEL && v > 0) opt.records[k[6] - '1'] = v;
    }
    fclose(q);
}
static void toggle_sound(void) { sound_on = !sound_on; master.to = sound_on ? 1.f : 0.f; prefs_save(); toast(sound_on ? "Sound on" : "Sound off", 1200); }
static void apply_aniso(void) {
    for (int i = 0; i < nTex; i++) if (texs[i].gl && texs[i].layers) { glActiveTexture(GL_TEXTURE0 + 15); glBindTexture(GL_TEXTURE_2D_ARRAY, texs[i].gl); glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_MAX_ANISO, (float)MINV(MINV(Q->anis, 8), anisoMax)); }
}
static struct { double t; int n; } perf;
static void perf_tick(double dt) {
    if (qPref >= 0 || dt > 1) return;
    perf.t += dt; perf.n++;
    if (perf.t < 3) return;
    double fps = perf.n / perf.t;
    perf.t = perf.n = 0;
    if (fps < 44 && qIdx > 0) { set_quality(qIdx - 1); apply_aniso(); }
}

// ── loading, one job per picture so the bar moves
enum { L_ROAD, L_LAND, L_OBJECTS, L_TREES, L_CARS, L_WARM, L_DONE };
static struct { int step, level; bool demo, shown; double t0; } load;
static int demoLevel;
static void queue_load(int lv, bool demo) { load.step = 0; load.level = lv; load.demo = demo; load.shown = false; load.t0 = now_ms(); gameState = S_LOADING; loading.label = "Laying the tarmac"; loading.f = 0; snd_silence(); }
static void start_level(int L, int mode) { raceMode = mode; ui.track = L; queue_load(L, false); }
static void enter_title(void) { raceMode = M_QUICK; queue_load(demoLevel++ % NLEVEL, true); }
static void warm_up(void) {
    // everything drawn once behind the loading screen, so nothing hitches later
    static Inst *all[4] = { &nature, &side, &bridge, &outer };
    int k = 0, n = 0;
    slotBase = (Q->lite ? 0 : 2) + (opt.weapons ? 1 : 0) + (look.lights ? 4 : 0);
    for (int a = 0; a < 4; a++) n += all[a]->t->n;
    u8 *was = xalloc(n * 2);
    for (int a = 0; a < 4; a++) for (int i = 0; i < all[a]->t->n; i++, k++) { was[k * 2] = (u8)all[a]->t->nodes[i].flags; was[k * 2 + 1] = all[a]->n[i].on; all[a]->t->nodes[i].flags &= ~4; all[a]->n[i].on = 1; }
    for (int a = 0; a < 4; a++) inst_update(all[a]);
    cs.cut = true;
    crowdAll = true;
    render_world(0.001);
    crowdAll = false;
    k = 0;
    for (int a = 0; a < 4; a++) { for (int i = 0; i < all[a]->t->n; i++, k++) { all[a]->t->nodes[i].flags = was[k * 2]; all[a]->n[i].on = was[k * 2 + 1]; } inst_update(all[a]); }
    free(was);
    view_cut();
}
static void load_step(void) {
    static const char *LABEL[] = { "Shaping the land", "Building bridges", "Planting trees", "Rolling out the grid", "Warming the tyres", "Ready" };
    switch (load.step) {
    case L_ROAD: loadGen++; track_load(load.level); track_check(); break;
    case L_LAND: scenery_light(); scenery_ground(); apply_aniso(); break;
    case L_OBJECTS: scenery_objects(); break;
    case L_TREES: scenery_trees(); break;
    case L_CARS:
        if (load.demo) show_demo(); else { init_car(); init_ai(false); view_race_cars(); reset_race(); view_cut(); }
        break;
    case L_WARM: { int c = compiled; warm_up(); evict_old(); logf_("track %d ready in %.0f ms, %d shaders compiled, %d draws, %dk triangles", level + 1, now_ms() - load.t0, compiled - c, stat.draws, stat.tris / 1000); break; }
    case L_DONE:
        gameState = load.demo ? S_TITLE : S_RACING;
        if (!load.demo) countdown.start = now_ms();
        steady.skip = 40; perf.t = perf.n = 0;
        return;
    }
    loading.label = LABEL[load.step++];
    loading.f = load.step / 6.0;
}

// ── keys
static void set_fullscreen(bool on);
static void cycle_camera(void) { char b[40]; if (gameState != S_RACING) return; camMode = (camMode + 1) % 3; prefs_save(); view_cut(); sprintf(b, "Camera: %s", CAMS[camMode]); toast(b, 1500); }
static void ui_key(int k);
static void menu_pick(void) {
    snd_select();
    switch (ui.idx) {
    case 0: raceMode = M_QUICK; gameState = S_CARSEL; break;
    case 1: raceMode = M_CHAMP; gameState = S_CARSEL; break;
    case 2: raceMode = M_RANDOM; gameState = S_CARSEL; break;
    case 3: opt.diff = (opt.diff + 1) % 3; prefs_save(); break;
    case 4: opt.weapons = !opt.weapons; prefs_save(); break;
    case 5: opt.caravans = !opt.caravans; prefs_save(); for (int i = 0; i < nAi; i++) hitch_up(&ai[i], &vans[i + 1]); view_race_cars(); break;
    case 6: gameState = S_HOWTO; break;
    case 7: qPref = qPref + 1 >= COUNT(QUALITY) ? -1 : qPref + 1; set_quality(qPref < 0 ? autoStart : qPref); apply_aniso(); perf.t = perf.n = 0; prefs_save(); break;
    case 8: set_fullscreen(!fullscreen); prefs_save(); break;
    case 9: toggle_sound(); break;
    case 10: running = false; break;
    }
    if (gameState == S_CARSEL) snd_silence();
}
static void ui_key(int k) {
    bool ok = k == K_ENTER || k == ' ', up = k == K_UP || k == 'w', down = k == K_DOWN || k == 's', left = k == K_LEFT || k == 'a', right = k == K_RIGHT || k == 'd', esc = k == K_ESC;
    switch (gameState) {
    case S_TITLE: if (ok) { snd_select(); ui.idx = 0; gameState = S_MENU; } else if (esc) running = false; break;
    case S_MENU: {
        const char *t[12], *v[12];
        int n = menu_items(t, v);
        if (up || down) { ui.idx = (ui.idx + (up ? n - 1 : 1)) % n; snd_move(); } else if (ok) menu_pick(); else if (esc) { snd_move(); gameState = S_TITLE; }
        break;
    }
    case S_CARSEL:
        if (left || right) { ui.car = (ui.car + (left ? nCarType - 1 : 1)) % nCarType; snd_move(); }
        else if (ok) { snd_select(); prefs_save(); if (raceMode == M_CHAMP) { memset(&champ, 0, sizeof champ); start_level(0, M_CHAMP); } else if (raceMode == M_RANDOM) start_level((int)(rnd01() * NLEVEL), M_QUICK); else gameState = S_TRACKSEL; }
        else if (esc) { snd_move(); gameState = S_MENU; }
        break;
    case S_TRACKSEL:
        if (left || right) { ui.track = (ui.track + (left ? NLEVEL - 1 : 1)) % NLEVEL; snd_move(); }
        else if (up || down) { ui.track = (ui.track + 3) % NLEVEL; snd_move(); }
        else if (ok) { snd_select(); start_level(ui.track, M_QUICK); }
        else if (esc) { snd_move(); gameState = S_CARSEL; }
        break;
    case S_HOWTO: if (ok || esc) { snd_move(); gameState = S_MENU; } break;
    case S_STANDINGS: if (ok) { snd_select(); if (++champ.raceIdx >= NLEVEL) { champ.raceIdx = NLEVEL - 1; show_demo(); gameState = S_CHAMPION; } else start_level(champ.raceIdx, M_CHAMP); } break;
    case S_CHAMPION: if (ok || esc) enter_title(); break;
    case S_PAUSED:
        if (esc || k == 'p') { resume_pause(); snd_move(); }
        if (up || down) { ui.pause = (ui.pause + (up ? 2 : 1)) % 3; snd_move(); }
        if (ok) { snd_select(); if (ui.pause == 0) resume_pause(); else if (ui.pause == 1) start_level(level, raceMode); else enter_title(); }
        break;
    case S_RACING:
        if (race.finished) {
            if (car.armed && now_ms() - race.finishedAt < 1200) return;
            if (ok) { snd_select(); if (raceMode == M_CHAMP) gameState = S_STANDINGS; else { show_demo(); gameState = S_TRACKSEL; } return; }
            if (k == 'r' && raceMode != M_CHAMP) { snd_select(); start_level(level, raceMode); }
            return;
        }
        if (esc || k == 'p') { enter_pause(); snd_move(); return; }
        if (k == 'r') { start_level(level, raceMode); return; }
        if (k == K_SHIFT || k == 'f' || k == K_ENTER) fire_weapon(&car, car.weapon);
        if (k == 'e') cycle_weapon(1, -1);
        if (k == 'q') cycle_weapon(-1, -1);
        if (k >= '1' && k < '1' + NWEAPON) cycle_weapon(0, k - '1');
        if (k == 'z') showFps = !showFps;
        break;
    }
}
static void point(int index) { if (index < 0) return; if (gameState == S_MENU) ui.idx = index; else if (gameState == S_PAUSED) ui.pause = index; else if (gameState == S_TRACKSEL) ui.track = index; }
static void click(void) {
    for (int i = nHot - 1; i >= 0; i--) if (over_(hots[i].x, hots[i].y, hots[i].w, hots[i].h)) { int k = hots[i].key; point(hots[i].index); ui_key(k); return; }
}

// ── gamepad
static DWORD(WINAPI *padGet)(DWORD, XINPUT_STATE *);
static DWORD(WINAPI *padSet)(DWORD, XINPUT_VIBRATION *);
static double rumbleOff, rumbleNext;
static int padIdx = -1; static double padLook;
static void rumble(double strong, double weak, double ms) { if (padIdx < 0 || !padSet) return; XINPUT_VIBRATION v = { (WORD)(MINV(1, strong) * 65535), (WORD)(MINV(1, weak) * 65535) }; padSet(padIdx, &v); rumbleOff = now_ms() + ms; }
static void pad_poll(void) {
    static WORD was;
    XINPUT_STATE s;
    double now = now_ms();
    in.pad = false;
    if (!padGet) return;
    if (padIdx < 0) { if (now < padLook) return; padLook = now + 2000; for (int i = 0; i < 4 && padIdx < 0; i++) if (!padGet(i, &s)) padIdx = i; if (padIdx < 0) return; }
    if (padGet(padIdx, &s)) { padIdx = -1; return; }
    if (rumbleOff && now > rumbleOff) { XINPUT_VIBRATION v = { 0 }; padSet(padIdx, &v); rumbleOff = 0; }
    double x = clampd(s.Gamepad.sThumbLX / 32767.0, -1, 1), y = clampd(s.Gamepad.sThumbLY / 32767.0, -1, 1), m = MAXV(0, fabs(x) - 0.15) / 0.85;
    WORD b = s.Gamepad.wButtons;
    in.pad = true;
    in.psteer = signd(x) * pow(m, 1.4);
    in.pgas = s.Gamepad.bRightTrigger / 255.0; in.pbrake = s.Gamepad.bLeftTrigger / 255.0;
    in.phand = (b & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_RIGHT_SHOULDER)) != 0;
    if (y > 0.6) b |= XINPUT_GAMEPAD_DPAD_UP;
    if (y < -0.6) b |= XINPUT_GAMEPAD_DPAD_DOWN;
    if (x < -0.6) b |= XINPUT_GAMEPAD_DPAD_LEFT;
    if (x > 0.6) b |= XINPUT_GAMEPAD_DPAD_RIGHT;
    WORD e = b & ~was;
    bool inRace = gameState == S_RACING && !race.finished;
    was = b;
    if (e & XINPUT_GAMEPAD_Y) cycle_camera();
    if (inRace && (e & XINPUT_GAMEPAD_X)) fire_weapon(&car, car.weapon);
    if (inRace && (e & XINPUT_GAMEPAD_LEFT_SHOULDER)) cycle_weapon(1, -1);
    if (e & XINPUT_GAMEPAD_START) { ui_key(inRace ? K_ESC : K_ENTER); return; }
    if (inRace) return;
    if (e & XINPUT_GAMEPAD_DPAD_UP) ui_key(K_UP);
    if (e & XINPUT_GAMEPAD_DPAD_DOWN) ui_key(K_DOWN);
    if (e & XINPUT_GAMEPAD_DPAD_LEFT) ui_key(K_LEFT);
    if (e & XINPUT_GAMEPAD_DPAD_RIGHT) ui_key(K_RIGHT);
    if (e & XINPUT_GAMEPAD_A) ui_key(K_ENTER);
    if (e & XINPUT_GAMEPAD_B) ui_key(K_ESC);
}
static void road_rumble(double dt) {
    if (padIdx < 0 || fabs(car.speed) < 1 || (rumbleNext -= dt) > 0) return;
    double rd = road_dist(car.col, car.row, car.pi), sf = fabs(car.speed) / car.maxSpeed, bump = fabs(terrain_height(car.col + cos(car.angle) * 0.3, car.row + sin(car.angle) * 0.3, car.pi) - ground_at(&car));
    bool on = rd < halfW + 0.9, ground = car.airHeight <= 0;
    if (on && rd > halfW && road_kerb(car.col, car.row, car.pi) > 0.5) { rumble(0.25 * sf, 0.35 * sf, 60); rumbleNext = 0.1; }
    else if (!on && ground) { double r = MINV(1, bump * 2 + 0.1) * sf; rumble(r * 0.15, r * 0.25, 80); rumbleNext = 0.08; }
    else if (bump > 0.3 && ground) { rumble(bump * 0.1 * sf, bump * 0.2 * sf, 50); rumbleNext = 0.12; }
    else if (!ground && car.vertVel < -2) { rumble(0.4, 0.5, 120); rumbleNext = 0.2; }
}

// ── the window
static void set_fullscreen(bool on) {
    static WINDOWPLACEMENT wp = { sizeof wp };
    fullscreen = on;
    if (on) {
        MONITORINFO mi = { sizeof mi };
        GetWindowPlacement(win, &wp);
        GetMonitorInfoA(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongA(win, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(win, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
    } else { SetWindowLongA(win, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE); SetWindowPlacement(win, &wp); SetWindowPos(win, 0, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED); }
}
static void held(WPARAM k, bool on) {
    if (k == VK_LEFT || k == 'A') in.left = on;
    if (k == VK_RIGHT || k == 'D') in.right = on;
    if (k == VK_UP || k == 'W') in.up = on;
    if (k == VK_DOWN || k == 'S') in.down = on;
    if (k == VK_SPACE) in.space = on;
}
static double mouseHide;
static LRESULT CALLBACK on_msg(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CLOSE: running = false; return 0;
    case WM_SIZE: if (w != SIZE_MINIMIZED && LOWORD(l) && HIWORD(l)) { winW = LOWORD(l); winH = HIWORD(l); if (postMat[4]) targets_make(); } return 0;
    case WM_ERASEBKGND: return 1;
    case WM_KILLFOCUS: in.left = in.right = in.up = in.down = in.space = false; if (gameState == S_RACING && !race.finished && !getenv("SKID_TEST")) enter_pause(); return 0;
    case WM_SYSKEYDOWN: if (w == VK_RETURN && !(l & 1 << 30)) { set_fullscreen(!fullscreen); prefs_save(); return 0; } break;
    case WM_SYSCHAR: if (w == VK_RETURN) return 0; break;
    case WM_KEYDOWN: {
        bool rep = (l & 1 << 30) != 0, arrow = w >= VK_LEFT && w <= VK_DOWN;
        held(w, true);
        if (rep && !arrow) return 0;
        if (w == VK_F11) { set_fullscreen(!fullscreen); prefs_save(); }
        else if (w == 'M') toggle_sound();
        else if (w == 'V') cycle_camera();
        else ui_key(w == VK_UP ? K_UP : w == VK_DOWN ? K_DOWN : w == VK_LEFT ? K_LEFT : w == VK_RIGHT ? K_RIGHT : w == VK_SHIFT ? K_SHIFT : w >= 'A' && w <= 'Z' ? (int)w + 32 : (int)w);
        return 0;
    }
    case WM_KEYUP: held(w, false); return 0;
    case WM_MOUSEMOVE: {
        double x = (short)LOWORD(l), y = (short)HIWORD(l);
        if (x == mouseX && y == mouseY) return 0;
        mouseX = x; mouseY = y; mouseHide = now_ms() + 2500;
        for (int i = nHot - 1; i >= 0; i--) if (over_(hots[i].x, hots[i].y, hots[i].w, hots[i].h)) { point(hots[i].index); break; }
        return 0;
    }
    case WM_LBUTTONDOWN: mouseX = (short)LOWORD(l); mouseY = (short)HIWORD(l); click(); return 0;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { SetCursor(gameState == S_RACING && !race.finished && now_ms() > mouseHide ? 0 : LoadCursorA(0, (LPCSTR)IDC_ARROW)); return TRUE; } break;
    }
    return DefWindowProcA(h, m, w, l);
}
static void window_open(void) {
    static HGLRC(WINAPI *mk)(HDC, HGLRC, const int *);
    static BOOL(WINAPI *swap)(int);
    HINSTANCE hi = GetModuleHandleA(0);
    WNDCLASSA wc = { CS_OWNDC, on_msg, 0, 0, hi, LoadIconA(hi, MAKEINTRESOURCEA(1)), 0, 0, 0, "SuperSkidders" };
    RegisterClassA(&wc);
    if (getenv("SKID_SIZE")) sscanf(getenv("SKID_SIZE"), "%dx%d", &winW, &winH);
    RECT r = { 0, 0, winW, winH };
    bool test = getenv("SKID_TEST") != 0;
    DWORD style = test ? WS_POPUP : WS_OVERLAPPEDWINDOW;
    AdjustWindowRect(&r, style, 0);
    int w = r.right - r.left, h = r.bottom - r.top, sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    win = CreateWindowA("SuperSkidders", "Super Skidders", style, test ? 0 : MAXV(0, (sw - w) / 2), test ? 0 : MAXV(0, (sh - h) / 2), w, h, 0, 0, hi, 0);
    dc = GetDC(win);
    PIXELFORMATDESCRIPTOR pf = { sizeof pf, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 24 };
    int f = ChoosePixelFormat(dc, &pf);
    if (!f || !SetPixelFormat(dc, f, &pf)) die("Windows could not open a 3D window.");
    HGLRC a = wglCreateContext(dc);
    if (!a || !wglMakeCurrent(dc, a)) die("OpenGL is not available on this computer.");
    *(void **)&mk = gl_sym("wglCreateContextAttribsARB");
    if (mk) {
        static const int V[][2] = { { 4, 5 }, { 4, 3 }, { 4, 1 }, { 3, 3 } };
        for (int i = 0; i < COUNT(V); i++) {
            int at[] = { 0x2091, V[i][0], 0x2092, V[i][1], 0x9126, 1, 0 };
            HGLRC c = mk(dc, 0, at);
            if (c) { wglMakeCurrent(dc, c); wglDeleteContext(a); break; }
        }
    }
    gl_load();
    *(void **)&swap = gl_sym("wglSwapIntervalEXT");
    vsync = !getenv("SKID_NOVSYNC");
    if (swap) swap(vsync);
    const char *rn = (const char *)glGetString(GL_RENDERER), *vn = (const char *)glGetString(GL_VERSION);
    logf_("graphics: %s, OpenGL %s", rn, vn);
    driver_hash = fnv(vn, fnv(rn, 2166136261u));
    if ((strstr(rn, "Intel") && (strstr(rn, "HD") || strstr(rn, "UHD"))) || strstr(rn, "930MX") || strstr(rn, "GDI")) autoStart = 0;
    glGetIntegerv(0x84FF, &anisoMax);
    if (!test) ShowWindow(win, SW_SHOW);
}
static void cars_info(void) {
    Rd r = { ent("cars", E_TEXT)->p };
    char c[16];
    nCarType = r_i(&r);
    if (nCarType > COUNT(carTypes)) die("Too many cars");
    for (int i = 0; i < nCarType; i++) { CarType *t = &carTypes[i]; r_s(&r, t->name, sizeof t->name); r_s(&r, t->desc, sizeof t->desc); r_s(&r, t->shape, sizeof t->shape); r_s(&r, c, sizeof c); t->color = hexcol(c); t->cyl = r_i(&r); t->maxSpeed = r_f(&r); t->accel = r_f(&r); t->brake = r_f(&r); t->turnSpeed = r_f(&r); t->grip = r_f(&r); }
    nDriver = r_i(&r);
    if (nDriver > COUNT(drivers)) die("Too many drivers");
    for (int i = 0; i < nDriver; i++) { r_s(&r, drivers[i].name, sizeof drivers[i].name); r_s(&r, drivers[i].shape, sizeof drivers[i].shape); r_s(&r, c, sizeof c); drivers[i].color = hexcol(c); }
}

static double fpsS = 60;
static void frame(double raw) {
    double dt = clampd(raw, 0, 0.1);
    music_tick();
    pad_poll();
    if (gameState == S_LOADING) {
        if (load.shown) load_step();
        load.shown = true;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    } else {
        perf_tick(raw);
        if (gameState != S_CARSEL) steady_tick(raw);
        if (raw > 0) fpsS = lerpd(fpsS, 1 / raw, 0.05);
        if (gameState == S_CARSEL) { snd_showroom(dt); render_showroom(dt); }
        else {
            bool paused = gameState == S_PAUSED;
            if (!paused) { simulate(dt); snd_update(dt); if (gameState == S_RACING) road_rumble(dt); }
            render_world(paused ? 0 : dt);
        }
    }
    if (showFps && gameState == S_RACING) { char b[90]; sprintf(b, "%.0f fps, %dk triangles, %d draws, %s, sharpness %.0f%%", fpsS, stat.tris / 1000, stat.draws, Q->name, STEPS[steady.i] * 100); toast(b, 400); }
    gpu_mark(5);
    ui_begin();
    draw_hud(dt);
    draw_menus();
    ui_flush();
    gpu_mark(-1);
}
static void screenshot(const char *path_) {
    int row = (winW * 3 + 3) & ~3;
    u8 *b = xalloc(row * winH);
    BITMAPFILEHEADER h = { 0x4d42, 54 + row * winH, 0, 0, 54 };
    BITMAPINFOHEADER i = { 40, winW, winH, 1, 24 };
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(0x0D05, 4);
    glReadPixels(0, 0, winW, winH, GL_BGRA_ - 1, GL_UNSIGNED_BYTE, b);
    FILE *f = fopen(path_, "wb");
    if (f) { fwrite(&h, 14, 1, f); fwrite(&i, 40, 1, f); fwrite(b, 1, row * winH, f); fclose(f); }
    free(b);
}
#include "test.c"

// a crash leaves its place in the log
static LONG WINAPI on_crash(EXCEPTION_POINTERS *e) {
    void *st_[24];
    int n = CaptureStackBackTrace(0, 24, st_, 0);
    logf_("CRASH %08lx at +%llx", e->ExceptionRecord->ExceptionCode, (unsigned long long)((char *)e->ExceptionRecord->ExceptionAddress - (char *)GetModuleHandleA(0)));
    for (int i = 0; i < n; i++) logf_("  +%llx", (unsigned long long)((char *)st_[i] - (char *)GetModuleHandleA(0)));
    return EXCEPTION_EXECUTE_HANDLER;
}
int WINAPI WinMain(HINSTANCE a, HINSTANCE b, LPSTR cmd, int show) {
    char p[MAX_PATH + 40];
    (void)a; (void)b; (void)cmd; (void)show;
    SetProcessDPIAware();
    SetUnhandledExceptionFilter(on_crash);
    clock_init();
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    rnd_state = (u32)q.LowPart | 1;
    GetModuleFileNameA(0, exe_dir, MAX_PATH);
    *strrchr(exe_dir, '\\') = 0;
    const char *ad = getenv("SKID_SAVE");
    if (ad) strcpy(save_dir, ad); else sprintf(save_dir, "%s\\SuperSkidders", getenv("APPDATA") ? getenv("APPDATA") : exe_dir);
    CreateDirectoryA(save_dir, 0);
    sprintf(p, "%s\\shaders", save_dir); CreateDirectoryA(p, 0);
    sprintf(p, "%s\\log.txt", save_dir); log_file = fopen(p, "w");
    sprintf(p, "%s\\skidders.dat", exe_dir);
    pak_open(p);
    cars_info(); levels_info(); prefs_load();
    HMODULE x = LoadLibraryA("xinput1_4.dll");
    if (x) { *(void **)&padGet = (void *)GetProcAddress(x, "XInputGetState"); *(void **)&padSet = (void *)GetProcAddress(x, "XInputSetState"); }
    window_open();
    if (getenv("SKID_TEST")) return run_test();
    if (fullscreen) set_fullscreen(true);
    ui_init(); make_icons();
    snd_init();
    render_init();
    set_quality(qPref < 0 ? autoStart : qPref);
    demoLevel = 0;
    enter_title();
    double last = now_ms();
    while (running) {
        MSG m;
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        if (IsIconic(win)) { Sleep(50); last = now_ms(); continue; }
        double t = now_ms(), raw = (t - last) / 1000;
        last = t;
        frame(raw);
        SwapBuffers(dc);
    }
    prefs_save();
    if (padIdx >= 0 && padSet) { XINPUT_VIBRATION v = { 0 }; padSet(padIdx, &v); }
    ExitProcess(0);
}
