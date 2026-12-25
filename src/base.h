// Shared basics: types, maths, random numbers, small helpers
#pragma once
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#undef near
#undef far
#undef NEAR
#undef FAR
#define NEAR
#define FAR
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t i32;

#define PI 3.14159265358979323846
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define MINV(a, b) ((a) < (b) ? (a) : (b))
#define MAXV(a, b) ((a) > (b) ? (a) : (b))

static double clampd(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static double lerpd(double a, double b, double t) { return a + (b - a) * t; }
static double smoothd(double a, double b, double x) { double t = clampd((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static double signd(double x) { return x > 0 ? 1 : x < 0 ? -1 : 0; }
static double ang_diff(double a) { while (a > PI) a -= PI * 2; while (a < -PI) a += PI * 2; return a; }
static int imod(int a, int n) { a %= n; return a < 0 ? a + n : a; }

static u32 rnd_state = 2463534242u;
static double rnd01(void) { rnd_state ^= rnd_state << 13; rnd_state ^= rnd_state >> 17; rnd_state ^= rnd_state << 5; return rnd_state / 4294967296.0; }
static double rndc(double a) { return (rnd01() - 0.5) * a; }

static double qpc_freq;
static LARGE_INTEGER qpc_start;
static void clock_init(void) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); qpc_freq = (double)f.QuadPart; QueryPerformanceCounter(&qpc_start); }
static double clock_skew, clock_fake = -1; // tests can run on a clock of their own
static double real_ms(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return (t.QuadPart - qpc_start.QuadPart) * 1000.0 / qpc_freq; }
static double now_ms(void) { return clock_fake >= 0 ? clock_fake : real_ms() + clock_skew; }

static FILE *log_file;
static void logf_(const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    if (log_file) { vfprintf(log_file, fmt, a); fputc('\n', log_file); fflush(log_file); }
    va_end(a);
}
static void die(const char *fmt, ...) {
    char b[2048];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    logf_("FATAL %s", b);
    if (!getenv("SKID_TEST")) MessageBoxA(0, b, "Super Skidders", MB_ICONERROR);
    ExitProcess(1);
}
static void *xalloc(size_t n) { void *p = calloc(1, n ? n : 1); if (!p) die("Out of memory"); return p; }

// ── vectors and matrices (column major, like OpenGL)
typedef struct { float x, y, z; } V3;
typedef struct { float m[16]; } M4;
static V3 v3(double x, double y, double z) { V3 v = { (float)x, (float)y, (float)z }; return v; }
static V3 vadd(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static V3 vsub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static V3 vmul(V3 a, double k) { return v3(a.x * k, a.y * k, a.z * k); }
static double vdot(V3 a, V3 b) { return (double)a.x * b.x + (double)a.y * b.y + (double)a.z * b.z; }
static V3 vcross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static double vlen(V3 a) { return sqrt(vdot(a, a)); }
static V3 vnorm(V3 a) { double l = vlen(a); return l > 0 ? vmul(a, 1 / l) : a; }
static V3 vlerp(V3 a, V3 b, double t) { return v3(lerpd(a.x, b.x, t), lerpd(a.y, b.y, t), lerpd(a.z, b.z, t)); }

static M4 m4_id(void) { M4 r = { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } }; return r; }
static M4 m4_mul(const M4 *a, const M4 *b) {
    M4 r;
    for (int c = 0; c < 4; c++)
        for (int i = 0; i < 4; i++)
            r.m[c * 4 + i] = a->m[i] * b->m[c * 4] + a->m[4 + i] * b->m[c * 4 + 1] + a->m[8 + i] * b->m[c * 4 + 2] + a->m[12 + i] * b->m[c * 4 + 3];
    return r;
}
static M4 m4_trans(double x, double y, double z) { M4 r = m4_id(); r.m[12] = (float)x; r.m[13] = (float)y; r.m[14] = (float)z; return r; }
static M4 m4_scale(double x, double y, double z) { M4 r = m4_id(); r.m[0] = (float)x; r.m[5] = (float)y; r.m[10] = (float)z; return r; }
static M4 m4_rotx(double a) { M4 r = m4_id(); float c = (float)cos(a), s = (float)sin(a); r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r; }
static M4 m4_roty(double a) { M4 r = m4_id(); float c = (float)cos(a), s = (float)sin(a); r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r; }
static M4 m4_rotz(double a) { M4 r = m4_id(); float c = (float)cos(a), s = (float)sin(a); r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c; return r; }
static M4 m4_axis(V3 k, double a) {
    M4 r = m4_id();
    float c = (float)cos(a), s = (float)sin(a), t = 1 - c;
    r.m[0] = t * k.x * k.x + c; r.m[1] = t * k.x * k.y + s * k.z; r.m[2] = t * k.x * k.z - s * k.y;
    r.m[4] = t * k.x * k.y - s * k.z; r.m[5] = t * k.y * k.y + c; r.m[6] = t * k.y * k.z + s * k.x;
    r.m[8] = t * k.x * k.z + s * k.y; r.m[9] = t * k.y * k.z - s * k.x; r.m[10] = t * k.z * k.z + c;
    return r;
}
static V3 m4_pt(const M4 *a, V3 p) {
    return v3(a->m[0] * p.x + a->m[4] * p.y + a->m[8] * p.z + a->m[12], a->m[1] * p.x + a->m[5] * p.y + a->m[9] * p.z + a->m[13], a->m[2] * p.x + a->m[6] * p.y + a->m[10] * p.z + a->m[14]);
}
static V3 m4_dir(const M4 *a, V3 p) {
    return v3(a->m[0] * p.x + a->m[4] * p.y + a->m[8] * p.z, a->m[1] * p.x + a->m[5] * p.y + a->m[9] * p.z, a->m[2] * p.x + a->m[6] * p.y + a->m[10] * p.z);
}
static float m4_maxscale(const M4 *a) {
    float x = a->m[0] * a->m[0] + a->m[1] * a->m[1] + a->m[2] * a->m[2], y = a->m[4] * a->m[4] + a->m[5] * a->m[5] + a->m[6] * a->m[6], z = a->m[8] * a->m[8] + a->m[9] * a->m[9] + a->m[10] * a->m[10];
    return sqrtf(MAXV(x, MAXV(y, z)));
}
// view matrix (world to camera) from a camera frame
static M4 m4_view(V3 pos, V3 right, V3 up, V3 back) {
    M4 r = { { right.x, up.x, back.x, 0, right.y, up.y, back.y, 0, right.z, up.z, back.z, 0, 0, 0, 0, 1 } };
    r.m[12] = -(float)vdot(right, pos); r.m[13] = -(float)vdot(up, pos); r.m[14] = -(float)vdot(back, pos);
    return r;
}
static M4 m4_frustum(double l, double r_, double b, double t, double n, double f) {
    M4 r;
    memset(&r, 0, sizeof r);
    r.m[0] = (float)(2 * n / (r_ - l)); r.m[5] = (float)(2 * n / (t - b));
    r.m[8] = (float)((r_ + l) / (r_ - l)); r.m[9] = (float)((t + b) / (t - b)); r.m[10] = (float)(-(f + n) / (f - n)); r.m[11] = -1;
    r.m[14] = (float)(-2 * f * n / (f - n));
    return r;
}
static M4 m4_ortho(double rad, double n, double f) {
    M4 r = m4_id();
    r.m[0] = r.m[5] = (float)(1 / rad); r.m[10] = (float)(-2 / (f - n)); r.m[14] = (float)(-(f + n) / (f - n));
    return r;
}
// inverse transpose of the upper 3x3, for normals
static void m4_normal(const M4 *a, float *o) {
    const float *m = a->m;
    float c00 = m[5] * m[10] - m[6] * m[9], c01 = m[6] * m[8] - m[4] * m[10], c02 = m[4] * m[9] - m[5] * m[8];
    float d = m[0] * c00 + m[1] * c01 + m[2] * c02, k = d ? 1 / d : 0;
    o[0] = c00 * k; o[1] = c01 * k; o[2] = c02 * k;
    o[3] = (m[2] * m[9] - m[1] * m[10]) * k; o[4] = (m[0] * m[10] - m[2] * m[8]) * k; o[5] = (m[1] * m[8] - m[0] * m[9]) * k;
    o[6] = (m[1] * m[6] - m[2] * m[5]) * k; o[7] = (m[2] * m[4] - m[0] * m[6]) * k; o[8] = (m[0] * m[5] - m[1] * m[4]) * k;
}
typedef struct { float p[6][4]; } Frustum;
static Frustum frustum_of(const M4 *vp) {
    Frustum f;
    const float *m = vp->m;
    for (int i = 0; i < 6; i++) {
        int a = i / 2;
        float s = i & 1 ? -1.f : 1.f, l = 0;
        for (int k = 0; k < 4; k++) f.p[i][k] = m[k * 4 + 3] + s * m[k * 4 + a];
        l = sqrtf(f.p[i][0] * f.p[i][0] + f.p[i][1] * f.p[i][1] + f.p[i][2] * f.p[i][2]);
        for (int k = 0; k < 4; k++) f.p[i][k] /= l;
    }
    return f;
}
static bool in_frustum(const Frustum *f, V3 c, float r) {
    for (int i = 0; i < 6; i++) if (f->p[i][0] * c.x + f->p[i][1] * c.y + f->p[i][2] * c.z + f->p[i][3] < -r) return false;
    return true;
}
static float srgb2lin(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static u32 hexcol(const char *s) { return (u32)strtoul(s + 1, 0, 16); }
