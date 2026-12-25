// OpenGL: loading its functions, shaders, textures and buffers
#include <GL/gl.h>
typedef char GLchar;
typedef ptrdiff_t GLsizeiptr_, GLintptr_;
#define GLFUNCS(X) \
    X(GLuint, CreateShader, (GLenum)) X(void, ShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *)) X(void, CompileShader, (GLuint)) X(void, GetShaderiv, (GLuint, GLenum, GLint *)) \
    X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) X(GLuint, CreateProgram, (void)) X(void, AttachShader, (GLuint, GLuint)) X(void, LinkProgram, (GLuint)) X(void, GetProgramiv, (GLuint, GLenum, GLint *)) \
    X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) X(void, UseProgram, (GLuint)) X(void, DeleteShader, (GLuint)) X(void, DeleteProgram, (GLuint)) X(void, BindAttribLocation, (GLuint, GLuint, const GLchar *)) \
    X(GLint, GetUniformLocation, (GLuint, const GLchar *)) X(void, Uniform1i, (GLint, GLint)) X(void, Uniform1f, (GLint, GLfloat)) X(void, Uniform2f, (GLint, GLfloat, GLfloat)) X(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat)) X(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(void, Uniform1fv, (GLint, GLsizei, const GLfloat *)) X(void, Uniform2fv, (GLint, GLsizei, const GLfloat *)) X(void, Uniform3fv, (GLint, GLsizei, const GLfloat *)) X(void, Uniform4fv, (GLint, GLsizei, const GLfloat *)) \
    X(void, UniformMatrix3fv, (GLint, GLsizei, GLboolean, const GLfloat *)) X(void, UniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat *)) \
    X(void, GenBuffers, (GLsizei, GLuint *)) X(void, DeleteBuffers, (GLsizei, const GLuint *)) X(void, BindBuffer, (GLenum, GLuint)) X(void, BufferData, (GLenum, GLsizeiptr_, const void *, GLenum)) X(void, BufferSubData, (GLenum, GLintptr_, GLsizeiptr_, const void *)) \
    X(void, GenVertexArrays, (GLsizei, GLuint *)) X(void, DeleteVertexArrays, (GLsizei, const GLuint *)) X(void, BindVertexArray, (GLuint)) X(void, EnableVertexAttribArray, (GLuint)) X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) X(void, VertexAttribDivisor, (GLuint, GLuint)) X(void, VertexAttrib3f, (GLuint, GLfloat, GLfloat, GLfloat)) \
    X(void, DrawElementsInstanced, (GLenum, GLsizei, GLenum, const void *, GLsizei)) X(void, DrawArraysInstanced, (GLenum, GLint, GLsizei, GLsizei)) \
    X(void, ActiveTexture, (GLenum)) X(void, TexImage3D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) X(void, GenerateMipmap, (GLenum)) \
    X(void, GenFramebuffers, (GLsizei, GLuint *)) X(void, DeleteFramebuffers, (GLsizei, const GLuint *)) X(void, BindFramebuffer, (GLenum, GLuint)) X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) X(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) X(GLenum, CheckFramebufferStatus, (GLenum)) X(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) \
    X(void, GenRenderbuffers, (GLsizei, GLuint *)) X(void, DeleteRenderbuffers, (GLsizei, const GLuint *)) X(void, BindRenderbuffer, (GLenum, GLuint)) X(void, RenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei)) \
    X(void, BlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) X(void, GenQueries, (GLsizei, GLuint *)) X(void, BeginQuery, (GLenum, GLuint)) X(void, EndQuery, (GLenum)) X(void, GetQueryObjectiv, (GLuint, GLenum, GLint *)) X(void, GetQueryObjectui64v, (GLuint, GLenum, uint64_t *)) \
    X(void, GetProgramBinary, (GLuint, GLsizei, GLsizei *, GLenum *, void *)) X(void, ProgramBinary, (GLuint, GLenum, const void *, GLsizei)) X(void, ProgramParameteri, (GLuint, GLenum, GLint))
#define X(r, n, a) static r (APIENTRY *gl##n) a;
GLFUNCS(X)
#undef X
enum {
    GL_VERTEX_SHADER = 0x8B31, GL_FRAGMENT_SHADER = 0x8B30, GL_COMPILE_STATUS = 0x8B81, GL_LINK_STATUS = 0x8B82, GL_ARRAY_BUFFER = 0x8892, GL_ELEMENT_ARRAY_BUFFER = 0x8893, GL_STATIC_DRAW = 0x88E4, GL_STREAM_DRAW = 0x88E0,
    GL_TEXTURE0 = 0x84C0, GL_TEXTURE_2D_ARRAY = 0x8C1A, GL_CLAMP_TO_EDGE = 0x812F, GL_MIRRORED_REPEAT = 0x8370, GL_SRGB8_ALPHA8 = 0x8C43, GL_RGBA16F = 0x881A, GL_RGBA32F = 0x8814, GL_R16F = 0x822D, GL_R8 = 0x8229, GL_RED_ = 0x1903, GL_HALF_FLOAT = 0x140B,
    GL_FRAMEBUFFER = 0x8D40, GL_READ_FRAMEBUFFER = 0x8CA8, GL_DRAW_FRAMEBUFFER = 0x8CA9, GL_RENDERBUFFER = 0x8D41, GL_COLOR_ATTACHMENT0 = 0x8CE0, GL_DEPTH_ATTACHMENT = 0x8D00, GL_FRAMEBUFFER_COMPLETE = 0x8CD5, GL_DEPTH_COMPONENT24 = 0x81A6, GL_MAX_ANISO = 0x84FE, GL_TEXTURE_MAX_LEVEL = 0x813D,
    GL_TIME_ELAPSED = 0x88BF, GL_QUERY_RESULT = 0x8866, GL_QUERY_AVAILABLE = 0x8867, GL_PROGRAM_BINARY_LENGTH = 0x8741, GL_PROGRAM_BINARY_HINT = 0x8257, GL_MULTISAMPLE_ = 0x809D, GL_BGRA_ = 0x80E1
};
static void *gl_sym(const char *n) {
    void *p = (void *)wglGetProcAddress(n);
    if (p > (void *)3 && p != (void *)-1) return p;
    static HMODULE lib;
    if (!lib) lib = GetModuleHandleA("opengl32.dll");
    return (void *)GetProcAddress(lib, n);
}
static void(APIENTRY *glDrawElementsInstancedBaseInstance)(GLenum, GLsizei, GLenum, const void *, GLsizei, GLuint); // OpenGL 4.2, may be missing
static void gl_load(void) {
#define X(r, n, a) if (!(*(void **)&gl##n = gl_sym("gl" #n))) die("This graphics driver is too old: gl" #n " is missing.");
    GLFUNCS(X)
#undef X
    *(void **)&glDrawElementsInstancedBaseInstance = gl_sym("glDrawElementsInstancedBaseInstance");
}
static char exe_dir[MAX_PATH], save_dir[MAX_PATH];

// ── shaders. Names of vertex inputs always sit at the same place
static const struct { const char *n; int at; } ATTR[] = { { "position", 0 }, { "normal", 1 }, { "uv", 2 }, { "color", 3 }, { "instanceMatrix", 4 }, { "instanceColor", 8 }, { "seed", 9 }, { "ip", 10 }, { "ic", 11 }, { "id", 12 }, { "a", 13 }, { "uv1", 14 } };
static int attr_at(const char *n) { for (int i = 0; i < COUNT(ATTR); i++) if (!strcmp(ATTR[i].n, n)) return ATTR[i].at; return -1; }
static int anisoMax = 8, compiled;
static u32 driver_hash;
static u32 fnv(const char *s, u32 h) { while (*s) h = (h ^ (u8)*s++) * 16777619u; return h; }

static GLuint shader_make(GLenum kind, const char *src, const char *what) {
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &src, 0);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char b[1500];
        glGetShaderInfoLog(s, sizeof b, 0, b);
        logf_("---- shader that failed (%s)\n%s", what, src);
        die("A shader did not compile (%s):\n%s", what, b);
    }
    return s;
}
// WebGL's shading language is a subset of the desktop one apart from its first line
static char *desktop(const char *s) {
    const char *v = strstr(s, "#version 300 es");
    size_t n = strlen(s);
    char *o = xalloc(n + 64);
    if (!v) { strcpy(o, s); return o; }
    strcpy(o, "#version 330 core");
    strcat(o, v + 15);
    return o;
}
static GLuint program_make(const char *vs, const char *fs, const char *what) {
    char f[MAX_PATH + 40];
    u32 h1 = fnv(fs, fnv(vs, 2166136261u ^ driver_hash)), h2 = fnv(vs, fnv(fs, 84696351u ^ driver_hash));
    sprintf(f, "%s\\shaders\\%08x%08x.bin", save_dir, h1, h2);
    GLuint p = glCreateProgram();
    FILE *q = fopen(f, "rb");
    if (q) {
        // compiled on an earlier run
        fseek(q, 0, SEEK_END);
        long n = ftell(q) - 4;
        GLenum fmt = 0;
        GLint ok = 0;
        fseek(q, 0, SEEK_SET);
        if (n > 0) {
            void *b = xalloc(n);
            if (fread(&fmt, 4, 1, q) == 1 && fread(b, 1, n, q) == (size_t)n) { glProgramBinary(p, fmt, b, n); glGetProgramiv(p, GL_LINK_STATUS, &ok); }
            free(b);
        }
        fclose(q);
        if (ok) return p;
        while (glGetError()) {}
    }
    compiled++;
    char *a = desktop(vs), *b = desktop(fs);
    GLuint v = shader_make(GL_VERTEX_SHADER, a, what), s = shader_make(GL_FRAGMENT_SHADER, b, what);
    free(a); free(b);
    glAttachShader(p, v); glAttachShader(p, s);
    for (int i = 0; i < COUNT(ATTR); i++) glBindAttribLocation(p, ATTR[i].at, ATTR[i].n);
    glProgramParameteri(p, GL_PROGRAM_BINARY_HINT, 1);
    glLinkProgram(p);
    glDeleteShader(v); glDeleteShader(s);
    GLint ok = 0, n = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char e[1500]; glGetProgramInfoLog(p, sizeof e, 0, e); die("A shader did not link (%s):\n%s", what, e); }
    glGetProgramiv(p, GL_PROGRAM_BINARY_LENGTH, &n);
    if (n > 0 && (q = fopen(f, "wb"))) {
        GLenum fmt = 0;
        void *m = xalloc(n);
        glGetProgramBinary(p, n, 0, &fmt, m);
        fwrite(&fmt, 4, 1, q); fwrite(m, 1, n, q);
        fclose(q);
        free(m);
    }
    return p;
}

// ── textures
static void tex_params(GLenum t, bool wrapS, bool wrapT, bool linear, bool mips) {
    glTexParameteri(t, GL_TEXTURE_WRAP_S, wrapS ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(t, GL_TEXTURE_WRAP_T, wrapT ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(t, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(t, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : linear ? GL_LINEAR : GL_NEAREST);
}
static const struct { GLint in; GLenum fmt, type; int bytes; } TF[] = { { 0 }, { GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE, 4 }, { GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, 4 }, { GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, 8 }, { GL_R16F, GL_RED_, GL_HALF_FLOAT, 2 }, { GL_RGBA32F, GL_RGBA, GL_FLOAT, 16 }, { GL_R8, GL_RED_, GL_UNSIGNED_BYTE, 1 } };
// what each track loads is marked with its number; what the next one doesn't use is freed
static int loadGen = 1, keepAll; // keepAll: made for good
static int *texGen, *blobGen, *geoGen;
#define MARK(a, n, i) do { if (!(a)) (a) = xalloc((n) * sizeof(int)); if (keepAll) (a)[i] = 1 << 30; else if ((a)[i] < loadGen) (a)[i] = loadGen; } while (0)
static GLuint tex_gl(int id) {
    if (id < 0) return 0;
    Tex *t = &texs[id];
    MARK(texGen, nTex, id);
    if (t->gl) return t->gl;
    GLenum k = t->layers ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D;
    void *d = blob_load(t->blob);
    glActiveTexture(GL_TEXTURE0 + 15);
    glGenTextures(1, &t->gl);
    glBindTexture(k, t->gl);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (t->layers) glTexImage3D(k, 0, TF[t->fmt].in, t->w, t->h, t->layers, 0, TF[t->fmt].fmt, TF[t->fmt].type, d);
    else glTexImage2D(k, 0, TF[t->fmt].in, t->w, t->h, 0, TF[t->fmt].fmt, TF[t->fmt].type, d);
    static const GLenum WR[] = { GL_REPEAT, GL_CLAMP_TO_EDGE, GL_MIRRORED_REPEAT };
    tex_params(k, false, false, !t->magN, t->mips);
    glTexParameteri(k, GL_TEXTURE_WRAP_S, WR[t->wrapS]);
    glTexParameteri(k, GL_TEXTURE_WRAP_T, WR[t->wrapT]);
    if (t->mips) { glGenerateMipmap(k); if (t->aniso > 1) glTexParameterf(k, GL_MAX_ANISO, (float)MINV(t->aniso, anisoMax)); }
    glBindTexture(k, 0);
    free(d);
    return t->gl;
}

// ── buffers
static int type_size(int t) { return t == GL_FLOAT || t == GL_UNSIGNED_INT ? 4 : t == GL_UNSIGNED_SHORT || t == GL_SHORT ? 2 : 1; }
static unsigned *blobVbo;
static GLuint vbo_of(int blob) {
    if (!blobVbo) blobVbo = xalloc(pak.nBlob * sizeof *blobVbo);
    MARK(blobGen, pak.nBlob, blob);
    if (!blobVbo[blob]) {
        void *d = blob_load(blob);
        glGenBuffers(1, &blobVbo[blob]);
        glBindBuffer(GL_ARRAY_BUFFER, blobVbo[blob]);
        glBufferData(GL_ARRAY_BUFFER, blob_size(blob), d, GL_STATIC_DRAW);
        free(d);
    }
    return blobVbo[blob];
}
static void inst_attribs(GLuint m, GLuint c) {
    glBindBuffer(GL_ARRAY_BUFFER, m);
    for (int i = 0; i < 4; i++) { glEnableVertexAttribArray(4 + i); glVertexAttribPointer(4 + i, 4, GL_FLOAT, 0, 64, (void *)(size_t)(i * 16)); glVertexAttribDivisor(4 + i, 1); }
    if (c) { glBindBuffer(GL_ARRAY_BUFFER, c); glEnableVertexAttribArray(8); glVertexAttribPointer(8, 3, GL_FLOAT, 0, 0, 0); glVertexAttribDivisor(8, 1); }
}
static GLuint geo_vao(int id, GLuint instM, GLuint instC) {
    Geo *g = &geos[id];
    GLuint v;
    glGenVertexArrays(1, &v);
    glBindVertexArray(v);
    for (int i = 0; i < g->nAttr; i++) {
        Attr *a = &g->at[i];
        int at = attr_at(a->name);
        if (at < 0) continue;
        glBindBuffer(GL_ARRAY_BUFFER, g->vbo[i] = vbo_of(a->blob));
        glEnableVertexAttribArray(at);
        glVertexAttribPointer(at, a->size, a->type, (GLboolean)a->norm, 0, 0);
        glVertexAttribDivisor(at, a->inst);
    }
    if (instM) inst_attribs(instM, instC);
    return v;
}
static GLuint geo_index(int id, int lite) {
    Geo *g = &geos[id];
    if (lite && !g->ixCount[1]) lite = 0;
    if (!g->ixCount[lite]) return 0;
    MARK(geoGen, nGeo, id);
    if (!g->ibo[lite]) {
        void *d = blob_load(g->ixBlob[lite]);
        glBindVertexArray(0);
        glGenBuffers(1, &g->ibo[lite]);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo[lite]);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, blob_size(g->ixBlob[lite]), d, GL_STATIC_DRAW);
        free(d);
    }
    return g->ibo[lite];
}
