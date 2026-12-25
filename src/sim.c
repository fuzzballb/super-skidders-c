// Driving, rivals, contacts, weapons, caravans, the train and the race itself
enum { S_LOADING, S_TITLE, S_MENU, S_CARSEL, S_TRACKSEL, S_HOWTO, S_RACING, S_PAUSED, S_STANDINGS, S_CHAMPION };
enum { M_QUICK, M_CHAMP, M_RANDOM };
enum { W_FRONT, W_REAR, W_HOMING, W_ORBIT, W_MINE, NWEAPON };
static int gameState = S_LOADING, raceMode = M_QUICK;
static struct { int page, idx, car, track, pause; } ui;

typedef struct { char name[24], desc[64], shape[16]; u32 color; int cyl; double maxSpeed, accel, brake, turnSpeed, grip; } CarType;
typedef struct { char name[24], shape[16]; u32 color; } Driver;
static CarType carTypes[32]; static int nCarType;
static Driver drivers[16]; static int nDriver;

typedef struct Car {
    const char *name;
    u32 color;
    char shape[16];
    int cyl, model, look; // model: index in the renderer's list
    double col, row, prevCol, prevRow, angle, speed, vx, vy, maxSpeed, accel, brake, turnSpeed, grip, latGrip, slip, slipSigned;
    double airHeight, vertVel, jumpBaseH, steer, throttle, braking, wheelRot;
    bool airborne, handbrake, hasH, isVan, hasSkid;
    double w, s, prevH, fh, fv, groundVel, scrape, thudAt, squash, skid, skidL[2], skidR[2];
    int pi, deck;
    bool armed;
    int ammo[NWEAPON], weapon, armedLap;
    double armour, wreck, stun, grace, reload, trigger;
    int lap, pathIdx;
    bool crossedStart, reachedFar;
    double wander, lane, stuck, reach;
    struct Car *van, *owner;
} Car;
static Car car, ai[4], vans[5];
static int nAi;
static double carFriction = 8;

typedef struct { bool player; Car *c; const char *name; u32 color; double time; } Result;
static struct {
    int lap, totalLaps, nextGate, passed, nResult, playerPos, carCount;
    double lapStart, best, startAbs, firstFinish, finishedAt, pausedAt;
    bool started, finished, newRecord;
    Result results[5];
} race;
static struct { bool active, go; double start, goTime; int lights; } countdown;
static struct { int raceIdx, nEntry; struct { const char *name; u32 color; bool player; int points, last; } e[8]; } champ;
static struct { double acc; bool show; } wrongWay;
static int playerPathIdx;
static struct { bool weapons, caravans; int diff; double records[NLEVEL]; } opt;
static const struct { const char *name; double pace, calm; } DIFF[] = { { "Easy", 0.84, 2.4 }, { "Normal", 0.92, 1.5 }, { "Hard", 1, 1 } };

static struct { bool left, right, up, down, space, pad; double psteer, pgas, pbrake; bool phand; } in;

typedef struct { int kind; Car *owner, *target; double turn, age, life, damage, col, row, angle, y, speed, base, w, s; int pi, deck; } Shot;
typedef struct { double col, row, y, age; int pi; Car *owner; bool seen; } Mine;
static const struct { const char *name; int ammo; double damage; } WEAPONS[] = { { "Missile", 4, 34 }, { "Rear missile", 3, 34 }, { "Homing missile", 2, 34 }, { "Orbiters", 1, 26 }, { "Mine", 3, 42 } };
#define MAX_SHOTS 24
#define MAX_MINES 24
static Shot shots[MAX_SHOTS]; static int nShot;
static Mine mines[MAX_MINES]; static int nMine;
static struct { bool on; double beep; } lockOn;
static struct { double at; } train;
#define T_WAGON 8.0
#define T_GAP 0.5
#define T_COUNT 13
#define T_SPEED 14.0
#define T_LEN (T_COUNT * (T_WAGON + T_GAP))
#define T_TOP 6.4

// provided by the effects, sound and interface code
static void fx_sparks(double col, double row, double h, int n, double vx, double vy);
static void fx_dust(double col, double row, double h, int n, const double *rgb);
static void fx_smoke(const double *p, double h, double level, double vx, double vy);
static void fx_blast(double col, double row, double y, double size);
static void fx_trail(double col, double row, double y);
static void fx_burn(double col, double row, double y, bool fire);
static void fx_damage(Car *o, double bad);
static void fx_clear(void);
static void skid_add(const double *a, const double *b, double level);
static void view_blowup(Car *o);
static void view_clear_wrecks(void);
static void view_cut(void);
static void view_shake(double k);
static void view_race_cars(void);
static void snd_beep(double f, double dur, int type, double vol, double delay);
static void snd_thud(double k);
static void snd_launch(double vol);
static void snd_explosion(double vol, bool big);
static void snd_silence(void);
static void snd_fanfare(bool win);
static void rumble(double strong, double weak, double ms);
static void toast(const char *t, double ms);
static void start_level(int L, int mode);
static void prefs_save(void);
static const char *nice(const char *s);
enum { SINE, TRIANGLE, SQUARE, SAW };

static double wreck_of(const Car *o) { return o->isVan ? o->owner->wreck : o->wreck; }
static double top_of(const Car *o) { return o->isVan ? o->owner->maxSpeed : o->maxSpeed; }
static bool dazed(const Car *o) { return o->wreck > 0 || o->stun > 0; }
static bool has_finished(const Car *o) { for (int i = 0; i < race.nResult; i++) if (race.results[i].c == o) return true; return false; }
static bool can_be_hit(const Car *o) { return !(o->wreck > 0) && !(o->grace > 0) && !has_finished(o); }
static bool counting_down(void) { return countdown.active && !countdown.go; }
static int racers(Car **l) { int n = 0; l[n++] = &car; for (int i = 0; i < nAi; i++) l[n++] = &ai[i]; return n; }
static int on_road(Car **l) { if (gameState == S_RACING) return racers(l); int n = 0; for (int i = 0; i < nAi; i++) l[n++] = &ai[i]; return n; }

static void locate(Car *o) {
    Proj p = project_near(o->col, o->row, o->pi, 9, false);
    if (fabs(p.w) > wallDist + 5) p = project_near(o->col, o->row, nearest_path(o->col, o->row), 4, false);
    o->pi = p.i; o->w = p.w; o->s = p.s; o->deck = deckAt[p.i];
}
static double ground_at(const Car *o) { return terrain_height(o->col, o->row, o->pi); }
static double altitude(const Car *o) { return o->airborne ? o->jumpBaseH + o->airHeight : ground_at(o); }
static double air_clearance(const Car *o) { return o->airborne ? o->jumpBaseH + o->airHeight - ground_at(o) : 0; }

static void launch(Car *o, double h, double v) { o->vertVel = v; o->airHeight = 0.01; o->jumpBaseH = h; o->airborne = true; }

// ── caravans
#define VAN_L 2.1
#define VAN_FOLD 1.05
static void ball_of(const Car *o, double *b) { b[0] = o->col - cos(o->angle) * o->van->reach; b[1] = o->row - sin(o->angle) * o->van->reach; }
static void straighten(Car *o) {
    Car *v = o->van;
    if (!v) return;
    double b[2], c = cos(o->angle), s = sin(o->angle);
    ball_of(o, b);
    v->angle = o->angle; v->col = v->prevCol = b[0] - c * VAN_L; v->row = v->prevRow = b[1] - s * VAN_L;
    v->vx = c * o->speed; v->vy = s * o->speed; v->speed = o->speed;
    v->slip = v->slipSigned = v->airHeight = v->vertVel = v->jumpBaseH = v->groundVel = v->fv = v->skid = v->scrape = v->squash = 0;
    v->airborne = v->hasH = v->hasSkid = false;
    v->pi = o->pi;
    locate(v);
}
static void hitch_up(Car *o, Car *v) {
    static const struct { const char *s; double r; } H[] = { { "compact", 2.2 }, { "muscle", 2.5 }, { "wedge", 2.3 }, { "formula", 2.4 }, { "cow", 1.55 }, { "pig", 1.75 }, { "police", 2.4 }, { "ambulance", 2.55 }, { "firetruck", 2.85 } };
    o->van = 0;
    if (!opt.caravans) return;
    memset(v, 0, sizeof *v);
    v->owner = o; v->isVan = true; v->reach = 2.2;
    for (int i = 0; i < COUNT(H); i++) if (!strcmp(H[i].s, o->shape)) v->reach = H[i].r;
    v->reach /= 1.42;
    v->model = o->model;
    o->van = v;
    straighten(o);
}
static void towing(Car *o) { if (!opt.caravans) return; o->maxSpeed *= 0.95; o->accel *= 0.88; o->latGrip *= 0.88; }

typedef struct { double col, row, angle; int idx; } Slot;
static const double GRID_SLOTS[2][4][2] = { { { -4.5, 1 }, { -6.5, -1 }, { -10, 1 }, { -12, -1 } }, { { -4.5, 1 }, { -9, -1 }, { -13.5, 1 }, { -18, -1 } } };
static Slot start_slot(int k) {
    const double *g = GRID_SLOTS[opt.caravans][k];
    int i = imod((int)floor(g[0] / pathStep + 0.5), pathCount);
    double o = g[1] * halfW * 0.36;
    Slot s = { path[i][0] + pathN[i][0] * o, path[i][1] + pathN[i][1] * o, atan2(pathT[i][1], pathT[i][0]), i };
    return s;
}
static Slot slot_on_path(int i) { Slot s = { path[i][0], path[i][1], atan2(pathT[i][1], pathT[i][0]), i }; return s; }
static void place_on_grid(Car *o, Slot s) {
    o->col = o->prevCol = s.col; o->row = o->prevRow = s.row; o->angle = s.angle;
    o->speed = o->vx = o->vy = o->slip = o->slipSigned = 0;
    o->airHeight = o->vertVel = o->jumpBaseH = 0;
    o->airborne = o->hasH = o->hasSkid = false;
    o->steer = o->throttle = o->braking = o->groundVel = o->fv = o->wheelRot = 0;
    o->pi = s.idx;
    locate(o);
    straighten(o);
}
static void init_car(void) {
    CarType *t = &carTypes[ui.car];
    memset(&car, 0, sizeof car);
    car.name = "Player"; car.color = t->color; car.cyl = t->cyl; car.model = ui.car;
    strcpy(car.shape, t->shape);
    place_on_grid(&car, start_slot(3));
    car.maxSpeed = t->maxSpeed; car.accel = t->accel; car.brake = t->brake; car.turnSpeed = t->turnSpeed; car.grip = t->grip;
    towing(&car);
    hitch_up(&car, &vans[0]);
}
static void init_ai(bool demo) {
    int roster[16], n = 0;
    for (int i = 0; i < nDriver; i++) if (demo || drivers[i].color != carTypes[ui.car].color) roster[n++] = i;
    int rot = level % n;
    double k = demo ? 1 : DIFF[opt.diff].pace;
    nAi = demo ? 4 : 3;
    for (int i = 0; i < nAi; i++) {
        int d = roster[(i + rot) % n];
        Car *a = &ai[i];
        memset(a, 0, sizeof *a);
        a->name = drivers[d].name; a->color = drivers[d].color; a->model = nCarType + d;
        strcpy(a->shape, drivers[d].shape);
        a->cyl = 4;
        a->maxSpeed = (22.1 + (aiPace - 13) * 0.6 + (2 - i) * 0.7) * k;
        a->latGrip = (22.5 + (aiPace - 13) * 1.8 + (2 - i) * 1.1) * k * k;
        a->grip = 8.5;
        a->wander = rnd01() * 100;
        Slot s = start_slot(i);
        a->pathIdx = s.idx;
        place_on_grid(a, s);
        towing(a);
        hitch_up(a, &vans[i + 1]);
        a->lane = i % 2 ? -1.4 : 1.4;
    }
}

// ── handling shared by everything on wheels
static void slide(Car *o, double dt, double grip, bool flying, bool onTrack) {
    if (flying) grip *= 0.12; else if (!onTrack) grip *= 0.55;
    double hx = cos(o->angle), hy = sin(o->angle), k = 1 - exp(-grip * dt);
    o->vx += (hx * o->speed - o->vx) * k;
    o->vy += (hy * o->speed - o->vy) * k;
    o->slipSigned = o->vy * hx - o->vx * hy;
    o->slip = fabs(o->slipSigned);
    o->col = clampd(o->col + o->vx * dt, 1, MAP_SIZE - 1);
    o->row = clampd(o->row + o->vy * dt, 1, MAP_SIZE - 1);
    locate(o);
}
static void hit_barrier(Car *o, double dt, bool isPlayer) {
    double lim = wallDist - 0.85, d = fabs(o->w);
    o->scrape = MAXV(0, o->scrape - dt * 5);
    if (d <= lim) return;
    double *c = path[o->pi], *q = path[(o->pi + 1) % pathCount], l = hypot(q[0] - c[0], q[1] - c[1]);
    if (!l) l = 1;
    double nx = -(q[1] - c[1]) / l * signd(o->w), ny = (q[0] - c[0]) / l * signd(o->w);
    o->col -= nx * (d - lim); o->row -= ny * (d - lim);
    double vn = o->vx * nx + o->vy * ny;
    if (vn <= 0) return;
    double v0 = hypot(o->vx, o->vy);
    o->vx -= nx * vn * 1.28; o->vy -= ny * vn * 1.28;
    double keep = MAXV(0.35, 1 - vn / (v0 + 0.01) * 0.75);
    o->speed *= 1 - (1 - keep) * MINV(1, vn / 5) - 0.35 * dt;
    double da = ang_diff(atan2(o->vy, o->vx) - o->angle);
    if (fabs(da) < 1.4) o->angle += da * MINV(0.5, 0.06 + vn * 0.03);
    o->scrape = 1;
    double force = MINV(1, vn / 14);
    if (vn > 1.2) fx_sparks(o->col + nx * 0.7, o->row + ny * 0.7, ground_at(o) + 1.2, (int)(2.5 + force * 14), o->vx, o->vy);
    if (isPlayer && vn > 2.5 && now_ms() - o->thudAt > 250) {
        o->thudAt = now_ms();
        snd_thud(0.25 + force * 0.75);
        rumble(force * 0.6, force * 0.8, 200);
        view_shake(force);
    }
}
static double ramp_at(const Car *o) {
    if (!nRamp || fabs(o->w) > halfW - 0.6) return 0;
    for (int i = 0; i < nRamp; i++) {
        double ds = o->s - ramps[i];
        if (ds > trackLen / 2) ds -= trackLen;
        if (ds < -trackLen / 2) ds += trackLen;
        if (ds > -1.3 && ds <= 0.3) return 9;
    }
    return 0;
}
static bool going_forward(const Car *o) { int i = (int)floor(o->s / pathStep) % pathCount; return pathT[i][0] * o->vx + pathT[i][1] * o->vy > 0; }
static void update_vertical(Car *o, double dt, double g, bool isPlayer) {
    static const double GREY[3] = { 150, 145, 138 };
    double h = ground_at(o);
    if (!o->airborne) {
        double gv = o->hasH ? clampd((h - o->prevH) / dt, -40, 14) : 0, was = o->groundVel, ramp = ramp_at(o), sf = o->speed / top_of(o);
        if (ramp && sf > 0.25 && o->speed > 0 && going_forward(o)) launch(o, h, MINV(ramp * (0.5 + MINV(sf, 1.1)), 15));
        else {
            o->fv -= g * dt;
            o->fh = (o->hasH ? o->fh : h) + o->fv * dt;
            if (o->fh <= h) { o->fh = h; o->fv = lerpd(was, gv, 0.35); }
            else if (o->fh > h + 0.14) launch(o, o->fh, clampd(o->fv, -4, 11));
            o->groundVel = lerpd(was, gv, 0.35);
        }
        if (!o->hasH && ramp) o->fh = h;
        o->prevH = h;
        o->hasH = true;
        if (!o->airborne) return;
    }
    o->vertVel -= g * dt;
    o->airHeight += o->vertVel * dt;
    if (o->jumpBaseH + o->airHeight <= h) {
        double impact = -o->vertVel;
        if (impact > 6) {
            fx_dust(o->col, o->row, h, (int)ceil(MINV(14, impact)), GREY);
            o->squash = MINV(1, impact / 16);
            if (isPlayer) { snd_thud(MINV(1, impact / 18) * 0.6); view_shake(MINV(0.6, impact / 26)); }
        }
        o->airborne = false;
        o->airHeight = o->vertVel = o->jumpBaseH = 0;
        o->prevH = o->fh = h;
        o->hasH = true;
        o->groundVel = o->fv = 0;
    }
}
static void tyre_effects(Car *o, double dt, bool onTrack, bool hb) {
    bool flying = air_clearance(o) > 0.1, spin = o->throttle > 0.6 && o->speed > 0.5 && o->speed < 6, lock = o->braking > 0.6 && o->speed > 9;
    double lv = 0;
    if (!flying) { lv = smoothd(2.2, 6, o->slip); if (hb && o->speed > 5) lv = MAXV(lv, 0.8); if (spin) lv = MAXV(lv, 0.55); if (lock) lv = MAXV(lv, 0.4); }
    o->skid = lv;
    if (lv < 0.05 || !onTrack) o->hasSkid = false;
    else {
        double c = cos(o->angle), s = sin(o->angle), f = o->isVan ? 0 : -0.92, w = o->isVan ? 0.62 : 0.56;
        double L[2] = { o->col + c * f + s * w, o->row + s * f - c * w }, R[2] = { o->col + c * f - s * w, o->row + s * f + c * w };
        double d = o->hasSkid ? hypot(L[0] - o->skidL[0], L[1] - o->skidL[1]) : 9;
        if (d < 2 && d > 0.12 && !o->deck) { skid_add(o->skidL, L, lv); skid_add(o->skidR, R, lv); }
        if (d >= 2 || d > 0.12) { memcpy(o->skidL, L, sizeof L); memcpy(o->skidR, R, sizeof R); }
        o->hasSkid = true;
        if (lv > 0.25 && rnd01() < dt * 46 * lv) fx_smoke(rnd01() < 0.5 ? L : R, ground_at(o), lv, o->vx, o->vy);
    }
    if (!onTrack && !flying && fabs(o->speed) > 5 && rnd01() < dt * 34) {
        double x = o->col - cos(o->angle), y = o->row - sin(o->angle);
        fx_dust(x, y, terrain_height(o->col, o->row, o->pi), 1, look.dust);
    }
}

// ── the player
static void update_gates(void);
static void update_car(double dt) {
    car.prevCol = car.col; car.prevRow = car.row;
    bool flying = air_clearance(&car) > 0.25, onTrack = on_tarmac(car.col, car.row, car.pi), digital = false;
    double steer = 0;
    if (in.left) { steer -= 1; digital = true; }
    if (in.right) { steer += 1; digital = true; }
    if (in.pad && fabs(in.psteer) > 0) { steer = in.psteer; digital = false; }
    if (car.wreck > 0) steer = 0;
    car.steer += (steer - car.steer) * MINV(1, dt * (digital ? 13 : 24));
    double sf = MINV(1, fabs(car.speed) / car.maxSpeed), turnMul = 0.4 + 0.7 * smoothd(0, 1, sf), roll = MINV(1, fabs(car.speed) / 3) * (car.speed < 0 ? -1 : 1);
    car.handbrake = in.space || in.phand;
    bool hb = car.handbrake && !flying && car.speed > 4;
    car.angle += car.steer * car.turnSpeed * turnMul * dt * roll * (flying ? 0.2 : 1) * (hb ? 1.25 : 1);

    double gas = in.up, brk = in.down;
    if (in.pad) { if (in.pgas > 0.05) gas = MAXV(gas, in.pgas); if (in.pbrake > 0.05) brk = MAXV(brk, in.pbrake); }
    if (dazed(&car)) { gas = brk = 0; car.speed *= exp(-dt * (car.wreck > 0 ? 4 : 0.8)); }
    car.throttle = gas;
    car.braking = brk > 0 && car.speed > 0.5 ? brk : 0;
    if (!flying) {
        if (brk > 0) car.speed -= car.brake * brk * dt * (car.speed > 0 ? 1 : 0.45);
        else if (gas > 0) car.speed += car.accel * gas * 1.15 * (1 - pow(sf, 6)) * dt * (car.speed < 0 ? 1.8 : 1);
        else car.speed -= signd(car.speed) * MINV(fabs(car.speed), carFriction * dt);
        if (hb) car.speed -= car.speed * 0.55 * dt;
    }
    double top = onTrack || flying ? car.maxSpeed : car.maxSpeed * 0.5;
    if (car.speed > top) car.speed += (top - car.speed) * MINV(1, 3 * dt);
    car.speed = MAXV(-car.maxSpeed * 0.3, car.speed);
    if (!flying) {
        double h0 = ground_at(&car), h1 = terrain_height(car.col + cos(car.angle) * 0.6, car.row + sin(car.angle) * 0.6, car.pi);
        car.speed -= clampd(h1 - h0, -0.4, 0.4) * 16 * dt;
    }
    slide(&car, dt, car.grip * gripMul * (hb ? 0.24 : 1), flying, onTrack);
    if (car.slip > 3 && !flying) car.speed *= 1 - MINV(0.5, car.slip * 0.02) * dt * (hb ? 1.5 : 3);
    hit_barrier(&car, dt, true);
    update_vertical(&car, dt, 30, true);
    tyre_effects(&car, dt, onTrack, hb);
    update_gates();
}
// After the flag the player's car is driven round by itself
static void coast(Car *o, double dt) {
    playerPathIdx = nearest_path_near(o->col, o->row, playerPathIdx, 20);
    double t[2];
    line_point(playerPathIdx + 14 + (int)floor(o->speed * 0.5 + 0.5), 0, t);
    double turn = clampd(ang_diff(atan2(t[1] - o->row, t[0] - o->col) - o->angle) * 4, -2.4, 2.4);
    o->angle += turn * dt;
    o->steer = lerpd(o->steer, turn / 2.4, dt * 8);
    o->speed += (9 - o->speed) * MINV(1, dt * 0.9);
    o->braking = o->speed > 11;
    o->throttle = 0;
    slide(o, dt, 8, false, true);
    hit_barrier(o, dt, false);
    update_vertical(o, dt, 30, false);
    o->skid = 0;
    o->hasSkid = false;
}

// ── race bookkeeping
static bool segs_cross(double ax, double ay, double bx, double by, double cx, double cy, double dx, double dy) {
    double ux = bx - ax, uy = by - ay, vx = dx - cx, vy = dy - cy, den = ux * vy - uy * vx;
    if (fabs(den) < 0.0001) return false;
    double t = ((cx - ax) * vy - (cy - ay) * vx) / den, u = ((cx - ax) * uy - (cy - ay) * ux) / den;
    return t >= 0 && t <= 1 && u >= 0 && u <= 1;
}
static bool crossed(const Car *o, const Gate *g) {
    return segs_cross(o->prevCol, o->prevRow, o->col, o->row, g->col + g->nx * g->dPos, g->row + g->ny * g->dPos, g->col - g->nx * g->dNeg, g->row - g->ny * g->dNeg);
}
static double progress_of(int idx, int lap) { return lap + (double)imod(idx, pathCount) / pathCount * 0.999; }
static double finish_window(void) { return opt.weapons ? 20000 : 10000; }
static void add_result(Car *o, double t) { if (race.nResult < 5) { Result r = { o == &car, o, o->name, o->color, t }; race.results[race.nResult++] = r; } }
static int by_time(const void *a, const void *b) { double x = ((const Result *)a)->time, y = ((const Result *)b)->time; return x < y ? -1 : x > y; }
static int sorted_results(Result *o) {
    memcpy(o, race.results, sizeof race.results);
    // stable: nobody shares a time except those who didn't finish
    for (int i = 0; i < race.nResult; i++) if (!isfinite(o[i].time)) o[i].time = 1e12 + i;
    qsort(o, race.nResult, sizeof *o, by_time);
    for (int i = 0; i < race.nResult; i++) if (o[i].time >= 1e12) o[i].time = INFINITY;
    return race.nResult;
}
static void finalize_race(void) {
    static const int PTS[] = { 10, 6, 3, 1 };
    if (race.finished) return;
    Car *l[5];
    int n = racers(l), rank = 0;
    for (int i = 0; i < n; i++) if (!has_finished(l[i])) add_result(l[i], INFINITY);
    race.finished = true;
    race.finishedAt = now_ms();
    Result r[5];
    n = sorted_results(r);
    for (int i = 0; i < champ.nEntry; i++) champ.e[i].last = 0;
    for (int i = 0; i < n; i++) {
        if (r[i].player) rank = i;
        if (raceMode != M_CHAMP) continue;
        int p = isfinite(r[i].time) && i < 4 ? PTS[i] : 0, k = 0;
        while (k < champ.nEntry && strcmp(champ.e[k].name, r[i].name)) k++;
        if (k == champ.nEntry && k < COUNT(champ.e)) { champ.nEntry++; champ.e[k].name = r[i].name; champ.e[k].color = r[i].color; champ.e[k].player = r[i].player; champ.e[k].points = 0; }
        if (k < COUNT(champ.e)) { champ.e[k].last = p; champ.e[k].points += p; }
    }
    snd_fanfare(rank == 0);
}
static void update_gates(void) {
    if (!nGate) return;
    if (!crossed(&car, &gates[race.nextGate])) return;
    double now = now_ms();
    if (race.nextGate == 0) {
        if (race.started && race.passed >= nGate - 1) {
            double t = now - race.lapStart;
            if (t < race.best) race.best = t;
            if (t < opt.records[level]) { opt.records[level] = t; race.newRecord = true; prefs_save(); }
            race.lap++;
            if (race.lap < race.totalLaps) { snd_beep(660, 0.1, TRIANGLE, 0.18, 0); snd_beep(990, 0.16, TRIANGLE, 0.18, 0.1); }
            if (race.lap >= race.totalLaps && !race.finished) {
                if (!has_finished(&car)) { add_result(&car, now - race.startAbs); if (!race.firstFinish) race.firstFinish = now; }
                if (race.nResult >= 1 + nAi) finalize_race();
            }
        }
        race.started = true;
        race.lapStart = now;
        race.passed = 0;
    } else race.passed++;
    race.nextGate = (race.nextGate + 1) % nGate;
}
static bool gate_passed(int i) {
    if (!race.started || i == 0) return false;
    if (race.nextGate == 0) return race.passed >= nGate - 1 || i <= race.passed;
    return i < race.nextGate;
}
static void update_progress(void) {
    int prev = playerPathIdx, total = pathCount;
    playerPathIdx = nearest_path_near(car.col, car.row, prev, 30);
    double delta = playerPathIdx - prev;
    if (delta > total / 2.0) delta -= total;
    if (delta < -total / 2.0) delta += total;
    if (fabs(car.speed) > 4) { wrongWay.acc = clampd(wrongWay.acc + delta, -40, 10); if (delta > 0) wrongWay.acc = MINV(10, wrongWay.acc + 0.5); }
    else if (wrongWay.acc < 0) wrongWay.acc += 0.2;
    wrongWay.show = wrongWay.acc < -12;
    // finishers rank by time, the rest by how far they have come
    double mine = progress_of(playerPathIdx, race.lap), myTime = -1;
    for (int i = 0; i < race.nResult; i++) if (race.results[i].player) myTime = race.results[i].time;
    int pos = 1;
    for (int i = 0; i < nAi; i++) {
        double t = -1;
        for (int k = 0; k < race.nResult; k++) if (race.results[k].c == &ai[i]) t = race.results[k].time;
        if (t >= 0 ? myTime < 0 || t < myTime : myTime < 0 && progress_of(ai[i].pathIdx, ai[i].lap) > mine) pos++;
    }
    race.playerPos = pos;
    race.carCount = nAi + 1;
}
static void update_countdown(void) {
    if (!countdown.active) return;
    double e = (now_ms() - countdown.start) / 1000;
    int was = countdown.lights;
    if (e < 4) countdown.lights = (int)e;
    else {
        if (!countdown.go) { countdown.go = true; countdown.goTime = race.startAbs = now_ms(); snd_beep(660, 0.5, SQUARE, 0.3, 0); }
        if (now_ms() - countdown.goTime > 1000) countdown.active = false;
    }
    if (countdown.lights > was) snd_beep(330, 0.18, SQUARE, 0.3, 0);
}

// ── the train
static double train_head(void) { return rail.y0 + train.at; }
static void reset_train(void) {
    if (!rail.on) return;
    if (rail.jump < 0) { train.at = 60; return; }
    double cycle = MAP_SIZE + T_LEN + 25, eta = 5.5 + 4 * (PACE - 1) + rail.jump * pathStep / 19;
    train.at = fmod(fmod(path[rail.jump][1] + 30 - rail.y0 - T_SPEED * eta, cycle) + cycle, cycle);
}
static bool train_hits(double col, double row, int deck, double alt) {
    if (rail.jump < 0 || deck || fabs(col - rail.x) > 1.9) return false;
    double h = train_head();
    return row < h + 0.8 && row > h - T_LEN - 0.8 && alt < rail.z + T_TOP;
}
static void knock_back(Car *o) {
    fx_sparks(o->col, o->row, altitude(o) + 1, 14, 0, T_SPEED);
    if (o == &car) { snd_thud(1); rumble(0.8, 1, 300); view_shake(1); view_cut(); }
    int i = imod(rail.jump - (int)floor(30 / pathStep + 0.5), pathCount);
    place_on_grid(o, slot_on_path(i));
    o->speed = 12; o->vx = pathT[i][0] * 12; o->vy = pathT[i][1] * 12;
    if (o == &car) playerPathIdx = i; else o->pathIdx = i;
}
static void move_train(double dt) {
    if (!rail.on) return;
    train.at += T_SPEED * dt;
    if (train.at > MAP_SIZE + T_LEN + 25) train.at = 0;
    Car *l[5];
    int n = on_road(l);
    for (int i = 0; i < n; i++) if (train_hits(l[i]->col, l[i]->row, l[i]->deck, altitude(l[i]))) knock_back(l[i]);
}

// ── weapons
static double earshot(double col, double row) { return clampd(1.1 - hypot(col - car.col, row - car.row) / 60, 0, 1); }
static void reset_weapons(void) {
    nShot = nMine = 0;
    lockOn.on = false;
    view_clear_wrecks();
    Car *l[5];
    int n = racers(l);
    for (int i = 0; i < n; i++) {
        Car *o = l[i];
        o->armed = opt.weapons;
        for (int k = 0; k < NWEAPON; k++) o->ammo[k] = WEAPONS[k].ammo;
        o->armour = 100; o->weapon = 0; o->armedLap = 0;
        o->stun = o->wreck = o->grace = o->reload = 0;
        o->trigger = 5 + rnd01() * 5;
    }
}
static void cycle_weapon(int dir, int to) {
    if (!car.armed || race.finished) return;
    if (to >= 0) car.weapon = to;
    else {
        int i = car.weapon;
        for (int k = 0; k < NWEAPON; k++) { i = imod(i + dir, NWEAPON); if (car.ammo[i]) break; }
        car.weapon = i;
    }
    snd_beep(720, 0.05, TRIANGLE, 0.12, 0);
}
static double aim_from(Car *o, int back) {
    double a0 = o->angle + (back < 0 ? PI : 0), best = 0, bd = 30;
    Car *l[5];
    int n = racers(l);
    for (int i = 0; i < n; i++) {
        Car *t = l[i];
        if (t == o || !can_be_hit(t) || fabs(altitude(t) - altitude(o)) > 3) continue;
        double d = hypot(t->col - o->col, t->row - o->row), T = d / (back > 0 ? 38 : 30), a = ang_diff(atan2(t->row + t->vy * T - o->row, t->col + t->vx * T - o->col) - a0);
        if (d < bd && fabs(a) < 0.16) { bd = d; best = a; }
    }
    return a0 + best;
}
static Car *car_ahead(Car *o, double reach) {
    Car *l[5], *best = 0;
    int n = racers(l);
    double bd = reach / pathStep;
    for (int i = 0; i < n; i++) { int d = imod(l[i]->pi - o->pi, pathCount); if (l[i] != o && d > 2 && d < bd && !has_finished(l[i])) { bd = d; best = l[i]; } }
    return best;
}
static void shot_locate(Shot *m) {
    Proj p = project_near(m->col, m->row, m->pi, 9, false);
    if (fabs(p.w) > wallDist + 5) p = project_near(m->col, m->row, nearest_path(m->col, m->row), 4, false);
    m->pi = p.i; m->w = p.w; m->s = p.s; m->deck = deckAt[p.i];
}
static bool fire_weapon(Car *o, int w) {
    if (!o->armed || gameState != S_RACING || race.finished || counting_down() || dazed(o) || o->reload > 0 || has_finished(o)) return false;
    double c = cos(o->angle), s = sin(o->angle);
    bool blocked = !o->ammo[w] || (w == W_MINE ? air_clearance(o) > 0.25 || nMine >= MAX_MINES || (rail.on && !o->deck && fabs(o->col - rail.x) < 5) : nShot >= MAX_SHOTS - 1);
    if (blocked) { if (o == &car) snd_beep(150, 0.09, SQUARE, 0.12, 0); return false; }
    o->ammo[w]--;
    o->reload = 0.4;
    if (w == W_MINE) {
        Car *v = o->van;
        Mine m = { v ? v->col - cos(v->angle) * 2 : o->col - c * 2.1, v ? v->row - sin(v->angle) * 2 : o->row - s * 2.1, 0, 0, o->pi, o, rnd01() < 0.6 };
        m.pi = project_near(m.col, m.row, m.pi, 9, false).i;
        m.y = terrain_height(m.col, m.row, m.pi);
        mines[nMine++] = m;
        if (o == &car) snd_beep(240, 0.12, SQUARE, 0.14, 0);
    } else if (w == W_ORBIT) {
        for (int k = 0; k < 2; k++) { Shot m = { w, o, 0, k * PI, 0, 7, WEAPONS[w].damage, o->col, o->row, 0, altitude(o) + 1.4, 0, 0, 0, 0, o->pi, 0 }; shots[nShot++] = m; }
        snd_launch(earshot(o->col, o->row));
    } else {
        int back = w == W_REAR ? -1 : 1;
        double off = back < 0 && o->van ? 5 : 1.7;
        Shot m = { 0 };
        m.kind = w; m.owner = o; m.damage = WEAPONS[w].damage; m.life = w == W_HOMING ? 6 : 2.4; m.target = w == W_HOMING ? car_ahead(o, 110) : 0; m.pi = o->pi;
        m.col = o->col + c * back * off; m.row = o->row + s * back * off; m.angle = aim_from(o, back);
        m.speed = w == W_HOMING ? 36 : back > 0 ? MAXV(38, o->speed + 18) : 30;
        m.y = m.base = altitude(o) + 1.2;
        shot_locate(&m);
        shots[nShot++] = m;
        snd_launch(earshot(o->col, o->row));
    }
    if (o == &car && !o->ammo[w]) cycle_weapon(1, -1);
    return true;
}
static void hit_car(Car *o, double damage, Car *by) {
    if (!can_be_hit(o)) return;
    char t[96];
    o->armour = MAXV(0, o->armour - damage);
    o->speed *= 0.4; o->vx *= 0.55; o->vy *= 0.55;
    if (!o->airborne) launch(o, ground_at(o), 5);
    bool dead = o->armour <= 0;
    if (dead) {
        o->wreck = 3.6;
        o->stun = 0;
        view_blowup(o);
        snd_explosion(earshot(o->col, o->row), true);
        if (o == &car) { if (by == &car) toast("Wrecked by your own weapon", 2200); else { sprintf(t, "%s wrecked you", nice(by->name)); toast(t, 2200); } }
        else if (by == &car) { sprintf(t, "You wrecked %s", nice(o->name)); toast(t, 2200); }
    } else { o->stun = 0.9; o->grace = 1.5; }
    if (o == &car) { rumble(1, 1, dead ? 500 : 250); view_shake(dead ? 1 : 0.7); }
}
static void explode(double col, double row, double y, double size) { fx_blast(col, row, y, size); snd_explosion(earshot(col, row) * (size > 1 ? 1 : 0.75), false); }
static bool touches(const Shot *m, const Car *b) {
    double dx = m->col - b->col, dy = m->row - b->row, c = cos(b->angle), s = sin(b->angle), f = dx * c + dy * s, l = -dx * s + dy * c;
    return hypot(f - clampd(f, -1, 1), l) <= 0.95 && fabs(altitude(b) + 1 - m->y) <= 2.6;
}
static bool move_shot(Shot *m, double dt) {
    Car *l[5];
    int n = racers(l);
    m->age += dt;
    if (m->kind == W_ORBIT) {
        if (m->age > m->life || m->owner->wreck > 0 || has_finished(m->owner)) return false;
        m->turn += dt * 5.5;
        double r = 3 * smoothd(0, 0.5, m->age);
        m->col = m->owner->col + cos(m->turn) * r; m->row = m->owner->row + sin(m->turn) * r;
        m->angle = m->turn + PI / 2;
        m->y = altitude(m->owner) + 1.4;
    } else {
        if (m->kind == W_HOMING) {
            Car *t = m->target;
            if (t && has_finished(t)) m->target = 0;
            double p[2];
            if (t && hypot(t->col - m->col, t->row - m->row) < 13 && fabs(altitude(t) - m->y) < 4) { p[0] = t->col; p[1] = t->row; }
            else line_point(m->pi + (int)floor(8 / pathStep + 0.5), 0, p);
            m->angle += clampd(ang_diff(atan2(p[1] - m->row, p[0] - m->col) - m->angle) * 9, -5, 5) * dt;
            if (m->target == &car) lockOn.on = true;
        }
        m->col = clampd(m->col + cos(m->angle) * m->speed * dt, 1, MAP_SIZE - 1);
        m->row = clampd(m->row + sin(m->angle) * m->speed * dt, 1, MAP_SIZE - 1);
        shot_locate(m);
        m->y = m->base = MAXV(terrain_height(m->col, m->row, m->pi) + 1.2, m->y - 9 * dt);
        if (m->age > m->life || fabs(m->w) > wallDist - 0.4 || (rail.on && train_hits(m->col, m->row, m->deck, m->y))) { explode(m->col, m->row, m->y, 0.8); return false; }
    }
    if (rnd01() < dt * (m->kind == W_ORBIT ? 25 : 70)) fx_trail(m->col - cos(m->angle) * 0.5, m->row - sin(m->angle) * 0.5, m->y);
    for (int i = 0; i < n; i++) {
        Car *o = l[i];
        if (o == m->owner || !can_be_hit(o) || (!touches(m, o) && !(o->van && touches(m, o->van)))) continue;
        explode(m->col, m->row, m->y, 1);
        hit_car(o, m->damage, m->owner);
        return false;
    }
    return true;
}
static void recover(Car *o) {
    int i = o->pi;
    double p[2];
    line_point(i, 0, p);
    Slot s = { p[0], p[1], atan2(pathT[i][1], pathT[i][0]), i };
    place_on_grid(o, s);
    o->wreck = 0; o->armour = 100; o->grace = 2; o->speed = 9;
    o->vx = pathT[i][0] * 9; o->vy = pathT[i][1] * 9;
    if (o == &car) view_cut();
}
static void ai_trigger(Car *a, double dt) {
    a->trigger -= dt;
    if (a->trigger > 0 || !race.started || dazed(a) || has_finished(a)) return;
    a->trigger = 0.25;
    Car *l[5];
    int n = racers(l), pick[24], np = 0;
    double c = cos(a->angle), s = sin(a->angle);
    for (int i = 0; i < n; i++) {
        Car *o = l[i];
        if (o == a || !can_be_hit(o) || fabs(altitude(o) - altitude(a)) > 3) continue;
        double dx = o->col - a->col, dy = o->row - a->row, f = dx * c + dy * s, q = fabs(-dx * s + dy * c);
        if (f > 5 && f < 26 && q < 0.6 + f * 0.09 && a->ammo[W_FRONT]) pick[np++] = W_FRONT;
        if (f < -4 && f > -20 && q < 0.6 - f * 0.08 && a->ammo[W_REAR]) pick[np++] = W_REAR;
        if (f < -4 && f > -15 && q < 3 && a->ammo[W_MINE]) pick[np++] = W_MINE;
        if (hypot(dx, dy) < 4.5 && a->ammo[W_ORBIT]) pick[np++] = W_ORBIT;
    }
    if (a->ammo[W_HOMING] && rnd01() < 0.06) { Car *t = car_ahead(a, 70); if (t && can_be_hit(t)) pick[np++] = W_HOMING; }
    if (np && fire_weapon(a, pick[(int)(rnd01() * np)])) a->trigger = (8 + rnd01() * 8) * DIFF[opt.diff].calm;
}
static void update_weapons(double dt) {
    if (!car.armed || gameState != S_RACING || counting_down()) return;
    Car *l[5];
    int n = racers(l);
    for (int i = 0; i < n; i++) {
        Car *o = l[i];
        o->reload = MAXV(0, o->reload - dt); o->grace = MAXV(0, o->grace - dt); o->stun = MAXV(0, o->stun - dt);
        if (o->wreck > 0) {
            o->wreck -= dt;
            if (rnd01() < dt * 40) fx_burn(o->col, o->row, altitude(o) + 1.5, true);
            if (o->wreck <= 0) recover(o);
        } else if (o->armour < 100) { double bad = 1 - o->armour / 100; if (rnd01() < dt * (26 + 34 * bad)) fx_damage(o, bad); }
        int lap = o == &car ? race.lap : o->lap;
        if (lap > o->armedLap) {
            o->armedLap = lap;
            for (int k = 0; k < NWEAPON; k++) o->ammo[k] = MINV(WEAPONS[k].ammo, o->ammo[k] + 1);
            if (o == &car && lap < race.totalLaps) toast("Rearmed", 1100);
        }
    }
    for (int i = 0; i < nAi; i++) ai_trigger(&ai[i], dt);
    lockOn.on = false;
    for (int i = nShot - 1; i >= 0; i--) if (!move_shot(&shots[i], dt)) { memmove(&shots[i], &shots[i + 1], (nShot - i - 1) * sizeof *shots); nShot--; }
    if (lockOn.on && (lockOn.beep -= dt) <= 0) { lockOn.beep = 0.28; snd_beep(1500, 0.07, SQUARE, 0.1, 0); }
    for (int i = nMine - 1; i >= 0; i--) {
        Mine *m = &mines[i];
        m->age += dt;
        for (int k = 0; k < n; k++) {
            Car *o = l[k];
            double d = MINV(hypot(o->col - m->col, o->row - m->row), o->van ? hypot(o->van->col - m->col, o->van->row - m->row) : 9);
            if (m->age < (o == m->owner ? 1.5 : 0.3) || d > 1.35 || fabs(altitude(o) - m->y) > 1.5 || !can_be_hit(o)) continue;
            Car *by = m->owner;
            explode(m->col, m->row, m->y, 1.2);
            memmove(m, m + 1, (nMine - i - 1) * sizeof *m);
            nMine--;
            hit_car(o, WEAPONS[W_MINE].damage, by);
            break;
        }
    }
}

// ── rivals
static void update_ai(double dt) {
    bool racing = gameState == S_RACING;
    Car *others[10];
    int no = on_road(others), nf = no;
    for (int i = 0; i < nf; i++) if (others[i]->van) others[no++] = others[i]->van;
    for (int q = 0; q < nAi; q++) {
        Car *a = &ai[q];
        a->prevCol = a->col; a->prevRow = a->row;
        a->pathIdx = nearest_path_near(a->col, a->row, a->pathIdx, 14);
        bool flying = air_clearance(a) > 0.25;
        a->wander += dt;
        double want = sin(a->wander * 0.23) * 1.1, c = cos(a->angle), s = sin(a->angle), boxed = 1;
        for (int i = 0; i < no; i++) {
            Car *o = others[i];
            if (o == a || o == a->van) continue;
            double dx = o->col - a->col, dy = o->row - a->row, fwd = dx * c + dy * s, lat = -dx * s + dy * c;
            if (fwd > 0 && fwd < 8 && fabs(lat) < 2.1) { want = a->lane + (lat > 0 ? -2.6 : 2.6); if (fwd < 3.4 && fabs(lat) < 1.1 && o->speed < a->speed) boxed = 0.9; }
        }
        for (int i = 0; i < nMine; i++) {
            Mine *m = &mines[i];
            double dx = m->col - a->col, dy = m->row - a->row, fwd = dx * c + dy * s, lat = -dx * s + dy * c;
            if (m->seen && fwd > 0 && fwd < 13 && fabs(lat) < 1.9) want = a->lane + (lat > 0 ? -2.6 : 2.6);
        }
        a->lane += (clampd(want, -3.2, 3.2) - a->lane) * MINV(1, dt * 1.8);
        double t[2];
        line_point(a->pathIdx + (int)floor((3.2 + a->speed * 0.26) / pathStep + 0.5), a->lane, t);
        double turn = clampd(ang_diff(atan2(t[1] - a->row, t[0] - a->col) - a->angle) * 5.5, -2.9, 2.9);
        if (!flying) a->angle += turn * dt * MINV(1, a->speed / 3);
        a->steer = lerpd(a->steer, clampd(turn / 2.2, -1, 1), MINV(1, dt * 10));
        double v = a->maxSpeed, g = sqrt(a->latGrip * gripMul);
        for (int k = 0; k < 44; k += 4) { double cap = lineSpeed[(a->pathIdx + k) % pathCount] * g; v = MINV(v, sqrt(cap * cap + 2 * 17 * MAXV(0, k * pathStep - 1.5))); }
        if (racing && race.started) v *= 1 - clampd((progress_of(a->pathIdx, a->lap) - progress_of(playerPathIdx, race.lap)) * 0.22, -0.045, 0.06);
        v *= boxed;
        if (dazed(a)) v = a->wreck > 0 ? 0 : a->speed * 0.9;
        double dv = v - a->speed;
        a->braking = dv < -1.5;
        a->throttle = dv > 0;
        if (!flying) a->speed += clampd(dv * 4, -24, a->speed < 6 ? 15 : 11) * dt;
        a->speed = MAXV(0, a->speed);
        bool onTrack = on_tarmac(a->col, a->row, a->pi);
        slide(a, dt, a->grip, flying, onTrack);
        hit_barrier(a, dt, false);
        update_vertical(a, dt, 30, false);
        tyre_effects(a, dt, onTrack, false);
        a->stuck = a->speed < 1.5 && !dazed(a) ? a->stuck + dt : 0;
        if (a->stuck > 3) {
            int i = (a->pathIdx + 4) % pathCount;
            line_point(i, 0, t);
            a->col = t[0]; a->row = t[1]; a->angle = atan2(pathT[i][1], pathT[i][0]); a->speed = 6; a->stuck = 0; a->pi = i;
            locate(a);
            straighten(a);
        }
        double rel = (double)a->pathIdx / pathCount;
        if (rel > 0.4 && rel < 0.7) a->reachedFar = true;
        if (nGate && !race.finished && crossed(a, &gates[0])) {
            if (a->crossedStart && a->reachedFar) {
                a->lap++;
                a->reachedFar = false;
                if (racing && a->lap >= race.totalLaps && !has_finished(a)) {
                    add_result(a, now_ms() - race.startAbs);
                    if (!race.firstFinish) race.firstFinish = now_ms();
                    if (race.nResult >= 1 + nAi) finalize_race();
                }
            }
            a->crossedStart = true;
        }
    }
}
static void collisions(void) {
    Car *all[10];
    int n = on_road(all), nf = n;
    for (int i = 0; i < nf; i++) if (all[i]->van) all[n++] = all[i]->van;
    const double R = 0.74, OFF[2] = { 0.72, -0.72 };
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) {
        Car *a = all[i], *b = all[j];
        if (a->van == b || fabs(a->col - b->col) > 4 || fabs(a->row - b->row) > 4 || fabs(altitude(a) - altitude(b)) > 3) continue;
        for (int p = 0; p < 2; p++) for (int q = 0; q < 2; q++) {
            double ax = a->col + cos(a->angle) * OFF[p], ay = a->row + sin(a->angle) * OFF[p], bx = b->col + cos(b->angle) * OFF[q], by = b->row + sin(b->angle) * OFF[q];
            double dx = bx - ax, dy = by - ay, d = hypot(dx, dy);
            if (d >= R * 2 || d < 0.001) continue;
            double nx = dx / d, ny = dy / d, pen = R * 2 - d;
            a->col -= nx * pen * 0.5; a->row -= ny * pen * 0.5; b->col += nx * pen * 0.5; b->row += ny * pen * 0.5;
            double rel = (a->vx - b->vx) * nx + (a->vy - b->vy) * ny;
            if (rel <= 0) continue;
            double imp = rel * 0.62;
            for (int k = 0; k < 2; k++) {
                Car *o = k ? b : a;
                double sg = k ? 1 : -1, off = k ? OFF[q] : OFF[p], c, s;
                o->vx += nx * imp * sg; o->vy += ny * imp * sg;
                c = cos(o->angle); s = sin(o->angle);
                o->speed += (nx * c + ny * s) * imp * sg * 0.8;
                o->angle += clampd((c * ny - s * nx) * sg * off * imp * 0.02, -0.12, 0.12);
            }
            if (rel > 3) {
                fx_sparks((ax + bx) / 2, (ay + by) / 2, ground_at(a) + 1, (int)ceil(MINV(12, rel)), a->vx, a->vy);
                if (a == &car && gameState == S_RACING && now_ms() - car.thudAt > 250) { car.thudAt = now_ms(); snd_thud(MINV(1, rel / 16)); rumble(0.3, 0.45, 110); view_shake(MINV(0.5, rel / 24)); }
            }
        }
    }
}
static bool keep_inside(Car *v) {
    double over = fabs(v->w) - (wallDist - 0.8);
    if (over <= 0) return false;
    double *p = path[v->pi], *q = path[(v->pi + 1) % pathCount], l = hypot(q[0] - p[0], q[1] - p[1]), side = signd(v->w);
    if (!l) l = 1;
    v->col += (q[1] - p[1]) / l * side * over;
    v->row -= (q[0] - p[0]) / l * side * over;
    locate(v);
    return true;
}
static void move_van(Car *o, Car *v, double dt) {
    double x0 = v->col, y0 = v->row;
    bool flying = air_clearance(v) > 0.2, onTrack = on_tarmac(v->col, v->row, v->pi);
    double nx = -sin(v->angle), ny = cos(v->angle), lat = v->vx * nx + v->vy * ny, g = sqrt(gripMul) * (flying ? 0.05 : onTrack ? 1 : 0.6);
    double hold = signd(lat) * MINV(fabs(lat) * (1 - exp(-16 * dt)), 36 * g * dt);
    v->vx -= nx * hold; v->vy -= ny * hold;
    v->col += v->vx * dt; v->row += v->vy * dt;
    locate(v);
    v->speed = hypot(v->vx, v->vy);
    hit_barrier(v, dt, o == &car && gameState == S_RACING);
    double b[2], px = v->col, py = v->row, a = 0, rel = 0;
    ball_of(o, b);
    for (int k = 0; k < 3; k++) {
        rel = clampd(ang_diff(atan2(b[1] - v->row, b[0] - v->col) - o->angle), -VAN_FOLD, VAN_FOLD);
        a = o->angle + rel;
        v->col = clampd(b[0] - cos(a) * VAN_L, 1, MAP_SIZE - 1); v->row = clampd(b[1] - sin(a) * VAN_L, 1, MAP_SIZE - 1);
        locate(v);
        if (!keep_inside(v)) break;
    }
    double cx = v->col - px, cy = v->row - py;
    v->angle = a;
    v->vx = clampd((v->col - x0) / dt, -45, 45); v->vy = clampd((v->row - y0) / dt, -45, 45);
    v->speed = hypot(v->vx, v->vy);
    if (!flying && !o->airborne) {
        double hx = -sin(o->angle), hy = cos(o->angle), pull = clampd(-(cx * hx + cy * hy) / dt, -8, 8) * 0.07;
        o->vx += hx * pull; o->vy += hy * pull;
        o->angle += sin(rel) * MINV(1, fabs(o->speed) / 20) * 0.45 * dt * (o->speed < 0 ? -1 : 1);
    }
    update_vertical(v, dt, 30, false);
    double dh = altitude(v) - altitude(o), far_ = 2.6;
    if (fabs(dh) > far_ && (o->airborne || v->airborne)) {
        double want = altitude(o) + signd(dh) * far_, h = ground_at(v);
        if (want > h) { if (!v->airborne) launch(v, h, 0); v->airHeight = want - v->jumpBaseH; v->vertVel = o->vertVel; }
        else { v->airborne = false; v->airHeight = v->vertVel = v->jumpBaseH = v->groundVel = v->fv = 0; v->prevH = v->fh = h; v->hasH = true; }
    }
    v->slipSigned = -v->vx * sin(a) + v->vy * cos(a);
    v->slip = fabs(v->slipSigned);
    tyre_effects(v, dt, onTrack, false);
}

// ── one frame of the world, in small fixed steps
static bool autopilot; // tests: the player's car drives itself
static void auto_drive(void) {
    double t[2], v = car.maxSpeed, g = sqrt(20 * gripMul);
    line_point(playerPathIdx + (int)floor((3.2 + car.speed * 0.26) / pathStep + 0.5), 0, t);
    for (int k = 0; k < 44; k += 4) { double cap = lineSpeed[(playerPathIdx + k) % pathCount] * g; v = MINV(v, sqrt(cap * cap + 2 * 14 * MAXV(0, k * pathStep - 1.5))); }
    in.pad = true;
    in.psteer = clampd(ang_diff(atan2(t[1] - car.row, t[0] - car.col) - car.angle) * 2.5, -1, 1);
    in.pgas = car.speed < v; in.pbrake = car.speed > v + 1.5;
}
static void sim_step(double dt) {
    if (gameState == S_RACING) {
        update_countdown();
        if (race.firstFinish > 0 && !race.finished && now_ms() - race.firstFinish >= finish_window()) finalize_race();
        if (counting_down()) car.throttle = in.up ? 1 : in.pad ? in.pgas : 0;
        else {
            if (autopilot) auto_drive();
            if (has_finished(&car)) coast(&car, dt); else update_car(dt);
            update_ai(dt);
            if (!race.finished) update_progress();
        }
    } else update_ai(dt);
    if (!counting_down()) { Car *l[5]; int n = on_road(l); for (int i = 0; i < n; i++) if (l[i]->van) move_van(l[i], l[i]->van, dt); }
    collisions();
    move_train(dt);
    update_weapons(dt);
}
static void simulate(double dt) {
    double t = dt * PACE;
    int n = MAXV(1, (int)ceil(t * 120 - 0.01));
    for (int i = 0; i < n; i++) sim_step(t / n);
}
static Car *demo_focus(void) {
    if (gameState == S_RACING || gameState == S_PAUSED) return &car;
    Car *best = 0;
    double bp = -1e18;
    for (int i = 0; i < nAi; i++) { double p = progress_of(ai[i].pathIdx, ai[i].lap); if (p > bp) { bp = p; best = &ai[i]; } }
    return best;
}
static bool under_bridge(const Car *o) {
    if (o->deck) return false;
    for (int k = 0; k < nBridge; k++) {
        Bridge *b = &bridges[k];
        if ((!rail.on || b->low != rail.z) && pathElev[o->pi] < pathElev[b->c] - BRIDGE_H * 0.6 && hypot(o->col - path[b->c][0], o->row - path[b->c][1]) < wallDist + 7) return true;
    }
    return false;
}

static void reset_race(void) {
    memset(&race, 0, sizeof race);
    race.totalLaps = levelLaps;
    race.best = INFINITY;
    race.playerPos = 1;
    race.carCount = 1 + nAi;
    memset(&wrongWay, 0, sizeof wrongWay);
    playerPathIdx = 0;
    reset_train();
    reset_weapons();
    fx_clear();
    memset(&countdown, 0, sizeof countdown);
    countdown.active = true;
    countdown.start = now_ms();
}
static void show_demo(void) { countdown.active = false; init_ai(true); nShot = nMine = 0; view_race_cars(); fx_clear(); view_cut(); }
static void enter_pause(void) { ui.pause = 0; race.pausedAt = now_ms(); gameState = S_PAUSED; snd_silence(); }
static void resume_pause(void) {
    if (race.pausedAt) {
        double d = now_ms() - race.pausedAt;
        if (race.lapStart) race.lapStart += d;
        if (race.startAbs) race.startAbs += d;
        if (race.firstFinish) race.firstFinish += d;
        if (countdown.active) { countdown.start += d; if (countdown.go) countdown.goTime += d; }
        race.pausedAt = 0;
    }
    gameState = S_RACING;
}
