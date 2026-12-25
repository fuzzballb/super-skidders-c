// The data file: compressed blobs plus a table of contents
typedef struct { int w, h, layers, fmt, wrapS, wrapT, magN, minN, mips, aniso, blob; unsigned gl; } Tex;
typedef struct { char name[20]; int size, type, norm, inst, count, blob; } Attr;
typedef struct { int nAttr; Attr at[8]; int ixType[2], ixCount[2], ixBlob[2]; float sph[4]; unsigned vbo[8], ibo[2]; const void *mem[8]; } Geo;
typedef struct { char name[44]; int type, size, n; float *d; } Uni;
typedef struct { char name[44]; int tex; } Samp;
typedef struct Material {
    char type[32];
    int transparent, depthWrite, depthTest, side, blend, shadowSide, onePass;
    float poF, poU, alphaTest, color[3], emissive[3], emisI, opacity;
    int map, prog[10], nUni, nSamp;
    Uni *uni;
    Samp *samp;
    struct Bind *bind[10];
} Material;
typedef struct { int parent; char tag[12]; M4 local; V3 pos; int flags; float order; int geo, mat, inst, instBlob, colBlob, far[5]; float sph[4]; unsigned instVbo, colVbo, vao; int grp; } Node; // grp: 1 + its crowd, see render.c
typedef struct { int n; Node *nodes; } Tree;
typedef struct { int kind; char name[40]; const u8 *p; int len; } Entry;
enum { E_TREE = 1, E_ARR, E_MAT, E_TEX, E_TEXT };

static struct { const u8 *base; int nBlob, meta; void **cache; } pak;
static Tex *texs; static int nTex;
static Geo *geos; static int nGeo;
static struct { int vs, fs; } *progSrc; static int nProg;
static Material *mats; static int nMat;
static int depthProg[4];
static Entry *ents; static int nEnt;

// ── inflate (RFC 1951)
typedef struct { const u8 *in; size_t pos, len; u32 bits; int nb; } Inf;
typedef struct { u16 count[16], sym[288]; u16 fast[1024]; } Huff;
static void inf_need(Inf *s, int n) { while (s->nb < n) { s->bits |= (u32)(s->pos < s->len ? s->in[s->pos] : 0) << s->nb; s->pos++; s->nb += 8; } }
static u32 inf_get(Inf *s, int n) { if (!n) return 0; inf_need(s, n); u32 v = s->bits & ((1u << n) - 1); s->bits >>= n; s->nb -= n; return v; }
static void huff_make(Huff *h, const u8 *len, int n) {
    u16 offs[16], code[16];
    memset(h->count, 0, sizeof h->count);
    memset(h->fast, 0, sizeof h->fast);
    for (int i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    offs[1] = 0; code[1] = 0;
    for (int i = 1; i < 15; i++) { offs[i + 1] = offs[i] + h->count[i]; code[i + 1] = (u16)((code[i] + h->count[i]) << 1); }
    for (int i = 0; i < n; i++) if (len[i]) {
        int l = len[i];
        h->sym[offs[l]++] = (u16)i;
        u32 c = code[l]++, r = 0;
        if (l <= 10) {
            for (int k = 0; k < l; k++) r |= ((c >> k) & 1) << (l - 1 - k);
            for (; r < 1024; r += 1u << l) h->fast[r] = (u16)(i << 4 | l);
        }
    }
}
static int huff_sym(Inf *s, const Huff *h) {
    inf_need(s, 15);
    int f = h->fast[s->bits & 1023];
    if (f) { s->bits >>= f & 15; s->nb -= f & 15; return f >> 4; }
    int code = 0, first = 0, index = 0;
    for (int l = 1; l <= 15; l++) {
        code |= s->bits & 1; s->bits >>= 1; s->nb--;
        int c = h->count[l];
        if (code - c < first) return h->sym[index + (code - first)];
        index += c; first += c; first <<= 1; code <<= 1;
    }
    return -1;
}
static bool inflate_raw(const u8 *in, size_t n, u8 *out, size_t cap) {
    static const u16 LB[] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 }, DB[] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
    static const u8 LE[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 }, DE[] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 }, OR[] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    Inf s = { in, 0, n, 0, 0 };
    Huff *hl = xalloc(sizeof *hl), *hd = xalloc(sizeof *hd);
    size_t o = 0;
    bool ok = true;
    for (int last = 0; !last && ok;) {
        last = inf_get(&s, 1);
        int type = inf_get(&s, 2);
        if (type == 0) {
            inf_get(&s, s.nb & 7);
            u32 len = inf_get(&s, 16);
            inf_get(&s, 16);
            while (len && s.nb >= 8 && o < cap) { out[o++] = (u8)inf_get(&s, 8); len--; }
            if (o + len > cap || s.pos + len > s.len) { ok = false; break; }
            memcpy(out + o, s.in + s.pos, len);
            o += len; s.pos += len;
            continue;
        }
        u8 l[320] = { 0 };
        if (type == 1) {
            for (int i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            huff_make(hl, l, 288);
            memset(l, 5, 30);
            huff_make(hd, l, 30);
        } else {
            int a = inf_get(&s, 5) + 257, b = inf_get(&s, 5) + 1, c = inf_get(&s, 4) + 4, i = 0;
            for (int k = 0; k < c; k++) l[OR[k]] = (u8)inf_get(&s, 3);
            huff_make(hl, l, 19);
            memset(l, 0, sizeof l);
            while (i < a + b) {
                int y = huff_sym(&s, hl), r = 1, v = 0;
                if (y < 0) { ok = false; break; }
                if (y < 16) v = y;
                else if (y == 16) { v = i ? l[i - 1] : 0; r = 3 + inf_get(&s, 2); }
                else r = y == 17 ? 3 + inf_get(&s, 3) : 11 + inf_get(&s, 7);
                while (r-- && i < 320) l[i++] = (u8)v;
            }
            u8 d[32] = { 0 };
            memcpy(d, l + a, b);
            huff_make(hl, l, a);
            huff_make(hd, d, b);
        }
        while (ok) {
            int y = huff_sym(&s, hl);
            if (y < 256) { if (y < 0 || o >= cap) { ok = false; break; } out[o++] = (u8)y; continue; }
            if (y == 256) break;
            y -= 257;
            if (y > 28) { ok = false; break; }
            int len = LB[y] + inf_get(&s, LE[y]), q = huff_sym(&s, hd);
            if (q < 0 || q > 29) { ok = false; break; }
            size_t dist = DB[q] + inf_get(&s, DE[q]);
            if (dist > o || o + len > cap) { ok = false; break; }
            for (int k = 0; k < len; k++, o++) out[o] = out[o - dist];
        }
        if (s.pos > s.len + 8) ok = false;
    }
    free(hl); free(hd);
    return ok && o == cap;
}

static const u32 *blob_head(int id) { return (const u32 *)(pak.base + 16 + id * 16); }
static size_t blob_size(int id) { return blob_head(id)[2]; }
// unpacked copy; the caller frees it
static void *blob_load(int id) {
    if (id < 0 || id >= pak.nBlob) die("Bad blob %d in skidders.dat", id);
    const u32 *h = blob_head(id);
    size_t n = h[2], f = h[3];
    u8 *o = xalloc(n + 1);
    if (!inflate_raw(pak.base + h[0], h[1], o, n)) die("skidders.dat is damaged (blob %d)", id);
    size_t d = f > 100 ? 1 : f;
    if (d) for (size_t i = d; i < n; i++) o[i] = (u8)(o[i] + o[i - d]);
    if (f > 100) {
        size_t k = f - 100, c = n / k;
        u8 *q = xalloc(n + 1);
        for (size_t p = 0; p < k; p++) for (size_t i = 0; i < c; i++) q[i * k + p] = o[p * c + i];
        memcpy(q + c * k, o + c * k, n - c * k);
        free(o);
        o = q;
    }
    return o;
}
// kept for good
static void *blob_keep(int id) { if (!pak.cache[id]) pak.cache[id] = blob_load(id); return pak.cache[id]; }

typedef struct { const u8 *p; } Rd;
static int r_i(Rd *r) { i32 v; memcpy(&v, r->p, 4); r->p += 4; return v; }
static float r_f(Rd *r) { float v; memcpy(&v, r->p, 4); r->p += 4; return v; }
static void r_s(Rd *r, char *o, int cap) { int n = r_i(r), m = MINV(n, cap - 1); memcpy(o, r->p, m); o[m] = 0; r->p += n; }

static void pak_open(const char *path) {
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0), m = f == INVALID_HANDLE_VALUE ? 0 : CreateFileMappingA(f, 0, PAGE_READONLY, 0, 0, 0);
    pak.base = m ? MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : 0;
    if (!pak.base || memcmp(pak.base, "SSKD", 4)) die("Can't read the game data:\n%s\n\nIt has to sit next to the program.", path);
    pak.nBlob = ((u32 *)pak.base)[1];
    pak.meta = ((u32 *)pak.base)[2];
    pak.cache = xalloc(pak.nBlob * sizeof(void *));
    Rd r = { blob_keep(pak.meta) };
    if (r_i(&r) != 0x434b5353) die("skidders.dat has the wrong version");
    texs = xalloc((nTex = r_i(&r)) * sizeof *texs);
    for (int i = 0; i < nTex; i++) { memcpy(&texs[i], r.p, 44); r.p += 44; }
    geos = xalloc((nGeo = r_i(&r)) * sizeof *geos);
    for (int i = 0; i < nGeo; i++) {
        Geo *g = &geos[i];
        g->nAttr = r_i(&r);
        if (g->nAttr > 8) die("Too many attributes");
        for (int k = 0; k < g->nAttr; k++) { Attr *a = &g->at[k]; r_s(&r, a->name, sizeof a->name); a->size = r_i(&r); a->type = r_i(&r); a->norm = r_i(&r); a->inst = r_i(&r); a->count = r_i(&r); a->blob = r_i(&r); }
        for (int k = 0; k < 2; k++) { g->ixType[k] = r_i(&r); g->ixCount[k] = r_i(&r); g->ixBlob[k] = r_i(&r); }
        for (int k = 0; k < 4; k++) g->sph[k] = r_f(&r);
    }
    progSrc = xalloc((nProg = r_i(&r)) * sizeof *progSrc);
    for (int i = 0; i < nProg; i++) { progSrc[i].vs = r_i(&r); progSrc[i].fs = r_i(&r); }
    mats = xalloc((nMat = r_i(&r)) * sizeof *mats);
    for (int i = 0; i < nMat; i++) {
        Material *m = &mats[i];
        r_s(&r, m->type, sizeof m->type);
        int *st[] = { &m->transparent, &m->depthWrite, &m->depthTest, &m->side, &m->blend, &m->shadowSide, &m->onePass };
        for (int k = 0; k < 7; k++) *st[k] = r_i(&r);
        m->poF = r_f(&r); m->poU = r_f(&r); m->alphaTest = r_f(&r);
        for (int k = 0; k < 3; k++) m->color[k] = r_f(&r);
        for (int k = 0; k < 3; k++) m->emissive[k] = r_f(&r);
        m->emisI = r_f(&r); m->opacity = r_f(&r); m->map = r_i(&r);
        for (int k = 0; k < 10; k++) m->prog[k] = r_i(&r);
        m->uni = xalloc((m->nUni = r_i(&r)) * sizeof(Uni));
        for (int k = 0; k < m->nUni; k++) { Uni *u = &m->uni[k]; r_s(&r, u->name, sizeof u->name); u->type = r_i(&r); u->size = r_i(&r); u->n = r_i(&r); u->d = xalloc(u->n * 4); memcpy(u->d, r.p, u->n * 4); r.p += u->n * 4; }
        m->samp = xalloc((m->nSamp = r_i(&r)) * sizeof(Samp));
        for (int k = 0; k < m->nSamp; k++) { r_s(&r, m->samp[k].name, sizeof m->samp[k].name); m->samp[k].tex = r_i(&r); }
    }
    for (int k = 0; k < 4; k++) depthProg[k] = r_i(&r);
    ents = xalloc((nEnt = r_i(&r)) * sizeof *ents);
    for (int i = 0; i < nEnt; i++) { ents[i].kind = r_i(&r); r_s(&r, ents[i].name, sizeof ents[i].name); ents[i].len = r_i(&r); ents[i].p = r.p; r.p += ents[i].len; }
}
static Entry *ent_find(const char *name, int kind) {
    for (int i = 0; i < nEnt; i++) if (ents[i].kind == kind && !strcmp(ents[i].name, name)) return &ents[i];
    return 0;
}
static Entry *ent(const char *name, int kind) { Entry *e = ent_find(name, kind); if (!e) die("Missing in skidders.dat: %s", name); return e; }
// numbers as doubles, whatever they were stored as; the caller frees them
static double *arr_load(const char *name, int *count) {
    Rd r = { ent(name, E_ARR)->p };
    int w = r_i(&r), n = r_i(&r), b = r_i(&r);
    void *q = blob_load(b);
    if (count) *count = n;
    if (w == 8) return q;
    double *o = xalloc(n * sizeof(double));
    for (int i = 0; i < n; i++) o[i] = ((float *)q)[i];
    free(q);
    return o;
}
static Tree *tree_load(const char *name) {
    Rd r = { ent(name, E_TREE)->p };
    Tree *t = xalloc(sizeof *t);
    t->nodes = xalloc((t->n = r_i(&r)) * sizeof(Node));
    for (int i = 0; i < t->n; i++) {
        Node *n = &t->nodes[i];
        n->parent = r_i(&r); r_s(&r, n->tag, sizeof n->tag);
        memcpy(&n->local, r.p, 64); r.p += 64;
        n->pos.x = r_f(&r); n->pos.y = r_f(&r); n->pos.z = r_f(&r);
        n->flags = r_i(&r); n->order = r_f(&r); n->geo = r_i(&r); n->mat = r_i(&r); n->inst = r_i(&r); n->instBlob = r_i(&r); n->colBlob = r_i(&r);
        for (int k = 0; k < 5; k++) n->far[k] = r_i(&r);
        for (int k = 0; k < 4; k++) n->sph[k] = r_f(&r);
    }
    return t;
}
static int mat_entry(const char *name, int *geo) { Rd r = { ent(name, E_MAT)->p }; int m = r_i(&r), g = r_i(&r); if (geo) *geo = g; return m; }
static int tex_entry(const char *name) { Rd r = { ent(name, E_TEX)->p }; return r_i(&r); }
