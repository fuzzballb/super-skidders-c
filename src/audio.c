// All sound is made from scratch: engines, tyres, bangs, music. Played through WASAPI
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <avrt.h>
#undef small
#define SR 48000
#define BLOCK 128
static CRITICAL_SECTION snd_cs;
static volatile bool sound_on = true, snd_alive;
static u32 arnd = 88172645u;
static float anoise(void) { arnd = arnd * 1664525u + 1013904223u; return (float)(arnd / 2147483648.0 - 1); }
static float arand(void) { return anoise() * 0.5f + 0.5f; }

typedef struct { float a, b, k, a1, a2, a3, lo, bp; } SVF;
static void svf_set(SVF *s, float f, float q) { float g = tanf(3.14159265f * MINV(f, SR * 0.42f) / SR), k = 1 / q; s->k = k; s->a1 = 1 / (1 + g * (g + k)); s->a2 = g * s->a1; s->a3 = g * s->a2; }
static float svf_run(SVF *s, float x) {
    float v3_ = x - s->b, v1 = s->a1 * s->a + s->a2 * v3_, v2 = s->b + s->a2 * s->a + s->a3 * v3_;
    s->a = 2 * v1 - s->a + 1e-20f; s->b = 2 * v2 - s->b;
    s->lo = v2; s->bp = v1 * s->k;
    return v2;
}
// ── engines, cylinder by cylinder
typedef struct {
    const char *kind;
    int n; float fire[8]; int bank[8]; float w, len[2], refl, bal, form[3][3], lp[2], rasp, intake[2], pops, whine, drive, gain;
    double idle, red, up; int nGear; double gears[6];
} Engine;
static const Engine ENGINES[] = {
    { "compact", 4, { 0, .25f, .5f, .75f }, { 0, 1, 1, 0 }, .05f, { 1.15f, 1.2f }, .62f, .92f, { { 128, 1.6f, 1 }, { 410, 2.2f, .75f }, { 1150, 1.8f, .32f } }, { 900, 5200 }, .4f, { 330, .8f }, 1, 0, 1.5f, 1.15f, 1000, 7400, 9, 5, { .24, .4, .58, .79, 1.1 } },
    { "muscle", 8, { 0, .125f, .25f, .375f, .5f, .625f, .75f, .875f }, { 0, 1, 0, 0, 1, 0, 1, 1 }, .045f, { 1.9f, 2.25f }, .6f, .62f, { { 72, 1.3f, 1.5f }, { 185, 1.8f, 1 }, { 620, 1.6f, .35f } }, { 650, 3600 }, .34f, { 210, .9f }, .7f, 0, 1.7f, .85f, 780, 6200, 7, 4, { .29, .5, .77, 1.12 } },
    { "formula", 6, { 0, 1 / 6.f, 2 / 6.f, .5f, 4 / 6.f, 5 / 6.f }, { 0, 1, 0, 1, 0, 1 }, .07f, { .62f, .64f }, .55f, .94f, { { 260, 1.4f, .8f }, { 780, 1.8f, .9f }, { 2100, 1.7f, .4f } }, { 1500, 8200 }, .32f, { 620, .7f }, .9f, .05f, 1.5f, 1, 2600, 12200, 16, 6, { .24, .37, .51, .66, .84, 1.08 } },
    { "twin", 2, { 0, .375f }, { 0, 0 }, .042f, { .85f, .85f }, .6f, 1, { { 95, 1.5f, 1.2f }, { 270, 2, 1 }, { 900, 1.8f, .4f } }, { 900, 4200 }, .45f, { 260, 1 }, .8f, 0, 1.6f, .8f, 1050, 6800, 10, 3, { .32, .6, 1.12 } },
    { "six", 6, { 0, 1 / 6.f, 2 / 6.f, .5f, 4 / 6.f, 5 / 6.f }, { 0, 0, 0, 1, 1, 1 }, .05f, { 1.4f, 1.55f }, .6f, .8f, { { 105, 1.5f, 1 }, { 330, 2, .9f }, { 980, 1.8f, .35f } }, { 800, 5000 }, .45f, { 280, .8f }, .8f, 0, 1.5f, 1, 900, 7200, 9, 5, { .24, .4, .58, .79, 1.1 } },
};
static int engine_kind(const char *shape, int cyl) { for (int i = 0; i < COUNT(ENGINES); i++) if (!strcmp(ENGINES[i].kind, shape)) return i; return cyl == 2 ? 3 : cyl == 6 ? 4 : cyl == 8 ? 1 : 0; }
typedef struct { float buf[512], z, r; int n, i; } Pipe;
typedef struct { int kind; float rpm, red, load, vol, pan, far_; } VTarget;
typedef struct { int kind; float rpm, load, vol, pan, age[8], amp[8], trim[8], phase, pop, popE, dcX, dcY, wp, wasLoad, drift; int next; Pipe pipe[2]; SVF form[3], tone, air, hiss, dist; VTarget t; } Voice;
#define NVOICE 5
static Voice voices[NVOICE];
static float pipe_run(Pipe *p, float x) { float d = p->buf[p->i]; p->z += (d - p->z) * 0.45f; float y = x - p->z * p->r + 1e-20f; p->buf[p->i] = y; if (++p->i >= p->n) p->i = 0; return y; }
static void voice_kind(Voice *v, int k) {
    const Engine *p = &ENGINES[k];
    VTarget t = v->t;
    float rpm = v->rpm, load = v->load, vol = v->vol, pan = v->pan;
    memset(v, 0, sizeof *v);
    v->t = t; v->rpm = rpm; v->load = load; v->vol = vol; v->pan = pan; v->kind = k;
    for (int i = 0; i < 8; i++) { v->age[i] = 9; v->trim[i] = 1 + 0.13f * sinf(i * 12.9898f + 4.1f); }
    for (int i = 0; i < 2; i++) { v->pipe[i].n = (int)(2 * p->len[i] / 480 * SR + 0.5f); v->pipe[i].r = p->refl; }
    for (int i = 0; i < 3; i++) svf_set(&v->form[i], p->form[i][0], p->form[i][1]);
    svf_set(&v->air, p->intake[0], 2.2f); svf_set(&v->hiss, 1900, 0.8f);
}
static void voice_render(Voice *v, float *L, float *R, int n) {
    VTarget *t = &v->t;
    if (t->kind != v->kind || !v->pipe[0].n) voice_kind(v, t->kind);
    const Engine *p = &ENGINES[v->kind];
    if (t->vol < 0.0005f && v->vol < 0.0005f) { v->vol = 0; v->rpm = t->rpm; return; }
    const float kR = 1 - expf(-1 / (0.028f * SR)), kL = 1 - expf(-1 / (0.022f * SR)), kV = 1 - expf(-1 / (0.05f * SR)), popFade = expf(-1 / (0.0045f * SR));
    float rn = MINV(1, v->rpm / t->red), open = MINV(1, v->load * 0.72f + rn * 0.38f), hiR = 0.35f + 0.65f * rn;
    svf_set(&v->tone, p->lp[0] + (p->lp[1] - p->lp[0]) * open * open, 0.75f);
    svf_set(&v->dist, 9000 * expf(-2.6f * t->far_) + 350, 0.7f);
    if (v->wasLoad > 0.5f && t->load < 0.15f && rn > 0.55f) v->popE = p->pops;
    v->wasLoad = t->load > 0.5f ? 1 : t->load < 0.15f ? 0 : v->wasLoad;
    if (t->load > 0.3f) v->popE = 0;
    v->popE *= expf(-n / (0.55f * SR));
    v->drift += (anoise() * 0.012f * (1 - rn) - v->drift) * MINV(1, n / (0.06f * SR));
    for (int i = 0; i < n; i++) {
        v->rpm += (t->rpm - v->rpm) * kR; v->load += (t->load - v->load) * kL; v->vol += (t->vol - v->vol) * kV; v->pan += (t->pan - v->pan) * kV;
        float dp = v->rpm * (1 + v->drift) / 120 / SR, load = v->load;
        v->phase += dp;
        if (v->phase >= 1 && v->next >= p->n) { v->phase -= 1; v->next = 0; }
        while (v->next < p->n && v->phase >= p->fire[v->next]) {
            int k = v->next++;
            v->age[k] = v->phase - p->fire[k];
            v->amp[k] = v->trim[k] * (0.42f + 0.58f * load) * (1 + anoise() * (0.07f + 0.16f * (1 - load) * (1 - rn)));
            if (v->popE > 0.04f && fabsf(anoise()) < v->popE * 0.3f) v->pop = 1.1f + 0.9f * fabsf(anoise());
        }
        float bk[2] = { 0, 0 }, breathe = 0, w = p->w * (1 - 0.25f * load);
        for (int k = 0; k < p->n; k++) {
            float g = v->age[k];
            if (g > 0.75f) continue;
            v->age[k] = g + dp;
            float x = g / w;
            if (x < 9) bk[p->bank[k]] += x * expf(1 - x) * v->amp[k];
            if (g > 0.25f && g < 0.5f) breathe += sinf((g - 0.25f) * 12.566f);
        }
        float nz = anoise(), rasp = nz * (bk[0] + bk[1]) * p->rasp * (0.12f + 0.5f * load * hiR), crack = 0;
        if (v->pop > 0.002f) { crack = (nz * 0.8f + 0.5f) * v->pop; v->pop *= popFade; }
        float pi_ = pipe_run(&v->pipe[0], bk[0] + rasp + crack) + pipe_run(&v->pipe[1], bk[1] + crack * 0.6f) * p->bal, y = pi_ * 0.42f;
        for (int f = 0; f < 3; f++) { svf_run(&v->form[f], pi_); y += v->form[f].bp * p->form[f][2]; }
        y = svf_run(&v->tone, y);
        svf_run(&v->air, breathe * (0.5f + 0.35f * nz)); y += v->air.bp * p->intake[1] * load * load * 0.8f;
        svf_run(&v->hiss, nz); y += v->hiss.bp * (0.012f + 0.05f * load * rn);
        if (p->whine) { v->wp += dp * 21; v->wp -= floorf(v->wp); y += sinf(v->wp * 6.28318f) * p->whine * (0.4f + load) * rn; }
        float o = y - v->dcX + 0.996f * v->dcY;
        v->dcX = y; v->dcY = o;
        float s = tanhf(o * p->drive * (0.75f + 0.35f * load)) * p->gain;
        if (t->far_ > 0.02f) s = svf_run(&v->dist, s);
        s *= v->vol;
        L[i] += s * sqrtf(0.5f - 0.5f * v->pan) * 1.414f; R[i] += s * sqrtf(0.5f + 0.5f * v->pan) * 1.414f;
    }
}

// ── tone filters and level control
typedef struct { float b0, b1, b2, a1, a2, x1, x2, y1, y2; } Biq;
static float biq_run(Biq *q, float x) { float y = q->b0 * x + q->b1 * q->x1 + q->b2 * q->x2 - q->a1 * q->y1 - q->a2 * q->y2 + 1e-20f; q->x2 = q->x1; q->x1 = x; q->y2 = q->y1; q->y1 = y; return y; }
enum { F_NONE, F_LOW, F_HIGH, F_BAND, F_SHELF, F_PEAK };
static void biq_set(Biq *q, int type, double f, double Q_, double db) {
    double w = 2 * PI * MINV(f, SR * 0.45) / SR, c = cos(w), s = sin(w), A = pow(10, db / 40), al = s / (2 * (type == F_LOW || type == F_HIGH ? pow(10, Q_ / 20) : Q_)), b0, b1, b2, a0, a1, a2;
    if (type == F_LOW) { b0 = b2 = (1 - c) / 2; b1 = 1 - c; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
    else if (type == F_HIGH) { b0 = b2 = (1 + c) / 2; b1 = -1 - c; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
    else if (type == F_BAND) { b0 = al; b1 = 0; b2 = -al; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
    else if (type == F_SHELF) { double e = s * sqrt(2) * sqrt(A); b0 = A * (A + 1 - (A - 1) * c + e); b1 = 2 * A * (A - 1 - (A + 1) * c); b2 = A * (A + 1 - (A - 1) * c - e); a0 = A + 1 + (A - 1) * c + e; a1 = -2 * (A - 1 + (A + 1) * c); a2 = A + 1 + (A - 1) * c - e; }
    else { b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * c; a2 = 1 - al / A; }
    q->b0 = (float)(b0 / a0); q->b1 = (float)(b1 / a0); q->b2 = (float)(b2 / a0); q->a1 = (float)(a1 / a0); q->a2 = (float)(a2 / a0);
}
typedef struct { float thr, knee, slope, at, rl, g, make; } Comp;
static float comp_db(const Comp *c, float x) { float o = x - c->thr; return o <= 0 ? 0 : o < c->knee ? -c->slope * o * o / (2 * c->knee) : -c->slope * (o - c->knee / 2); }
static void comp_init(Comp *c, float thr, float knee, float ratio, float at, float rl) { c->thr = thr; c->knee = knee; c->slope = 1 - 1 / ratio; c->at = 1 - expf(-BLOCK / 8 / (at * SR)); c->rl = 1 - expf(-BLOCK / 8 / (rl * SR)); c->g = 0; c->make = -0.6f * comp_db(c, 0); }
static void comp_run(Comp *c, float *L, float *R, int n) {
    for (int o = 0; o < n; o += 8) {
        float p = 1e-6f;
        for (int i = o; i < o + 8; i++) { p = MAXV(p, fabsf(L[i])); p = MAXV(p, fabsf(R[i])); }
        float want = comp_db(c, 20 * log10f(p)), g0 = c->g;
        c->g += (want - c->g) * (want < c->g ? c->at : c->rl);
        float a = powf(10, (g0 + c->make) / 20), b = powf(10, (c->g + c->make) / 20);
        for (int i = o; i < o + 8; i++) { float k = a + (b - a) * (i - o) / 8; L[i] *= k; R[i] *= k; }
    }
}

// ── one-off sounds
typedef struct { bool on, music; int wave, ftype; const float *buf[2]; int len; double pos, rate; double ph, f0, f1, ft; float vol, dur, att; double fc0, fc1, fq; int delay, age; Biq bq[2]; } Snd;
enum { W_NOISE = 10, W_BUF };
#define NSND 96
static Snd snds[NSND];
static float noiseBuf[SR];
static void snd_add(Snd s) {
    if (!snd_alive) return;
    EnterCriticalSection(&snd_cs);
    int k = 0;
    for (int i = 0; i < NSND; i++) { if (!snds[i].on) { k = i; break; } if (snds[i].age > snds[k].age) k = i; }
    s.on = true;
    snds[k] = s;
    LeaveCriticalSection(&snd_cs);
}
static float wave_at(int w, double p) {
    double x = p - floor(p);
    switch (w) { case SINE: return (float)sin(x * 2 * PI); case TRIANGLE: return (float)(x < 0.25 ? 4 * x : x < 0.75 ? 2 - 4 * x : 4 * x - 4); case SQUARE: return x < 0.5 ? 0.8f : -0.8f; default: return (float)(x < 0.5 ? 2 * x : 2 * x - 2) * 0.9f; }
}
static void snd_render(Snd *s, float *L, float *R, int n) {
    int i = 0;
    if (s->delay >= n) { s->delay -= n; return; }
    i = s->delay; s->delay = 0;
    double t = (double)s->age / SR;
    if (s->ftype) for (int c = 0; c < 2; c++) biq_set(&s->bq[c], s->ftype, s->fc1 ? s->fc0 * pow(s->fc1 / s->fc0, MINV(1, t / s->dur)) : s->fc0, s->fq, 0);
    for (; i < n; i++, s->age++) {
        t = (double)s->age / SR;
        float l, r, g;
        if (s->wave == W_BUF) {
            int k = (int)s->pos;
            if (k + 1 >= s->len) { s->on = false; return; }
            float f = (float)(s->pos - k);
            l = s->buf[0][k] + (s->buf[0][k + 1] - s->buf[0][k]) * f; r = s->buf[1][k] + (s->buf[1][k + 1] - s->buf[1][k]) * f;
            s->pos += s->rate;
            l = biq_run(&s->bq[0], l); r = biq_run(&s->bq[1], r);
            g = s->vol;
        } else {
            if (t > s->dur + 0.03) { s->on = false; return; }
            if (s->wave == W_NOISE) { l = noiseBuf[(int)s->pos % SR]; s->pos += s->rate; }
            else { l = wave_at(s->wave, s->ph); s->ph += (s->f1 ? s->f0 * pow(s->f1 / s->f0, MINV(1, t / s->ft)) : s->f0) / SR; }
            if (s->ftype) l = biq_run(&s->bq[0], l);
            r = l;
            g = t < s->att ? s->vol * (float)(t / s->att) : s->vol * powf(0.001f / s->vol, (float)MINV(1, (t - s->att) / (s->dur - s->att)));
        }
        L[i] += l * g; R[i] += r * g;
    }
}
static void snd_beep(double f, double dur, int type, double vol, double delay) { Snd s = { .wave = type, .f0 = f, .vol = (float)vol, .dur = (float)dur, .delay = (int)(delay * SR) }; snd_add(s); }
static void snd_noise(double vol, double dur, double from, double to, int type, double q) { if (vol < 0.02) return; Snd s = { .wave = W_NOISE, .rate = 1, .vol = (float)vol, .dur = (float)dur, .ftype = type, .fc0 = from, .fc1 = to, .fq = q }; snd_add(s); }
static void snd_thud(double k) { Snd s = { .wave = SINE, .f0 = 90, .f1 = 35, .ft = 0.12, .vol = (float)(0.5 * k), .dur = 0.18f }; if (k < 0.01) return; snd_add(s); snd_noise(0.25 * k, 0.1, 900, 0, F_LOW, 1); }
static void snd_launch(double vol) { snd_noise(0.55 * vol, 0.55, 2600, 500, F_BAND, 0.8); }
static void snd_move(void) { snd_beep(600, 0.06, TRIANGLE, 0.12, 0); }
static void snd_select(void) { snd_beep(880, 0.1, TRIANGLE, 0.15, 0); snd_beep(1320, 0.12, TRIANGLE, 0.1, 0.07); }
static void snd_fanfare(bool win) {
    static const int N[] = { 523, 659, 784, 1047, 784, 1047 };
    if (win) for (int i = 0; i < 6; i++) snd_beep(N[i], 0.18, TRIANGLE, 0.2, i * 0.13);
    else { snd_beep(523, 0.15, TRIANGLE, 0.18, 0); snd_beep(392, 0.3, TRIANGLE, 0.18, 0.16); }
}

// ── bangs and tyre loops, worked out once
typedef struct { float a, k, gain; } Smooth;
static Smooth smoother(double hz) { Smooth s; s.a = 0; s.k = (float)(1 - exp(-6.2832 * hz / SR)); s.gain = 0.9f / sqrtf(s.k / (2 - s.k) / 3); return s; }
static float smooth_next(Smooth *s) { s->a += (anoise() - s->a) * s->k; return s->a * s->gain; }
static struct { float *d[2]; int n; } blast[2];
static struct { float *d; int n; } squeal, scrub;
static void make_blast(int big) {
    static const double B[2][3][2] = { { { 0, 1 } }, { { 0, 1 }, { 0.17, 0.75 }, { 0.42, 0.35 } } };
    int nb = big ? 3 : 1, N = (int)(SR * (big ? 4.4 : 2));
    float *sub = xalloc(N * 4), *o[2] = { xalloc(N * 4), xalloc(N * 4) }, peak = 0;
    struct { float t, f, a, d, pan; } bits[34];
    for (int k = 0; k < 34; k++) { bits[k].t = 0.35f + powf(arand(), 1.5f) * 2.5f; bits[k].f = 380 + arand() * 2300; bits[k].a = 0.03f + arand() * 0.09f; bits[k].d = 14 + arand() * 40; bits[k].pan = arand(); }
    for (int b = 0; b < nb; b++) { double ph = 0; for (int i = (int)(B[big][b][0] * SR); i < N; i++) { double t = (double)i / SR - B[big][b][0]; ph += 6.2832 * (29 + 85 * exp(-t * 11)) / SR; sub[i] += (float)(sin(ph) * MINV(1, t * 400) * exp(-t * (big ? 3.4 : 6)) * B[big][b][1]); } }
    for (int c = 0; c < 2; c++) {
        Smooth churn = smoother(16);
        float a = 0, b = 0, hp = 0;
        for (int i = 0; i < N; i++) {
            float t = (float)i / SR, w = anoise(), en = 0, crack = 0;
            for (int q = 0; q < nb; q++) { float u = t - (float)B[big][q][0], am = (float)B[big][q][1]; if (u < 0) continue; en += am * MINV(1, u * 700) * (expf(-u * (big ? 3.6f : 6.5f)) + (big ? 0.24f : 0.12f) * expf(-u * 1.25f)); crack += am * expf(-u * 75); }
            float fc = 85 + 6500 * expf(-t * 10) + 900 * expf(-t * 2.1f), k = 1 - expf(-6.2832f * fc / SR);
            a += (w - a) * k; b += (a - b) * k;
            float body = b * 0.9f / sqrtf(k) * en * (0.75f + 0.5f * smooth_next(&churn));
            hp += (w - hp) * 0.25f;
            float snap = big && t > 0.3f && arand() < 0.0009f * expf(-(t - 0.3f) * 0.8f) ? anoise() * 1.6f : 0;
            o[c][i] = tanhf(1.9f * (body + sub[i] * 0.85f + (w - hp) * crack * 0.9f)) * 0.9f + snap * 0.22f;
        }
        static const float M[4][2] = { { 1, 1 }, { 1.58f, 0.7f }, { 2.41f, 0.5f }, { 3.13f, 0.3f } };
        if (big) for (int k = 0; k < 34; k++) for (int m = 0; m < 4; m++) {
            int s = (int)(bits[k].t * SR), n = MINV(N, s + (int)(SR * 5 / bits[k].d));
            float g = bits[k].a * (c ? bits[k].pan : 1 - bits[k].pan) * 1.4f * M[m][1], stp = 6.2832f * bits[k].f * M[m][0] / SR, dk = expf(-bits[k].d * (0.7f + 0.3f * M[m][0]) / SR), e = 1;
            for (int i = s; i < n; i++, e *= dk) o[c][i] += sinf((i - s) * stp) * e * g;
        }
        const double E[3][2] = { { 0.13 + c * 0.021, 0.24 }, { 0.29 - c * 0.027, 0.18 }, { 0.52 + c * 0.033, 0.12 } };
        for (int e = 0; e < 3; e++) { int d = (int)(E[e][0] * SR); float z = 0, *src = xalloc(N * 4); memcpy(src, o[c], N * 4); for (int i = d; i < N; i++) o[c][i] += (z += (src[i - d] - z) * 0.09f) * (float)E[e][1] * 2; free(src); }
        for (int i = 0; i < N; i++) { o[c][i] *= MINV(1, (N - i) / (SR * 0.5f)); peak = MAXV(peak, fabsf(o[c][i])); }
    }
    for (int c = 0; c < 2; c++) for (int i = 0; i < N; i++) o[c][i] *= 0.95f / peak;
    free(sub);
    blast[big].d[0] = o[0]; blast[big].d[1] = o[1];
    MemoryBarrier();
    blast[big].n = N;
}
static float *close_loop(float *x, int N, int F) {
    double s = 0;
    for (int i = 0; i < F; i++) x[i] = x[i] * sinf((float)i / F * 1.5708f) + x[N + i] * cosf((float)i / F * 1.5708f);
    for (int i = 0; i < N; i++) s += x[i] * x[i];
    float k = 0.2f / (float)sqrt(s / N);
    for (int i = 0; i < N; i++) x[i] = tanhf(x[i] * k);
    return x;
}
static void make_tyres(void) {
    int N = (int)(3.7 * SR), F = (int)(0.3 * SR);
    float *x = xalloc((N + F) * 4);
    static const double FR[4] = { 610, 688, 835, 1010 };
    for (int q = 0; q < 4; q++) {
        Smooth slow = smoother(5), fast = smoother(70), amp = smoother(9);
        double ph = q;
        float y1 = 0, y2 = 0;
        for (int i = 0; i < N + F; i++) {
            float f = (float)FR[q] * (1 + 0.045f * smooth_next(&slow) + 0.022f * smooth_next(&fast)), w = 6.2832f * f / SR, p = (float)(ph += w);
            float tone = sinf(p) + 0.55f * sinf(2 * p + 0.6f) + 0.34f * sinf(3 * p) + 0.16f * sinf(4 * p + 1) + 0.08f * sinf(5 * p), y = anoise() * 0.16f + 2 * 0.991f * cosf(w * 1.02f) * y1 - 0.991f * 0.991f * y2;
            y2 = y1; y1 = y;
            x[i] += (tone * 0.55f + y * 0.8f) * MAXV(0.08f, 0.55f + 0.6f * smooth_next(&amp));
            if (ph > 6283.185307) ph -= 6283.185307;
        }
    }
    squeal.d = close_loop(x, N, F); MemoryBarrier(); squeal.n = N;
    N = (int)(2.9 * SR);
    x = xalloc((N + F) * 4);
    Smooth grain = smoother(38), swell = smoother(6);
    float a = 0, b = 0, c = 0;
    for (int i = 0; i < N + F; i++) { a += (anoise() - a) * 0.16f; b += (a - b) * 0.16f; c += (b - c) * 0.028f; x[i] = (b - c) * (0.7f + 0.45f * smooth_next(&grain) + 0.3f * smooth_next(&swell)); }
    scrub.d = close_loop(x, N, F); MemoryBarrier(); scrub.n = N;
}
static void snd_explosion(double vol, bool big) {
    if (vol < 0.02 || !blast[big].n) return;
    Snd s = { .wave = W_BUF, .buf = { blast[big].d[0], blast[big].d[1] }, .len = blast[big].n, .rate = (big ? 0.92 : 1.02) + rnd01() * 0.2, .vol = (float)((big ? 1.7 : 1.15) * vol), .dur = 5, .ftype = F_LOW, .fc0 = 500 + 17000 * vol * vol, .fq = 1 };
    snd_add(s);
}

// ── loops that follow the car; every value glides to its target
typedef struct { volatile float to; float v; } Glide;
static float glide(Glide *g, double tau) { return g->v += (g->to - g->v) * (1 - expf((float)(-BLOCK / (SR * tau)))); }
static struct { Glide sq, sc, sqR, scR, pan; double p1, p2; } tyre[2] = { { .p2 = 0 }, { .p1 = 1.6 * SR, .p2 = 1.6 * SR } };
static struct { Glide g, f, q; int pos; Biq bq; } terr = { .f = { 800, 800 }, .q = { 0.8f, 0.8f } };
static Glide engGate, master = { 1, 0 };
static float loop_at(const float *d, int n, double *p, float rate) { int k = (int)*p; float f = (float)(*p - k), v = d[k] + (d[k + 1 < n ? k + 1 : 0] - d[k]) * f; *p += rate; if (*p >= n) *p -= n; return v; }
// open air: a few filtered echoes
static struct { float b[4][4096], z[4]; int i[4]; } rev[2];
static float reverb(int c, float x) {
    static const int D[2][4] = { { 1123, 1571, 2063, 2659 }, { 1213, 1487, 2179, 2531 } };
    float o = 0;
    for (int k = 0; k < 4; k++) {
        int n = D[c][k], *i = &rev[c].i[k];
        float d = rev[c].b[k][*i];
        rev[c].z[k] += (d - rev[c].z[k]) * 0.3f;
        rev[c].b[k][*i] = x + rev[c].z[k] * expf(-8.f * n / SR) + 1e-20f;
        if (++*i >= n) *i = 0;
        o += k & 1 ? -rev[c].z[k] : rev[c].z[k];
    }
    return o * 0.5f;
}
static void mix_block(float *out) {
    static Biq hp[2], warm[2], pres[2];
    static Comp ec, lim;
    static bool ready;
    if (!ready) { for (int c = 0; c < 2; c++) { biq_set(&hp[c], F_HIGH, 32, 1, 0); biq_set(&warm[c], F_SHELF, 110, 1, 3); biq_set(&pres[c], F_PEAK, 2400, 0.8, 1.5); } comp_init(&ec, -16, 30, 3, 0.006f, 0.16f); comp_init(&lim, -4, 3, 20, 0.001f, 0.16f); ready = true; }
    float E[2][BLOCK] = { 0 }, W[2][BLOCK], M[2][BLOCK] = { 0 }, S[2][BLOCK] = { 0 }, U[2][BLOCK] = { 0 };
    float g0 = engGate.v, g1 = glide(&engGate, 0.012);
    if (g0 > 1e-4f || g1 > 1e-4f) {
        for (int i = 0; i < NVOICE; i++) voice_render(&voices[i], E[0], E[1], BLOCK);
        for (int c = 0; c < 2; c++) for (int i = 0; i < BLOCK; i++) { E[c][i] = biq_run(&pres[c], biq_run(&warm[c], biq_run(&hp[c], E[c][i]))); W[c][i] = reverb(c, E[c][i]) * 0.22f; }
        comp_run(&ec, E[0], E[1], BLOCK);
        for (int i = 0; i < BLOCK; i++) { float g = 0.25f * (g0 + (g1 - g0) * i / BLOCK); M[0][i] += (E[0][i] + W[0][i]) * g; M[1][i] += (E[1][i] + W[1][i]) * g; }
    }
    if (squeal.n && scrub.n) for (int k = 0; k < 2; k++) {
        float a0 = tyre[k].sq.v, b0 = tyre[k].sc.v, a = glide(&tyre[k].sq, 0.05), b = glide(&tyre[k].sc, 0.04), r1 = glide(&tyre[k].sqR, 0.09), r2 = glide(&tyre[k].scR, 0.09), pan = glide(&tyre[k].pan, 0.05), pl = cosf((pan + 1) * 0.785398f), pr = sinf((pan + 1) * 0.785398f);
        if (a0 < 1e-5f && b0 < 1e-5f && a < 1e-5f && b < 1e-5f) continue;
        for (int i = 0; i < BLOCK; i++) { float q = (float)i / BLOCK, s = loop_at(squeal.d, squeal.n, &tyre[k].p1, r1) * (a0 + (a - a0) * q) + loop_at(scrub.d, scrub.n, &tyre[k].p2, r2) * (b0 + (b - b0) * q); M[0][i] += s * pl; M[1][i] += s * pr; }
    }
    g0 = terr.g.v; g1 = glide(&terr.g, 0.03);
    if (g0 > 1e-5f || g1 > 1e-5f) { biq_set(&terr.bq, F_BAND, glide(&terr.f, 0.03), glide(&terr.q, 0.03), 0); for (int i = 0; i < BLOCK; i++) { float s = biq_run(&terr.bq, noiseBuf[terr.pos]) * (g0 + (g1 - g0) * i / BLOCK); if (++terr.pos >= SR) terr.pos = 0; M[0][i] += s; M[1][i] += s; } }
    EnterCriticalSection(&snd_cs);
    for (int i = 0; i < NSND; i++) if (snds[i].on) { if (snds[i].music) snd_render(&snds[i], U[0], U[1], BLOCK); else snd_render(&snds[i], S[0], S[1], BLOCK); }
    LeaveCriticalSection(&snd_cs);
    g0 = master.v; g1 = glide(&master, 0.03);
    for (int c = 0; c < 2; c++) for (int i = 0; i < BLOCK; i++) M[c][i] = (M[c][i] + S[c][i] * 0.5f + U[c][i] * 0.35f) * (g0 + (g1 - g0) * i / BLOCK);
    comp_run(&lim, M[0], M[1], BLOCK);
    for (int i = 0; i < BLOCK; i++) { out[i * 2] = MAXV(-1, MINV(1, M[0][i])); out[i * 2 + 1] = MAXV(-1, MINV(1, M[1][i])); }
}
static DWORD WINAPI snd_prepare(void *p) { (void)p; make_tyres(); make_blast(0); make_blast(1); return 0; }
static const GUID kCLSID_Enum = { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } }, kIID_Enum = { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
static const GUID kIID_Client = { 0x1CB9AD4C, 0xDBFA, 0x4C32, { 0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2 } }, kIID_Render = { 0xF294ACFC, 0x3146, 0x4483, { 0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2 } };
static volatile LONG snd_peak; // loudest sample so far, for tests
static DWORD WINAPI snd_thread(void *arg) {
    (void)arg;
    float blk[BLOCK * 2];
    int left = 0;
    CoInitializeEx(0, COINIT_MULTITHREADED);
    for (;;) { // starts again when the headphones come out or the device changes
        IMMDeviceEnumerator *en = 0;
        IMMDevice *dev = 0;
        IAudioClient *cl = 0;
        IAudioRenderClient *rc = 0;
        HANDLE ev = CreateEventA(0, 0, 0, 0);
        UINT32 total = 0;
        WAVEFORMATEX f = { WAVE_FORMAT_IEEE_FLOAT, 2, SR, SR * 8, 8, 32, 0 };
        HRESULT h = CoCreateInstance(&kCLSID_Enum, 0, CLSCTX_ALL, &kIID_Enum, (void **)&en);
        if (SUCCEEDED(h)) h = IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, eRender, eConsole, &dev);
        if (SUCCEEDED(h)) h = IMMDevice_Activate(dev, &kIID_Client, CLSCTX_ALL, 0, (void **)&cl);
        if (SUCCEEDED(h)) h = IAudioClient_Initialize(cl, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 400000, 0, &f, 0);
        if (SUCCEEDED(h)) h = IAudioClient_SetEventHandle(cl, ev);
        if (SUCCEEDED(h)) h = IAudioClient_GetBufferSize(cl, &total);
        if (SUCCEEDED(h)) h = IAudioClient_GetService(cl, &kIID_Render, (void **)&rc);
        if (SUCCEEDED(h)) h = IAudioClient_Start(cl);
        logf_("sound: %s (0x%08lx), buffer %u", SUCCEEDED(h) ? "on" : "no device", (unsigned long)h, total);
        DWORD task = 0;
        HANDLE mm = AvSetMmThreadCharacteristicsA("Pro Audio", &task);
        while (SUCCEEDED(h)) {
            UINT32 pad = 0;
            BYTE *d;
            if (WaitForSingleObject(ev, 2000) != WAIT_OBJECT_0) break;
            if (FAILED(h = IAudioClient_GetCurrentPadding(cl, &pad))) break;
            UINT32 n = total - pad;
            if (!n) continue;
            if (FAILED(h = IAudioRenderClient_GetBuffer(rc, n, &d))) break;
            for (UINT32 i = 0; i < n; i++) {
                if (!left) { mix_block(blk); left = BLOCK; for (int k = 0; k < BLOCK * 2; k++) { LONG q = (LONG)(fabsf(blk[k]) * 10000); if (q > snd_peak) snd_peak = q; } }
                memcpy(d + i * 8, blk + (BLOCK - left) * 2, 8);
                left--;
            }
            h = IAudioRenderClient_ReleaseBuffer(rc, n, 0);
        }
        if (mm) AvRevertMmThreadCharacteristics(mm);
        if (rc) IAudioRenderClient_Release(rc);
        if (cl) IAudioClient_Release(cl);
        if (dev) IMMDevice_Release(dev);
        if (en) IMMDeviceEnumerator_Release(en);
        CloseHandle(ev);
        Sleep(1500);
    }
}
static void snd_init(void) {
    InitializeCriticalSection(&snd_cs);
    for (int i = 0; i < SR; i++) noiseBuf[i] = anoise();
    for (int i = 0; i < NVOICE; i++) voices[i].t.red = voices[i].t.rpm = 1000;
    master.to = sound_on ? 1.f : 0.f;
    snd_alive = true;
    CreateThread(0, 0, snd_prepare, 0, 0, 0);
    CreateThread(0, 0, snd_thread, 0, 0, 0);
}

// ── gearboxes, and what each engine should sound like now
typedef struct { int kind, gear; double rpm, cut, blip, load; bool set; } Drive;
static Drive drive[NVOICE];
static void send_engine(int i, int kind, double rpm, double load, double vol, double pan, double far_) { VTarget t = { kind, (float)rpm, (float)ENGINES[kind].red, (float)load, (float)vol, (float)pan, (float)far_ }; voices[i].t = t; }
static void snd_silence(void) { for (int i = 0; i < NVOICE; i++) voices[i].t.vol = voices[i].t.load = 0; engGate.to = 0; terr.g.to = 0; for (int k = 0; k < 2; k++) tyre[k].sq.to = tyre[k].sc.to = 0; }
static void run_drive(Drive *d, int kind, double s, double gas, double slip, bool air, double dt) {
    const Engine *E = &ENGINES[kind];
    if (!d->set || d->kind != kind) { memset(d, 0, sizeof *d); d->set = true; d->kind = kind; d->rpm = E->idle; }
    if (!air && d->cut <= 0) {
        if (d->gear < E->nGear - 1 && s > E->gears[d->gear] * 0.94) { d->gear++; d->cut = 0.085; }
        else if (d->gear > 0 && s < E->gears[d->gear - 1] * 0.7) { d->gear--; d->blip = 0.13; }
    }
    d->cut -= dt; d->blip -= dt;
    double want = E->red * (s / E->gears[d->gear]);
    want += E->red * clampd(slip * 0.016, 0, 0.13) * gas;
    if (d->gear == 0) want = MAXV(want, E->idle + (E->red * 0.46 - E->idle) * gas);
    if (air) want = E->idle + (E->red - E->idle) * (0.3 + 0.7 * gas);
    if (want > E->red) want = E->red * (0.965 + rnd01() * 0.035);
    want = MAXV(want, E->idle);
    d->rpm += (want - d->rpm) * (1 - exp(-dt * E->up * (want < d->rpm ? 1.6 : 2)));
    d->load = d->cut > 0 ? 0.2 : d->blip > 0 ? 0.65 : gas;
}
static double introT = 9; static int introCar = -1;
static void snd_showroom(double dt) {
    int k = engine_kind(carTypes[ui.car].shape, carTypes[ui.car].cyl);
    const Engine *E = &ENGINES[k];
    Drive *P = &drive[0];
    if (introCar != ui.car) { introCar = ui.car; introT = -0.12; }
    introT += dt;
    for (int i = 0; i < NVOICE; i++) voices[i].t.vol = voices[i].t.load = 0;
    if (introT > 0 && introT < 3.2) {
        bool gas = (introT > 0.35 && introT < 0.6) || (introT > 1 && introT < 1.5);
        if (!P->set || P->kind != k) { memset(P, 0, sizeof *P); P->set = true; P->kind = k; P->rpm = E->idle; }
        P->rpm += ((gas ? E->red * 0.85 : E->idle) - P->rpm) * (1 - exp(-dt * (gas ? 6 : 3.2)));
        send_engine(0, k, P->rpm, gas, 0.7 * clampd((3.2 - introT) / 1.1, 0, 1), 0, 0);
    }
    engGate.to = 1;
}
static void set_tyres(int k, double lv, double fast, double vol, double pan) {
    double push = lv * (0.45 + 0.55 * fast) * vol;
    tyre[k].sq.to = (float)(smoothd(0.12, 0.75, lv) * push * (look.wet ? 0.07 : 0.62)); tyre[k].sc.to = (float)(push * (look.wet ? 0.7 : 0.42));
    tyre[k].sqR.to = (float)(0.74 + 0.24 * fast + 0.16 * lv); tyre[k].scR.to = (float)(0.7 + 0.7 * fast); tyre[k].pan.to = (float)pan;
}
static double pan_of(const Car *o) { double dx = o->col - cam.pos.x, dz = o->row - cam.pos.z; return clampd((dx * cam.right.x + dz * cam.right.z) / (hypot(dx, dz) + 4), -0.8, 0.8); }
static void snd_update(double dt) {
    bool racing = gameState == S_RACING, wait = racing && counting_down();
    introCar = -1;
    if (racing) {
        int k = engine_kind(car.shape, car.cyl);
        const Engine *E = &ENGINES[k];
        Drive *P = &drive[0];
        double gas = car.throttle;
        if (wait) {
            if (!P->set || P->kind != k) run_drive(P, k, 0, 0, 0, false, dt);
            P->gear = 0;
            P->rpm += ((gas ? E->red * (0.72 + 0.03 * sin(now_ms() * 0.02)) : E->idle) - P->rpm) * (1 - exp(-dt * (gas ? 7 : 4)));
            P->load = gas;
        } else run_drive(P, k, fabs(car.speed) / car.maxSpeed, gas * (car.handbrake && car.speed > 4 ? 0.35 : 1), car.slip, air_clearance(&car) > 0.4, dt);
        send_engine(0, k, P->rpm, P->load, car.wreck > 0 ? 0 : 1, 0, 0);
    } else voices[0].t.vol = voices[0].t.load = 0;
    Car *ref = demo_focus();
    for (int i = 1; i < NVOICE; i++) {
        if (i > nAi) { voices[i].t.vol = voices[i].t.load = 0; continue; }
        Car *a = &ai[i - 1];
        Drive *d = &drive[i];
        run_drive(d, engine_kind(a->shape, a->cyl), wait ? 0 : a->speed / a->maxSpeed, wait ? 0.12 : a->throttle, a->slip, air_clearance(a) > 0.4, dt);
        double near_ = hypot(a->col - ref->col, a->row - ref->row), f = clampd(near_ / 34, 0, 1), rv = near_ > 0.5 ? ((a->vx - ref->vx) * (a->col - ref->col) + (a->vy - ref->vy) * (a->row - ref->row)) / near_ : 0;
        send_engine(i, d->kind, d->rpm * (1 - clampd(rv * 1.5 / 343, -0.15, 0.15)), d->load, a->wreck > 0 ? 0 : (racing ? 0.6 : 0.5) * pow(1 - f, 1.7), pan_of(a), f);
    }
    engGate.to = 1;
    if (!racing || race.finished || has_finished(&car) || wait) { terr.g.to = 0; set_tyres(0, 0, 0, 1, 0); set_tyres(1, 0, 0, 1, 0); return; }
    double rd = road_dist(car.col, car.row, car.pi), sf = fabs(car.speed) / car.maxSpeed;
    bool on = rd < halfW + 0.9, ground = car.airHeight <= 0;
    if (on && rd > halfW && ground && road_kerb(car.col, car.row, car.pi) > 0.5) { terr.g.to = (float)(0.08 * sf); terr.f.to = 1200; terr.q.to = 2; }
    else if (!on && ground) { bool w = raw_height(car.col, car.row) < WATER_LEVEL; terr.g.to = (float)((w ? 0.1 : 0.05) * sf); terr.f.to = w ? 600.f : 2000.f; terr.q.to = w ? 0.5f : 1.f; }
    else terr.g.to = 0;
    set_tyres(0, on && air_clearance(&car) < 0.1 && !(car.wreck > 0) ? MAXV(car.skid, car.van ? 0.7 * car.van->skid : 0) : 0, clampd(fabs(car.speed) / 25, 0, 1), 1, 0);
    Car *b = 0;
    double bv = 0;
    for (int i = 0; i < nAi; i++) { double v = (ai[i].wreck > 0 ? 0 : ai[i].skid) * pow(clampd(1 - hypot(ai[i].col - car.col, ai[i].row - car.row) / 30, 0, 1), 1.6); if (v > bv) { bv = v; b = &ai[i]; } }
    if (b) set_tyres(1, b->skid, clampd(b->speed / 25, 0, 1), bv / b->skid * 0.55, pan_of(b)); else set_tyres(1, 0, 0, 0, 0);
}

// ── menu music
static void music_note(double midi, double delay, double dur, int type, double vol) {
    Snd s = { .music = true, .wave = type, .f0 = 440 * pow(2, (midi - 69) / 12), .vol = (float)vol, .dur = (float)dur, .att = 0.012f, .delay = (int)(delay * SR), .ftype = F_LOW, .fc0 = type == SAW ? 700 + 500 * sin(now_ms() * 0.0004) : 420, .fc1 = 220, .fq = 3 };
    snd_add(s);
}
static void music_tick(void) {
    static bool playing; static int step; static double next;
    static const struct { int root, third; } BARS[] = { { 45, 3 }, { 41, 4 }, { 36, 4 }, { 43, 4 } };
    static const int ARP[] = { 0, 1, 2, 3, 2, 1, 0, 2, 1, 3, 2, 1, 0, 1, 2, 3 };
    bool menus = gameState != S_LOADING && gameState != S_RACING && gameState != S_PAUSED;
    if (!menus || !sound_on) { playing = false; return; }
    double now = now_ms() / 1000;
    if (!playing) { playing = true; step = 0; next = now + 0.1; }
    if (next < now - 0.5) next = now + 0.05;
    while (next < now + 0.18) {
        double d = MAXV(0, next - now);
        int s = step % 16, root = BARS[step / 16 % 4].root, ch[] = { root + 12, root + 12 + BARS[step / 16 % 4].third, root + 19, root + 24 };
        if (s % 2 == 0) music_note(root + (s == 14 ? 12 : 0), d, 0.22, TRIANGLE, 0.5);
        music_note(ch[ARP[s]], d, 0.24, SAW, 0.075);
        if (s % 4 == 2) { Snd q = { .music = true, .wave = W_NOISE, .rate = 2, .vol = 0.1f, .dur = 0.04f, .delay = (int)(d * SR), .ftype = F_HIGH, .fc0 = 6500, .fq = 1 }; snd_add(q); }
        if (s % 4 == 0) { Snd q = { .music = true, .wave = SINE, .f0 = 110, .f1 = 40, .ft = 0.1, .vol = 0.45f, .dur = 0.12f, .delay = (int)(d * SR) }; snd_add(q); }
        step = (step + 1) % 64;
        next += 0.125;
    }
}
