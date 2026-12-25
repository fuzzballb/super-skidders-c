// The road: path data from the data file, and every question the game asks about it
#define MAP_SIZE 200
#define WATER_LEVEL 3.0
#define HS 0.41
#define PACE 1.2
#define KMH (5.4 * PACE)
#define SDF_N 1024
#define SDF_CELL ((double)MAP_SIZE / SDF_N)
#define HN 501
#define HCELL ((double)MAP_SIZE / (HN - 1))
#define SDF_R 22.0
#define BRIDGE_H 11.0
#define NLEVEL 6

typedef struct { int c; double half, low; int a, b; } Bridge;
typedef struct { int idx; double col, row, nx, ny, dPos, dNeg; } Gate;
typedef struct {
    V3 sunDir, sunCol; double sunI; V3 zenith, horizon; double cloud; V3 fogCol; double fogD, envI;
    bool lights, wet; double expo, dust[3];
} Look;
typedef struct { char name[40], desc[80]; int n; double *path; double len; int laps; } LevelInfo;
static LevelInfo levels[NLEVEL];

static int level = -1; // the track now loaded
static Look look;
static int pathCount;
static double (*path)[2], (*pathN)[2], (*pathT)[2], *pathCurv, *pathKerb, *pathElev, *raceLine, *lineSpeed;
static u8 *deckAt;
static double *hGrid;
static float *sdf;
static Bridge bridges[16]; static int nBridge;
static double ramps[16]; static int nRamp;
static struct { bool on; double x, z; int jump; double y0, y1, wx, wy; } rail;
static Gate gates[16]; static int nGate;
static int flagGate[64], nFlag;
static double halfW, wallDist, pathStep, trackLen, gripMul, aiPace, waterY;
static int levelLaps;

typedef struct { double w, s, past; int i; } Proj;
static Proj project_near(double x, double y, int i0, int win, bool groundOnly) {
    int n = pathCount;
    double bd = 1e9;
    Proj r = { 0, 0, 0, i0 };
    for (int o = -win; o < win; o++) {
        int i = imod(i0 + o, n), j = i + 1 == n ? 0 : i + 1;
        if (groundOnly && (deckAt[i] || deckAt[j])) continue;
        const double *a = path[i], *b = path[j];
        double ex = b[0] - a[0], ey = b[1] - a[1], l2 = ex * ex + ey * ey;
        if (!l2) l2 = 1;
        double t0 = ((x - a[0]) * ex + (y - a[1]) * ey) / l2, t = clampd(t0, 0, 1);
        double dx = x - a[0] - ex * t, dy = y - a[1] - ey * t, d = dx * dx + dy * dy;
        if (d < bd) {
            bd = d;
            double l = sqrt(l2);
            r.w = signd((dx * -ey + dy * ex) / l) * sqrt(d);
            r.s = (i + t) * pathStep;
            r.i = i;
            r.past = !groundOnly ? 0 : t0 > 1 && deckAt[(j + 1) % n] ? (t0 - 1) * l : t0 < 0 && deckAt[imod(i - 1, n)] ? -t0 * l : 0;
        }
    }
    return r;
}
static int nearest_path(double col, double row) {
    int best = 0;
    double bd = 1e18;
    for (int j = 0; j < pathCount; j++) { double dx = path[j][0] - col, dy = path[j][1] - row, d = dx * dx + dy * dy; if (d < bd) { bd = d; best = j; } }
    return best;
}
static int nearest_path_near(double col, double row, int from, int win) {
    int best = from;
    double bd = 1e18;
    for (int o = -win; o <= win; o++) { int j = imod(from + o, pathCount); double dx = path[j][0] - col, dy = path[j][1] - row, d = dx * dx + dy * dy; if (d < bd) { bd = d; best = j; } }
    return bd > 100 ? nearest_path(col, row) : best;
}
static double ground_dist(double x, double y) {
    double fx = clampd(x / SDF_CELL - 0.5, 0, SDF_N - 1.001), fy = clampd(y / SDF_CELL - 0.5, 0, SDF_N - 1.001);
    int ix = (int)fx, iy = (int)fy;
    double u = fx - ix, v = fy - iy;
    const float *k = sdf + ((size_t)iy * SDF_N + ix) * 4, *q = k + SDF_N * 4;
    double a = fabs(k[0]), b = fabs(k[4]), c = fabs(q[0]), d = fabs(q[4]);
    return (a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v;
}
static double road_dist_any(double x, double y) {
    double d = ground_dist(x, y);
    for (int k = 0; k < nBridge; k++) {
        Bridge *b = &bridges[k];
        if (hypot(x - path[b->c][0], y - path[b->c][1]) < b->half + wallDist + 12) d = MINV(d, fabs(project_near(x, y, b->c, (int)ceil(b->half / pathStep) + 4, false).w));
    }
    if (rail.on) d = MINV(d, fabs(x - rail.x) + wallDist - 4);
    return d;
}
static double road_dist(double x, double y, int pi) { return fabs(project_near(x, y, pi, 9, false).w); }
static bool on_tarmac(double x, double y, int pi) { return road_dist(x, y, pi) < halfW + 0.9; }
static double road_kerb(double x, double y, int pi) { Proj p = project_near(x, y, pi, 9, false); return deckAt[p.i] ? 0 : pathKerb[p.i]; }

static double raw_height(double c, double r) {
    double fx = clampd(c / HCELL, 0, HN - 1.001), fy = clampd(r / HCELL, 0, HN - 1.001);
    int ix = (int)fx, iy = (int)fy, k = iy * HN + ix;
    double u = fx - ix, v = fy - iy, a = hGrid[k], b = hGrid[k + 1], d = hGrid[k + HN], e = hGrid[k + HN + 1];
    return u + v < 1 ? a + (b - a) * u + (d - a) * v : e + (d - e) * (1 - u) + (b - e) * (1 - v);
}
static double world_y(double c, double r) { return raw_height(c, r) * HS; }
static double terrain_height(double c, double r, int pi) {
    if (nBridge) {
        Proj p = project_near(c, r, pi, 9, false);
        if (deckAt[p.i]) { double f = p.s / pathStep; int i = (int)floor(f); return lerpd(pathElev[i % pathCount], pathElev[(i + 1) % pathCount], f - i); }
    }
    return MAXV(raw_height(c, r), WATER_LEVEL);
}
static void line_point(int i, double extra, double *o) {
    i = imod(i, pathCount);
    double k = clampd(raceLine[i] + extra, -(halfW - 1.2), halfW - 1.2);
    o[0] = path[i][0] + pathN[i][0] * k;
    o[1] = path[i][1] + pathN[i][1] * k;
}

// Distance field of the road, also what the ground shader paints from
static void build_sdf(void) {
    int n = pathCount, R = (int)ceil(SDF_R / SDF_CELL);
    size_t N2 = (size_t)SDF_N * SDF_N;
    if (!sdf) sdf = xalloc(N2 * 16);
    float *best = xalloc(N2 * 4);
    short *own = xalloc(N2 * 2);
    for (size_t k = 0; k < N2; k++) { best[k] = 1e9f; own[k] = -1; }
    for (int i = 0; i < n; i++) {
        if (deckAt[i]) continue;
        double px = path[i][0], py = path[i][1];
        int ci = (int)floor(px / SDF_CELL + 0.5), cj = (int)floor(py / SDF_CELL + 0.5);
        for (int y = MAXV(0, cj - R); y <= MINV(SDF_N - 1, cj + R); y++) {
            double dy = (y + 0.5) * SDF_CELL - py;
            int half = (int)floor(sqrt((double)MAXV(0, R * R - (y - cj) * (y - cj))));
            for (int x = MAXV(0, ci - half); x <= MINV(SDF_N - 1, ci + half); x++) {
                double dx = (x + 0.5) * SDF_CELL - px;
                float d = (float)(dx * dx + dy * dy);
                size_t k = (size_t)y * SDF_N + x;
                if (d < best[k]) { best[k] = d; own[k] = (short)i; }
            }
        }
    }
    for (size_t k = 0; k < N2; k++) {
        float *o = sdf + k * 4;
        if (own[k] < 0) { o[0] = (float)SDF_R; o[1] = o[2] = o[3] = 0; continue; }
        double x = ((k % SDF_N) + 0.5) * SDF_CELL, y = ((k / SDF_N) + 0.5) * SDF_CELL;
        Proj p = project_near(x, y, own[k], 4, true);
        o[0] = (float)(p.past > 0.1 ? (p.w < 0 ? -1 : 1) * MAXV(fabs(p.w), halfW + 1 + p.past) : p.w);
        o[1] = (float)p.s;
        int i0 = (int)floor(p.s / pathStep) % n;
        o[2] = (float)pathKerb[i0];
        o[3] = (float)raceLine[i0];
    }
    for (int q = 0; q < nBridge; q++) {
        Bridge *b = &bridges[q];
        double cx = path[b->c][0], cy = path[b->c][1], r = b->half + wallDist + 3;
        int reach = (int)floor(b->half / pathStep + 0.5) + 3;
#define LIM(v) ((int)clampd(floor((v) / SDF_CELL + 0.5), 0, SDF_N - 1))
        for (int y = LIM(cy - r); y <= LIM(cy + r); y++)
            for (int x = LIM(cx - r); x <= LIM(cx + r); x++) {
                float *o = sdf + ((size_t)y * SDF_N + x) * 4;
                if (fabs(o[0]) < halfW + 1) continue;
                Proj p = project_near((x + 0.5) * SDF_CELL, (y + 0.5) * SDF_CELL, b->c, reach + 8, false);
                int k = abs(p.i - b->c);
                if (fabs(p.w) < wallDist + 0.8 && MINV(k, n - k) <= reach) o[2] = -1;
            }
#undef LIM
    }
    free(best); free(own);
}

static void levels_info(void) {
    for (int i = 0; i < NLEVEL; i++) {
        char k[32];
        sprintf(k, "L%d.text", i);
        Rd r = { ent(k, E_TEXT)->p };
        r_s(&r, levels[i].name, sizeof levels[i].name);
        r_s(&r, levels[i].desc, sizeof levels[i].desc);
        sprintf(k, "L%d.path", i);
        levels[i].path = arr_load(k, &levels[i].n);
        levels[i].n /= 2;
        sprintf(k, "L%d.look", i);
        double *l = arr_load(k, 0);
        levels[i].len = l[28];
        levels[i].laps = (int)l[29];
        free(l);
    }
}
static void track_load(int L) {
    char k[32];
    int n;
#define ARR(name) (sprintf(k, "L%d." name, L), arr_load(k, &n))
    free(path); free(pathN); free(pathT); free(pathCurv); free(pathKerb); free(pathElev); free(raceLine); free(lineSpeed); free(hGrid); free(deckAt);
    path = (void *)ARR("path"); pathCount = n / 2;
    pathN = (void *)ARR("pathN"); pathT = (void *)ARR("pathT");
    pathCurv = ARR("curv"); pathKerb = ARR("kerb"); pathElev = ARR("elev"); raceLine = ARR("line"); lineSpeed = ARR("speed");
    double *d = ARR("deck");
    deckAt = xalloc(n);
    for (int i = 0; i < n; i++) deckAt[i] = (u8)d[i];
    free(d);
    hGrid = ARR("height");
    d = ARR("bridge"); nBridge = n / 5;
    for (int i = 0; i < nBridge; i++) { Bridge b = { (int)d[i * 5], d[i * 5 + 1], d[i * 5 + 2], (int)d[i * 5 + 3], (int)d[i * 5 + 4] }; bridges[i] = b; }
    free(d);
    d = ARR("ramps"); nRamp = n;
    for (int i = 0; i < n; i++) ramps[i] = d[i];
    free(d);
    d = ARR("rail");
    if ((rail.on = n > 0) != 0) { rail.x = d[0]; rail.z = d[1]; rail.jump = (int)d[2]; rail.y0 = d[3]; rail.y1 = d[4]; rail.wx = d[5]; rail.wy = d[6]; }
    free(d);
    d = ARR("gates"); nGate = n / 7;
    for (int i = 0; i < nGate; i++) { double *g = d + i * 7; Gate q = { (int)g[0], g[1], g[2], g[3], g[4], g[5], g[6] }; gates[i] = q; }
    free(d);
    d = ARR("flags"); nFlag = MINV(n, 64);
    for (int i = 0; i < nFlag; i++) flagGate[i] = (int)d[i];
    free(d);
    d = ARR("look");
    double *q = d;
#define VEC() (q += 3, v3(q[-3], q[-2], q[-1]))
    look.sunDir = VEC(); look.sunCol = VEC(); look.sunI = *q++; look.zenith = VEC(); look.horizon = VEC(); look.cloud = *q++; look.fogCol = VEC(); look.fogD = *q++; look.envI = *q++;
    look.lights = *q++ > 0; look.wet = *q++ > 0; look.expo = *q++;
    for (int i = 0; i < 3; i++) look.dust[i] = *q++;
    halfW = *q++; wallDist = *q++; pathStep = *q++; trackLen = *q++; levelLaps = (int)*q++; aiPace = *q++; gripMul = *q++; waterY = *q++;
    free(d);
    level = L;
    build_sdf();
}
// Compares this code with numbers worked out by the web version
static double track_check(void) {
    char k[32];
    int n, bad = 0;
    double *c = arr_load((sprintf(k, "L%d.check", level), k), &n), worst = 0;
    for (int i = 0; i + 10 <= n; i += 10) {
        double *q = c + i, x = q[0], y = q[1];
        int pi = (int)q[2], ix = (int)(x / SDF_CELL), iy = (int)(y / SDF_CELL);
        float *s = sdf + ((size_t)iy * SDF_N + ix) * 4;
        double e[] = { nearest_path(x, y) - q[2], ground_dist(x, y) - q[3], road_dist_any(x, y) - q[4], raw_height(x, y) - q[5], terrain_height(x, y, pi) - q[6], s[0] - q[7], s[1] - q[8], s[2] - q[9] };
        for (int j = 0; j < COUNT(e); j++) { if (fabs(e[j]) > worst) worst = fabs(e[j]); if (fabs(e[j]) > 1e-3) bad++; }
    }
    logf_("track %d: %d numbers checked, %d differ by more than 0.001, worst %.6f", level + 1, n / 10 * 8, bad, worst);
    free(c);
    return worst;
}
