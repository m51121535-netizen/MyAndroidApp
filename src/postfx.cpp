#include "postfx.h"

#include "gamedata.h"
#include <plugin-sdk/game_sa/base/Timer.h>
#include <plugin-sdk/game_sa/entity/PlayerPed.h>
#include "mojlog.h"
#include "settings.h"
#include "shaders.h"

#include <mod/amlmod.h>
#include <plugin-sdk/game_sa/Events.h>

#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <time.h>
#include <unordered_map>

namespace PostFx {
namespace {

// ES 3.0 tokens (only used when the context offers them)
constexpr GLenum kReadFb = 0x8CA8, kDrawFb = 0x8CA9;
constexpr GLenum kDepth16 = 0x81A5, kDepth24 = 0x81A6, kDepth24Stencil8 = 0x88F0, kDepthStencil = 0x84F9;
constexpr GLenum kUInt248 = 0x84FA, kDepthStencilAtt = 0x821A;
constexpr GLbitfield kDepthBit = 0x00000100;

typedef void (*BlitFn)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
typedef void (*DrawBuffersFn)(GLsizei, const GLenum *);
typedef void (*BindVaoFn)(GLuint);
BlitFn p_blit = nullptr;
DrawBuffersFn p_drawBuffers = nullptr;
BindVaoFn p_bindVao = nullptr;

double NowMs() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1.0e6;
}

// ---------------------------------------------------------------------------------------------------------------
// Programs
// ---------------------------------------------------------------------------------------------------------------

struct Prog {
    GLuint id = 0;
    std::unordered_map<std::string, GLint> loc;
    GLint L(const char *name) {
        auto it = loc.find(name);
        if (it != loc.end()) return it->second;
        GLint l = glGetUniformLocation(id, name);
        loc[name] = l;
        return l;
    }
    void f1(const char *n, float a) { glUniform1f(L(n), a); }
    void f2(const char *n, float a, float b) { glUniform2f(L(n), a, b); }
    void f3(const char *n, const float *v) { glUniform3f(L(n), v[0], v[1], v[2]); }
    void f4(const char *n, float a, float b, float c, float d) { glUniform4f(L(n), a, b, c, d); }
    void i1(const char *n, int a) { glUniform1i(L(n), a); }
};

GLuint Compile(GLenum type, const std::string &src) {
    GLuint s = glCreateShader(type);
    const char *p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {0};
        glGetShaderInfoLog(s, sizeof(log) - 1, nullptr, log);
        LOGE("shader compile failed: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

bool Build(Prog &p, const std::string &fragBody, const std::string &defines = "") {
    GLuint vs = Compile(GL_VERTEX_SHADER, Shaders::kVertex);
    GLuint fs = Compile(GL_FRAGMENT_SHADER, std::string(Shaders::kPrecision) + defines + Shaders::kCommon + fragBody);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return false;
    }
    p.id = glCreateProgram();
    glAttachShader(p.id, vs);
    glAttachShader(p.id, fs);
    glBindAttribLocation(p.id, 0, "aPos");
    glLinkProgram(p.id);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p.id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = {0};
        glGetProgramInfoLog(p.id, sizeof(log) - 1, nullptr, log);
        LOGE("program link failed: %s", log);
        glDeleteProgram(p.id);
        p.id = 0;
        return false;
    }
    p.loc.clear();
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// Resources
// ---------------------------------------------------------------------------------------------------------------

struct Target {
    GLuint tex = 0, fbo = 0;
    int w = 0, h = 0;
};

Prog g_down, g_downK, g_up, g_bright, g_blur, g_ao, g_refl, g_exp;
std::unordered_map<uint32_t, Prog> g_comp; // keyed by feature mask
GLuint g_vbo = 0;
GLuint g_sceneTex = 0;
Target g_blurT[2];       // quarter resolution gaussian
Target g_bl[5];          // bloom chain: 1/2, 1/4, 1/8, 1/16, 1/32
Target g_aoT, g_reflT;   // half resolution
Target g_expT[2];        // 1x1 ping-pong
int g_expCur = 0;
GLuint g_depthTex = 0, g_depthFbo = 0;
int g_w = 0, g_h = 0;
double g_pauseUntil = 0;
int g_srcDepth = 0, g_srcStencil = 0, g_frames = 0, g_depthRetry = 0;
bool g_camSeen = false;
bool g_glReady = false, g_failed = false, g_hasAlpha = true, g_depthOk = false, g_depthTried = false, g_es3 = false;
bool g_expInit = false;
EGLContext g_ctx = EGL_NO_CONTEXT;

bool g_preHud = false;       // pre-HUD hook ran this frame
long g_swaps = 0, g_lastPre = -100000;
long g_mainArea = 0;
bool g_preWorks = false;     // pre-HUD hook has run on a GL thread at least once
GameData::Cam g_prevCam;
bool g_havePrev = false;
Stats g_stats = {};
double g_lastSwap = 0.0;

void DeleteTarget(Target &t) {
    if (t.fbo) glDeleteFramebuffers(1, &t.fbo);
    if (t.tex) glDeleteTextures(1, &t.tex);
    t = Target();
}

GLuint NewTex(int w, int h, GLenum fmt, const void *data = nullptr) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, data);
    return t;
}

bool MakeTarget(Target &t, int w, int h, const void *data = nullptr) {
    DeleteTarget(t);
    t.w = w;
    t.h = h;
    t.tex = NewTex(w, h, GL_RGBA, data);
    glGenFramebuffers(1, &t.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

void DestroyTargets() {
    if (g_sceneTex) glDeleteTextures(1, &g_sceneTex);
    g_sceneTex = 0;
    for (auto &t : g_blurT) DeleteTarget(t);
    for (auto &t : g_bl) DeleteTarget(t);
    DeleteTarget(g_aoT);
    DeleteTarget(g_reflT);
    if (g_depthFbo) glDeleteFramebuffers(1, &g_depthFbo);
    if (g_depthTex) glDeleteTextures(1, &g_depthTex);
    g_depthFbo = g_depthTex = 0;
    g_w = g_h = 0;
}

// depth texture + FBO, formats chosen to match the game's depth buffer so glBlitFramebuffer is legal
bool MakeDepth(int w, int h) {
    struct Fmt { GLenum internal, format, type, att; };
    GLint depthBits = g_srcDepth, stencilBits = g_srcStencil; // measured on the game's own framebuffer
    LOGI("game framebuffer: depth %d bits, stencil %d bits", depthBits, stencilBits);
    if (depthBits <= 0) { depthBits = 24; stencilBits = 8; LOGI("depth size not reported, trying 24/8"); }

    Fmt list[3];
    int n = 0;
    if (depthBits >= 24 && stencilBits > 0) list[n++] = {kDepth24Stencil8, kDepthStencil, kUInt248, kDepthStencilAtt};
    if (depthBits >= 24) list[n++] = {kDepth24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, GL_DEPTH_ATTACHMENT};
    if (depthBits >= 16 && depthBits < 24) list[n++] = {kDepth16, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, GL_DEPTH_ATTACHMENT};
    if (depthBits >= 24 && stencilBits == 0) list[n++] = {kDepth24Stencil8, kDepthStencil, kUInt248, kDepthStencilAtt};

    for (int i = 0; i < n; i++) {
        glGetError();
        glGenTextures(1, &g_depthTex);
        glBindTexture(GL_TEXTURE_2D, g_depthTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, list[i].internal, w, h, 0, list[i].format, list[i].type, nullptr);
        glGenFramebuffers(1, &g_depthFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, g_depthFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, list[i].att, GL_TEXTURE_2D, g_depthTex, 0);
        const GLenum none = 0; // GL_NONE
        if (p_drawBuffers) p_drawBuffers(1, &none);
        bool ok = glGetError() == GL_NO_ERROR && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        if (ok) {
            LOGI("depth copy target: format 0x%x", list[i].internal);
            return true;
        }
        glDeleteFramebuffers(1, &g_depthFbo);
        glDeleteTextures(1, &g_depthTex);
        g_depthFbo = g_depthTex = 0;
    }
    return false;
}

bool CreateTargets(int w, int h, bool wantDepth) {
    DestroyTargets();
    g_w = w;
    g_h = h;
    g_sceneTex = NewTex(w, h, g_hasAlpha ? GL_RGBA : GL_RGB);
    bool ok = true;
    for (int i = 0; i < 2; i++) ok = MakeTarget(g_blurT[i], w / 4 > 16 ? w / 4 : 16, h / 4 > 16 ? h / 4 : 16) && ok;
    int bw = w / 2, bh = h / 2;
    for (int i = 0; i < 5; i++) {
        ok = MakeTarget(g_bl[i], bw > 4 ? bw : 4, bh > 4 ? bh : 4) && ok;
        bw /= 2;
        bh /= 2;
    }
    ok = MakeTarget(g_aoT, w / 2, h / 2) && ok;
    ok = MakeTarget(g_reflT, w / 2, h / 2) && ok;
    // exposure: encoded EV = 0 -> 16 bit value 32767
    const unsigned char init[4] = {127, 255, 0, 255};
    ok = MakeTarget(g_expT[0], 1, 1, init) && ok;
    ok = MakeTarget(g_expT[1], 1, 1, init) && ok;
    g_expInit = true;
    if (wantDepth && g_es3 && p_blit) {
        g_depthOk = MakeDepth(w, h);
        if (!g_depthOk) LOGE("depth copy not available: SSAO, fog, DOF, motion blur and wet roads stay off");
    }
    g_depthTried = true;
    return ok;
}

bool InitGL() {
    GLint alphaBits = 8;
    glGetIntegerv(GL_ALPHA_BITS, &alphaBits);
    g_hasAlpha = alphaBits > 0;

    const char *ver = (const char *)glGetString(GL_VERSION);
    g_es3 = ver && strstr(ver, "OpenGL ES 3") != nullptr;
    LOGI("GL: %s | %s", ver ? ver : "?", (const char *)glGetString(GL_RENDERER));
    p_blit = (BlitFn)eglGetProcAddress("glBlitFramebuffer");
    p_drawBuffers = (DrawBuffersFn)eglGetProcAddress("glDrawBuffers");
    p_bindVao = (BindVaoFn)eglGetProcAddress(g_es3 ? "glBindVertexArray" : "glBindVertexArrayOES");

    std::string d = std::string(Shaders::kDepth);
    if (!Build(g_down, Shaders::kDown) || !Build(g_downK, Shaders::kDownKawase) || !Build(g_up, Shaders::kUp) ||
        !Build(g_bright, Shaders::kBright) || !Build(g_blur, Shaders::kBlur) ||
        !Build(g_ao, d + Shaders::kAo) || !Build(g_refl, d + Shaders::kRefl) || !Build(g_exp, Shaders::kExp))
        return false;

    const float quad[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glGenBuffers(1, &g_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    return true;
}

void ResetGL() { // the EGL context changed: every old object died with it
    g_down = g_downK = g_up = g_bright = g_blur = g_ao = g_refl = g_exp = Prog();
    g_comp.clear();
    g_vbo = 0;
    g_sceneTex = 0;
    for (auto &t : g_blurT) t = Target();
    for (auto &t : g_bl) t = Target();
    g_aoT = g_reflT = Target();
    g_expT[0] = g_expT[1] = Target();
    g_depthTex = g_depthFbo = 0;
    g_w = g_h = 0;
    g_glReady = false;
    g_failed = false;
    g_depthOk = g_depthTried = false;
    g_depthRetry = 0;
}

// ---------------------------------------------------------------------------------------------------------------
// GL state save / restore (the game's own GL state must survive our passes untouched)
// ---------------------------------------------------------------------------------------------------------------

constexpr int kAttribs = 8;
constexpr int kUnits = 7;

struct Attrib {
    GLint enabled, size, type, norm, stride, buf;
    void *ptr;
};

struct Saved {
    GLint program, arrayBuf, elemBuf, fbo, activeTex, vao;
    GLint tex[kUnits];
    GLint viewport[4];
    GLboolean colorMask[4];
    GLboolean scissor, blend, depth, cull, stencil, dither, polyOffset;
    GLint blendSrcRgb, blendDstRgb, blendSrcA, blendDstA, blendEqRgb, blendEqA;
    Attrib at[kAttribs];
};

void Save(Saved &s) {
    glGetIntegerv(GL_CURRENT_PROGRAM, &s.program);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &s.arrayBuf);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &s.elemBuf);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &s.fbo);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &s.activeTex);
    for (int i = 0; i < kUnits; i++) {
        glActiveTexture(GL_TEXTURE0 + i);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.tex[i]);
    }
    glGetIntegerv(GL_VIEWPORT, s.viewport);
    glGetBooleanv(GL_COLOR_WRITEMASK, s.colorMask);
    s.scissor = glIsEnabled(GL_SCISSOR_TEST);
    s.blend = glIsEnabled(GL_BLEND);
    s.depth = glIsEnabled(GL_DEPTH_TEST);
    s.cull = glIsEnabled(GL_CULL_FACE);
    s.stencil = glIsEnabled(GL_STENCIL_TEST);
    s.dither = glIsEnabled(GL_DITHER);
    s.polyOffset = glIsEnabled(GL_POLYGON_OFFSET_FILL);
    glGetIntegerv(GL_BLEND_SRC_RGB, &s.blendSrcRgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &s.blendDstRgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &s.blendSrcA);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &s.blendDstA);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &s.blendEqRgb);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &s.blendEqA);
    s.vao = 0;
    if (p_bindVao) {
        glGetIntegerv(0x85B5 /* VERTEX_ARRAY_BINDING (OES and ES3 share the value) */, &s.vao);
        p_bindVao(0);
    }
    for (int i = 0; i < kAttribs; i++) {
        Attrib &a = s.at[i];
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &a.enabled);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_SIZE, &a.size);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_TYPE, &a.type);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, &a.norm);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &a.stride);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &a.buf);
        a.ptr = nullptr;
        glGetVertexAttribPointerv(i, GL_VERTEX_ATTRIB_ARRAY_POINTER, &a.ptr);
        if (a.enabled) glDisableVertexAttribArray(i); // our passes read attribute 0 only
    }
}

void Restore(const Saved &s) {
    for (int i = 0; i < kAttribs; i++) {
        const Attrib &a = s.at[i];
        glBindBuffer(GL_ARRAY_BUFFER, (GLuint)a.buf);
        if (a.size) glVertexAttribPointer(i, a.size, (GLenum)(a.type ? a.type : GL_FLOAT), (GLboolean)a.norm, a.stride, a.ptr);
        if (a.enabled) glEnableVertexAttribArray(i); else glDisableVertexAttribArray(i);
    }
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)s.arrayBuf);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, (GLuint)s.elemBuf);
    if (p_bindVao) p_bindVao((GLuint)s.vao);

    for (int i = kUnits - 1; i >= 0; i--) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, (GLuint)s.tex[i]);
    }
    glActiveTexture((GLenum)s.activeTex);

    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)s.fbo);
    glViewport(s.viewport[0], s.viewport[1], s.viewport[2], s.viewport[3]);
    glColorMask(s.colorMask[0], s.colorMask[1], s.colorMask[2], s.colorMask[3]);
    glBlendEquationSeparate((GLenum)s.blendEqRgb, (GLenum)s.blendEqA);
    glBlendFuncSeparate((GLenum)s.blendSrcRgb, (GLenum)s.blendDstRgb, (GLenum)s.blendSrcA, (GLenum)s.blendDstA);
    auto set = [](GLenum cap, GLboolean on) { if (on) glEnable(cap); else glDisable(cap); };
    set(GL_SCISSOR_TEST, s.scissor);
    set(GL_BLEND, s.blend);
    set(GL_DEPTH_TEST, s.depth);
    set(GL_CULL_FACE, s.cull);
    set(GL_STENCIL_TEST, s.stencil);
    set(GL_DITHER, s.dither);
    set(GL_POLYGON_OFFSET_FILL, s.polyOffset);
    glUseProgram((GLuint)s.program);
}

// ---------------------------------------------------------------------------------------------------------------
// Feature mask -> composite program
// ---------------------------------------------------------------------------------------------------------------

enum : uint32_t {
    F_FXAA = 1u << 0, F_CAS = 1u << 1, F_DEBAND = 1u << 2, F_CHROMA = 1u << 3, F_MBLUR = 1u << 4, F_SSAO = 1u << 5,
    F_WET = 1u << 6, F_FOG = 1u << 7, F_DOF = 1u << 8, F_TILT = 1u << 9, F_BLOOM = 1u << 10, F_RAYS = 1u << 11,
    F_FLARE = 1u << 12, F_DIRT = 1u << 13, F_GLOW = 1u << 14, F_GRADE = 1u << 15, F_LOOKS = 1u << 16, F_TINT = 1u << 17,
    F_DALTON = 1u << 18, F_VIGN = 1u << 19, F_GRAIN = 1u << 20, F_SCAN = 1u << 21, F_DITHER = 1u << 22,
    F_AUTOEXP = 1u << 23, F_DEBUG = 1u << 24,
};

struct Plan {
    uint32_t mask = 0;
    bool needDepth = false, needBloom = false, needBlur = false, needAO = false, needRefl = false;
};

Plan MakePlan(const Settings::Data &s, bool depthOk) {
    Plan p;
    auto on = [&](bool b, uint32_t f) { if (b) p.mask |= f; };
    on(s.fxaa && s.fxaaStrength > 0, F_FXAA);
    on(s.sharpen && s.sharpenAmount > 0, F_CAS);
    on(s.deband, F_DEBAND);
    on(s.chroma && s.chromaAmount > 0, F_CHROMA);
    on(s.mblur && depthOk && s.mblurAmount > 0, F_MBLUR);
    on(s.ssao && depthOk, F_SSAO);
    on(s.wet && depthOk, F_WET);
    on(s.fog && depthOk, F_FOG);
    on(s.dof && depthOk, F_DOF);
    on(s.tilt && s.tiltBlur > 0, F_TILT);
    on(s.bloom && s.bloomIntensity > 0, F_BLOOM);
    on(s.rays, F_RAYS);
    on(s.flare, F_FLARE);
    on(s.dirt, F_DIRT);
    on(s.glow && s.glowStrength > 0, F_GLOW);
    on(s.grade, F_GRADE);
    on(s.bleach > 0 || s.splitAmount > 0 || s.sepia > 0 || s.mono > 0, F_LOOKS);
    on(s.tintAmount > 0, F_TINT);
    on(s.dalton, F_DALTON);
    on(s.vignette && s.vigStrength > 0, F_VIGN);
    on(s.grain && s.grainAmount > 0, F_GRAIN);
    on(s.scan, F_SCAN);
    on(s.dither, F_DITHER);
    on(s.autoExp, F_AUTOEXP);
    on(s.debugView > 0 && depthOk, F_DEBUG);

    p.needBloom = (p.mask & (F_BLOOM | F_RAYS | F_FLARE | F_DIRT)) != 0;
    p.needBlur = (p.mask & (F_GLOW | F_TILT | F_DOF | F_FOG | F_WET | F_AUTOEXP)) != 0;
    p.needAO = (p.mask & F_SSAO) != 0 || (s.debugView == 3 && depthOk);
    p.needRefl = (p.mask & F_WET) != 0 || (s.debugView == 4 && depthOk);
    p.needDepth = depthOk && ((p.mask & (F_MBLUR | F_SSAO | F_WET | F_FOG | F_DOF | F_DEBUG)) != 0);
    return p;
}

Prog *GetComposite(uint32_t mask) {
    auto it = g_comp.find(mask);
    if (it != g_comp.end()) return it->second.id ? &it->second : nullptr;
    static const struct { uint32_t bit; const char *name; } names[] = {
        {F_FXAA, "FX_FXAA"}, {F_CAS, "FX_CAS"}, {F_DEBAND, "FX_DEBAND"}, {F_CHROMA, "FX_CHROMA"}, {F_MBLUR, "FX_MBLUR"},
        {F_SSAO, "FX_SSAO"}, {F_WET, "FX_WET"}, {F_FOG, "FX_FOG"}, {F_DOF, "FX_DOF"}, {F_TILT, "FX_TILT"},
        {F_BLOOM, "FX_BLOOM"}, {F_RAYS, "FX_RAYS"}, {F_FLARE, "FX_FLARE"}, {F_DIRT, "FX_DIRT"}, {F_GLOW, "FX_GLOW"},
        {F_GRADE, "FX_GRADE"}, {F_LOOKS, "FX_LOOKS"}, {F_TINT, "FX_TINT"}, {F_DALTON, "FX_DALTON"}, {F_VIGN, "FX_VIGN"},
        {F_GRAIN, "FX_GRAIN"}, {F_SCAN, "FX_SCAN"}, {F_DITHER, "FX_DITHER"}, {F_AUTOEXP, "FX_AUTOEXP"}, {F_DEBUG, "FX_DEBUG"}};
    std::string def;
    for (auto &n : names)
        if (mask & n.bit) def += std::string("#define ") + n.name + "\n";
    if (mask & (F_BLOOM | F_RAYS | F_FLARE | F_DIRT)) def += "#define FX_BLOOMANY\n";
    Prog &p = g_comp[mask];
    if (!Build(p, std::string(Shaders::kDepth) + Shaders::kComposite, def)) {
        LOGE("composite variant 0x%x failed to build", mask);
        return nullptr;
    }
    LOGI("composite variant 0x%x built (%d total)", mask, (int)g_comp.size());
    return &p;
}

// ---------------------------------------------------------------------------------------------------------------
// The frame
// ---------------------------------------------------------------------------------------------------------------

void Quad() { glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); }

void Tex(int unit, GLuint t) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, t);
}

void Pass(const Target &dst, Prog &p) {
    glBindFramebuffer(GL_FRAMEBUFFER, dst.fbo);
    glViewport(0, 0, dst.w, dst.h);
    glUseProgram(p.id);
}

float Dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

void RunPasses(int w, int h, GLuint targetFbo) {
    const Settings::Data s = Settings::g; // snapshot: the UI thread may change values mid-frame
    GameData::Cam cam = GameData::Read();
    g_stats.camOk = cam.valid;
    if (!g_havePrev || !cam.valid || fabsf(cam.pos[0] - g_prevCam.pos[0]) + fabsf(cam.pos[1] - g_prevCam.pos[1]) +
                                         fabsf(cam.pos[2] - g_prevCam.pos[2]) > 60.0f)
        g_prevCam = cam; // first frame / teleport: no motion blur this frame

    const Plan plan = MakePlan(s, g_depthOk && cam.valid);
    Prog *comp = GetComposite(plan.mask);
    if (!comp) return;

    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_DITHER);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);

    // 1) copy the frame (and depth)
    glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
    Tex(0, g_sceneTex);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);

    bool depthNow = false;
    if (plan.needDepth) {
        glGetError();
        glBindFramebuffer(kReadFb, targetFbo);
        glBindFramebuffer(kDrawFb, g_depthFbo);
        p_blit(0, 0, w, h, 0, 0, w, h, kDepthBit, GL_NEAREST);
        const GLenum err = glGetError();
        glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
        if (err != GL_NO_ERROR) {
            LOGE("depth blit failed (0x%x): depth effects disabled", err);
            g_depthOk = false;
        } else {
            depthNow = true;
        }
    }
    const float one[4] = {1, 1, 1, 1};
    (void)one;

    const float tanX = cam.tanX, tanY = cam.tanY;
    const float upV[3] = {cam.right[2], cam.up[2], cam.fwd[2]}; // world +Z expressed in camera space
    const float tnow = (float)fmod(NowMs() * 0.001, 1000.0);

    // 2) gaussian blur (quarter resolution): glow, tilt-shift, DOF, fog colour, sky colour, exposure
    GLuint blurTex = g_blurT[0].tex;
    if (plan.needBlur) {
        Pass(g_blurT[0], g_down);
        Tex(0, g_sceneTex);
        g_down.i1("uTex", 0);
        g_down.f2("uTexel", 1.0f / w, 1.0f / h);
        Quad();
        Pass(g_blurT[1], g_blur);
        g_blur.i1("uTex", 0);
        const float tx = s.blurRadius / g_blurT[0].w, ty = s.blurRadius / g_blurT[0].h;
        for (int i = 0; i < s.blurPasses; i++) {
            Pass(g_blurT[1], g_blur);
            Tex(0, g_blurT[0].tex);
            g_blur.f2("uDir", tx, 0.0f);
            Quad();
            Pass(g_blurT[0], g_blur);
            Tex(0, g_blurT[1].tex);
            g_blur.f2("uDir", 0.0f, ty);
            Quad();
        }
    }

    // 3) bloom: bright pass, 4 downsamples, 4 additive upsamples (dual filter)
    GLuint bloomTex = g_bl[0].tex;
    if (plan.needBloom) {
        Pass(g_bl[0], g_bright);
        Tex(0, g_sceneTex);
        g_bright.i1("uTex", 0);
        g_bright.f2("uTexel", 1.0f / w, 1.0f / h);
        g_bright.f4("uBr", s.bloomThreshold, 0.15f, s.bloomSaturation, 0.0f);
        Quad();
        for (int i = 1; i < 5; i++) {
            Pass(g_bl[i], g_downK);
            Tex(0, g_bl[i - 1].tex);
            g_downK.i1("uTex", 0);
            g_downK.f2("uTexel", 1.0f / g_bl[i - 1].w, 1.0f / g_bl[i - 1].h);
            Quad();
        }
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_ONE, GL_ONE);
        // wider radius = more weight on the coarse levels
        static const float baseW[4] = {0.50f, 0.38f, 0.26f, 0.16f}; // weight of level i+1 added into level i
        for (int i = 3; i >= 0; i--) {
            Pass(g_bl[i], g_up);
            Tex(0, g_bl[i + 1].tex);
            g_up.i1("uTex", 0);
            g_up.f2("uTexel", s.bloomRadius / g_bl[i + 1].w, s.bloomRadius / g_bl[i + 1].h);
            g_up.f1("uW", baseW[i] * (0.6f + 0.5f * s.bloomRadius));
            Quad();
        }
        glDisable(GL_BLEND);
    }

    // 4) eye adaptation
    GLuint expTex = g_expT[g_expCur].tex;
    if ((plan.mask & F_AUTOEXP) && g_expInit) {
        const int dst = 1 - g_expCur;
        Pass(g_expT[dst], g_exp);
        Tex(0, blurTex);
        Tex(1, g_expT[g_expCur].tex);
        g_exp.i1("uBlur", 0);
        g_exp.i1("uPrev", 1);
        g_exp.f4("uExp", s.eyeTarget, s.eyeSpeed, s.eyeMinEv, s.eyeMaxEv);
        Quad();
        g_expCur = dst;
        expTex = g_expT[g_expCur].tex;
    }

    // 5) SSAO
    if (plan.needAO && depthNow) {
        Pass(g_aoT, g_ao);
        Tex(3, g_depthTex);
        g_ao.i1("uDepth", 3);
        g_ao.f4("uProj", cam.nearPlane, cam.farPlane, tanX, tanY);
        g_ao.f2("uTexel", 1.0f / w, 1.0f / h);
        g_ao.f4("uAO", s.ssaoRadius, s.ssaoStrength, 0.0f, 0.0f);
        Quad();
    }

    // 6) wet road reflections
    if (plan.needRefl && depthNow) {
        Pass(g_reflT, g_refl);
        Tex(0, g_sceneTex);
        Tex(1, blurTex);
        Tex(3, g_depthTex);
        g_refl.i1("uScene", 0);
        g_refl.i1("uBlur", 1);
        g_refl.i1("uDepth", 3);
        g_refl.f4("uProj", cam.nearPlane, cam.farPlane, tanX, tanY);
        g_refl.f2("uTexel", 1.0f / w, 1.0f / h);
        g_refl.f3("uUpV", upV);
        g_refl.f3("uCamR", cam.right);
        g_refl.f3("uCamU", cam.up);
        g_refl.f3("uCamF", cam.fwd);
        g_refl.f3("uCamP", cam.pos);
        g_refl.f4("uWet", s.wetAmount, s.wetRipple, s.wetPuddleScale, s.wetRoadOnly ? 1.0f : 0.0f);
        g_refl.f4("uSSR", (float)s.wetSteps, s.wetMaxDist, s.wetNormalMin, tnow);
        Quad();
    }

    // 7) composite into the game's framebuffer
    glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
    glViewport(0, 0, w, h);
    glUseProgram(comp->id);
    Tex(0, g_sceneTex);
    Tex(1, blurTex);
    Tex(2, bloomTex);
    Tex(3, depthNow ? g_depthTex : 0);
    Tex(4, g_aoT.tex);
    Tex(5, g_reflT.tex);
    Tex(6, expTex);
    comp->i1("uScene", 0);
    comp->i1("uBlur", 1);
    comp->i1("uBloom", 2);
    comp->i1("uDepth", 3);
    comp->i1("uAOTex", 4);
    comp->i1("uReflTex", 5);
    comp->i1("uExpTex", 6);
    comp->f2("uTexel", 1.0f / w, 1.0f / h);
    comp->f1("uTime", tnow);
    comp->f1("uDbg", (float)s.debugView);

    comp->f4("uFx", s.fxaaStrength, s.sharpenAmount, s.chromaAmount, 6.0f + 4.0f * s.fxaaQuality);
    comp->f4("uBloomP", s.bloomIntensity, 0.0f, s.glowStrength, s.dirtStrength);
    comp->f4("uTilt", s.tiltBlur, s.tiltFocus, s.tiltWidth, 0.0f);
    comp->f4("uGrade", s.exposure, s.contrast, s.brightness, s.saturation);
    comp->f4("uGrade2", s.hue * 0.01745329f, s.gamma, s.shadowLift, (float)s.tonemap);
    comp->f4("uTint", s.tintR, s.tintG, s.tintB, s.tintAmount);
    comp->f4("uLook", s.vignette ? s.vigStrength : 0.0f, s.vigRadius, s.vigSoft, s.grainAmount);
    comp->f4("uMisc", s.scanStrength, (float)w / (float)h, 0.0f, 0.0f);
    comp->f4("uLvl", s.levelBlack, s.levelWhite, 0.0f, 0.0f);
    comp->f4("uCol", s.vibrance, s.lift, s.gammaLgg, s.gain);
    comp->f4("uDeb", s.debandRange, (float)s.debandIter, s.debandT1, s.debandT2);
    comp->f4("uSplit", s.splitAmount, s.splitBalance, s.bleach, s.sepia);
    comp->f4("uMono", s.mono, (float)(s.daltonType + 1), 0.0f, 0.0f);
    comp->f4("uSplitS", s.shadowR, s.shadowG, s.shadowB, 0.0f);
    comp->f4("uSplitH", s.highR, s.highG, s.highB, 0.0f);
    comp->f4("uFog", s.fogDensity, s.fogStart, s.fogStrength, s.fogAutoColor ? 1.0f : 0.0f);
    comp->f4("uFogC", s.fogR, s.fogG, s.fogB, 0.0f);
    comp->f4("uDof", s.dofFocus, s.dofRange, s.dofBlur, s.dofAuto ? 1.0f : 0.0f);
    comp->f4("uMB", s.mblurAmount, (float)s.mblurSamples, 0.0f, 0.0f);
    comp->f4("uRays", s.raysStrength, s.raysLength, s.flareStrength, 0.0f);
    comp->f4("uWetC", s.wetDarken, s.wetReflect, 0.0f, 0.0f);
    comp->f4("uProj", cam.nearPlane, cam.farPlane, tanX, tanY);
    comp->f4("uAOP", s.ssaoStrength, 0.0f, 0.0f, 0.0f);
    comp->f3("uUpV", upV);
    comp->f3("uCamR", cam.right);
    comp->f3("uCamU", cam.up);
    comp->f3("uCamF", cam.fwd);
    comp->f3("uCamP", cam.pos);
    comp->f3("uPrR", g_prevCam.right);
    comp->f3("uPrU", g_prevCam.up);
    comp->f3("uPrF", g_prevCam.fwd);
    comp->f3("uPrP", g_prevCam.pos);

    // sun: direction in view space and its position on screen
    float sunV[3] = {0, 0, 1};
    float sunS[4] = {0.5f, 0.5f, 0.0f, 0.0f};
    if (cam.valid && cam.sunValid) {
        sunV[0] = Dot3(cam.sun, cam.right);
        sunV[1] = Dot3(cam.sun, cam.up);
        sunV[2] = Dot3(cam.sun, cam.fwd);
        if (sunV[2] > 0.05f) {
            sunS[0] = (sunV[0] / sunV[2]) / tanX * 0.5f + 0.5f;
            sunS[1] = (sunV[1] / sunV[2]) / tanY * 0.5f + 0.5f;
            const float above = fminf(fmaxf((cam.sun[2] + 0.05f) * 6.0f, 0.0f), 1.0f); // sun below the horizon: no shafts
            const float front = fminf(sunV[2] * 4.0f, 1.0f);
            sunS[2] = above * front;
        }
    }
    comp->f3("uSunV", sunV);
    comp->f4("uSunS", sunS[0], sunS[1], sunS[2], 0.0f);
    Quad();

    g_prevCam = cam;
}

void ApplyFrame(EGLDisplay dpy, EGLSurface surf) {
    EGLContext ctx = eglGetCurrentContext();
    if (ctx == EGL_NO_CONTEXT) return;
    if (ctx != g_ctx) {
        if (g_ctx != EGL_NO_CONTEXT) LOGI("EGL context changed -> rebuilding post-fx");
        ResetGL();
        g_ctx = ctx;
    }
    const Settings::Data &s = Settings::g;
    g_stats.active = false;
    if (!s.masterOn || g_failed) return;

    // Loading screens and menus: the game has no player yet. Doing nothing here keeps the loading screen untouched
    // (running the whole pipeline on every loading frame stalls weak GPUs).
    g_frames++;
    {
        static double s_okSince = 0;
        const double now = NowMs();
        bool inGame = false;
        const GameData::Cam c = GameData::Read();
        if (c.valid && CTimer::m_snTimeInMilliseconds > 3000) {
            CPlayerPed *p = FindPlayerPed(-1);
            inGame = p != nullptr;
        }
        if (!inGame) { s_okSince = 0; return; }
        if (s_okSince == 0) s_okSince = now;
        if (now - s_okSince < 2500.0) return; // let the first in-game frames settle
        if (now < g_pauseUntil) return;       // protection after a very slow frame
    }

    Saved saved;
    Save(saved);

    // measure the game's depth buffer while its framebuffer is still bound
    if (!g_depthOk && g_depthRetry < 6 && (g_frames % 90) == 0) {
        GLint d = 0, st = 0;
        glGetIntegerv(GL_DEPTH_BITS, &d);
        glGetIntegerv(GL_STENCIL_BITS, &st);
        if (d <= 0 && saved.fbo != 0) {
            glGetError();
            glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, 0x8212, &d);
            glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, 0x8213, &st);
            if (glGetError() != GL_NO_ERROR) d = st = 0;
        }
        g_srcDepth = d;
        g_srcStencil = st;
    }

    // framebuffer size
    int w = 0, h = 0;
    if (saved.fbo == 0) {
        EGLint ew = 0, eh = 0;
        eglQuerySurface(dpy, surf, EGL_WIDTH, &ew);
        eglQuerySurface(dpy, surf, EGL_HEIGHT, &eh);
        w = ew;
        h = eh;
    } else {
        w = saved.viewport[2];
        h = saved.viewport[3];
    }
    if (w < 64 || h < 64) { Restore(saved); return; }
    {
        // the game also swaps/renders small helper targets (640x288 ...); only the main picture gets effects
        const long area = (long)w * h;
        if (area > g_mainArea) g_mainArea = area;
        if (area * 10 < g_mainArea * 6) { Restore(saved); return; }
    }

    if (!g_glReady) {
        g_glReady = InitGL();
        if (!g_glReady) {
            g_failed = true;
            LOGE("post-fx disabled: shaders did not build on this GPU");
            Restore(saved);
            return;
        }
    }
    if (w != g_w || h != g_h) {
        if (!CreateTargets(w, h, true)) {
            g_failed = true;
            LOGE("post-fx disabled: render targets failed");
            Restore(saved);
            return;
        }
        LOGI("post-fx targets %dx%d, depth %s", w, h, g_depthOk ? "yes" : "no");
    }

    if (!g_depthOk && g_es3 && p_blit && g_depthRetry < 6 && (g_frames % 90) == 0) {
        g_depthRetry++;
        if (g_depthFbo) { glDeleteFramebuffers(1, &g_depthFbo); g_depthFbo = 0; }
        if (g_depthTex) { glDeleteTextures(1, &g_depthTex); g_depthTex = 0; }
        g_depthOk = MakeDepth(w, h);
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)saved.fbo);
    }

    const double t0 = NowMs();
    RunPasses(w, h, (GLuint)saved.fbo);
    if (NowMs() - t0 > 400.0) { g_pauseUntil = NowMs() + 15000.0; LOGE("frame took %.0f ms, effects paused 15 s", NowMs() - t0); }
    g_stats.fxMs = (float)(NowMs() - t0);
    g_stats.active = true;
    g_stats.width = w;
    g_stats.height = h;
    g_stats.depthOk = g_depthOk;
    g_stats.programs = (int)g_comp.size();
    Restore(saved);
}

// ---------------------------------------------------------------------------------------------------------------
// Hooks
// ---------------------------------------------------------------------------------------------------------------

EGLBoolean (*orig_eglSwapBuffers)(EGLDisplay, EGLSurface) = nullptr;

// Runs right after the 3D world and its effects are drawn, before the HUD: the buffer holds the 3D scene only.
// Uses the SDK event (one shared hook of RenderEffects), so it cannot clash with the ImGui backend's own hooks.
void PreHudFrame() {
    if (g_preHud || eglGetCurrentContext() == EGL_NO_CONTEXT) return;
    g_lastPre = g_swaps;
    ApplyFrame(eglGetCurrentDisplay(), eglGetCurrentSurface(EGL_DRAW));
    g_preHud = true;
    if (!g_preWorks) {
        g_preWorks = true;
        LOGI("pre-HUD post-fx active (RenderEffects hook)");
    }
}

void (*orig_RenderEffects)() = nullptr;
void HookedRenderEffects() {
    if (orig_RenderEffects) orig_RenderEffects();
    PreHudFrame();
}

EGLBoolean HookedSwap(EGLDisplay dpy, EGLSurface surf) {
    const double now = NowMs();
    if (g_lastSwap > 0.0) {
        const float dt = (float)(now - g_lastSwap);
        g_stats.frameMs = g_stats.frameMs * 0.9f + dt * 0.1f;
        g_stats.fps = g_stats.frameMs > 0.01f ? 1000.0f / g_stats.frameMs : 0.0f;
    }
    g_lastSwap = now;

    g_swaps++;
    // fallback only while the pre-HUD hook is silent (then the HUD is processed too)
    if (!g_preHud && g_swaps - g_lastPre > 120) ApplyFrame(dpy, surf);
    if (g_swaps == 600 && !g_preWorks) LOGE("RenderEffects hook never fired: effects use the finished frame");
    g_stats.preHud = g_preHud;
    g_preHud = false;
    g_stats.failed = g_failed;
    return orig_eglSwapBuffers(dpy, surf);
}

} // namespace

bool Install() {
    void *egl = dlopen("libEGL.so", RTLD_NOW);
    void *target = egl ? dlsym(egl, "eglSwapBuffers") : nullptr;
    if (!target) {
        LOGE("eglSwapBuffers not found");
        return false;
    }
    if (!aml->Hook(target, (void *)&HookedSwap, (void **)&orig_eglSwapBuffers) || !orig_eglSwapBuffers) {
        LOGE("hooking eglSwapBuffers failed");
        return false;
    }
    LOGI("eglSwapBuffers hooked");

    void *gta = aml->GetLibHandle("libGTASA.so");
    void *re = gta ? (void *)aml->GetSym(gta, "_Z13RenderEffectsv") : (void *)nullptr;
    if (re && aml->Hook(re, (void *)&HookedRenderEffects, (void **)&orig_RenderEffects) && orig_RenderEffects)
        LOGI("RenderEffects hooked");
    else
        LOGE("RenderEffects not hooked, using the finished frame");
    LOGI("effects run before the HUD when the game reports its 3D pass; otherwise on the finished frame");
    return true;
}

Stats GetStats() { return g_stats; }

} // namespace PostFx
