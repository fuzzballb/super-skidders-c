// Menus and race display, drawn as flat shapes and text over the picture
typedef struct { float x, y, u, v; u32 c; } UV_;
#define UIMAX 12000
static UV_ uiV[UIMAX]; static int nUi;
static GLuint uiProg, uiVao, uiVbo, uiTex; static GLint uiSize, uiMode;
typedef struct { int tex; float g[128][8]; int px; } Font;
static Font fonts[3][6];
static const int FPX[] = { 20, 30, 46, 76, 128, 200 };
enum { F5, F6, F7 };
static double EM;
#define PAINT 0xf3f0e7
#define RED 0xc4231d
#define AMBER 0xffb22e
#define TAR 0x0c0d0f
#define WARN 0xff4a3d
#define DIM rgba(PAINT, 0.66)
static u32 rgba(u32 c, double a) { return (c >> 16 & 255) | (c & 0xff00) | (c & 255) << 16 | (u32)(clampd(a, 0, 1) * 255 + 0.5) << 24; }
static u32 fadec(u32 c, double a) { return (c & 0xffffff) | (u32)((c >> 24) * clampd(a, 0, 1) + 0.5) << 24; }

static void ui_init(void) {
    static const char *VS = "#version 330 core\nlayout(location=0) in vec2 p; layout(location=1) in vec2 t; layout(location=2) in vec4 c; uniform vec2 S; out vec2 uv; out vec4 col; void main(){ uv=t; col=c; gl_Position=vec4(p.x/S.x*2.-1.,1.-p.y/S.y*2.,0.,1.); }";
    // mode 0: shape with smooth edges, 1: letters, 2: picture
    static const char *FS = "#version 330 core\nin vec2 uv; in vec4 col; uniform sampler2D T; uniform int mode; out vec4 o; void main(){ o=col; if(mode==1) o.a*=texture(T,uv).r; else if(mode==2) o*=texture(T,uv); else { vec2 w=max(fwidth(uv),vec2(1e-6)), d=min(uv,1.-uv)/w; o.a*=clamp(min(d.x,d.y)+.5,0.,1.); } }";
    uiProg = program_make(VS, FS, "interface");
    glUseProgram(uiProg);
    glUniform1i(glGetUniformLocation(uiProg, "T"), 0);
    uiSize = glGetUniformLocation(uiProg, "S"); uiMode = glGetUniformLocation(uiProg, "mode");
    glGenVertexArrays(1, &uiVao); glGenBuffers(1, &uiVbo);
    glBindVertexArray(uiVao); glBindBuffer(GL_ARRAY_BUFFER, uiVbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, 0, 20, 0); glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, 0, 20, (void *)8); glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, 20, (void *)16);
    static const char *K[] = { "500", "600", "700i" }; static const int ARROW[] = { 0x2190, 0x2192, 0x2191, 0x2193, 0x25c0, 0x25b6 };
    for (int f = 0; f < 3; f++) for (int s = 0; s < 6; s++) {
        char n[40];
        int c;
        sprintf(n, "font.%s.%d", K[f], FPX[s]);
        if (!ent_find(n, E_TEX)) { fonts[f][s].tex = -1; continue; }
        Font *q = &fonts[f][s];
        q->tex = tex_entry(n); q->px = FPX[s];
        strcat(n, ".m");
        double *m = arr_load(n, &c);
        for (int i = 0; i + 8 <= c; i += 8) { int code = (int)m[i]; for (int a = 0; a < 6; a++) if (code == ARROW[a]) code = 1 + a; if (code < 128) for (int j = 0; j < 7; j++) q->g[code][j] = (float)m[i + 1 + j]; }
        free(m);
    }
}
static int uiModeNow;
static void ui_flush(void) {
    if (!nUi) return;
    glUniform1i(uiMode, uiModeNow);
    if (uiModeNow) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, uiTex); }
    glBufferData(GL_ARRAY_BUFFER, sizeof uiV, 0, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, nUi * sizeof *uiV, uiV);
    glDrawArrays(GL_TRIANGLES, 0, nUi);
    nUi = 0;
}
static void ui_begin(void) {
    st_reset(); st.vao = 0; bind_tex(0, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, winW, winH);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(uiProg); glUniform2f(uiSize, (float)winW, (float)winH);
    glBindVertexArray(uiVao); glBindBuffer(GL_ARRAY_BUFFER, uiVbo);
    EM = clampd(winW * 0.0105 + winH * 0.0035, 13, 22 * MAXV(1, winH / 1080.0));
}
static void quad4(int mode, GLuint tex, const double *p, const double *t, const u32 *c) {
    if (nUi + 6 > UIMAX || mode != uiModeNow || (mode && tex != uiTex)) ui_flush();
    uiModeNow = mode; if (mode) uiTex = tex;
    static const int I[] = { 0, 1, 2, 0, 2, 3 };
    for (int i = 0; i < 6; i++) { int k = I[i]; UV_ v = { (float)p[k * 2], (float)p[k * 2 + 1], (float)t[k * 2], (float)t[k * 2 + 1], c[k] }; uiV[nUi++] = v; }
}
static const double T01[] = { 0, 0, 1, 0, 1, 1, 0, 1 };
static void rect(double x, double y, double w, double h, u32 c) { double p[] = { x, y, x + w, y, x + w, y + h, x, y + h }; u32 q[] = { c, c, c, c }; if (w > 0) quad4(0, 0, p, T01, q); }
static void skewed(double x, double y, double w, double h, double deg, u32 c) { double k = tan(deg * PI / 180) * h / 2, p[] = { x + k, y, x + w + k, y, x + w - k, y + h, x - k, y + h }; u32 q[] = { c, c, c, c }; if (w > 0.5) quad4(0, 0, p, T01, q); }
static void hgrad(double x, double y, double w, double h, u32 a, u32 b) { double p[] = { x, y, x + w, y, x + w, y + h, x, y + h }, t[] = { 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5 }; u32 q[] = { a, b, b, a }; quad4(0, 0, p, t, q); }
static void picture(GLuint t, double x, double y, double w, double h, double a) { double p[] = { x, y, x + w, y, x + w, y + h, x, y + h }; u32 c = rgba(0xffffff, a), q[] = { c, c, c, c }; quad4(2, t, p, T01, q); }
static double textEx(int f, double px, double x, double y, const char *s, u32 c, bool tab, bool draw) {
    int k = 0;
    while (k < 5 && FPX[k] < px * 0.94) k++;
    while (fonts[f][k].tex < 0) k--;
    Font *q = &fonts[f][k];
    double z = px / q->px, x0 = x;
    Tex *t = &texs[q->tex];
    u32 cs[] = { c, c, c, c };
    for (; *s; s++) {
        const float *g = q->g[*s & 127];
        double ad = tab && *s >= '0' && *s <= '9' ? q->g['0'][6] : g[6];
        if (draw && *s != ' ') {
            double a = x + (g[4] + (ad - g[6]) / 2) * z, b = y + g[5] * z, w = g[2] * z, h = g[3] * z, p[] = { a, b, a + w, b, a + w, b + h, a, b + h };
            double u0 = g[0] / t->w, v0 = g[1] / t->h, u1 = (g[0] + g[2]) / t->w, v1 = (g[1] + g[3]) / t->h, uv[] = { u0, v0, u1, v0, u1, v1, u0, v1 };
            quad4(1, tex_gl(q->tex), p, uv, cs);
        }
        x += ad * z;
    }
    return x - x0;
}
static double textw(int f, double px, const char *s) { return textEx(f, px, 0, 0, s, 0, true, false); }
// y is the top of a line of the given height, as in the web page
static double text(int f, double px, double x, double top, double lh, const char *s, u32 c) { return textEx(f, px, x, top + (lh - 1.2 * px) / 2 + px, s, c, true, true); }
static double shade(int f, double px, double x, double top, double lh, const char *s, u32 c) { double a = (c >> 24) / 255.0; text(f, px, x, top + 1, lh, s, rgba(0, 0.55 * a)); text(f, px, x, top + 2.5, lh, s, rgba(0, 0.22 * a)); return text(f, px, x, top, lh, s, c); }
static double shader_(int f, double px, double right, double top, double lh, const char *s, u32 c) { double w = textw(f, px, s); shade(f, px, right - w, top, lh, s, c); return w; }

static const char *nice(const char *s) {
    static char b[4][48]; static int k;
    char *o = b[k = (k + 1) & 3];
    int i = 0, up = 1;
    for (; s[i] && i < 47; i++) { o[i] = (char)(up ? toupper((u8)s[i]) : tolower((u8)s[i])); up = s[i] == ' ' || s[i] == '-'; }
    o[i] = 0;
    return o;
}
static const char *name_of(const char *n) { return strcmp(n, "Player") ? nice(n) : "You"; }
static const char *time_str(double ms) {
    static char b[4][24]; static int k;
    char *o = b[k = (k + 1) & 3];
    int d = (int)(ms / 100 + 0.5);
    sprintf(o, "%d:%02d.%d", d / 600, d / 10 % 60, d % 10);
    return o;
}
static const char *suffix(int n) { return n == 1 ? "st" : n == 2 ? "nd" : n == 3 ? "rd" : "th"; }

// ── small pictures, drawn point by point: the map, track outlines and icons
typedef struct { int n; float *a; } Img;
static void over(float *o, u32 c, double a) { double k = a + o[3] * (1 - a); if (k <= 0) return; for (int i = 0; i < 3; i++) o[i] = (float)(((c >> (16 - i * 8) & 255) / 255.0 * a + o[i] * o[3] * (1 - a)) / k); o[3] = (float)k; }
static void near_seg(float *d, int n, double ax, double ay, double bx, double by, double r) {
    double ex = bx - ax, ey = by - ay, l = ex * ex + ey * ey;
    if (!l) l = 1e-9;
    for (int y = (int)MAXV(0, MINV(ay, by) - r); y <= MINV(n - 1, MAXV(ay, by) + r); y++) for (int x = (int)MAXV(0, MINV(ax, bx) - r); x <= MINV(n - 1, MAXV(ax, bx) + r); x++) {
        double px = x + 0.5 - ax, py = y + 0.5 - ay, t = clampd((px * ex + py * ey) / l, 0, 1), q = hypot(px - ex * t, py - ey * t);
        if (q < d[y * n + x]) d[y * n + x] = (float)q;
    }
}
static void stroke(Img *m, const float *d, double width, u32 c, double a) { for (int i = 0; i < m->n * m->n; i++) over(m->a + i * 4, c, a * clampd(width / 2 - d[i] + 0.5, 0, 1)); }
static GLuint img_tex(Img *m) {
    GLuint t;
    u8 *b = xalloc(m->n * m->n * 4);
    for (int i = 0; i < m->n * m->n; i++) { bool e = m->a[i * 4 + 3] <= 0; for (int k = 0; k < 4; k++) b[i * 4 + k] = e && k < 3 ? 255 : (u8)(m->a[i * 4 + k] * 255 + 0.5f); }
    glGenTextures(1, &t);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m->n, m->n, 0, GL_RGBA, GL_UNSIGNED_BYTE, b);
    glGenerateMipmap(GL_TEXTURE_2D);
    tex_params(GL_TEXTURE_2D, false, false, true, true);
    bind_tex(0, 0, 0);
    free(b); free(m->a);
    return t;
}
typedef struct { double k, ox, oy; } MapT;
// widths are in picture points when px is set, otherwise in map units
static GLuint layout_pic(const double *p, int n, int S, double margin, bool px, MapT *mt) {
    Img m = { S, xalloc(S * S * 16) };
    float *d = xalloc(S * S * 4);
    double a = 1e9, b = 1e9, c = -1e9, e = -1e9;
    for (int i = 0; i < n; i++) { a = MINV(a, p[i * 2]); c = MAXV(c, p[i * 2]); b = MINV(b, p[i * 2 + 1]); e = MAXV(e, p[i * 2 + 1]); }
    double k = px ? (S - margin) / MAXV(c - a, e - b) : S / (MAXV(c - a, e - b) + margin), ox = S / 2.0 - (a + c) / 2 * k, oy = S / 2.0 - (b + e) / 2 * k, wide = px ? 19 : 5 * k;
    for (int i = 0; i < S * S; i++) d[i] = 1e9f;
    for (int i = 0; i < n; i += 2) { int j = (i + 2) % (n & ~1); near_seg(d, S, p[i * 2] * k + ox, p[i * 2 + 1] * k + oy, p[j * 2] * k + ox, p[j * 2 + 1] * k + oy, wide); }
    if (px) { stroke(&m, d, 19, 0x0a0b0d, 0.55); stroke(&m, d, 9, PAINT, 0.92); } else stroke(&m, d, 5 * k, 0xffffff, 1);
    double tx = p[8] - p[0], ty = p[9] - p[1], l = hypot(tx, ty), h = px ? 14 : 6 * k, w = px ? 6 : 3.4 * k, x = p[0] * k + ox, y = p[1] * k + oy;
    for (int i = 0; i < S * S; i++) d[i] = 1e9f;
    near_seg(d, S, x + ty / l * h, y - tx / l * h, x - ty / l * h, y + tx / l * h, w);
    stroke(&m, d, w, RED, 1);
    free(d);
    if (mt) { mt->k = k; mt->ox = ox; mt->oy = oy; }
    return img_tex(&m);
}
static GLuint icons[NWEAPON], discTex, mapTex, layoutTex[NLEVEL];
static int mapLevel = -1; static MapT mapT;
static void make_icons(void) {
    enum { S = 96 };
    // each piece: 0 line, 1 circle (radius, dashes), 2 dot; on a 24 by 24 grid
    static const double P[NWEAPON][12][5] = {
        { { 0, 4, 12, 15, 12 }, { 0, 15, 8, 21, 12 }, { 0, 21, 12, 15, 16 }, { 0, 15, 16, 15, 8 }, { 0, 4, 9, 4, 15 } },
        { { 0, 20, 12, 9, 12 }, { 0, 9, 8, 3, 12 }, { 0, 3, 12, 9, 16 }, { 0, 9, 16, 9, 8 }, { 0, 20, 9, 20, 15 } },
        { { 1, 12, 12, 6.5, 0 }, { 0, 12, 2.5, 12, 7.5 }, { 0, 12, 16.5, 12, 21.5 }, { 0, 2.5, 12, 7.5, 12 }, { 0, 16.5, 12, 21.5, 12 } },
        { { 1, 12, 12, 8, 1 }, { 2, 12, 12, 3.2 } },
        { { 0, 4, 16.5, 20, 16.5 }, { 0, 20, 16.5, 17, 11 }, { 0, 17, 11, 7, 11 }, { 0, 7, 11, 4, 16.5 }, { 0, 12, 11, 12, 7.5 }, { 2, 12, 5.5, 2.8 } },
    };
    double k = S / 24.0;
    float *d = xalloc(S * S * 4);
    for (int w = 0; w < NWEAPON; w++) {
        Img m = { S, xalloc(S * S * 16) };
        for (int i = 0; i < S * S; i++) d[i] = 1e9f;
        for (int q = 0; q < 12; q++) {
            const double *p = P[w][q];
            if (!p[1]) break;
            if (p[0] == 0) near_seg(d, S, p[1] * k, p[2] * k, p[3] * k, p[4] * k, 8);
            else if (p[0] == 1) for (int i = 0; i < 120; i++) { double a = i * PI / 60, b = a + PI / 60, len = a * p[3]; if (p[4] && fmod(len, 12.5) > 9) continue; near_seg(d, S, (p[1] + cos(a) * p[3]) * k, (p[2] + sin(a) * p[3]) * k, (p[1] + cos(b) * p[3]) * k, (p[2] + sin(b) * p[3]) * k, 8); }
            else for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) d[y * S + x] = (float)MINV(d[y * S + x], hypot(x + 0.5 - p[1] * k, y + 0.5 - p[2] * k) - (p[3] - 1) * k);
        }
        stroke(&m, d, 2 * k, 0xffffff, 1);
        icons[w] = img_tex(&m);
    }
    Img m = { S, xalloc(S * S * 16) };
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) d[y * S + x] = (float)hypot(x + 0.5 - S / 2, y + 0.5 - S / 2);
    stroke(&m, d, S - 2, 0xffffff, 1);
    discTex = img_tex(&m);
    free(d);
    for (int i = 0; i < NLEVEL; i++) layoutTex[i] = layout_pic(levels[i].path, levels[i].n, 512, 12, false, 0);
}
static void disc(double x, double y, double r, u32 c) { double p[] = { x - r, y - r, x + r, y - r, x + r, y + r, x - r, y + r }; u32 q[] = { c, c, c, c }; quad4(2, discTex, p, T01, q); }

// ── things you can point at
typedef struct { double x, y, w, h; int key, index; } Hot;
static Hot hots[40]; static int nHot;
static double mouseX = -1, mouseY = -1;
enum { K_UP = 256, K_DOWN, K_LEFT, K_RIGHT, K_SHIFT, K_ENTER = 13, K_ESC = 27 };
static void hot(double x, double y, double w, double h, int key, int index) { if (nHot < COUNT(hots)) { Hot q = { x, y, w, h, key, index }; hots[nHot++] = q; } }
static bool over_(double x, double y, double w, double h) { return mouseX >= x && mouseX < x + w && mouseY >= y && mouseY < y + h; }

static void kerb(double x, double y, double w, double h, double show) {
    ui_flush();
    glEnable(GL_SCISSOR_TEST);
    glScissor((int)x, (int)(winH - y - h), (int)MAXV(0, w * show), (int)(h + 1));
    double per = 4.4 * EM / sin(105 * PI / 180), k = h * 0.268;
    rect(x, y, w, h, rgba(PAINT, 1));
    for (double q = x; q < x + w + per; q += per) { double a = q, b = q + per / 2, p[] = { a, y, b, y, b - k, y + h, a - k, y + h }; u32 r = rgba(RED, 1), c[] = { r, r, r, r }; quad4(0, 0, p, T01, c); }
    ui_flush();
    glDisable(GL_SCISSOR_TEST);
}
static void wall(void) { double w = winW, h = winH; hgrad(0, 0, w * 0.28, h, rgba(0x090a0c, 0.9), rgba(0x090a0c, 0.74)); hgrad(w * 0.28, 0, w * 0.34, h, rgba(0x090a0c, 0.74), rgba(0x090a0c, 0)); }
static double logo(double x, double y, const char *small, const char *big) {
    double s = clampd(winW * 0.094, 3.4 * EM, 9 * EM);
    text(F7, s * 0.43, x + s * 0.05, y, s * 0.335, small, rgba(PAINT, 1));
    text(F7, s, x, y + s * 0.37, s * 0.78, big, rgba(PAINT, 1));
    return s * 1.15;
}
static double hint(double x, double y, int n, const char *const *k) {
    for (int i = 0; i < n; i++) {
        double w = text(F5, EM, x + 0.15 * EM, y, 1.25 * EM, k[i * 2], rgba(PAINT, 1));
        if (*k[i * 2]) { rect(x, y + 1.22 * EM, w + 0.3 * EM, 2, DIM); x += w + 0.6 * EM; }
        x += text(F5, EM, x, y, 1.25 * EM, k[i * 2 + 1], DIM) + 1.5 * EM;
    }
    return x;
}
static bool fullscreen;
// long lists move closer together when the window is low
static double row_h(int n) { return MINV(2.05 * EM * 1.64, (winH * 0.94 - 7.45 * EM) / n); }
// a column of choices; returns its height
static double list(double x, double y, const char *const *t, const char *const *val, int n, int sel, int key) {
    double s = 2.05 * EM, h = row_h(n), top = (h - s) / 2 - 0.02 * s;
    for (int i = 0; i < n; i++) {
        double w = MAXV(textw(F7, s, t[i]) + (val && val[i] ? 0.7 * 0.56 * s + textw(F5, 0.56 * s, val[i]) : 0) + 1.8 * s, 9.4 * s), a = x - 0.7 * s;
        if (i == sel) skewed(a, y, w, h, 14, rgba(RED, 1));
        u32 c = i == sel ? rgba(0xffffff, 1) : DIM;
        double q = text(F7, s, x, y + top, s, t[i], c);
        if (val && val[i]) text(F5, 0.56 * s, x + q + 0.4 * s, y + top + 0.15 * s, s, val[i], fadec(c, 0.8));
        hot(a, y, w, h, key, i);
        y += h;
    }
    return n * h;
}
static double button(double x, double y, const char *t, int key, bool sel) {
    const char *l[] = { t };
    double s = 2.05 * EM;
    int k = nHot;
    list(x, y, l, 0, 1, sel ? 0 : -1, key);
    hots[k].index = -1;
    return MAXV(textw(F7, s, t) + 1.8 * s, 9.4 * s);
}
static u32 color_of(const char *n) { if (!strcmp(n, "Player")) return carTypes[ui.car].color; for (int i = 0; i < nDriver; i++) if (!strcmp(drivers[i].name, n)) return drivers[i].color; return 0xcccccc; }

// menu contents
static int menu_items(const char **t, const char **v) {
    static char gfx[40];
    static const char *A[] = { "Quick race", "Championship", "Random track", "Difficulty", "Weapons", "Caravans", "How to play", "Graphics", "Full screen", "Sound", "Quit" };
    memcpy((void *)t, A, sizeof A);
    memset((void *)v, 0, sizeof A);
    if (qPref < 0) sprintf(gfx, "Auto (%s)", Q->name); else strcpy(gfx, Q->name);
    v[3] = DIFF[opt.diff].name; v[4] = opt.weapons ? "On" : "Off"; v[5] = opt.caravans ? "On" : "Off"; v[7] = gfx; v[8] = fullscreen ? "On" : "Off"; v[9] = sound_on ? "On" : "Off";
    return COUNT(A);
}
static struct { const char *label; double f; } loading = { "Starting", 0 };
typedef struct { const char *name; u32 color; bool me; char col[2][20]; } Row;
static double table(double x, double y, double w, const Row *r, int n, int cols, const double *right) {
    double s = 1.45 * EM, h = s * 1.97;
    for (int i = 0; i < n; i++) {
        char b[8];
        rect(x, y, w, 1, rgba(PAINT, 0.16));
        if (r[i].me) rect(x, y, w, h, rgba(PAINT, 0.12));
        sprintf(b, "%d", i + 1);
        text(F7, 1.1 * s, x + 0.8 * s, y, h, b, rgba(PAINT, 1));
        skewed(x + 3 * s, y + h / 2 - 0.47 * s, 0.3 * s, 0.95 * s, 12, rgba(r[i].color, 1));
        text(F5, s, x + 3.9 * s, y, h, name_of(r[i].name), rgba(PAINT, 1));
        for (int c = 0; c < cols; c++) { double q = textw(F5, s, r[i].col[c]); text(c == cols - 1 && right[2] ? F7 : F5, s, x + right[c] - q, y, h, r[i].col[c], rgba(PAINT, 1)); }
        y += h;
    }
    return n * h;
}
static int champ_order(int *o) {
    int n = champ.nEntry;
    for (int i = 0; i < n; i++) o[i] = i;
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && champ.e[o[j]].points > champ.e[o[j - 1]].points; j--) { int t = o[j]; o[j] = o[j - 1]; o[j - 1] = t; }
    return n;
}
static void draw_menus(void) {
    double W = winW, H = winH, L = 0.06 * W, y;
    nHot = 0;
    switch (gameState) {
    case S_LOADING:
        rect(-2, -2, W + 4, H + 4, rgba(TAR, 1));
        wall();
        logo(L, H / 2 - clampd(W * 0.094, 3.4 * EM, 9 * EM) * 0.57, "SUPER", "SKIDDERS");
        y = H * 0.91 - 0.75 * EM;
        text(F5, 1.3 * EM, L, y - 2.25 * EM, 1.63 * EM, loading.label, DIM);
        kerb(L, y, MINV(33 * EM, 0.86 * W), 0.75 * EM, loading.f);
        break;
    case S_TITLE: {
        wall();
        double s = clampd(W * 0.094, 3.4 * EM, 9 * EM), h = s * 1.15 + 2.05 * EM + 4.1 * EM;
        y = H / 2 - h / 2;
        y += logo(L, y, "SUPER", "SKIDDERS") + 1.3 * EM;
        kerb(L, y, MINV(33 * EM, 0.82 * W), 0.75 * EM, 1);
        y += 0.75 * EM + 2.25 * EM;
        double p = 1.5 * EM, w = text(F5, p, L + 0.15 * p, y, 1.25 * p, "Enter", rgba(PAINT, 1));
        rect(L, y + 1.22 * p, w + 0.3 * p, 2, DIM);
        text(F5, p, L + w + 0.75 * p, y, 1.25 * p, "or click to start", rgba(PAINT, 1));
        hot(0, 0, W, H, K_ENTER, -1);
        break;
    }
    case S_MENU: {
        const char *t[12], *v[12];
        int n = menu_items(t, v);
        wall();
        y = H / 2 - (3.1 * EM + 1.3 * EM + n * row_h(n) + 3.05 * EM) / 2;
        text(F7, 3.1 * EM, L, y, 3.1 * EM, "Super Skidders", rgba(PAINT, 1));
        y += 4.4 * EM;
        y += list(L, y, t, v, n, ui.idx, K_ENTER);
        static const char *K[] = { "\3 \4", "choose", "Enter", "select", "F11", "full screen", "Esc", "back" };
        hint(L, y + 1.8 * EM, 4, K);
        break;
    }
    case S_CARSEL: {
        CarType *t = &carTypes[ui.car];
        hgrad(W * 0.73, 0, W * 0.27, H, rgba(0x07080a, 0.55), rgba(0x07080a, 0.86));
        hgrad(W * 0.54, 0, W * 0.19, H, rgba(0x07080a, 0), rgba(0x07080a, 0.55));
        text(F7, 3.1 * EM, L, 0.05 * H, 3.1 * EM, "Choose your car", rgba(PAINT, 1));
        double a = 2.4 * EM;
        for (int k = 0; k < 2; k++) { double x = k ? 0.57 * W : 0.01 * W, w = 2.2 * a, h = 3 * a; text(F5, a, x + 0.6 * a, H / 2 - a * 0.625, 1.25 * a, k ? "\6" : "\5", over_(x, H / 2 - h / 2, w, h) ? rgba(0xffffff, 1) : DIM); hot(x, H / 2 - h / 2, w, h, k ? K_RIGHT : K_LEFT, -1); }
        double sw = MINV(24 * EM, 0.34 * W), x = 0.95 * W - sw, s = 1.15 * EM;
        y = H / 2 - 11.8 * EM;
        text(F7, 4.4 * EM, x, y, 4.4 * EM, nice(t->name), rgba(PAINT, 1));
        y += 4.4 * EM + 0.35 * EM;
        text(F5, s, x, y, 1.25 * s, t->desc, DIM);
        y += 1.25 * s + 1.6 * s;
        const char *bn[] = { "Speed", "Acceleration", "Grip", "Turn-in" };
        double bv[] = { (t->maxSpeed - 19) / 10, (t->accel - 12) / 14, (t->grip - 4) / 11, (t->turnSpeed - 1.6) / 1.6 }, lw = textw(F5, s, bn[1]) + 1.1 * s;
        static double shown[4];
        for (int i = 0; i < 4; i++) {
            shown[i] += (clampd(bv[i], 0.06, 1) - shown[i]) * 0.2;
            text(F5, s, x, y, 1.25 * s, bn[i], rgba(PAINT, 1));
            skewed(x + lw, y + 0.4 * s, sw - lw, 0.5 * s, 24, rgba(PAINT, 0.16));
            skewed(x + lw, y + 0.4 * s, (sw - lw) * shown[i], 0.5 * s, 24, rgba(PAINT, 1));
            y += 2 * s;
        }
        y += 0.9 * s;
        char b[32];
        sprintf(b, "%d cylinders", t->cyl);
        text(F5, s, x, y, 1.25 * s, b, DIM);
        y += 1.25 * s + 1.7 * EM;
        const char *go = raceMode == M_CHAMP ? "Start championship" : raceMode == M_RANDOM ? "Race" : "Choose track";
        double g = 1.7 * EM, gw = textw(F7, g, go) + 2.3 * g, gh = 1.95 * g;
        skewed(x + 0.17 * g, y, gw - 0.35 * g, gh, 10, rgba(RED, 1));
        text(F7, g, x + g, y + 0.45 * g, g, go, rgba(PAINT, 1));
        hot(x, y, gw, gh, K_ENTER, -1);
        static const char *K[] = { "\1 \2", "browse", "Esc", "back" };
        hint(L, 0.96 * H - 1.25 * EM, 2, K);
        break;
    }
    case S_TRACKSEL: {
        rect(-2, -2, W + 4, H + 4, rgba(0x090a0c, 0.8));
        double gap = 1.1 * EM, cw = MINV(17 * EM, (0.88 * W - 2 * gap) / 3), pic = clampd(0.17 * H, 5 * EM, 9.4 * EM), ch = 0.8 * EM + pic + 0.6 * EM + 1.58 * EM + 2.5 * EM + 0.9 * EM + 0.22 * EM, tw = 3 * cw + 2 * gap, x0 = (W - tw) / 2;
        y = (H - (3.1 * EM + 1.4 * EM + 2 * ch + 0.5 * EM + 3.05 * EM)) / 2;
        text(F7, 3.1 * EM, x0, y, 3.1 * EM, "Choose a track", rgba(PAINT, 1));
        y += 4.5 * EM;
        for (int i = 0; i < NLEVEL; i++) {
            double x = x0 + i % 3 * (cw + gap), t = y + i / 3 * (ch + 0.5 * EM), in_ = x + EM, w = cw - 2 * EM;
            bool sel = i == ui.track;
            u32 c = sel ? rgba(PAINT, 1) : DIM;
            if (sel) rect(x, t, cw, ch, rgba(PAINT, 0.1));
            rect(x, t + ch - 0.22 * EM, cw, 0.22 * EM, sel ? rgba(RED, 1) : rgba(PAINT, 0.18));
            picture(layoutTex[i], in_ + (w - pic) / 2, t + 0.8 * EM, pic, pic, sel ? 1 : 0.6);
            double q = t + 1.4 * EM + pic;
            text(F7, 1.5 * EM, in_, q, 1.58 * EM, nice(levels[i].name), c);
            text(F5, EM, in_, q + 1.58 * EM, 1.25 * EM, levels[i].desc, c);
            char b[48];
            sprintf(b, "%d laps, %.2f km", levels[i].laps, levels[i].len * 1.5 / 1000);
            text(F5, EM, in_, q + 2.83 * EM, 1.25 * EM, b, c);
            if (isfinite(opt.records[i])) { const char *r = time_str(opt.records[i]); text(F5, EM, in_ + w - textw(F5, EM, r), q + 2.83 * EM, 1.25 * EM, r, c); }
            hot(x, t, cw, ch, K_ENTER, i);
        }
        static const char *K[] = { "Arrows", "choose", "Enter", "race", "Esc", "back" };
        hint(x0, y + 2 * ch + 0.5 * EM + 1.8 * EM, 3, K);
        break;
    }
    case S_HOWTO: {
        static const char *K[][2] = { { "Arrows or WASD", "Drive" }, { "Space", "Handbrake, for the big slides" }, { "V", "Change camera" }, { "Shift", "Fire, with weapons switched on (or F, or Enter)" }, { "1 to 5", "Choose a weapon (or Q and E)" }, { "Esc or P", "Pause" }, { "R", "Restart the race" }, { "M", "Sound on or off" }, { "F11", "Full screen or window" }, { "Gamepad", "Stick, triggers, A to slide, Y for camera, X to fire, LB to choose" } };
        static const char *T[] = { "Grass is slow and barriers cost you time. Hit ramps and", "crests flat out to fly. Pigs grip surprisingly well. Weapons", "restock a little every lap, and a wreck costs you a few seconds." };
        double s = 1.3 * EM, lw = textw(F6, s, K[0][0]) + 2 * s;
        wall();
        y = H / 2 - (3.1 * EM + 1.4 * EM + COUNT(K) * 1.75 * s + 1.4 * EM + 4.3 * EM + 4.7 * EM) / 2;
        text(F7, 3.1 * EM, L, y, 3.1 * EM, "How to play", rgba(PAINT, 1));
        y += 4.5 * EM;
        for (int i = 0; i < COUNT(K); i++, y += 1.75 * s) { text(F6, s, L, y, 1.25 * s, K[i][0], rgba(PAINT, 1)); text(F5, s, L + lw, y, 1.25 * s, K[i][1], DIM); }
        y += 1.1 * EM;
        for (int i = 0; i < 3; i++, y += 1.44 * EM) text(F5, 1.15 * EM, L, y, 1.44 * EM, T[i], DIM);
        button(L, y + 1.3 * EM, "Back", K_ENTER, true);
        break;
    }
    case S_PAUSED: {
        static const char *T[] = { "Resume", "Restart race", "Quit to menu" };
        rect(-2, -2, W + 4, H + 4, rgba(0x090a0c, 0.62));
        y = H / 2 - (4.4 * EM + 3 * 2.05 * 1.64 * EM) / 2;
        text(F7, 3.1 * EM, L, y, 3.1 * EM, "Paused", rgba(PAINT, 1));
        list(L, y + 4.4 * EM, T, 0, 3, ui.pause, K_ENTER);
        break;
    }
    case S_STANDINGS: case S_CHAMPION: {
        int o[8], n = champ_order(o), mine = 0;
        bool last = gameState == S_CHAMPION;
        Row r[8];
        char b[80];
        double tw = MINV(25 * 1.45 * EM, 0.88 * W), right[] = { tw - (last ? 1.2 : 5) * EM, tw - 1.2 * EM, 1 };
        memset(r, 0, sizeof r);
        for (int i = 0; i < n; i++) {
            r[i].name = champ.e[o[i]].name; r[i].me = champ.e[o[i]].player; r[i].color = color_of(r[i].name);
            if (r[i].me) mine = i;
            if (!last) sprintf(r[i].col[0], "+%d", champ.e[o[i]].last);
            sprintf(r[i].col[!last], "%d", champ.e[o[i]].points);
        }
        wall();
        double s = clampd(0.07 * W, 3 * EM, 6.6 * EM), top = last ? s * 1.3 + 2.3 * EM : 3.1 * EM;
        y = H / 2 - (top + 1.75 * EM + 1.6 * EM + n * 2.86 * EM + 4.7 * EM) / 2;
        if (last) {
            text(F7, s, L, y, 0.78 * s, mine == 0 ? "CHAMPION" : (sprintf(b, "%s", name_of(r[0].name)), _strupr(b)), rgba(PAINT, 1));
            if (mine) text(F7, 0.43 * s, L, y + 0.85 * s, 0.4 * s, "TAKES THE TITLE", rgba(PAINT, 1));
            kerb(L, y + s * 1.3 + 0.6 * EM, MINV(33 * EM, 0.82 * W), 0.75 * EM, 1);
            if (mine == 0) strcpy(b, "Six tracks, and nobody could catch you."); else sprintf(b, "You finished %d%s. There's always next season.", mine + 1, suffix(mine + 1));
        } else { text(F7, 3.1 * EM, L, y, 3.1 * EM, "Standings", rgba(PAINT, 1)); sprintf(b, "After race %d of %d", champ.raceIdx + 1, NLEVEL); }
        y += top + 0.35 * EM;
        text(F5, 1.15 * EM, L, y, 1.44 * EM, b, DIM);
        y += 3 * EM;
        y += table(L, y, tw, r, n, last ? 1 : 2, right);
        if (last) strcpy(b, "Back to title"); else if (champ.raceIdx + 1 >= NLEVEL) strcpy(b, "Final result"); else sprintf(b, "Next: %s", nice(levels[champ.raceIdx + 1].name));
        button(L, y + 1.3 * EM, b, K_ENTER, true);
        break;
    }
    case S_RACING: {
        bool done = has_finished(&car), ch = raceMode == M_CHAMP;
        if (!race.finished && !(race.firstFinish > 0 && done)) break;
        Result rs[5];
        Row r[5];
        int n = sorted_results(rs), pr = 0;
        char b[96];
        memset(r, 0, sizeof r);
        for (int i = 0; i < n; i++) {
            r[i].name = rs[i].name; r[i].color = rs[i].color; r[i].me = rs[i].player;
            if (rs[i].player) pr = i + 1;
            strcpy(r[i].col[0], isfinite(rs[i].time) ? time_str(rs[i].time) : "Did not finish");
            if (ch && race.finished) for (int k = 0; k < champ.nEntry; k++) if (!strcmp(champ.e[k].name, rs[i].name)) sprintf(r[i].col[1], "+%d", champ.e[k].last);
        }
        double tw = MINV(25 * 1.45 * EM, 0.88 * W), right[] = { tw - (ch ? 6 : 1.2) * EM, tw - 1.2 * EM, 0 }, bw = tw + 4 * EM, bh = 1.6 * EM + 3.1 * EM + 1.8 * EM + 1.1 * EM + 1.8 * EM + n * 2.86 * EM + (race.finished ? 4.7 : 3.1) * EM + 1.7 * EM, x = (W - bw) / 2;
        y = (H - bh) / 2;
        rect(x, y, bw, bh, rgba(0x090a0c, 0.82));
        x += 2 * EM; y += 1.6 * EM;
        if (pr == 1) strcpy(b, "You win"); else sprintf(b, "You finished %d%s", pr, suffix(pr));
        text(F7, 3.1 * EM, x, y, 3.1 * EM, b, rgba(PAINT, 1));
        y += 3.45 * EM;
        if (race.newRecord) sprintf(b, "%s. New lap record: %s", nice(levels[level].name), time_str(race.best)); else strcpy(b, nice(levels[level].name));
        text(F5, 1.15 * EM, x, y, 1.44 * EM, b, DIM);
        y += 2.5 * EM;
        double s = 1.07 * EM;
        text(F5, s, x + 3 * 1.45 * EM, y, 1.25 * s, "Driver", DIM);
        text(F5, s, x + right[0] - textw(F5, s, "Time"), y, 1.25 * s, "Time", DIM);
        if (ch) text(F5, s, x + right[1] - textw(F5, s, "Points"), y, 1.25 * s, "Points", DIM);
        y += 1.8 * EM;
        y += table(x, y, tw, r, n, ch ? 2 : 1, right);
        if (race.finished) { double w = button(x, y + 1.3 * EM, "Continue", K_ENTER, true); if (!ch) button(x + w, y + 1.3 * EM, "Race again", 'r', false); }
        else { sprintf(b, "Waiting for the others, %d s", (int)MAXV(0, ceil((finish_window() - now_ms() + race.firstFinish) / 1000))); text(F5, EM, x, y + 1.8 * EM, 1.25 * EM, b, DIM); }
        break;
    }
    }
}

// ── race display
static struct { char t[96]; double until, a; } toastS;
static void toast(const char *t, double ms) { strncpy(toastS.t, t, sizeof toastS.t - 1); toastS.until = now_ms() + ms; }
static void centred(int f, double px, double y, double lh, const char *s, u32 c) { shade(f, px, (winW - textw(f, px, s)) / 2, y, lh, s, c); }
static void draw_hud(double dt) {
    double W = winW, H = winH, x = 1.7 * EM, y = 1.1 * EM;
    if (gameState == S_RACING) {
        char b[64];
        bool done = has_finished(&car);
        double now = now_ms();
        // place and lap
        u32 c = race.playerPos == 1 ? rgba(AMBER, 1) : rgba(PAINT, 1);
        sprintf(b, "%d", race.playerPos);
        double w = shade(F7, 5.6 * EM, x, y, 4.48 * EM, b, c);
        shade(F7, 1.7 * EM, x + w + 0.42 * EM, y + 0.17 * EM, 1.7 * EM, suffix(race.playerPos), c);
        y += 4.48 * EM + 0.65 * EM;
        w = shade(F5, 1.45 * EM, x, y, 1.81 * EM, "Lap ", rgba(PAINT, 1));
        sprintf(b, "%d/%d", MINV(race.lap + 1, race.totalLaps), race.totalLaps);
        shade(F7, 1.45 * EM, x + w, y, 1.81 * EM, b, rgba(PAINT, 1));
        y += 1.81 * EM + 0.95 * EM;
        // running order
        struct { const char *n; double p; u32 c; bool me; } a[5];
        int n = 1 + nAi;
        for (int i = 0; i < n; i++) {
            Car *o = i ? &ai[i - 1] : &car;
            a[i].n = o->name; a[i].c = o->color; a[i].me = !i; a[i].p = i ? progress_of(o->pathIdx, o->lap) : progress_of(playerPathIdx, race.lap);
            int f = -1;
            for (int k = 0; k < race.nResult; k++) if (race.results[k].c == o) f = k;
            if (f >= 0) a[i].p = 1000 - f; else if (!race.started && a[i].p > 0.5 && a[i].p < 1) a[i].p -= 1;
            for (int j = i; j > 0 && a[j].p > a[j - 1].p; j--) { a[4].n = 0; struct { const char *n; double p; u32 c; bool me; } t; memcpy(&t, &a[j], sizeof t); memcpy(&a[j], &a[j - 1], sizeof t); memcpy(&a[j - 1], &t, sizeof t); }
        }
        double s = 1.05 * EM;
        for (int i = 0; i < n; i++, y += 1.5 * s) { skewed(x, y + 0.22 * s, 0.28 * s, 1.05 * s, 12, rgba(a[i].c, 1)); shade(a[i].me ? F6 : F5, s, x + 0.78 * s, y, 1.5 * s, name_of(a[i].n), a[i].me ? rgba(PAINT, 1) : DIM); }
        // times
        double r = W - 1.7 * EM;
        y = 1.1 * EM;
        shader_(F7, 3 * EM, r, y, 2.7 * EM, time_str(race.started && !done ? now - race.lapStart : 0), rgba(PAINT, 1));
        y += 2.7 * EM + 0.6 * EM; s = 1.1 * EM;
        const char *t1 = isfinite(race.best) ? time_str(race.best) : "-", *t2 = isfinite(opt.records[level]) ? time_str(opt.records[level]) : "-";
        double tw = MAXV(textw(F5, s, t1), textw(F5, s, t2));
        for (int i = 0; i < 2; i++, y += 1.3 * s) { shader_(F5, s, r, y, 1.25 * s, i ? t2 : t1, rgba(PAINT, 1)); shader_(F5, s, r - tw - 0.8 * s, y, 1.25 * s, i ? "Record" : "Best", DIM); }
        // speed
        y = H - EM - 0.34 * EM;
        skewed(x, y, 13 * EM, 0.34 * EM, 24, rgba(0, 0.42));
        double v = clampd(fabs(car.speed) / car.maxSpeed, 0, 1) * 13 * EM;
        skewed(x, y, MINV(v, 8.06 * EM), 0.34 * EM, 24, rgba(PAINT, 1));
        if (v > 8.06 * EM) skewed(x + 8.06 * EM, y, MINV(v, 10.4 * EM) - 8.06 * EM, 0.34 * EM, 24, rgba(AMBER, 1));
        if (v > 10.4 * EM) skewed(x + 10.4 * EM, y, v - 10.4 * EM, 0.34 * EM, 24, rgba(0xe0601f, 1));
        sprintf(b, "%d", (int)(hypot(car.vx, car.vy) * KMH + 0.5));
        y -= 0.75 * EM + 4.17 * EM;
        w = shade(F7, 4.9 * EM, x, y, 4.17 * EM, b, rgba(PAINT, 1));
        shade(F5, 1.15 * EM, x + w + 0.57 * EM, y + 2.35 * EM, 1.44 * EM, "km/h", DIM);
        // weapons
        if (car.armed) {
            double aw = 17 * EM, ax = (W - aw) / 2, ay = H - 1.1 * EM - 1.25 * EM, bw = (aw - 4 * 0.3 * EM) / 5;
            u32 q = lockOn.on ? rgba(WARN, 1) : DIM;
            w = shade(F5, EM, ax, ay, 1.25 * EM, "Armour", DIM);
            skewed(ax + w + 0.7 * EM, ay + 0.42 * EM, aw - w - 0.7 * EM, 0.4 * EM, 24, rgba(0, 0.42));
            skewed(ax + w + 0.7 * EM, ay + 0.42 * EM, (aw - w - 0.7 * EM) * car.armour / 100, 0.4 * EM, 24, car.armour < 45 ? rgba(WARN, 1) : rgba(PAINT, 1));
            ay -= 0.45 * EM + 2.2 * EM;
            for (int i = 0; i < NWEAPON; i++) {
                double bx = ax + i * (bw + 0.3 * EM), k = car.ammo[i] ? 1 : 0.4, iw = 1.45 * EM;
                rect(bx, ay, bw, 2.2 * EM, i == car.weapon ? rgba(RED, k) : rgba(TAR, 0.5 * k));
                sprintf(b, "%d", i + 1);
                text(F5, 0.72 * EM, bx + 0.22 * EM, ay + 0.07 * EM, 0.9 * EM, b, rgba(PAINT, 0.75 * k));
                sprintf(b, "%d", car.ammo[i]);
                double nw = textw(F7, 1.2 * EM, b), sx = bx + (bw - iw - 0.3 * EM - nw) / 2;
                picture(icons[i], sx, ay + (2.2 * EM - iw) / 2, iw, iw, k);
                text(F7, 1.2 * EM, sx + iw + 0.3 * EM, ay, 2.2 * EM, b, rgba(PAINT, k));
            }
            centred(F7, 1.35 * EM, ay - 1.9 * EM, 1.35 * EM, lockOn.on ? "Missile incoming" : car.wreck > 0 ? "Wrecked" : WEAPONS[car.weapon].name, lockOn.on ? q : rgba(PAINT, 1));
        }
        // map
        if (mapLevel != level) { if (mapTex) glDeleteTextures(1, &mapTex); mapTex = layout_pic(levels[level].path, levels[level].n, 360, 56, true, &mapT); mapLevel = level; uiTex = 0; glActiveTexture(GL_TEXTURE0); }
        double ms = 11.5 * EM, mx = W - 1.2 * EM - ms, my = H - EM - ms, z = ms / 360;
        picture(mapTex, mx, my, ms, ms, 1);
        for (int i = nAi; i >= 0; i--) {
            Car *o = i ? &ai[i - 1] : &car;
            double px = mx + (o->col * mapT.k + mapT.ox) * z, py = my + (o->row * mapT.k + mapT.oy) * z, rr = i ? 8.5 : 11;
            disc(px, py, (rr + 1.75) * z, i ? rgba(0x0a0b0d, 0.85) : rgba(0xffffff, 1));
            disc(px, py, (rr - 1.75) * z, rgba(o->color, 1));
        }
        // messages in the middle
        y = 0.24 * H;
        double big = 5.4 * EM;
        if (counting_down()) {
            if (countdown.lights) { sprintf(b, "%d", 4 - countdown.lights); centred(F7, big, y, big, b, rgba(PAINT, 1)); }
            else {
                centred(F7, big, y, big, nice(levels[level].name), rgba(PAINT, 1));
                if (raceMode == M_CHAMP) sprintf(b, "Race %d of %d, %d laps", champ.raceIdx + 1, NLEVEL, race.totalLaps); else sprintf(b, "%d laps", race.totalLaps);
                centred(F5, 1.5 * EM, y + big, 1.88 * EM, b, rgba(PAINT, 1));
            }
        } else if (countdown.active && countdown.go) { double t = clampd((now - countdown.goTime) / 225, 0, 1); centred(F7, big * (1.7 - 0.7 * t), y, big, "Go!", rgba(0x8dff9e, t)); }
        else if (!race.finished && !done && race.firstFinish > 0) { centred(F5, 1.5 * EM, y, 1.88 * EM, "Finish within", rgba(PAINT, 1)); sprintf(b, "%.1f", MAXV(0, (finish_window() - now + race.firstFinish) / 1000)); centred(F7, big, y + 1.88 * EM, big, b, rgba(WARN, 1)); }
        else if (wrongWay.show && !done && !race.finished) centred(F7, big, y, big, "Wrong way", rgba(WARN, 1));
    }
    toastS.a = clampd(toastS.a + (now_ms() < toastS.until ? dt : -dt) * 4, 0, 1);
    if (toastS.a > 0 && gameState != S_LOADING) {
        double s = 1.25 * EM, w = textw(F5, s, toastS.t) + 2.2 * s, h = 1.95 * s, ty = H * (car.armed && gameState == S_RACING ? 0.81 : 0.87) - h;
        rect((W - w) / 2, ty, w, h, rgba(TAR, 0.82 * toastS.a));
        text(F5, s, (W - w) / 2 + 1.1 * s, ty + 0.35 * s, 1.25 * s, toastS.t, rgba(PAINT, toastS.a));
    }
}
