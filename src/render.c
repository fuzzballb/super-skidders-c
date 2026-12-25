// Scenes, light, shadows and post-processing. The shaders are the web game's own.
typedef struct { const char *name; double scale; int msaa; bool ao; int shadow, grass, anis, far; double trees; bool lite; } Quality;
static const Quality QUALITY[] = {
    { "Very low", 0.6, 0, false, 768, 3500, 2, 0, 23, true }, { "Low", 0.8, 0, false, 1024, 9000, 2, 1, 45, false }, { "Medium", 1, 2, false, 2048, 26000, 4, 2, 75, false },
    { "High", 1, 4, true, 4096, 60000, 8, 3, 115, false }, { "Ultra", 1.5, 4, true, 4096, 110000, 16, 4, 115, false },
};
static int qIdx = 0, qPref = -1, autoStart = 3; // qPref -1: automatic
#define Q (&QUALITY[qIdx])
static int winW = 1280, winH = 720;

typedef struct { M4 loc, wld; V3 c; float r, emi, opa, col[3]; u8 on, vis, only, flip, hasCol; } NodeRT; // only: 1 = shadow only
typedef struct { Tree *t; NodeRT *n; } Inst;

typedef struct Prog {
    GLuint gl;
    int nSamp;
    char samp[16][44];
    u32 stamp;
    const Material *last;
    GLint model, modelView, normal, receive, diffuse, opacity, emissive, proj, view, camPos, ortho, fogCol, fogD, envI, uTime, time, uCarPos, uFocus, uSee, uLod;
    GLint dDir, dCol, dMat, dShadow[5], pPos, pCol, pDist, pDecay, sMat, sShadow[5], sl[8][7];
} Prog;
typedef struct Bind { Prog *p; int n, nt; struct { GLint loc; const Uni *u; } u[72]; struct { int unit, kind, tex; } t[12]; } Bind;
static Prog **progs;
static u32 stamp;
static int slotBase; // which light setup the shaders are for

enum { U_SHADOW = 12, U_ENV = 13, U_SPOT = 14 };
enum { K_TEX, K_SKID, K_TRACK, K_HEIGHT, K_NONE };

static Prog *prog_get(int id) {
    if (!progs) progs = xalloc(nProg * sizeof *progs);
    if (progs[id]) return progs[id];
    Prog *p = progs[id] = xalloc(sizeof *p);
    char *vs = blob_load(progSrc[id].vs), *fs = blob_load(progSrc[id].fs), what[24];
    // shadows are kept as plain depth here instead of being packed into colours
    const char *from = "unpackRGBAToDepth( texture2D( depths, uv ) )";
    char *at = strstr(fs, from);
    if (at) { char to[64]; memset(to, ' ', sizeof to); memcpy(to, "texture2D( depths, uv ).r", 25); memcpy(at, to, strlen(from)); }
    sprintf(what, "%d", id);
    p->gl = program_make(vs, fs, what);
    free(vs); free(fs);
    glUseProgram(p->gl);
#define L(n) glGetUniformLocation(p->gl, n)
    p->model = L("modelMatrix"); p->modelView = L("modelViewMatrix"); p->normal = L("normalMatrix"); p->receive = L("receiveShadow"); p->diffuse = L("diffuse"); p->opacity = L("opacity"); p->emissive = L("emissive");
    p->proj = L("projectionMatrix"); p->view = L("viewMatrix"); p->camPos = L("cameraPosition"); p->ortho = L("isOrthographic"); p->fogCol = L("fogColor"); p->fogD = L("fogDensity"); p->envI = L("envMapIntensity");
    p->uTime = L("uTime"); p->time = L("time"); p->uCarPos = L("uCarPos"); p->uFocus = L("uFocus"); p->uSee = L("uSee"); p->uLod = L("uLod");
    p->dDir = L("directionalLights[0].direction"); p->dCol = L("directionalLights[0].color"); p->dMat = L("directionalShadowMatrix[0]");
    static const char *SH[] = { "shadowIntensity", "shadowBias", "shadowNormalBias", "shadowRadius", "shadowMapSize" }, *SL[] = { "position", "direction", "color", "distance", "decay", "coneCos", "penumbraCos" };
    char b[64];
    for (int i = 0; i < 5; i++) { sprintf(b, "directionalLightShadows[0].%s", SH[i]); p->dShadow[i] = L(b); sprintf(b, "spotLightShadows[0].%s", SH[i]); p->sShadow[i] = L(b); }
    p->pPos = L("pointLights[0].position"); p->pCol = L("pointLights[0].color"); p->pDist = L("pointLights[0].distance"); p->pDecay = L("pointLights[0].decay");
    p->sMat = L("spotLightMatrix[0]");
    for (int k = 0; k < 8; k++) for (int i = 0; i < 7; i++) { sprintf(b, "spotLights[%d].%s", k, SL[i]); p->sl[k][i] = L(b); }
    glUniform1i(L("directionalShadowMap[0]"), U_SHADOW); glUniform1i(L("spotShadowMap[0]"), U_SPOT); glUniform1i(L("envMap"), U_ENV);
#undef L
    return p;
}
static void uni_set(GLint loc, const Uni *u) {
    switch (u->type) {
    case 0x1406: glUniform1fv(loc, u->size, u->d); break;
    case 0x8B50: glUniform2fv(loc, u->size, u->d); break;
    case 0x8B51: glUniform3fv(loc, u->size, u->d); break;
    case 0x8B52: glUniform4fv(loc, u->size, u->d); break;
    case 0x8B5B: glUniformMatrix3fv(loc, u->size, 0, u->d); break;
    case 0x8B5C: glUniformMatrix4fv(loc, u->size, 0, u->d); break;
    default: glUniform1i(loc, (int)u->d[0]);
    }
}
static int any_prog(const Material *m) { for (int i = 0; i < 10; i++) if (m->prog[i] >= 0) return i; return -1; }
static Bind *bind_get(Material *m, int slot) {
    if (m->bind[slot]) return m->bind[slot];
    int s = slot;
    // a shader this material was never seen with: take the closest light setup
    if (m->prog[s] < 0) { static const int ALT[] = { 2, 1, 3, 4, 6, 5, 7 }; for (int i = 0; i < 7 && m->prog[s] < 0; i++) if (slot < 8 && m->prog[slot ^ ALT[i]] >= 0) s = slot ^ ALT[i]; if (m->prog[s] < 0) s = any_prog(m); if (s < 0) die("Material without a shader: %s", m->type); logf_("material %d (%s): no shader for setup %d, using %d", (int)(m - mats), m->type, slot, s); }
    Bind *b = m->bind[slot] = xalloc(sizeof *b);
    b->p = prog_get(m->prog[s]);
    glUseProgram(b->p->gl);
    for (int i = 0; i < m->nUni; i++) {
        if (!strcmp(m->uni[i].name, "envMapIntensity")) continue;
        GLint loc = glGetUniformLocation(b->p->gl, m->uni[i].name);
        if (loc < 0) continue;
        if (b->n == COUNT(b->u)) die("Too many uniforms");
        b->u[b->n].loc = loc; b->u[b->n++].u = &m->uni[i];
    }
    for (int i = 0; i < m->nSamp; i++) {
        GLint loc = glGetUniformLocation(b->p->gl, m->samp[i].name);
        if (loc < 0) continue;
        int k = 0;
        while (k < b->p->nSamp && strcmp(b->p->samp[k], m->samp[i].name)) k++;
        if (k == b->p->nSamp) { if (k >= 12) die("Too many textures in one shader"); strcpy(b->p->samp[b->p->nSamp++], m->samp[i].name); glUniform1i(loc, k); }
        const char *nm = m->samp[i].name;
        b->t[b->nt].unit = k; b->t[b->nt].tex = m->samp[i].tex;
        b->t[b->nt++].kind = m->samp[i].tex >= 0 ? K_TEX : !strcmp(nm, "tSkid") ? K_SKID : !strcmp(nm, "tTrack") ? K_TRACK : !strcmp(nm, "tHeight") ? K_HEIGHT : K_NONE;
        if (m->samp[i].tex >= 0) tex_gl(m->samp[i].tex);
    }
    return b;
}
static Uni *mat_uni(int mat, const char *n) { Material *m = &mats[mat]; for (int i = 0; i < m->nUni; i++) if (!strcmp(m->uni[i].name, n)) return &m->uni[i]; return 0; }

// ── instances of node trees
static Inst inst_new(Tree *t) {
    Inst s = { t, xalloc(t->n * sizeof(NodeRT)) };
    for (int i = 0; i < t->n; i++) { s.n[i].loc = t->nodes[i].local; s.n[i].on = 1; s.n[i].emi = s.n[i].opa = -1; }
    return s;
}
static void inst_update(Inst *s) {
    for (int i = 0; i < s->t->n; i++) {
        Node *d = &s->t->nodes[i];
        NodeRT *n = &s->n[i];
        if (d->parent >= 0) { NodeRT *p = &s->n[d->parent]; n->vis = n->on && p->vis; if (!n->vis) continue; n->wld = m4_mul(&p->wld, &n->loc); }
        else { n->vis = n->on; if (!n->vis) continue; n->wld = n->loc; }
        if (d->geo < 0) continue;
        const float *q = d->sph[3] >= 0 ? d->sph : geos[d->geo].sph;
        n->c = m4_pt(&n->wld, v3(q[0], q[1], q[2]));
        n->r = q[3] * m4_maxscale(&n->wld);
        const float *m = n->wld.m;
        n->flip = m[0] * (m[5] * m[10] - m[6] * m[9]) - m[4] * (m[1] * m[10] - m[2] * m[9]) + m[8] * (m[1] * m[6] - m[2] * m[5]) < 0;
    }
}
static int tag_find(Tree *t, const char *tag) { for (int i = 0; i < t->n; i++) if (!strcmp(t->nodes[i].tag, tag)) return i; return -1; }

// ── cameras and per-frame values
typedef struct { V3 pos, right, up, back; double fov, aspect, near_, far_, offX, offY; M4 view, proj, vp; Frustum f; } Camera;
static Camera cam = { { 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, 50, 1.777, 0.12, 4000 };
static void cam_look(Camera *c, V3 at) { c->back = vnorm(vsub(c->pos, at)); c->right = vnorm(vcross(v3(0, 1, 0), c->back)); c->up = vcross(c->back, c->right); }
static void cam_update(Camera *c) {
    double t = c->near_ * tan(c->fov * PI / 360), w = t * c->aspect;
    // offX, offY: the picture shifted sideways, in parts of its size
    c->proj = m4_frustum(-w + 2 * w * c->offX, w + 2 * w * c->offX, -t - 2 * t * c->offY, t - 2 * t * c->offY, c->near_, c->far_);
    c->view = m4_view(c->pos, c->right, c->up, c->back);
    c->vp = m4_mul(&c->proj, &c->view);
    c->f = frustum_of(&c->vp);
}
static struct { double time, see, lodX, lodY; V3 carPos, focus; } G;
static struct { V3 dir, col, target, pos; double rad; M4 view, vp, mat; Frustum f; GLuint tex, fbo; int size; } sun;
typedef struct { V3 pos, dir, col; double dist, decay, cone, pen; } Spot;
static Spot spots[8]; static int nSpot;
static struct { V3 pos; double i; } flash;
static struct { bool on; GLuint tex, fbo; M4 vp, mat; } spotSh;
static GLuint skidTex, skidFbo, trackTex, heightTex, envTex;
static struct { V3 fogCol; double fogD, envI; } env;

static void frame_uniforms(Prog *p, const Camera *c) {
    V3 d = m4_dir(&c->view, sun.dir), q;
    glUniformMatrix4fv(p->proj, 1, 0, c->proj.m); glUniformMatrix4fv(p->view, 1, 0, c->view.m); glUniform3f(p->camPos, c->pos.x, c->pos.y, c->pos.z); glUniform1i(p->ortho, 0);
    glUniform3f(p->fogCol, env.fogCol.x, env.fogCol.y, env.fogCol.z); glUniform1f(p->fogD, (float)env.fogD); glUniform1f(p->envI, (float)env.envI);
    glUniform1f(p->uTime, (float)G.time); glUniform1f(p->time, (float)G.time); glUniform3f(p->uCarPos, G.carPos.x, G.carPos.y, G.carPos.z); glUniform3f(p->uFocus, G.focus.x, G.focus.y, G.focus.z); glUniform1f(p->uSee, (float)G.see); glUniform2f(p->uLod, (float)G.lodX, (float)G.lodY);
    if (p->dDir >= 0) {
        glUniform3f(p->dDir, d.x, d.y, d.z); glUniform3f(p->dCol, sun.col.x, sun.col.y, sun.col.z);
        glUniformMatrix4fv(p->dMat, 1, 0, sun.mat.m);
        glUniform1f(p->dShadow[0], 1); glUniform1f(p->dShadow[1], -0.0004f); glUniform1f(p->dShadow[2], 0.045f); glUniform1f(p->dShadow[3], 1); glUniform2f(p->dShadow[4], (float)sun.size, (float)sun.size);
    }
    if (p->pPos >= 0) { q = m4_pt(&c->view, flash.pos); glUniform3f(p->pPos, q.x, q.y, q.z); glUniform3f(p->pCol, (float)flash.i, (float)(flash.i * srgb2lin(0x9a / 255.f)), (float)(flash.i * srgb2lin(0x40 / 255.f))); glUniform1f(p->pDist, 34); glUniform1f(p->pDecay, 1.7f); }
    if (p->sl[0][0] >= 0) for (int k = 0; k < 8 && p->sl[k][0] >= 0; k++) {
        static const Spot NONE = { { 0 }, { 0, 1, 0 }, { 0 }, 1, 1, 0.9, 0.95 };
        const Spot *s = k < nSpot ? &spots[k] : &NONE;
        GLint *l = p->sl[k];
        q = m4_pt(&c->view, s->pos); glUniform3f(l[0], q.x, q.y, q.z); q = m4_dir(&c->view, s->dir); glUniform3f(l[1], q.x, q.y, q.z); glUniform3f(l[2], s->col.x, s->col.y, s->col.z);
        glUniform1f(l[3], (float)s->dist); glUniform1f(l[4], (float)s->decay); glUniform1f(l[5], (float)s->cone); glUniform1f(l[6], (float)s->pen);
    }
    if (p->sMat >= 0) { glUniformMatrix4fv(p->sMat, 1, 0, spotSh.mat.m); glUniform1f(p->sShadow[0], 1); glUniform1f(p->sShadow[1], -0.0003f); glUniform1f(p->sShadow[2], 0.02f); glUniform1f(p->sShadow[3], 1); glUniform2f(p->sShadow[4], 2048, 2048); }
}

// ── drawing
typedef struct { Inst *s; int node; float z; int order; } Item;
static Item items[6000]; static int nItem;
static struct { int tris, draws; } stat;
// how long the chip takes over each part, only while testing
static bool gpuOn;
static void gpu_mark(int part); // -1: end of the picture
static struct { GLuint vao; int cull, depthW, depthT, blend; float pf, pu; } st;
static void st_reset(void) { memset(&st, -1, sizeof st); st.pf = st.pu = 1e9f; }
static void set_cull(int side, bool flip) { // 0 front faces, 1 back faces, 2 both
    int k = side == 2 ? 2 : side ^ (flip ? 1 : 0);
    if (k == st.cull) return;
    st.cull = k;
    if (k == 2) glDisable(GL_CULL_FACE); else { glEnable(GL_CULL_FACE); glCullFace(k ? GL_FRONT : GL_BACK); }
}
static void set_state(const Material *m) {
    if (st.depthW != m->depthWrite) glDepthMask((GLboolean)(st.depthW = m->depthWrite));
    if (st.depthT != m->depthTest) { if ((st.depthT = m->depthTest) != 0) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST); }
    if (st.blend != m->blend) {
        st.blend = m->blend;
        if (!m->blend) glDisable(GL_BLEND);
        else {
            glEnable(GL_BLEND);
            if (m->blend == 1) glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            else if (m->blend == 2) glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE);
            else glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        }
    }
    if (st.pf != m->poF || st.pu != m->poU) { st.pf = m->poF; st.pu = m->poU; if (st.pf || st.pu) { glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(st.pf, st.pu); } else glDisable(GL_POLYGON_OFFSET_FILL); }
}
static void bind_tex(int unit, GLenum kind, GLuint t) {
    static GLuint now[16];
    if (!t && !kind) { memset(now, 0xff, sizeof now); return; }
    if (now[unit] == t) return;
    now[unit] = t;
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(kind, t);
}
static Prog *use_material(int mat, int slot, const Camera *c) {
    Material *m = &mats[mat];
    Bind *b = bind_get(m, slot);
    Prog *p = b->p;
    static Prog *cur;
    static u32 curStamp;
    if (cur != p || curStamp != stamp) { glUseProgram(p->gl); cur = p; curStamp = stamp; }
    if (p->stamp != stamp) { p->stamp = stamp; p->last = 0; frame_uniforms(p, c); }
    if (p->last != m) { p->last = m; for (int i = 0; i < b->n; i++) uni_set(b->u[i].loc, b->u[i].u); }
    for (int i = 0; i < b->nt; i++) {
        int k = b->t[i].kind, t = b->t[i].tex;
        if (k == K_TEX) { if (!texs[t].gl) { tex_gl(t); bind_tex(0, 0, 0); } texGen[t] = MAXV(texGen[t], loadGen); bind_tex(b->t[i].unit, texs[t].layers ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D, texs[t].gl); }
        else if (k != K_NONE) bind_tex(b->t[i].unit, GL_TEXTURE_2D, k == K_SKID ? skidTex : k == K_TRACK ? trackTex : heightTex);
    }
    set_state(m);
    return p;
}
static void bind_vao(GLuint v) { if (st.vao != v) glBindVertexArray(st.vao = v); }
static int drawBase; // first copy to draw
// ── crowds: things that stand still and come in many copies (trees, fences, people).
// Every picture only the copies in view are sent, and copies of the same thing
// from all over the map are drawn in one go. The picture stays exactly the same
enum { SHADOW, VIEW };
typedef struct { NodeRT *n; const Node *d; int kind; const float *mat, *col; float *ball; } Herd; // one node's copies; ball: centre and radius
typedef struct { Inst *s; int node, nHerd, herd[80], base[2], n[2]; float z; GLuint vao; } Crowd;
static Herd herds[1200]; static int nHerd;
static Crowd crowds[300]; static int nCrowd;
static GLuint crowdVbo[2]; static float *crowdM, *crowdC; static int crowdCap, crowdN;
static bool crowdAll; // no picking, while warming up
static int curPass;
static void crowd_clear(void) {
    for (int i = 0; i < nHerd; i++) { free((void *)herds[i].mat); free((void *)herds[i].col); free(herds[i].ball); }
    for (int i = 0; i < nCrowd; i++) if (crowds[i].vao) glDeleteVertexArrays(1, &crowds[i].vao);
    nHerd = nCrowd = crowdCap = 0;
    free(crowdM); free(crowdC);
    crowdM = crowdC = 0;
}
static void crowd_add(Inst *s, int skip) {
    if (!glDrawElementsInstancedBaseInstance) return;
    for (int i = 0; i < s->t->n; i++) {
        Node *d = &s->t->nodes[i];
        NodeRT *n = &s->n[i];
        d->grp = 0;
        if (d->geo < 0 || d->inst < 2 || i == skip || mats[d->mat].transparent || !geos[d->geo].ixCount[0] || nHerd == COUNT(herds)) continue;
        int g = 0;
        for (; g < nCrowd; g++) {
            Crowd *c = &crowds[g];
            Node *q = &c->s->t->nodes[c->node];
            if (q->geo == d->geo && q->mat == d->mat && q->flags == d->flags && q->order == d->order && (q->colBlob >= 0) == (d->colBlob >= 0) && c->nHerd < COUNT(c->herd) && !memcmp(&c->s->n[c->node].wld, &n->wld, 64)) break;
        }
        if (g == nCrowd) { if (g == COUNT(crowds)) continue; Crowd c = { s, i }; crowds[nCrowd++] = c; }
        const char *t = d->parent >= 0 ? s->t->nodes[d->parent].tag : "";
        Herd h = { n, d, !strcmp(t, "near") ? 1 : !strcmp(t, "far") ? 2 : 0, blob_load(d->instBlob), d->colBlob >= 0 ? blob_load(d->colBlob) : 0, xalloc(d->inst * 16) };
        const float *b = geos[d->geo].sph;
        for (int k = 0; k < d->inst; k++) {
            M4 w = m4_mul(&n->wld, (const M4 *)(h.mat + k * 16));
            V3 c = m4_pt(&w, v3(b[0], b[1], b[2]));
            float *o = h.ball + k * 4;
            // a little room for leaves moving in the wind
            o[0] = c.x; o[1] = c.y; o[2] = c.z; o[3] = b[3] * m4_maxscale(&w) + 0.5f;
        }
        crowds[g].herd[crowds[g].nHerd++] = nHerd;
        herds[nHerd++] = h;
        crowdCap += d->inst * 2;
        d->grp = g + 1;
    }
}
static int crowd_pick(Crowd *c, int pass, const Frustum *f, V3 eye) {
    int from = crowdN;
    Inst *s = c->s;
    Node *d0 = &s->t->nodes[c->node];
    float z = 1e18f;
    float in_ = (float)((G.lodX + G.lodY) * (G.lodX + G.lodY)), out = (float)((G.lodX - G.lodY) * (G.lodX - G.lodY));
    bool pick = Q->lite && !crowdAll;
    if (pass == SHADOW && (!(d0->flags & 1) || (Q->lite && (d0->flags & 8)))) return 0;
    for (int i = 0; i < c->nHerd; i++) {
        Herd *h = &herds[c->herd[i]];
        if (!h->n->vis || (h->n->only && pass == VIEW)) continue;
        if (!crowdAll && !in_frustum(f, h->n->c, h->n->r + 0.5f)) continue;
        int n = h->d->far[Q->far];
        for (int k = 0; k < n; k++) {
            const float *b = h->ball + k * 4, *m = h->mat + k * 16;
            if (pick && pass == VIEW && h->kind) {
                float dx = m[12] - cam.pos.x, dz = m[14] - cam.pos.z, q = dx * dx + dz * dz;
                if (h->kind == 1 ? q >= in_ : q <= out && m[12] > 0 && m[14] > 0 && m[12] < 200 && m[14] < 200) continue;
            }
            if (!crowdAll && !in_frustum(f, v3(b[0], b[1], b[2]), b[3])) continue;
            memcpy(crowdM + crowdN * 16, m, 64);
            if (h->col) memcpy(crowdC + crowdN * 3, h->col + k * 3, 12);
            crowdN++;
            float dx = b[0] - eye.x, dy = b[1] - eye.y, dz = b[2] - eye.z, q = dx * dx + dy * dy + dz * dz;
            if (q < z) z = q;
        }
    }
    c->base[pass] = from; c->n[pass] = crowdN - from; c->z = z;
    return c->n[pass];
}
static void crowds_pick(void) {
    if (!nCrowd) return;
    if (!crowdM) {
        crowdM = xalloc(crowdCap * 64); crowdC = xalloc(crowdCap * 12);
        if (!crowdVbo[0]) glGenBuffers(2, crowdVbo);
        for (int i = 0; i < nCrowd; i++) { Node *d = &crowds[i].s->t->nodes[crowds[i].node]; crowds[i].vao = geo_vao(d->geo, crowdVbo[0], d->colBlob >= 0 ? crowdVbo[1] : 0); }
        glBindVertexArray(0); st.vao = 0;
    }
    crowdN = 0;
    for (int g = 0; g < nCrowd; g++) { crowds[g].n[SHADOW] = crowds[g].n[VIEW] = 0; crowd_pick(&crowds[g], SHADOW, &sun.f, sun.pos); crowd_pick(&crowds[g], VIEW, &cam.f, cam.pos); }
    for (int k = 0; k < 2; k++) { int b = k ? 12 : 64; glBindBuffer(GL_ARRAY_BUFFER, crowdVbo[k]); glBufferData(GL_ARRAY_BUFFER, crowdCap * b, 0, GL_STREAM_DRAW); if (crowdN) glBufferSubData(GL_ARRAY_BUFFER, 0, crowdN * b, k ? crowdC : crowdM); }
}
static void crowds_collect(int pass) {
    curPass = pass;
    for (int g = 0; g < nCrowd; g++) if (crowds[g].n[pass] && nItem < COUNT(items)) { Node *d = &crowds[g].s->t->nodes[crowds[g].node]; Item it = { crowds[g].s, crowds[g].node, crowds[g].z, (int)d->order }; items[nItem++] = it; }
}
static int node_count(const Node *d) { return d->grp ? crowds[d->grp - 1].n[curPass] : d->inst ? d->far[Q->far] : 0; }
static GLuint node_vao(Node *d) {
    drawBase = 0;
    if (d->grp) { drawBase = crowds[d->grp - 1].base[curPass]; return crowds[d->grp - 1].vao; }
    if (d->vao) return d->vao;
    if (d->inst) { if (!d->instVbo) d->instVbo = vbo_of(d->instBlob); if (d->colBlob >= 0 && !d->colVbo) d->colVbo = vbo_of(d->colBlob); }
    st.vao = 0;
    return d->vao = geo_vao(d->geo, d->instVbo, d->colVbo);
}
static void draw_geo(int geo, int lite, int count) {
    Geo *g = &geos[geo];
    int k = lite && g->ixCount[1], n = g->ixCount[k];
    if (n) {
        GLuint ib = geo_index(geo, k);
        glBindVertexArray(st.vao);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
        if (count && drawBase) glDrawElementsInstancedBaseInstance(GL_TRIANGLES, n, g->ixType[k], 0, count, drawBase); else if (count) glDrawElementsInstanced(GL_TRIANGLES, n, g->ixType[k], 0, count); else glDrawElements(GL_TRIANGLES, n, g->ixType[k], 0);
    } else { n = g->at[0].count; if (count) glDrawArraysInstanced(GL_TRIANGLES, 0, n, count); else glDrawArrays(GL_TRIANGLES, 0, n); }
    stat.draws++; stat.tris += n / 3 * MAXV(1, count);
}
static void evict_old(void) {
    int n = 0;
    for (int i = 0; i < nTex; i++) if (texs[i].gl && texGen[i] < loadGen) { glDeleteTextures(1, &texs[i].gl); texs[i].gl = 0; n++; }
    for (int i = 0; i < pak.nBlob; i++) if (blobVbo[i] && blobGen[i] < loadGen) { glDeleteBuffers(1, &blobVbo[i]); blobVbo[i] = 0; n++; }
    for (int i = 0; i < nGeo; i++) for (int k = 0; k < 2; k++) if (geos[i].ibo[k] && geoGen[i] < loadGen) { glDeleteBuffers(1, &geos[i].ibo[k]); geos[i].ibo[k] = 0; n++; }
    bind_tex(0, 0, 0);
    logf_("freed %d pieces of the previous track", n);
}
// builds everything a model needs now, and keeps it
static void inst_keep(Inst *s) { keepAll = 1; for (int i = 0; i < s->t->n; i++) if (s->t->nodes[i].geo >= 0) { node_vao(&s->t->nodes[i]); geo_index(s->t->nodes[i].geo, 0); geo_index(s->t->nodes[i].geo, 1); } keepAll = 0; st.vao = 0; }
static void object_uniforms(Prog *p, const M4 *w, const Camera *c, bool receive) {
    float nm[9];
    M4 mv = m4_mul(&c->view, w);
    if (p->model >= 0) glUniformMatrix4fv(p->model, 1, 0, w->m);
    if (p->modelView >= 0) glUniformMatrix4fv(p->modelView, 1, 0, mv.m);
    if (p->normal >= 0) { m4_normal(&mv, nm); glUniformMatrix3fv(p->normal, 1, 0, nm); }
    if (p->receive >= 0) glUniform1i(p->receive, receive);
}
static void draw_item(const Item *it, const Camera *c) {
    Node *d = &it->s->t->nodes[it->node];
    NodeRT *n = &it->s->n[it->node];
    Material *m = &mats[d->mat];
    int count = node_count(d);
    if (d->inst && !count) return;
    GLuint v = node_vao(d);
    Prog *p = use_material(d->mat, slotBase, c);
    object_uniforms(p, &n->wld, c, (d->flags & 2) != 0);
    if (n->emi >= 0) { glUniform3f(p->emissive, m->emissive[0] * n->emi, m->emissive[1] * n->emi, m->emissive[2] * n->emi); p->last = 0; }
    if (n->opa >= 0) { glUniform1f(p->opacity, n->opa); p->last = 0; }
    if (n->hasCol) { glUniform3f(p->diffuse, n->col[0], n->col[1], n->col[2]); p->last = 0; }
    bind_vao(v);
    if (m->transparent && m->side == 2 && !m->onePass) { set_cull(1, n->flip); draw_geo(d->geo, Q->lite, count); }
    set_cull(m->transparent && m->side == 2 && !m->onePass ? 0 : m->side, n->flip);
    draw_geo(d->geo, Q->lite, count);
}
static int item_cmp(const void *a, const void *b) {
    const Item *x = a, *y = b;
    if (x->order != y->order) return x->order - y->order;
    const Node *p = &x->s->t->nodes[x->node], *q = &y->s->t->nodes[y->node];
    if (mats[p->mat].transparent) return x->z > y->z ? -1 : x->z < y->z;
    int i = mats[p->mat].prog[slotBase], j = mats[q->mat].prog[slotBase];
    if (i != j) return i - j;
    if (p->mat != q->mat) return p->mat - q->mat;
    return x->z < y->z ? -1 : x->z > y->z;
}
static void collect(Inst *s, const Frustum *f, V3 eye, bool shadow) {
    for (int i = 0; i < s->t->n; i++) {
        Node *d = &s->t->nodes[i];
        NodeRT *n = &s->n[i];
        if (d->geo < 0 || d->grp || !n->vis || (n->only && !shadow)) continue;
        if (shadow && (!(d->flags & 1) || (Q->lite && (d->flags & 8)))) continue;
        if ((d->flags & 4) && !in_frustum(f, n->c, n->r)) continue;
        if (nItem == COUNT(items)) return;
        V3 k = vsub(n->c, eye);
        Item it = { s, i, (float)vdot(k, k), (mats[d->mat].transparent ? 1000 : 0) + (int)d->order };
        items[nItem++] = it;
    }
}

// ── shadow maps
static GLuint depthGl[4];
static struct { GLint vp, model, alpha; } depthL[4];
static void depth_programs(void) {
    static const char *VS = "#version 330 core\n%s%sin vec3 position; in vec2 uv; in mat4 instanceMatrix; uniform mat4 uVP, uModel; out vec2 vUv;\nvoid main(){ vUv = uv; vec4 p = vec4(position,1.);\n#ifdef INST\np = instanceMatrix*p;\n#endif\ngl_Position = uVP*(uModel*p); }";
    static const char *FS[] = { "#version 330 core\nvoid main(){}", "#version 330 core\nin vec2 vUv; uniform sampler2D map; uniform float uAlpha; void main(){ if (texture(map, vUv).a < uAlpha) discard; }" };
    for (int i = 0; i < 4; i++) {
        char b[1024];
        sprintf(b, VS, i & 2 ? "#define INST\n" : "", "");
        depthGl[i] = program_make(b, FS[i & 1], "depth");
        glUseProgram(depthGl[i]);
        depthL[i].vp = glGetUniformLocation(depthGl[i], "uVP"); depthL[i].model = glGetUniformLocation(depthGl[i], "uModel"); depthL[i].alpha = glGetUniformLocation(depthGl[i], "uAlpha");
        glUniform1i(glGetUniformLocation(depthGl[i], "map"), 0);
    }
}
static void shadow_target(GLuint *tex, GLuint *fbo, int size) {
    if (!*tex) { glGenTextures(1, tex); glGenFramebuffers(1, fbo); }
    glActiveTexture(GL_TEXTURE0 + 15);
    glBindTexture(GL_TEXTURE_2D, *tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, 0);
    tex_params(GL_TEXTURE_2D, false, false, false, false);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, *tex, 0);
    glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE);
}
static int shadow_cmp(const void *a, const void *b) {
    const Node *p = &((const Item *)a)->s->t->nodes[((const Item *)a)->node], *q = &((const Item *)b)->s->t->nodes[((const Item *)b)->node];
    int i = (mats[p->mat].alphaTest > 0) * 2 + (p->inst > 0), j = (mats[q->mat].alphaTest > 0) * 2 + (q->inst > 0);
    return i != j ? i - j : p->mat - q->mat;
}
static void draw_shadows(GLuint fbo, int size, const M4 *vp) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, size, size);
    st_reset();
    glDepthMask(1); glEnable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_POLYGON_OFFSET_FILL);
    glClear(GL_DEPTH_BUFFER_BIT);
    qsort(items, nItem, sizeof *items, shadow_cmp);
    int cur = -1;
    float al = -1;
    for (int i = 0; i < 4; i++) { glUseProgram(depthGl[i]); glUniformMatrix4fv(depthL[i].vp, 1, 0, vp->m); }
    for (int i = 0; i < nItem; i++) {
        Node *d = &items[i].s->t->nodes[items[i].node];
        NodeRT *n = &items[i].s->n[items[i].node];
        Material *m = &mats[d->mat];
        int cut = m->alphaTest > 0 && m->map >= 0, k = cut + (d->inst ? 2 : 0), count = node_count(d);
        if (d->inst && !count) continue;
        GLuint v = node_vao(d);
        if (k != cur) { glUseProgram(depthGl[cur = k]); al = -1; }
        if (cut) { bind_tex(0, GL_TEXTURE_2D, tex_gl(m->map)); if (al != m->alphaTest) glUniform1f(depthL[k].alpha, al = m->alphaTest); }
        glUniformMatrix4fv(depthL[k].model, 1, 0, n->wld.m);
        set_cull(m->shadowSide, n->flip);
        bind_vao(v);
        draw_geo(d->geo, Q->lite, count);
    }
}
static const M4 BIAS = { { 0.5f, 0, 0, 0, 0, 0.5f, 0, 0, 0, 0, 0.5f, 0, 0.5f, 0.5f, 0.5f, 1 } };
static void aim_sun(V3 target, double rad) {
    int size = Q->shadow;
    if (sun.size != size) { shadow_target(&sun.tex, &sun.fbo, size); sun.size = size; }
    double tex = rad * 2 / size;
    V3 right = vnorm(vcross(v3(0, 1, 0), sun.dir)), up = vcross(sun.dir, right);
    double a = floor(vdot(target, right) / tex + 0.5) * tex, b = floor(vdot(target, up) / tex + 0.5) * tex;
    V3 p = vadd(vadd(vmul(right, a), vmul(up, b)), vmul(sun.dir, vdot(target, sun.dir)));
    sun.target = p; sun.pos = vadd(p, vmul(sun.dir, 200));
    sun.view = m4_view(sun.pos, right, up, sun.dir);
    M4 o = m4_ortho(rad, 1, 420);
    sun.vp = m4_mul(&o, &sun.view);
    sun.mat = m4_mul(&BIAS, &sun.vp);
    sun.f = frustum_of(&sun.vp);
    sun.rad = rad;
}

// ── drawing targets and post-processing
typedef struct { GLuint fbo, tex, rb, rbz; int w, h; } Target;
static Target mainT, msT, aoT[2], mips[6]; static int nMip;
static GLuint mainDepth, fsVao;
static int postMat[5]; // ao, aoblur, down, up, final
static void target_free(Target *t) { if (t->fbo) glDeleteFramebuffers(1, &t->fbo); if (t->tex) glDeleteTextures(1, &t->tex); if (t->rb) glDeleteRenderbuffers(1, &t->rb); if (t->rbz) glDeleteRenderbuffers(1, &t->rbz); memset(t, 0, sizeof *t); }
static void target_make(Target *t, int w, int h, bool linear) {
    t->w = MAXV(2, w); t->h = MAXV(2, h);
    glGenTextures(1, &t->tex); glGenFramebuffers(1, &t->fbo);
    glActiveTexture(GL_TEXTURE0 + 15);
    glBindTexture(GL_TEXTURE_2D, t->tex);
    // half the memory traffic for Very low, which matters most on built-in graphics
    glTexImage2D(GL_TEXTURE_2D, 0, Q->lite && !getenv("SKID_FAT") ? 0x8C3A /* R11F_G11F_B10F */ : GL_RGBA16F, t->w, t->h, 0, GL_RGBA, GL_HALF_FLOAT, 0);
    tex_params(GL_TEXTURE_2D, false, false, linear, false);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->tex, 0);
}
static struct { int i, n, late, skip; double good, wait, sinceUp; } steady = { 0, 0, 0, 0, 0, 4, 1e9 };
static const double STEPS[] = { 1, 0.9, 0.8, 0.72 };
static void targets_make(void) {
    target_free(&mainT); target_free(&msT); target_free(&aoT[0]); target_free(&aoT[1]);
    for (int i = 0; i < 6; i++) target_free(&mips[i]);
    if (mainDepth) glDeleteTextures(1, &mainDepth);
    double s = Q->scale, cap = sqrt((qIdx == COUNT(QUALITY) - 1 ? 8.8e6 : 4.4e6) / (winW * winH * s * s));
    s *= MINV(1, cap);
    if (Q->lite) s *= STEPS[steady.i];
    int w = MAXV(2, (int)(winW * s + 0.5)), h = MAXV(2, (int)(winH * s + 0.5));
    target_make(&mainT, w, h, true);
    glGenTextures(1, &mainDepth);
    glActiveTexture(GL_TEXTURE0 + 15);
    glBindTexture(GL_TEXTURE_2D, mainDepth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, 0);
    tex_params(GL_TEXTURE_2D, false, false, false, false);
    glBindTexture(GL_TEXTURE_2D, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, mainDepth, 0);
    if (Q->msaa) {
        msT.w = w; msT.h = h;
        glGenFramebuffers(1, &msT.fbo); glGenRenderbuffers(1, &msT.rb); glGenRenderbuffers(1, &msT.rbz);
        glBindRenderbuffer(GL_RENDERBUFFER, msT.rb); glRenderbufferStorageMultisample(GL_RENDERBUFFER, Q->msaa, GL_RGBA16F, w, h);
        glBindRenderbuffer(GL_RENDERBUFFER, msT.rbz); glRenderbufferStorageMultisample(GL_RENDERBUFFER, Q->msaa, GL_DEPTH_COMPONENT24, w, h);
        glBindFramebuffer(GL_FRAMEBUFFER, msT.fbo);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msT.rb); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msT.rbz);
    }
    if (Q->ao) { target_make(&aoT[0], w >> 1, h >> 1, false); target_make(&aoT[1], w >> 1, h >> 1, true); }
    nMip = Q->lite ? 4 : 6;
    for (int i = 0; i < nMip; i++) target_make(&mips[i], w >> (i + 1), h >> (i + 1), true);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    bind_tex(0, 0, 0);
}
static void steady_set(int i) { steady.i = i; steady.n = steady.late = 0; steady.good = 0; steady.skip = 8; targets_make(); }
static bool steadyLock;
static void steady_tick(double dt) {
    if (steadyLock || !Q->lite || dt > 0.25) return;
    steady.sinceUp += dt;
    if (steady.skip > 0) { steady.skip--; return; }
    steady.n++;
    if (dt > 0.0215) steady.late++;
    if (steady.n < 40) return;
    double late = (double)steady.late / steady.n;
    steady.good = late < 0.04 ? steady.good + steady.n / 60.0 : 0;
    steady.n = steady.late = 0;
    if (late > 0.12 && steady.i < COUNT(STEPS) - 1) { if (steady.sinceUp < 6) steady.wait = MINV(60, steady.wait * 2); steady_set(steady.i + 1); }
    else if (steady.good > steady.wait && steady.i > 0) { steady.sinceUp = 0; steady_set(steady.i - 1); }
}
static struct { double expo, blur; } final = { 1, 0 };
static GLuint post_begin(int k, GLuint fbo, int w, int h) {
    Material *m = &mats[postMat[k]];
    int s = any_prog(m);
    Bind *b = bind_get(m, s);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, w, h);
    glUseProgram(b->p->gl);
    for (int i = 0; i < b->n; i++) uni_set(b->u[i].loc, b->u[i].u);
    return b->p->gl;
}
static void post_tex(int k, const char *name, GLuint t) { Bind *b = bind_get(&mats[postMat[k]], any_prog(&mats[postMat[k]])); for (int i = 0; i < b->p->nSamp; i++) if (!strcmp(b->p->samp[i], name)) bind_tex(i, GL_TEXTURE_2D, t); }
#define PU(p, n) glGetUniformLocation(p, n)
static void draw_fs(void) { glBindVertexArray(fsVao); glDrawArrays(GL_TRIANGLES, 0, 3); st.vao = 0; }
static void draw_post(const Camera *c) {
    if (Q->msaa) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msT.fbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mainT.fbo);
        glBlitFramebuffer(0, 0, mainT.w, mainT.h, 0, 0, mainT.w, mainT.h, GL_COLOR_BUFFER_BIT | (Q->ao ? GL_DEPTH_BUFFER_BIT : 0), GL_NEAREST);
    }
    st_reset();
    glDisable(GL_DEPTH_TEST); glDepthMask(0); glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glDisable(GL_POLYGON_OFFSET_FILL);
    GLuint p;
    bool ao = Q->ao && postMat[0] >= 0;
    if (ao) {
        double t = tan(c->fov * PI / 360);
        p = post_begin(0, aoT[0].fbo, aoT[0].w, aoT[0].h);
        glUniform2f(PU(p, "nf"), (float)c->near_, (float)c->far_); glUniform2f(PU(p, "px"), 1.f / mainT.w, 1.f / mainT.h); glUniform4f(PU(p, "proj"), (float)(t * c->aspect), (float)t, 0, 0);
        post_tex(0, "tD", mainDepth); draw_fs();
        p = post_begin(1, aoT[1].fbo, aoT[1].w, aoT[1].h);
        glUniform2f(PU(p, "nf"), (float)c->near_, (float)c->far_); glUniform2f(PU(p, "px"), 2.f / mainT.w, 2.f / mainT.h);
        post_tex(1, "t", aoT[0].tex); draw_fs();
    }
    Target *src = &mainT;
    for (int i = 0; i < nMip; i++) {
        p = post_begin(2, mips[i].fbo, mips[i].w, mips[i].h);
        glUniform2f(PU(p, "px"), 1.f / src->w, 1.f / src->h); glUniform1f(PU(p, "first"), i == 0);
        post_tex(2, "t", src->tex); draw_fs();
        src = &mips[i];
    }
    glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE);
    for (int i = nMip - 1; i > 0; i--) {
        p = post_begin(3, mips[i - 1].fbo, mips[i - 1].w, mips[i - 1].h);
        glUniform2f(PU(p, "px"), 1.f / mips[i].w, 1.f / mips[i].h);
        post_tex(3, "t", mips[i].tex); draw_fs();
    }
    glDisable(GL_BLEND);
    p = post_begin(4, 0, winW, winH);
    glUniform1f(PU(p, "useAO"), ao); glUniform1f(PU(p, "blur"), Q->lite ? 0 : (float)final.blur); glUniform1f(PU(p, "expo"), (float)final.expo); glUniform1f(PU(p, "time"), (float)G.time); glUniform1f(PU(p, "dim"), 1); glUniform2f(PU(p, "res"), (float)mainT.w, (float)mainT.h);
    post_tex(4, "t", mainT.tex); post_tex(4, "tB", mips[0].tex); post_tex(4, "tA", ao ? aoT[1].tex : mips[0].tex);
    draw_fs();
}
static void begin_main(V3 clear) {
    glBindFramebuffer(GL_FRAMEBUFFER, Q->msaa ? msT.fbo : mainT.fbo);
    glViewport(0, 0, mainT.w, mainT.h);
    st_reset();
    glDepthMask(1);
    glClearColor(clear.x, clear.y, clear.z, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}
static void render_init(void) {
    glEnable(GL_MULTISAMPLE_);
    glDepthFunc(GL_LEQUAL);
    glVertexAttrib3f(3, 1, 1, 1); glVertexAttrib3f(8, 1, 1, 1);
    static const float TRI[] = { -1, -1, 0, 3, -1, 0, -1, 3, 0 };
    GLuint b;
    glGenVertexArrays(1, &fsVao); glGenBuffers(1, &b);
    glBindVertexArray(fsVao); glBindBuffer(GL_ARRAY_BUFFER, b);
    glBufferData(GL_ARRAY_BUFFER, sizeof TRI, TRI, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, 0, 0, 0);
    depth_programs();
    static const char *PN[] = { "post.ao", "post.aoblur", "post.down", "post.up", "post.final" };
    for (int i = 0; i < 5; i++) postMat[i] = mat_entry(PN[i], 0);
    // skid marks are painted once into one big picture of the map
    glGenTextures(1, &skidTex); glGenFramebuffers(1, &skidFbo);
    glBindTexture(GL_TEXTURE_2D, skidTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 4096, 4096, 0, GL_RED_, GL_UNSIGNED_BYTE, 0);
    tex_params(GL_TEXTURE_2D, false, false, true, false);
    glBindFramebuffer(GL_FRAMEBUFFER, skidFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, skidTex, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    bind_tex(0, 0, 0);
}
