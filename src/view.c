// What is in the picture: the track's scenery, cars, effects and the cameras
#define LOD_BAND 6.0
#define BEAM 120.0

// ── particles
typedef struct { double x, y, z, vx, vy, vz, s, gs, a, life, c[3], drag, age, rot, vr, d; bool spark, clear; } Puff;
#define FXN 700
static Puff puffs[FXN]; static int nPuff;
static GLuint fxVao, fxVbo[3];
static int fxMat;
static void emit(Puff p) {
    if (nPuff >= FXN) { memmove(puffs, puffs + 1, (FXN - 1) * sizeof *puffs); nPuff = FXN - 1; }
    p.age = 0; p.rot = rnd01() * 6.28; p.vr = rndc(1.6);
    puffs[nPuff++] = p;
}
#define PUFF(...) do { Puff p_ = { __VA_ARGS__ }; emit(p_); } while (0)
static void fx_dust(double col, double row, double h, int n, const double *rgb) {
    for (int i = 0; i < n; i++) PUFF(.x = col + rndc(1), .y = h * HS + 0.12, .z = row + rndc(1), .vx = rndc(2.6), .vy = 0.5 + rnd01() * 0.8, .vz = rndc(2.6), .s = 0.2 + rnd01() * 0.2, .gs = 1.3, .a = 0.42, .life = 0.7 + rnd01() * 0.8, .c = { pow(rgb[0] / 255, 2.2), pow(rgb[1] / 255, 2.2), pow(rgb[2] / 255, 2.2) }, .drag = 2.2);
}
static void fx_smoke(const double *p, double h, double level_, double vx, double vy) {
    bool w = look.wet;
    PUFF(.x = p[0] + rndc(0.2), .y = h * HS + 0.1, .z = p[1] + rndc(0.2), .vx = vx * 0.22 + rndc(0.7), .vy = 0.35 + rnd01() * 0.4, .vz = vy * 0.22 + rndc(0.7), .s = 0.2, .gs = 1.25, .a = 0.2 + 0.24 * level_, .life = 1 + rnd01() * 1.1, .c = { w ? 0.62 : 0.7, w ? 0.66 : 0.7, w ? 0.7 : 0.72 }, .drag = 1.6);
}
static void fx_sparks(double col, double row, double h, int n, double vx, double vy) {
    for (int i = 0; i < n; i++) PUFF(.spark = true, .x = col, .y = h * HS, .z = row, .vx = vx * 0.5 + rndc(7), .vy = 1 + rnd01() * 3, .vz = vy * 0.5 + rndc(7), .s = 0.016, .a = 1, .life = 0.2 + rnd01() * 0.4, .c = { 1, 0.55 + rnd01() * 0.25, 0.18 }, .drag = 0.6);
}
static void fx_blast(double col, double row, double y, double size) {
    for (int i = 0; i < 12 * size; i++) PUFF(.x = col + rndc(0.7), .y = y * HS, .z = row + rndc(0.7), .vx = rndc(7 * size), .vy = 0.6 + rnd01() * 2.4 * size, .vz = rndc(7 * size), .s = 0.25 * size, .gs = 1.1 * size, .a = 0.85, .life = 0.25 + rnd01() * 0.4, .c = { 9, 2.6 + rnd01() * 2, 0.5 }, .drag = 3);
    for (int i = 0; i < 9 * size; i++) PUFF(.x = col + rndc(1), .y = y * HS + 0.2, .z = row + rndc(1), .vx = rndc(3 * size), .vy = 0.9 + rnd01() * 1.3, .vz = rndc(3 * size), .s = 0.35 * size, .gs = 1.7 * size, .a = 0.5, .life = 0.9 + rnd01() * 0.9, .c = { 0.05, 0.048, 0.045 }, .drag = 1.7);
    fx_sparks(col, row, y + 0.5, (int)(16 * size + 0.5), 0, 0);
}
static void fx_trail(double col, double row, double y) { PUFF(.x = col, .y = y * HS - 0.2, .z = row, .vx = rndc(0.5), .vy = 0.15, .vz = rndc(0.5), .s = 0.13, .gs = 0.45, .a = 0.4, .life = 0.45 + rnd01() * 0.35, .c = { 0.75, 0.74, 0.72 }, .drag = 1.5); }
static void fx_burn(double col, double row, double y, bool fire) {
    if (fire) PUFF(.x = col + rndc(0.9), .y = y * HS - 0.2, .z = row + rndc(0.9), .vx = rndc(0.6), .vy = 1.2 + rnd01(), .vz = rndc(0.6), .s = 0.25, .gs = 0.35, .a = 0.8, .life = 0.25 + rnd01() * 0.3, .c = { 8, 2.4, 0.4 }, .drag = 1);
    PUFF(.x = col + rndc(0.5), .y = y * HS, .z = row + rndc(0.5), .vx = rndc(0.5), .vy = 1 + rnd01() * 0.7, .vz = rndc(0.5), .s = 0.2, .gs = fire ? 1.5 : 0.8, .a = fire ? 0.5 : 0.35, .life = 0.8 + rnd01() * 0.8, .c = { 0.05, 0.05, 0.05 }, .drag = 1);
}
static void fx_damage(Car *o, double bad) {
    double c = cos(o->angle), s = sin(o->angle), g = lerpd(0.62, 0.16, MINV(1, bad * 1.25));
    PUFF(.clear = true, .x = o->col + c * 0.8 + rndc(0.4), .y = altitude(o) * HS + 0.3, .z = o->row + s * 0.8 + rndc(0.4), .vx = o->vx * 0.7 + rndc(0.5), .vy = 1 + rnd01() * 0.6, .vz = o->vy * 0.7 + rndc(0.5), .s = 0.22 + 0.16 * bad, .gs = 0.8 + 0.9 * bad, .a = 0.5 + 0.4 * bad, .life = 0.9 + rnd01() * 0.6, .c = { g, g, g }, .drag = 1.5);
}
static int puff_far(const void *a, const void *b) { double x = ((const Puff *)a)->d, y = ((const Puff *)b)->d; return x > y ? -1 : x < y; }
static void fx_update(double dt) {
    int k = 0;
    for (int i = 0; i < nPuff; i++) {
        Puff p = puffs[i];
        if ((p.age += dt) >= p.life) continue;
        double d = exp(-p.drag * dt);
        p.vx = p.vx * d + (p.spark ? 0 : 0.5 * dt); p.vz *= d; p.vy = p.spark ? p.vy - 11 * dt : p.vy * d;
        p.x += p.vx * dt; p.y += p.vy * dt; p.z += p.vz * dt; p.rot += p.vr * dt;
        puffs[k++] = p;
    }
    int cap = Q->ao ? FXN : Q->lite ? 160 : 350;
    nPuff = MINV(k, cap);
}
static void fx_draw(void) {
    if (!nPuff) return;
    static Puff s[FXN];
    static float P[FXN][4], C[FXN][4], D[FXN][4];
    for (int i = 0; i < nPuff; i++) { Puff *p = &puffs[i]; V3 d = vsub(v3(p->x, p->y, p->z), cam.pos); p->d = vdot(d, d); s[i] = *p; }
    qsort(s, nPuff, sizeof *s, puff_far);
    for (int i = 0; i < nPuff; i++) {
        Puff *p = &s[i];
        double t = p->age / p->life, r = p->s + p->gs * (1 - (1 - t) * (1 - t)), a = p->spark ? 1 - t : p->a * MINV(1, t * 9) * pow(1 - t, 1.6);
        if (p->clear) a *= smoothd(1.8, 7.5, sqrt(p->d));
        float q[3][4] = { { (float)p->x, (float)(p->y + (p->spark ? 0 : r * 0.62)), (float)p->z, (float)r }, { (float)p->c[0], (float)p->c[1], (float)p->c[2], (float)a }, { (float)p->rot, p->spark, (float)p->vx, (float)p->vz } };
        memcpy(P[i], q[0], 16); memcpy(C[i], q[1], 16); memcpy(D[i], q[2], 16);
    }
    const void *src[] = { P, C, D };
    for (int i = 0; i < 3; i++) { glBindBuffer(GL_ARRAY_BUFFER, fxVbo[i]); glBufferData(GL_ARRAY_BUFFER, sizeof P, 0, GL_STREAM_DRAW); glBufferSubData(GL_ARRAY_BUFFER, 0, nPuff * 16, src[i]); }
    Prog *p = use_material(fxMat, slotBase, &cam);
    V3 a = vmul(vlerp(look.horizon, look.zenith, 0.4), 0.6), v = vnorm(m4_dir(&cam.view, sun.dir));
    glUniform3f(PU(p->gl, "sunC"), sun.col.x * 0.3f, sun.col.y * 0.3f, sun.col.z * 0.3f); glUniform3f(PU(p->gl, "amb"), a.x, a.y, a.z); glUniform3f(PU(p->gl, "sunV"), v.x, v.y, v.z);
    p->last = 0;
    bind_vao(fxVao); set_cull(2, false);
    glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, 0, nPuff);
    stat.draws++;
}

// ── skid marks
#define SKID_MAX 256
static float skidV[SKID_MAX * 6][5]; static int nSkid;
static GLuint skidVao, skidVbo;
static int skidMat;
static void skid_add(const double *a, const double *b, double lv) {
    if (nSkid >= SKID_MAX) return;
    double dx = b[0] - a[0], dy = b[1] - a[1], l = hypot(dx, dy), nx = -dy / (l ? l : 1) * 0.13, ny = dx / (l ? l : 1) * 0.13;
    const double *P[] = { a, a, b, b, a, b };
    static const int S[] = { 1, -1, 1, 1, -1, -1 };
    for (int i = 0; i < 6; i++) { float *o = skidV[nSkid * 6 + i]; o[0] = (float)((P[i][0] + nx * S[i]) / MAP_SIZE * 2 - 1); o[1] = (float)((P[i][1] + ny * S[i]) / MAP_SIZE * 2 - 1); o[2] = 0; o[3] = (float)S[i]; o[4] = (float)(0.3 * lv + 0.06); }
    nSkid++;
}
static void skid_flush(bool clear) {
    if (!nSkid && !clear) return;
    glBindFramebuffer(GL_FRAMEBUFFER, skidFbo);
    glViewport(0, 0, 4096, 4096);
    if (clear) { glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); }
    if (nSkid && skidVao) {
        glBindBuffer(GL_ARRAY_BUFFER, skidVbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof skidV, 0, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, nSkid * 6 * sizeof *skidV, skidV);
        glUseProgram(bind_get(&mats[skidMat], any_prog(&mats[skidMat]))->p->gl);
        glBindVertexArray(skidVao);
        glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE);
        glDrawArrays(GL_TRIANGLES, 0, nSkid * 6);
    }
    st_reset(); st.vao = 0;
    nSkid = 0;
}
static void fx_clear(void) { nPuff = 0; nSkid = 0; skid_flush(true); }

// ── cars
typedef struct { Inst in; V3 at, v, axis; double r, spin, age; M4 rot; V3 pos; int pi; bool active, burns, still; } Piece;
typedef struct {
    Inst in;
    bool loaded;
    int root, tilt, body, hub[4], spin[4], bea[2], pool[2], hulk, nWheel, nPiece, nBea;
    double r, lamp[3], eye[2], tall, M, tailBase, headI, pitch, roll, heave, vh, lastV, nx, nz;
    Piece *piece;
} Model;
static Model models[64], vanModels[64];
typedef struct { Car *o; Model *m; } View;
static View views[10]; static int nView, nCarView;

static Model *model_get(int i, bool van) {
    Model *m = van ? &vanModels[i] : &models[i];
    char base[24], k[40];
    sprintf(base, i < nCarType ? "car%d%s" : "ai%d%s", i < nCarType ? i : i - nCarType, van ? ".van" : "");
    if (!m->loaded) {
        m->loaded = true;
        Tree *t = tree_load(base);
        m->in = inst_new(t);
        inst_keep(&m->in);
        m->root = tag_find(t, "root"); m->tilt = tag_find(t, "tilt"); m->body = tag_find(t, "body"); m->hulk = tag_find(t, "hulk");
        for (int q = 0; q < 4; q++) { sprintf(k, "hub%d", q); m->hub[q] = tag_find(t, k); sprintf(k, "spin%d", q); m->spin[q] = tag_find(t, k); }
        for (int q = 0; q < 2; q++) { sprintf(k, "bea%d", q); m->bea[q] = tag_find(t, k); sprintf(k, "pool%d", q); m->pool[q] = tag_find(t, k); }
        sprintf(k, "%s.info", base);
        double *d = arr_load(k, 0);
        m->r = d[0];
        for (int q = 0; q < 3; q++) m->lamp[q] = d[1 + q];
        m->eye[0] = d[4]; m->eye[1] = d[5]; m->tall = d[6]; m->nBea = (int)d[7]; m->nPiece = (int)d[8]; m->nWheel = (int)d[10];
        m->M = t->nodes[m->tilt].local.m[0];
        m->piece = xalloc(m->nPiece * sizeof(Piece));
        for (int q = 0; q < m->nPiece; q++) { double *p = d + 11 + q * 4; m->piece[q].at = v3(p[0], p[1], p[2]); m->piece[q].r = p[3]; }
        free(d);
        if (m->hulk >= 0) m->in.n[m->hulk].on = 0;
    }
    if (opt.weapons && m->nPiece && !m->piece[0].in.t) for (int q = 0; q < m->nPiece; q++) { sprintf(k, "%s.piece%d", base, q); m->piece[q].in = inst_new(tree_load(k)); inst_keep(&m->piece[q].in); }
    m->pitch = m->roll = m->heave = m->vh = m->lastV = m->nx = m->nz = 0;
    return m;
}
static void view_race_cars(void) {
    view_clear_wrecks();
    nView = 0;
    for (int i = 0; i < nAi; i++) { View v = { &ai[i], model_get(ai[i].model, false) }; views[nView++] = v; }
    if (nAi == 3) { View v = { &car, model_get(car.model, false) }; views[nView++] = v; }
    nCarView = nView;
    for (int i = 0; i < nCarView; i++) if (views[i].o->van) { View v = { views[i].o->van, model_get(views[i].o->model, true) }; views[nView++] = v; }
    bool on = look.lights || look.wet;
    for (int i = 0; i < nView; i++) { views[i].m->tailBase = on ? 1.6 : 0.25; views[i].m->headI = on ? 9 : 0.5; }
}
static void model_lamps(Model *m, double tail, double head) {
    Tree *t = m->in.t;
    for (int i = 0; i < t->n; i++) { if (!strcmp(t->nodes[i].tag, "tail")) m->in.n[i].emi = (float)tail; else if (!strcmp(t->nodes[i].tag, "head")) m->in.n[i].emi = (float)head; }
}
static void model_beacons(Model *m, bool grounded) {
    for (int i = 0; i < m->nBea && i < 2; i++) {
        double p = fmod(G.time / 0.8 + i * 0.5, 1), v = smoothd(0, 0.07, p) * (1 - smoothd(0.3, 0.45, p));
        m->in.n[m->bea[i]].emi = (float)(0.3 + v * 9);
        m->in.n[m->pool[i]].opa = (float)(v * 0.5);
        m->in.n[m->pool[i]].on = grounded && v > 0.01;
    }
}
static void set_tilt(Model *m, double nx, double nz) {
    // the web version turns by -nx around x and nz around z, z first
    M4 a = m4_rotz(nz), b = m4_rotx(-nx), s = m4_scale(m->M, m->M, m->M), r = m4_mul(&a, &b);
    m->in.n[m->tilt].loc = m4_mul(&r, &s);
}
static void set_wheel(Model *m, int i, double steer, double y, double spin) {
    Node *h = &m->in.t->nodes[m->hub[i]];
    M4 t = m4_trans(h->pos.x, y, h->pos.z), r = m4_roty(steer), z = m4_rotz(spin);
    m->in.n[m->hub[i]].loc = m4_mul(&t, &r);
    m->in.n[m->spin[i]].loc = m4_mul(&m->in.t->nodes[m->spin[i]].local, &z);
}
static bool blinking(const Car *o) { const Car *c = o->isVan ? o->owner : o; return c->grace > 0 && !(c->stun > 0) && fmod(G.time, 0.16) < 0.06; }
static void pose_car(Car *o, Model *m, double dt) {
    double c = cos(o->angle), s = sin(o->angle), e = 0.85, clear = air_clearance(o);
#define HAT(x, z) terrain_height(x, z, o->pi)
    M4 t = m4_trans(o->col, altitude(o) * HS, o->row), r = m4_roty(-o->angle);
    m->in.n[m->root].loc = m4_mul(&t, &r);
    m->in.n[m->root].on = !blinking(o);
    double pitch = atan((HAT(o->col + c * e, o->row + s * e) - HAT(o->col - c * e, o->row - s * e)) * HS / (2 * e));
    double roll = atan((HAT(o->col - s * 0.5, o->row + c * 0.5) - HAT(o->col + s * 0.5, o->row - c * 0.5)) * HS);
    if (clear > 0.35) { pitch = clampd(o->vertVel * 0.018, -0.3, 0.3); roll = m->nx * 0.6; }
    double k = 1 - exp(-dt * 16);
    m->nz += (pitch - m->nz) * k; m->nx += (roll - m->nx) * k;
    set_tilt(m, m->nx, m->nz);
    double acc = clampd((o->speed - m->lastV) / MAXV(dt, 0.004), -40, 40);
    m->lastV = o->speed;
    double lean = clampd(o->slipSigned * 0.012 + o->steer * MINV(1, o->speed / 14) * 0.045, -0.1, 0.1);
    m->pitch += (acc * 0.0017 - m->pitch) * MINV(1, dt * 9); m->roll += (lean - m->roll) * MINV(1, dt * 9);
    if (o->squash) { m->vh -= o->squash * 1.6; o->squash = 0; }
    m->vh += (-m->heave * 190 - m->vh * 15) * MINV(dt, 0.02);
    m->heave = clampd(m->heave + m->vh * MINV(dt, 0.02), -0.09, 0.07);
    double buzz = o->speed > 3 && road_dist_any(o->col, o->row) > halfW ? sin(G.time * 61 + o->col) * 0.012 : 0;
    M4 bt = m4_trans(0, m->heave + buzz, 0), bx = m4_rotx(m->roll), bz = m4_rotz(m->pitch), b = m4_mul(&bt, &bx);
    m->in.n[m->body].loc = m4_mul(&b, &bz);
    o->wheelRot += o->speed / (m->r * m->M) * dt;
    for (int i = 0; i < m->nWheel; i++) {
        bool front = i < 2, locked = !front && o->handbrake && o->speed > 4;
        set_wheel(m, i, front ? -o->steer * 0.42 : 0, m->in.t->nodes[m->hub[i]].pos.y - (clear > 0.35 ? 0.05 : 0), -o->wheelRot * (i & 1 ? -1 : 1) * (locked ? 0.02 : 1));
    }
    model_lamps(m, (o->braking > 0.1 ? 6 : 0) + m->tailBase, m->headI);
    model_beacons(m, !(o->wreck > 0) && clear < 0.35);
}
static void pose_van(Car *v, Model *m, double dt) {
    Car *o = v->owner;
    double c = cos(v->angle), s = sin(v->angle), y = altitude(v) * HS;
    M4 t = m4_trans(v->col, y, v->row), r = m4_roty(-v->angle);
    m->in.n[m->root].loc = m4_mul(&t, &r);
    m->in.n[m->root].on = !blinking(v);
#undef HAT
#define HAT(x, z) terrain_height(x, z, v->pi)
    double pitch = clampd(atan2(altitude(o) * HS - y, VAN_L), -0.9, 0.9), slope = v->airborne ? m->nx : atan((HAT(v->col - s * 0.6, v->row + c * 0.6) - HAT(v->col + s * 0.6, v->row - c * 0.6)) * HS / 1.2), k = 1 - exp(-dt * 16);
#undef HAT
    m->nz += (pitch - m->nz) * k; m->nx += (slope - m->nx) * k;
    m->roll += (clampd(v->slipSigned * 0.02, -0.17, 0.17) - m->roll) * (1 - exp(-dt * 7));
    set_tilt(m, m->nx, m->nz);
    m->in.n[m->body].loc = m4_rotx(m->roll);
    v->wheelRot += (v->vx * c + v->vy * s) / (0.33 * m->M) * dt;
    for (int i = 0; i < m->nWheel; i++) set_wheel(m, i, 0, m->in.t->nodes[m->hub[i]].pos.y, -v->wheelRot * (i & 1 ? -1 : 1));
    model_lamps(m, (o->braking > 0.1 ? 5 : 0) + m->tailBase, 0.5);
}

// ── wrecks
static void show_wreck(Model *m, bool on) {
    m->in.n[m->body].on = !on;
    for (int i = 0; i < m->nWheel; i++) m->in.n[m->hub[i]].on = !on;
    if (m->hulk >= 0) m->in.n[m->hulk].on = on;
}
static void view_clear_wrecks(void) {
    flash.i = 0;
    for (int i = 0; i < nView; i++) { show_wreck(views[i].m, false); for (int k = 0; k < views[i].m->nPiece; k++) views[i].m->piece[k].active = false; }
}
static void view_blowup(Car *o) {
    double h = altitude(o);
    for (int i = 0; i < 46; i++) PUFF(.x = o->col + rndc(1.6), .y = h * HS + rnd01() * 0.6, .z = o->row + rndc(1.6), .vx = o->vx * 0.3 + rndc(13), .vy = 1 + rnd01() * 6, .vz = o->vy * 0.3 + rndc(13), .s = 0.5, .gs = 1.5 + rnd01() * 1.3, .a = 0.9, .life = 0.35 + rnd01() * 0.75, .c = { 10, 2.4 + rnd01() * 2.8, 0.45 }, .drag = 3.2);
    for (int i = 0; i < 28; i++) PUFF(.x = o->col + rndc(1.8), .y = h * HS + 0.4, .z = o->row + rndc(1.8), .vx = o->vx * 0.2 + rndc(6), .vy = 1.6 + rnd01() * 3.6, .vz = o->vy * 0.2 + rndc(6), .s = 0.6, .gs = 2.6 + rnd01() * 1.4, .a = 0.6, .life = 1.4 + rnd01() * 1.6, .c = { 0.035, 0.032, 0.03 }, .drag = 1.5);
    fx_sparks(o->col, o->row, h + 1, 70, o->vx, o->vy);
    flash.pos = v3(o->col, h * HS + 1.6, o->row);
    flash.i = 420;
    for (int i = 0; i < nView; i++) {
        if (views[i].o != o && views[i].o != o->van) continue;
        Car *c = views[i].o;
        Model *m = views[i].m;
        M4 w = m4_mul(&m->in.n[m->root].loc, &m->in.n[m->tilt].loc), rot = w;
        rot.m[12] = rot.m[13] = rot.m[14] = 0;
        for (int k = 0; k < 11; k++) if (k % 4 != 3) rot.m[k] /= (float)m->M;
        for (int k = 0; k < m->nPiece; k++) {
            Piece *p = &m->piece[k];
            if (!p->in.t) continue;
            p->pos = m4_pt(&w, p->at); p->rot = rot;
            double dx = p->pos.x - c->col, dz = p->pos.z - c->row, d = hypot(dx, dz), q = 2 + rnd01() * 4.5;
            if (!d) d = 1;
            p->v = v3(c->vx * 0.45 + dx / d * q + rndc(2), 3.5 + rnd01() * 5.5, c->vy * 0.45 + dz / d * q + rndc(2));
            p->axis = vnorm(v3(rndc(2), rndc(2), rndc(2)));
            p->spin = 5 + rnd01() * 11; p->age = 0; p->pi = c->pi; p->burns = rnd01() < 0.5; p->active = true; p->still = false;
        }
    }
}
static void update_wrecks(double dt) {
    for (int i = 0; i < nView; i++) {
        Model *m = views[i].m;
        show_wreck(m, wreck_of(views[i].o) > 0 && m->nPiece && m->piece[0].in.t);
        if (m->hulk >= 0) for (int k = m->hulk; k < m->in.t->n && (k == m->hulk || m->in.t->nodes[k].parent == m->hulk); k++) m->in.n[k].emi = (float)(0.05 + 0.04 * sin(G.time * 23));
        for (int k = 0; k < m->nPiece; k++) {
            Piece *p = &m->piece[k];
            if (!p->active) continue;
            if ((p->age += dt) > 7) { p->active = false; continue; }
            if (!p->still) {
                p->v.y -= (float)(12 * dt);
                p->pos = vadd(p->pos, vmul(p->v, dt));
                M4 q = m4_axis(p->axis, p->spin * dt);
                p->rot = m4_mul(&q, &p->rot);
                p->pos.x = (float)clampd(p->pos.x, 1, MAP_SIZE - 1); p->pos.z = (float)clampd(p->pos.z, 1, MAP_SIZE - 1);
                Car c = { 0 };
                c.col = p->pos.x; c.row = p->pos.z; c.pi = p->pi;
                locate(&c);
                p->pi = c.pi;
                double fl = terrain_height(c.col, c.row, c.pi) * HS + p->r;
                if (p->pos.y < fl) {
                    p->pos.y = (float)fl;
                    bool hard = p->v.y < -1.2;
                    p->v = v3(p->v.x * 0.6, hard ? p->v.y * -0.38 : 0, p->v.z * 0.6);
                    p->spin *= hard ? 0.6 : 0.3;
                    if (!hard && hypot(p->v.x, p->v.z) < 0.4) p->still = true;
                }
                if (p->burns && p->age < 1.6 && rnd01() < dt * 28) fx_burn(p->pos.x, p->pos.z, p->pos.y / HS, rnd01() < 0.5);
            }
            double k2 = m->M * (p->age > 6 ? 7 - p->age : 1);
            M4 t = m4_trans(p->pos.x, p->pos.y, p->pos.z), s = m4_scale(k2, k2, k2), a = m4_mul(&t, &p->rot);
            p->in.n[0].loc = m4_mul(&a, &s);
        }
    }
    flash.i *= exp(-dt * 7);
}

// ── missiles and mines
static Inst shotInst[4][MAX_SHOTS], mineInst[MAX_MINES];
static void weapons_load(void) {
    if (mineInst[0].t || !opt.weapons) return;
    static const char *N[] = { "shot.front", 0, "shot.homing", "shot.orbit" };
    for (int k = 0; k < 4; k++) { Tree *t = N[k] ? tree_load(N[k]) : shotInst[0][0].t; for (int i = 0; i < MAX_SHOTS; i++) shotInst[k][i] = inst_new(t); inst_keep(&shotInst[k][0]); }
    Tree *t = tree_load("mine");
    for (int i = 0; i < MAX_MINES; i++) mineInst[i] = inst_new(t);
    inst_keep(&mineInst[0]);
}
static void pose_weapons(void) {
    for (int i = 0; i < nShot; i++) {
        Shot *m = &shots[i];
        Inst *s = &shotInst[m->kind][i];
        M4 t = m4_trans(m->col, m->y * HS, m->row), r = m4_roty(-m->angle);
        s->n[0].loc = m4_mul(&t, &r);
        int f = tag_find(s->t, "flame");
        if (f >= 0) s->n[f].loc.m[0] = (float)(0.8 + rnd01() * 0.5);
        inst_update(s);
    }
    bool on = fmod(G.time, 0.7) < 0.35;
    for (int i = 0; i < nMine; i++) {
        Inst *s = &mineInst[i];
        s->n[0].loc = m4_trans(mines[i].col, mines[i].y * HS + 0.02, mines[i].row);
        int f = tag_find(s->t, "lamp");
        if (f >= 0) { NodeRT *n = &s->n[f]; n->hasCol = 1; n->col[0] = on ? 8 : 0.5f; n->col[1] = on ? 0.4f : 0.03f; n->col[2] = on ? 0.2f : 0.02f; }
        inst_update(s);
    }
}

// ── the track's scenery
static Inst nature, side, bridge, outer;
static struct { double x, z; int near_, low, far_, end; } cells[64]; static int nCell;
static struct { GLuint vao, vbo, ibo; int count; V3 c; float r; } chunk[100];
static GLuint chunkIb[2], chunkVbo;
static int chunkN[2], terrMat, grassMat, skyMat, grassGeo, skyGeo;
static GLuint grassVao, skyVao;
static int wheelsNode = -1, flagsNode = -1, flagKey = -2, waterNode = -1;
static double fade = 1;

static void inst_free(Inst *s) {
    if (!s->t) return;
    for (int i = 0; i < s->t->n; i++) {
        Node *d = &s->t->nodes[i];
        if (d->vao) glDeleteVertexArrays(1, &d->vao);
        if (d->instVbo && (d->instBlob < 0 || d->instVbo != blobVbo[d->instBlob])) glDeleteBuffers(1, &d->instVbo);
        if (d->colVbo && (d->colBlob < 0 || d->colVbo != blobVbo[d->colBlob])) glDeleteBuffers(1, &d->colVbo);
    }
    free(s->t->nodes); free(s->t); free(s->n);
    memset(s, 0, sizeof *s);
}
static void data_tex(GLuint *t, int fmt, int w, int h, const void *d, bool linear) {
    if (!*t) glGenTextures(1, t);
    glActiveTexture(GL_TEXTURE0 + 15);
    glBindTexture(GL_TEXTURE_2D, *t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, fmt == 5 ? GL_RGBA32F : GL_R16F, w, h, 0, fmt == 5 ? GL_RGBA : GL_RED_, GL_FLOAT, d);
    tex_params(GL_TEXTURE_2D, false, false, linear, false);
    glBindTexture(GL_TEXTURE_2D, 0);
}
static Inst level_tree(const char *n) { char k[32]; sprintf(k, "L%d.%s", level, n); Inst s = inst_new(tree_load(k)); return s; }
static void own_buffer(GLuint *b, int blob, int bytes) { void *d = blob_load(blob); glGenBuffers(1, b); glBindBuffer(GL_ARRAY_BUFFER, *b); glBufferData(GL_ARRAY_BUFFER, bytes, d, GL_STREAM_DRAW); free(d); }
static void scenery_ground(void) {
    char k[32];
    data_tex(&trackTex, 5, SDF_N, SDF_N, sdf, false);
    float *h = xalloc(HN * HN * 4), (*v)[6] = xalloc(HN * HN * 24);
    for (int i = 0; i < HN * HN; i++) h[i] = (float)(hGrid[i] * HS);
    data_tex(&heightTex, 4, HN, HN, h, true);
#define HA(x, y) h[(int)clampd(y, 0, HN - 1) * HN + (int)clampd(x, 0, HN - 1)]
    for (int y = 0; y < HN; y++) for (int x = 0; x < HN; x++) {
        float *o = v[y * HN + x];
        double nx = HA(x - 1, y) - HA(x + 1, y), nz = HA(x, y - 1) - HA(x, y + 1), l = sqrt(nx * nx + 4 * HCELL * HCELL + nz * nz);
        o[0] = (float)(x * HCELL); o[1] = HA(x, y); o[2] = (float)(y * HCELL); o[3] = (float)(nx / l); o[4] = (float)(2 * HCELL / l); o[5] = (float)(nz / l);
    }
    if (!chunkVbo) glGenBuffers(1, &chunkVbo);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, chunkVbo);
    glBufferData(GL_ARRAY_BUFFER, HN * HN * 24, v, GL_STATIC_DRAW);
    if (!chunkIb[0]) {
        for (int q = 0; q < 2; q++) {
            int st_ = q + 1, n = 50 / st_, c = 0;
            u32 *ix = xalloc(n * n * 6 * 4);
            for (int y = 0; y < 50; y += st_) for (int x = 0; x < 50; x += st_) { u32 a = y * HN + x, b = a + st_, d = a + st_ * HN, e = d + st_, s[6] = { a, d, b, b, d, e }; memcpy(ix + c, s, 24); c += 6; }
            glGenBuffers(1, &chunkIb[q]); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, chunkIb[q]); glBufferData(GL_ELEMENT_ARRAY_BUFFER, c * 4, ix, GL_STATIC_DRAW);
            chunkN[q] = c;
            free(ix);
        }
        for (int i = 0; i < 100; i++) {
            size_t base = (size_t)((i / 10) * 50 * HN + (i % 10) * 50) * 24;
            glGenVertexArrays(1, &chunk[i].vao); glBindVertexArray(chunk[i].vao);
            glBindBuffer(GL_ARRAY_BUFFER, chunkVbo);
            glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, 0, 24, (void *)base); glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, 0, 24, (void *)(base + 12));
        }
    }
    for (int i = 0; i < 100; i++) {
        float lo = 1e9f, hi = -1e9f;
        int cx = i % 10, cy = i / 10;
        for (int y = 0; y <= 50; y++) for (int x = 0; x <= 50; x++) { float q = h[(cy * 50 + y) * HN + cx * 50 + x]; lo = MINV(lo, q); hi = MAXV(hi, q); }
        chunk[i].c = v3(cx * 20 + 10, (lo + hi) / 2, cy * 20 + 10); chunk[i].r = sqrtf(200 + (hi - lo) * (hi - lo) / 4);
    }
    free(h); free(v);
    sprintf(k, "L%d.terrain", level); terrMat = mat_entry(k, 0);
    sprintf(k, "L%d.grass", level); grassMat = mat_entry(k, &grassGeo);
    sprintf(k, "L%d.sky", level); skyMat = mat_entry(k, &skyGeo);
    keepAll = 1;
    if (!grassVao) { grassVao = geo_vao(grassGeo, 0, 0); geo_index(grassGeo, 0); }
    if (!skyVao) { skyVao = geo_vao(skyGeo, 0, 0); geo_index(skyGeo, 0); }
    keepAll = 0;
    Uni *u = mat_uni(terrMat, "uGrid");
    if (u) for (int i = 0; i < 8 && i < u->n; i++) u->d[i] = (float)GRID_SLOTS[opt.caravans][i / 2][i % 2];
    sprintf(k, "L%d.fx", level);
    int fg;
    fxMat = mat_entry(k, &fg);
    if (!fxVao) {
        glGenBuffers(3, fxVbo);
        keepAll = 1; fxVao = geo_vao(fg, 0, 0); keepAll = 0;
        for (int i = 0; i < 3; i++) { glBindBuffer(GL_ARRAY_BUFFER, fxVbo[i]); glEnableVertexAttribArray(10 + i); glVertexAttribPointer(10 + i, 4, GL_FLOAT, 0, 0, 0); glVertexAttribDivisor(10 + i, 1); }
        static const u16 IX[] = { 0, 1, 2, 0, 2, 3 };
        GLuint b;
        glGenBuffers(1, &b); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b); glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof IX, IX, GL_STATIC_DRAW);
        sprintf(k, "L%d.skid", level); skidMat = mat_entry(k, 0);
        glGenVertexArrays(1, &skidVao); glGenBuffers(1, &skidVbo);
        glBindVertexArray(skidVao); glBindBuffer(GL_ARRAY_BUFFER, skidVbo);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, 0, 20, 0); glEnableVertexAttribArray(13); glVertexAttribPointer(13, 2, GL_FLOAT, 0, 20, (void *)12);
    }
    glBindVertexArray(0);
    st.vao = 0;
}
static void scenery_objects(void) {
    crowd_clear();
    inst_free(&nature); inst_free(&side); inst_free(&bridge); inst_free(&outer);
    side = level_tree("side"); bridge = level_tree("bridges"); outer = level_tree("outer");
    flagsNode = tag_find(side.t, "flags"); wheelsNode = tag_find(bridge.t, "wheels"); waterNode = tag_find(outer.t, "water");
    flagKey = -2; fade = 1;
    if (flagsNode >= 0) { Node *d = &side.t->nodes[flagsNode]; own_buffer(&d->colVbo, d->colBlob, d->inst * 12); }
    if (wheelsNode >= 0) { Node *d = &bridge.t->nodes[wheelsNode]; own_buffer(&d->instVbo, d->instBlob, d->inst * 64); d->flags &= ~4; }
    inst_update(&side); inst_update(&outer); inst_update(&bridge);
}
static void scenery_trees(void) {
    nature = level_tree("nature");
    char k[32];
    int n;
    sprintf(k, "L%d.cells", level);
    double *d = arr_load(k, &n);
    nCell = MINV(n / 2, COUNT(cells));
    int c = -1;
    for (int i = 0; i < nature.t->n; i++) {
        const char *t = nature.t->nodes[i].tag;
        if (!strcmp(t, "near")) { if (++c >= nCell) break; cells[c].x = d[c * 2]; cells[c].z = d[c * 2 + 1]; cells[c].near_ = i; }
        else if (c >= 0 && !strcmp(t, "low")) cells[c].low = i;
        else if (c >= 0 && !strcmp(t, "far")) cells[c].far_ = i;
    }
    free(d);
    inst_update(&nature);
    if (!getenv("SKID_NOCROWD")) { crowd_add(&nature, -1); crowd_add(&side, flagsNode); crowd_add(&outer, -1); }
    logf_("%d crowds from %d groups, %d copies", nCrowd, nHerd, crowdCap / 2);
}
static void scenery_light(void) {
    char k[32];
    sprintf(k, "L%d.env", level);
    envTex = tex_gl(tex_entry(k));
    sun.dir = look.sunDir; sun.col = vmul(look.sunCol, look.sunI);
    env.fogCol = look.fogCol; env.fogD = look.fogD; env.envI = look.envI;
}
static void update_lod(void) {
    double lim = Q->trees * (Q->lite ? lerpd(1.35, 1, smoothd(34, 48, cam.fov)) : cam.fov < 40 ? 1.35 : 1);
    G.lodX = lim; G.lodY = Q->lite ? LOD_BAND : 0;
    for (int c = 0; c < nCell; c++) {
        double dx = fabs(cells[c].x - cam.pos.x), dz = fabs(cells[c].z - cam.pos.z);
        bool nearOn, farOn, shadowOn = true;
        if (!Q->lite) { farOn = hypot(dx, dz) > lim; nearOn = !farOn; }
        else {
            nearOn = hypot(MAXV(0, dx - 20), MAXV(0, dz - 20)) < lim + LOD_BAND;
            farOn = hypot(dx + 20, dz + 20) > lim - LOD_BAND;
            shadowOn = hypot(cells[c].x - sun.target.x, cells[c].z - sun.target.z) < 95;
        }
        nature.n[cells[c].far_].vis = farOn;
        for (int i = cells[c].near_ + 1; i < nature.t->n && nature.t->nodes[i].parent == cells[c].near_; i++) {
            NodeRT *n = &nature.n[i];
            if (Q->lite) { bool leaf = !strcmp(nature.t->nodes[i].tag, "leaf"); n->vis = nearOn || (leaf && shadowOn); n->only = !nearOn; }
            else { n->vis = nearOn; n->only = 0; }
        }
        for (int i = cells[c].low + 1; i < nature.t->n && nature.t->nodes[i].parent == cells[c].low; i++) nature.n[i].vis = Q->lite || nearOn;
        for (int i = cells[c].far_ + 1; i < nature.t->n && nature.t->nodes[i].parent == cells[c].far_; i++) nature.n[i].vis = farOn;
    }
}
static void update_scenery(double dt) {
    // start lights and checkpoint flags
    bool cd = countdown.active && gameState != S_TITLE;
    for (int i = 0; i < side.t->n; i++) {
        const char *t = side.t->nodes[i].tag;
        if (!strncmp(t, "red", 3)) side.n[i].emi = cd && !countdown.go && t[3] - '0' < countdown.lights ? 14.f : 0.f;
        else if (!strncmp(t, "green", 5)) side.n[i].emi = cd && countdown.go ? 14.f : 0.f;
    }
    if (flagsNode >= 0) {
        int key = gameState == S_RACING || gameState == S_PAUSED ? race.passed * 10 + race.lap + (race.started ? 1000 : 0) : -1;
        if (key != flagKey) {
            float c[64][3];
            flagKey = key;
            for (int i = 0; i < nFlag; i++) { bool g = key >= 0 && gate_passed(flagGate[i]); c[i][0] = g ? 0.55f : 0.3f; c[i][1] = g ? 0.3f : 0.012f; c[i][2] = 0.012f; }
            glBindBuffer(GL_ARRAY_BUFFER, side.t->nodes[flagsNode].colVbo);
            glBufferSubData(GL_ARRAY_BUFFER, 0, MINV(nFlag, side.t->nodes[flagsNode].inst) * 12, c);
        }
    }
    if (rail.on) {
        int k = 0, w = 0;
        M4 m[T_COUNT * 4];
        for (int i = 0; i < bridge.t->n; i++) {
            if (strcmp(bridge.t->nodes[i].tag, "wagon")) continue;
            double z = train_head() - (k + 0.5) * T_WAGON - k * T_GAP;
            k++;
            NodeRT *n = &bridge.n[i];
            n->loc.m[14] = (float)z;
            n->on = z > rail.y0 - 4.6 && z < rail.y1 + 4.6;
            for (int e = -1; e <= 1; e += 2) for (int d = -1; d <= 1; d += 2, w++) {
                if (w >= COUNT(m)) break;
                if (n->on) { m[w] = m4_rotx(train.at / 0.262); m[w].m[12] = (float)rail.wx; m[w].m[13] = (float)rail.wy; m[w].m[14] = (float)(z + e * (T_WAGON / 2 - 1.5) + d * 0.5); }
                else m[w] = m4_scale(0, 0, 0);
            }
        }
        if (wheelsNode >= 0 && w) { glBindBuffer(GL_ARRAY_BUFFER, bridge.t->nodes[wheelsNode].instVbo); glBufferSubData(GL_ARRAY_BUFFER, 0, MINV(w, bridge.t->nodes[wheelsNode].inst) * 64, m); }
    }
    extern int camMode;
    Car *f = demo_focus();
    bool under = f && nBridge && gameState == S_RACING && camMode == 0 && under_bridge(f);
    fade += ((under ? 0.3 : 1) - fade) * MINV(1, dt * 9);
    if (nBridge) for (int i = 0; i < bridge.t->n; i++) if (!strcmp(bridge.t->nodes[i].tag, "fade")) bridge.n[i].opa = (float)fade;
    if (rail.on) inst_update(&bridge);
}

// ── cameras
static const char *CAMS[] = { "Classic", "Chase", "Bonnet" };
int camMode;
static struct { bool cut; int mode, tvKind; V3 look, tvPos; double head, shake, zoom, tvT, tvFov, up; } cs = { true, -1, 0, { 0 }, { 0 }, 0, 0, 1, 0, 30, 0 };
static void view_cut(void) { cs.cut = true; cs.tvT = 0; }
static void view_shake(double k) { cs.shake = MINV(1, cs.shake + k * 0.8); }
static void update_camera(double dt) {
    Car *f = demo_focus();
    if (!f) return;
    int mode = camMode == 2 && f->wreck > 0 ? 1 : camMode;
    if (mode != cs.mode) cs.cut = true;
    cs.mode = mode;
    V3 P = v3(f->col, altitude(f) * HS, f->row), at;
    bool racing = f == &car, cut = cs.cut;
#define E_(k) (cut ? 1 : 1 - exp(-dt * (k)))
    double wide = (double)winW / winH, fov = 40, blur = 0, rad = 48;
    cam.aspect = wide;
    G.carPos = vadd(P, v3(0, 0.5, 0));
    G.see = 0;
    if (racing && mode == 0) {
        cs.look = vlerp(cs.look, vadd(P, v3(f->vx * 0.3, 0, f->vy * 0.3)), E_(4.5));
        double sp = MINV(1, fabs(f->speed) / 25), el = 0.74;
        cs.zoom += (lerpd(29, 37, sp) * (wide < 1 ? 1.35 : 1) - cs.zoom) * E_(1.4);
        double d = cs.zoom;
        cam.pos = vadd(cs.look, v3(d * cos(el) * 0.7071, d * sin(el), d * cos(el) * 0.7071));
        cam_look(&cam, cs.look);
        fov = 32; G.see = 1; rad = 46;
        G.focus = cs.look;
    } else if (racing) {
        Model *own = views[nCarView - 1].m;
        double vang = f->speed > 3 ? atan2(f->vy, f->vx) : f->angle, aim = f->angle + ang_diff(vang - f->angle) * (mode == 1 ? 0.35 : 0);
        if (cut) { cs.head = aim; cs.up = P.y; }
        cs.head += ang_diff(aim - cs.head) * E_(mode == 1 ? 7 : 30);
        double c = cos(cs.head), s = sin(cs.head), sp = clampd(fabs(f->speed) / 27, 0, 1);
        cs.up += (P.y - cs.up) * E_(9);
        if (mode == 1) {
            double tow = f->van ? 1 : own->tall, d = (lerpd(4.5, 5, sp) + 3.6 * tow) * (wide < 1 ? 1.35 : 1), px = P.x - c * d, pz = P.z - s * d;
            double gy = px >= 0 && px <= 200 && pz >= 0 && pz <= 200 ? world_y(px, pz) : cs.up;
            cam.pos = v3(px, MAXV(cs.up + 1.72 + 1.5 * tow, gy + 0.75), pz);
            cam_look(&cam, v3(P.x + c * 4, cs.up + 0.62, P.z + s * 4));
            fov = lerpd(56, 71, sp * sp); blur = 0.055 * smoothd(0.6, 1, sp); G.see = 1;
        } else {
            cam.pos = v3(P.x + c * own->eye[0], P.y + own->eye[1], P.z + s * own->eye[0]);
            cam_look(&cam, v3(P.x + c * 12, P.y + own->eye[1] - 0.27 + sin(own->nz) * 12, P.z + s * 12));
            fov = lerpd(66, 80, sp * sp); blur = 0.07 * smoothd(0.6, 1, sp);
        }
        rad = 40;
        G.focus = v3(P.x + c * 21, P.y, P.z + s * 21);
    } else {
        cs.tvT -= dt;
        if (cs.tvT <= 0 || vlen(vsub(P, cs.tvPos)) > 58) {
            static const double UP[] = { 0.55, 1.1, 5.2 };
            cs.tvT = 9;
            cs.tvKind = (cs.tvKind + 1) % 3;
            int i = (f->pathIdx + (int)floor((cs.tvKind == 1 ? 26 : 34) / pathStep + 0.5)) % pathCount;
            double off = (pathCurv[i] > 0 ? -1 : 1) * (cs.tvKind == 2 ? wallDist + 1 : halfW + 1.6), x = path[i][0] + pathN[i][0] * off, z = path[i][1] + pathN[i][1] * off;
            cs.tvPos = v3(x, (deckAt[i] ? pathElev[i] * HS : world_y(clampd(x, 0, 200), clampd(z, 0, 200))) + UP[cs.tvKind], z);
            cs.cut = cut = true;
            cs.look = P;
        }
        cs.look = vlerp(cs.look, vadd(P, v3(f->vx * 0.12, 0.45, f->vy * 0.12)), E_(7));
        cam.pos = cs.tvPos;
        cam_look(&cam, cs.look);
        double d = vlen(vsub(cam.pos, cs.look)), want = clampd(2 * atan(5.4 / MAXV(3, d)) * 180 / PI, 13, 62);
        cs.tvFov += (want - cs.tvFov) * E_(2.4);
        fov = cs.tvFov * (wide < 1 ? 1.5 : 1);
        G.see = 1;
        at = vlerp(cam.pos, cs.look, clampd(16 / MAXV(d, 16), 0.2, 0.8));
        G.focus = v3(at.x, P.y, at.z);
        rad = 44;
    }
    if (cs.shake > 0.01) {
        cs.shake *= exp(-dt * 6);
        double k = cs.shake * cs.shake * (camMode == 0 && racing ? 0.5 : 0.16), t = G.time * 47, r = sin(t * 1.3) * k * 0.08;
        cam.pos.x += (float)(sin(t * 1.1) * k); cam.pos.y += (float)(sin(t * 1.7) * k);
        V3 a = vadd(vmul(cam.right, cos(r)), vmul(cam.up, sin(r)));
        cam.up = vcross(cam.back, a); cam.right = a;
    }
    cam.fov = cut ? fov : lerpd(cam.fov, fov, E_(6));
    cam_update(&cam);
    cs.cut = false;
    final.blur = blur;
    at = racing ? (camMode == 0 ? cs.look : G.focus) : vlerp(P, cam.pos, 0.3);
    if (Q->lite && racing) rad = camMode == 0 ? 36 : 34;
    aim_sun(v3(at.x, P.y, at.z), rad);
}

// ── one picture of the race
static void headlights(void) {
    nSpot = 0;
    if (!look.lights) return;
    V3 col = vmul(v3(1, srgb2lin(0xe6 / 255.f), srgb2lin(0xbd / 255.f)), BEAM);
    for (int i = Q->lite ? nCarView - 1 : 0; i < nCarView && nSpot < 7; i++) {
        Model *m = views[i].m;
        M4 *w = &m->in.n[m->tilt].wld;
        for (int s = 1; s >= -1; s -= 2) {
            Spot q;
            q.pos = m4_pt(w, v3(m->lamp[0] - 0.35, m->lamp[1], s * m->lamp[2]));
            q.dir = vnorm(vsub(q.pos, m4_pt(w, v3(m->lamp[0] + 10, m->lamp[1] - 4.2, s * (m->lamp[2] + 0.1)))));
            q.col = views[i].o->wreck > 0 ? v3(0, 0, 0) : col;
            q.dist = 38; q.decay = 1.25; q.cone = cos(0.56); q.pen = cos(0.56 * 0.1);
            spots[nSpot++] = q;
        }
    }
}
static void collect_all(const Frustum *f, V3 eye, bool shadow) {
    collect(&side, f, eye, shadow); collect(&bridge, f, eye, shadow); collect(&nature, f, eye, shadow); collect(&outer, f, eye, shadow);
    for (int i = 0; i < nView; i++) {
        collect(&views[i].m->in, f, eye, shadow);
        for (int k = 0; k < views[i].m->nPiece; k++) if (views[i].m->piece[k].active) collect(&views[i].m->piece[k].in, f, eye, shadow);
    }
    for (int i = 0; i < nShot; i++) collect(&shotInst[shots[i].kind][i], f, eye, shadow);
    for (int i = 0; i < nMine; i++) collect(&mineInst[i], f, eye, shadow);
}
static void draw_ground(void) {
    M4 id = m4_id();
    Prog *p = use_material(terrMat, slotBase, &cam);
    object_uniforms(p, &id, &cam, true);
    set_cull(0, false);
    int k = Q->lite;
    for (int i = 0; i < 100; i++) {
        if (!in_frustum(&cam.f, chunk[i].c, chunk[i].r)) continue;
        bind_vao(chunk[i].vao);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, chunkIb[k]);
        glDrawElements(GL_TRIANGLES, chunkN[k], GL_UNSIGNED_INT, 0);
        stat.draws++; stat.tris += chunkN[k] / 3;
    }
}
static void draw_grass(void) {
    M4 id = m4_id();
    Prog *p = use_material(grassMat, slotBase, &cam);
    object_uniforms(p, &id, &cam, true);
    bind_vao(grassVao); set_cull(2, false);
    draw_geo(grassGeo, 0, Q->grass);
}
static void draw_sky(void) {
    use_material(skyMat, slotBase, &cam);
    bind_vao(skyVao); set_cull(1, false);
    draw_geo(skyGeo, 0, 0);
}
static void draw_items(int from, int to) { for (int i = 0; i < nItem; i++) if (items[i].order >= from && items[i].order < to) draw_item(&items[i], &cam); }
// ground shadows for the settings above Very low, where the land throws them too
static void draw_ground_shadow(void) {
    M4 id = m4_id();
    glUseProgram(depthGl[0]);
    glUniformMatrix4fv(depthL[0].model, 1, 0, id.m);
    set_cull(1, false);
    for (int i = 0; i < 100; i++) if (in_frustum(&sun.f, chunk[i].c, chunk[i].r)) { bind_vao(chunk[i].vao); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, chunkIb[0]); glDrawElements(GL_TRIANGLES, chunkN[0], GL_UNSIGNED_INT, 0); }
}
static void render_world(double dt) {
    G.time += dt;
    for (int i = 0; i < nView; i++) { if (views[i].o->isVan) pose_van(views[i].o, views[i].m, dt > 0 ? dt : 1e-4); else pose_car(views[i].o, views[i].m, dt > 0 ? dt : 1e-4); }
    skid_flush(false);
    if (dt > 0 || cs.cut) update_camera(dt > 0 ? dt : 0.016);
    if (opt.weapons) { weapons_load(); pose_weapons(); }
    update_wrecks(dt * PACE);
    fx_update(dt);
    update_lod();
    update_scenery(dt);
    for (int i = 0; i < nView; i++) { inst_update(&views[i].m->in); for (int k = 0; k < views[i].m->nPiece; k++) if (views[i].m->piece[k].active) inst_update(&views[i].m->piece[k].in); }
    headlights();
    slotBase = (Q->lite ? 0 : 2) + (opt.weapons ? 1 : 0) + (look.lights ? 4 : 0);
    final.expo = look.expo;
    stat.tris = stat.draws = 0;
    stamp++;
    gpu_mark(0);
    crowds_pick();
    nItem = 0;
    crowds_collect(SHADOW);
    collect_all(&sun.f, sun.pos, true);
    draw_shadows(sun.fbo, sun.size, &sun.vp);
    if (!Q->lite) draw_ground_shadow();
    bind_tex(U_SHADOW, GL_TEXTURE_2D, sun.tex); bind_tex(U_ENV, GL_TEXTURE_2D, envTex);
    gpu_mark(1);
    begin_main(v3(0, 0, 0));
    nItem = 0;
    crowds_collect(VIEW);
    collect_all(&cam.f, cam.pos, false);
    qsort(items, nItem, sizeof *items, item_cmp);
    draw_items(0, 5);
    gpu_mark(2);
    draw_grass();
    draw_ground();
    gpu_mark(3);
    draw_items(5, 10); // land outside the map
    draw_sky();
    draw_items(1000, 1005);
    fx_draw();
    draw_items(1005, 2000);
    gpu_mark(4);
    draw_post(&cam);
}

// ── the showroom
static Inst hall;
static int showCar = -1;
static double showSpin;
static void render_showroom(double dt) {
    static Camera c = { { 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, 30, 1.777, 0.1, 100 };
    static GLuint hallEnv;
    if (!hall.t) { hall = inst_new(tree_load("showroom")); inst_keep(&hall); inst_update(&hall); hallEnv = tex_gl(tex_entry("showroom.env")); shadow_target(&spotSh.tex, &spotSh.fbo, 2048); }
    G.time += dt;
    Model *m = model_get(ui.car, false);
    if (showCar != ui.car) { showCar = ui.car; showSpin = -1.05; }
    showSpin += dt * 0.42;
    M4 t = m4_trans(0, 0.09, 0), r = m4_roty(showSpin);
    m->in.n[m->root].loc = m4_mul(&t, &r); m->in.n[m->root].on = 1;
    set_tilt(m, 0, 0);
    m->in.n[m->body].loc = m4_id();
    show_wreck(m, false);
    for (int i = 0; i < m->nWheel; i++) set_wheel(m, i, i < 2 ? 0.3 : 0, m->in.t->nodes[m->hub[i]].pos.y, 0);
    model_lamps(m, 0.4, 3);
    model_beacons(m, true);
    inst_update(&m->in);
    double wide = (double)winW / winH;
    c.aspect = wide;
    c.pos = v3(0, 2.15, wide > 1.25 ? 8.2 : 11);
    cam_look(&c, v3(0, 0.55, 0));
    c.offX = wide > 1.25 ? 0.17 : 0; c.offY = wide > 1.25 ? 0 : 0.17;
    cam_update(&c);
    // key light with a shadow, and a cool rim light
    V3 k = v3(3.5, 7, 4.5), b = v3(-5, 4, -5);
    Spot a = { k, vnorm(k), vmul(v3(1, srgb2lin(0xf2 / 255.f), srgb2lin(0xe0 / 255.f)), 900), 30, 1.8, cos(0.6), cos(0.6 * 0.2) }, z = { b, vnorm(b), vmul(v3(srgb2lin(0x9c / 255.f), srgb2lin(0xc4 / 255.f), 1), 160), 30, 1.8, cos(0.7), cos(0.7 * 0.1) };
    spots[0] = a; spots[1] = z; nSpot = 2;
    Camera l = { k, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, 1.2 * 180 / PI, 1, 2, 30 };
    cam_look(&l, v3(0, 0, 0)); cam_update(&l);
    spotSh.vp = l.vp; spotSh.mat = m4_mul(&BIAS, &l.vp);
    V3 fog = env.fogCol;
    double fd = env.fogD, ei = env.envI;
    env.fogCol = v3(srgb2lin(7 / 255.f), srgb2lin(8 / 255.f), srgb2lin(10 / 255.f)); env.fogD = 0.075; env.envI = 1;
    G.see = 0;
    slotBase = Q->lite ? 8 : 9;
    stamp++;
    nItem = 0;
    collect(&hall, &l.f, k, true); collect(&m->in, &l.f, k, true);
    draw_shadows(spotSh.fbo, 2048, &spotSh.vp);
    bind_tex(U_SPOT, GL_TEXTURE_2D, spotSh.tex); bind_tex(U_ENV, GL_TEXTURE_2D, hallEnv);
    begin_main(env.fogCol);
    nItem = 0;
    collect(&hall, &c.f, c.pos, false); collect(&m->in, &c.f, c.pos, false);
    qsort(items, nItem, sizeof *items, item_cmp);
    for (int i = 0; i < nItem; i++) draw_item(&items[i], &c);
    final.expo = 1; final.blur = 0;
    draw_post(&c);
    env.fogCol = fog; env.fogD = fd; env.envI = ei;
}
static void set_quality(int i) {
    qIdx = i;
    steady.i = 0; steady.skip = 40; steady.n = steady.late = 0;
    targets_make();
}
