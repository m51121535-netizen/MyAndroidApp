#include "postfx.h"

#include "settings.h"

#include <mod/amlmod.h>
#include <mod/logger.h>

#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#include <dlfcn.h>
#include <math.h>
#include <mutex>
#include <string.h>
#include <time.h>

namespace PostFx {
namespace {

// ---------------------------------------------------------------------------------------------------------------
// Shaders (GLSL ES 1.00). Written for this project.
// ---------------------------------------------------------------------------------------------------------------

const char *kVertexSrc = R"(
attribute vec2 aPos;
varying vec2 vUV;
void main() {
    vUV = aPos * 0.5 + 0.5;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

const char *kPrecision = R"(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
)";

// 4x4 box downsample (four bilinear taps at +-1 source texel)
const char *kDownSrc = R"(
varying vec2 vUV;
uniform sampler2D uTex;
uniform vec2 uTexel;
void main() {
    vec3 c = texture2D(uTex, vUV + uTexel * vec2(-1.0, -1.0)).rgb
           + texture2D(uTex, vUV + uTexel * vec2( 1.0, -1.0)).rgb
           + texture2D(uTex, vUV + uTexel * vec2(-1.0,  1.0)).rgb
           + texture2D(uTex, vUV + uTexel * vec2( 1.0,  1.0)).rgb;
    gl_FragColor = vec4(c * 0.25, 1.0);
}
)";

// 9-tap gaussian written as 5 bilinear taps, one direction per pass
const char *kBlurSrc = R"(
varying vec2 vUV;
uniform sampler2D uTex;
uniform vec2 uDir;
void main() {
    vec3 c = texture2D(uTex, vUV).rgb * 0.227027;
    vec2 o1 = uDir * 1.384615;
    vec2 o2 = uDir * 3.230769;
    c += (texture2D(uTex, vUV + o1).rgb + texture2D(uTex, vUV - o1).rgb) * 0.316216;
    c += (texture2D(uTex, vUV + o2).rgb + texture2D(uTex, vUV - o2).rgb) * 0.070270;
    gl_FragColor = vec4(c, 1.0);
}
)";

const char *kCompositeSrc = R"(
varying vec2 vUV;
uniform sampler2D uScene;
uniform sampler2D uBlur;
uniform vec2 uTexel;
uniform float uTime;
uniform vec4 uFx;     // x fxaa, y sharpen, z chroma, w dither
uniform vec4 uBloom;  // x intensity, y threshold, z saturation, w glow
uniform vec4 uTilt;   // x blur, y focus, z width, w dirt
uniform vec4 uGrade;  // x exposure(EV), y contrast, z brightness, w saturation
uniform vec4 uGrade2; // x hue(rad), y gamma, z shadow lift, w tonemap
uniform vec4 uTint;   // rgb colour, a amount
uniform vec4 uLook;   // x vignette, y radius, z softness, w grain
uniform vec4 uMisc;   // x scanlines, y aspect, z grade on, w unused
uniform float uRectCount;
uniform vec4 uRects[8]; // x0,y0,x1,y1 in GL uv (origin bottom-left)

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
vec3 scene(vec2 uv) { return texture2D(uScene, uv).rgb; }

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float vnoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), f.x),
               mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), f.x), f.y);
}

// edge-directed blur: a small FXAA-style filter
vec3 antiAlias(vec2 uv, vec3 base) {
    vec3 nw = scene(uv + uTexel * vec2(-1.0, -1.0));
    vec3 ne = scene(uv + uTexel * vec2( 1.0, -1.0));
    vec3 sw = scene(uv + uTexel * vec2(-1.0,  1.0));
    vec3 se = scene(uv + uTexel * vec2( 1.0,  1.0));
    float lNW = luma(nw), lNE = luma(ne), lSW = luma(sw), lSE = luma(se), lM = luma(base);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), (lNW + lSW) - (lNE + lSE));
    float reduce = max((lNW + lNE + lSW + lSE) * 0.03125, 0.0078125);
    float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * rcp, vec2(-8.0), vec2(8.0)) * uTexel;
    vec3 a = 0.5 * (scene(uv + dir * (1.0 / 3.0 - 0.5)) + scene(uv + dir * (2.0 / 3.0 - 0.5)));
    vec3 b = a * 0.5 + 0.25 * (scene(uv + dir * -0.5) + scene(uv + dir * 0.5));
    float lB = luma(b);
    vec3 res = (lB < lMin || lB > lMax) ? a : b;
    return mix(base, res, uFx.x);
}

void main() {
    vec2 uv = vUV;
    vec3 orig = scene(uv);
    vec3 c = orig;

    // chromatic aberration: red and blue drift apart towards the screen corners
    if (uFx.z > 0.0) {
        vec2 d = uv - 0.5;
        vec2 off = d * dot(d, d) * uFx.z * 0.06;
        c = vec3(scene(uv - off).r, orig.g, scene(uv + off).b);
    }

    if (uFx.x > 0.0) c = antiAlias(uv, c);

    if (uFx.y > 0.0) {
        vec3 around = (scene(uv + vec2(uTexel.x, 0.0)) + scene(uv - vec2(uTexel.x, 0.0)) +
                       scene(uv + vec2(0.0, uTexel.y)) + scene(uv - vec2(0.0, uTexel.y))) * 0.25;
        c = clamp(c + (c - around) * uFx.y, 0.0, 1.0);
    }

    vec3 blurred = texture2D(uBlur, uv).rgb;

    // tilt-shift: blur everything away from a horizontal focus band (top of screen = 0)
    if (uTilt.x > 0.0) {
        float vy = 1.0 - uv.y;
        float m = smoothstep(uTilt.z, uTilt.z + 0.25, abs(vy - uTilt.y)) * uTilt.x;
        c = mix(c, blurred, m);
    }

    // bloom + lens dirt share the same bright-pass
    if (uBloom.x > 0.0 || uTilt.w > 0.0) {
        vec3 bright = max(blurred - uBloom.y, 0.0) / max(1.0 - uBloom.y, 0.05);
        float bl = luma(bright);
        bright = mix(vec3(bl), bright, uBloom.z);
        vec3 add = bright * uBloom.x;
        if (uTilt.w > 0.0) {
            float dirt = vnoise(uv * vec2(7.0, 4.0)) * vnoise(uv * 19.0 + 3.7);
            dirt = smoothstep(0.18, 0.55, dirt);
            add += bright * dirt * uTilt.w * 1.6;
        }
        c = 1.0 - (1.0 - clamp(c, 0.0, 1.0)) * (1.0 - clamp(add, 0.0, 1.0)); // screen blend
    }
    if (uBloom.w > 0.0) c = c + blurred * uBloom.w * (1.0 - clamp(c, 0.0, 1.0));

    // colour grade
    if (uMisc.z > 0.5) {
        c *= exp2(uGrade.x);
        if (uGrade2.w > 0.5 && uGrade2.w < 1.5) {
            c = c * (1.0 + c / 2.25) / (1.0 + c) * 1.385;
        } else if (uGrade2.w >= 1.5) {
            c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14) / 0.804;
        }
        c = clamp(c, 0.0, 1.0);
        c = c * (1.0 - uGrade2.z) + uGrade2.z;
        c = pow(c, vec3(1.0 / uGrade2.y));
        c = (c - 0.5) * uGrade.y + 0.5 + uGrade.z;
        float l = luma(c);
        c = mix(vec3(l), c, uGrade.w);
        float cs = cos(uGrade2.x);
        float sn = sin(uGrade2.x);
        vec3 k = vec3(0.57735);
        c = c * cs + cross(k, c) * sn + k * dot(k, c) * (1.0 - cs);
    }

    if (uTint.a > 0.0) {
        vec3 tinted = c * (uTint.rgb / max(luma(uTint.rgb), 0.05));
        c = mix(c, tinted, uTint.a);
    }

    if (uLook.x > 0.0) {
        float dist = length((uv - 0.5) * vec2(uMisc.y, 1.0));
        float v = 1.0 - smoothstep(uLook.y - uLook.z, uLook.y, dist);
        c *= mix(1.0, v, uLook.x);
    }
    if (uLook.w > 0.0) {
        float n = hash12(uv * (1.0 / uTexel) + fract(uTime) * 91.7) - 0.5;
        c += n * uLook.w * (1.0 - 0.5 * luma(c));
    }
    if (uMisc.x > 0.0) {
        float s = 0.5 + 0.5 * sin(uv.y / uTexel.y * 3.14159);
        c *= 1.0 - uMisc.x * (1.0 - s) * 0.5;
    }
    if (uFx.w > 0.0) c += (hash12(gl_FragCoord.xy) - 0.5) * (1.0 / 255.0);

    // HUD protector: protected rectangles show the untouched frame
    float inside = 0.0;
    for (int i = 0; i < 8; i++) {
        if (float(i) < uRectCount) {
            vec4 r = uRects[i];
            if (uv.x >= r.x && uv.x <= r.z && uv.y >= r.y && uv.y <= r.w) inside = 1.0;
        }
    }
    c = mix(c, orig, inside);

    gl_FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

// ---------------------------------------------------------------------------------------------------------------
// GL objects
// ---------------------------------------------------------------------------------------------------------------

struct Program {
    GLuint id = 0;
    GLint uTex = -1, uScene = -1, uBlur = -1, uTexel = -1, uDir = -1, uTime = -1;
    GLint uFx = -1, uBloom = -1, uTilt = -1, uGrade = -1, uGrade2 = -1, uTint = -1, uLook = -1, uMisc = -1;
    GLint uRectCount = -1, uRects = -1;
};

Program g_down, g_blur, g_comp;
GLuint g_vbo = 0;
GLuint g_sceneTex = 0, g_blurTex[2] = {0, 0};
GLuint g_blurFbo[2] = {0, 0};
int g_w = 0, g_h = 0, g_bw = 0, g_bh = 0;
bool g_glReady = false;
bool g_failed = false;
bool g_hasAlpha = true;
EGLContext g_ctx = EGL_NO_CONTEXT;
bool g_hasVao = false;
void (*p_glBindVertexArrayOES)(GLuint) = nullptr;

std::mutex g_rectMutex;
Rect g_rects[8];
int g_rectCount = 0;

Stats g_stats = {};
double g_lastSwap = 0.0;

double NowMs() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1.0e6;
}

GLuint Compile(GLenum type, const char *src, const char *prefix) {
    GLuint s = glCreateShader(type);
    const char *parts[2] = {prefix, src};
    glShaderSource(s, 2, parts, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = {0};
        glGetShaderInfoLog(s, sizeof(log) - 1, nullptr, log);
        logger->Error("shader compile failed: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

bool Build(Program &p, const char *fragSrc) {
    GLuint vs = Compile(GL_VERTEX_SHADER, kVertexSrc, "");
    GLuint fs = Compile(GL_FRAGMENT_SHADER, fragSrc, kPrecision);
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
        char log[512] = {0};
        glGetProgramInfoLog(p.id, sizeof(log) - 1, nullptr, log);
        logger->Error("program link failed: %s", log);
        glDeleteProgram(p.id);
        p.id = 0;
        return false;
    }
#define U(field, name) p.field = glGetUniformLocation(p.id, name);
    U(uTex, "uTex") U(uScene, "uScene") U(uBlur, "uBlur") U(uTexel, "uTexel") U(uDir, "uDir") U(uTime, "uTime")
    U(uFx, "uFx") U(uBloom, "uBloom") U(uTilt, "uTilt") U(uGrade, "uGrade") U(uGrade2, "uGrade2")
    U(uTint, "uTint") U(uLook, "uLook") U(uMisc, "uMisc") U(uRectCount, "uRectCount") U(uRects, "uRects[0]")
#undef U
    return true;
}

GLuint MakeTexture(int w, int h, GLenum format) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, format, GL_UNSIGNED_BYTE, nullptr);
    return t;
}

void DestroyTargets() {
    if (g_sceneTex) glDeleteTextures(1, &g_sceneTex);
    if (g_blurTex[0]) glDeleteTextures(2, g_blurTex);
    if (g_blurFbo[0]) glDeleteFramebuffers(2, g_blurFbo);
    g_sceneTex = 0;
    g_blurTex[0] = g_blurTex[1] = 0;
    g_blurFbo[0] = g_blurFbo[1] = 0;
    g_w = g_h = 0;
}

bool CreateTargets(int w, int h) {
    DestroyTargets();
    g_w = w;
    g_h = h;
    g_bw = w / 4 > 16 ? w / 4 : 16;
    g_bh = h / 4 > 16 ? h / 4 : 16;

    g_sceneTex = MakeTexture(w, h, g_hasAlpha ? GL_RGBA : GL_RGB);
    for (int i = 0; i < 2; i++) {
        g_blurTex[i] = MakeTexture(g_bw, g_bh, GL_RGBA);
        glGenFramebuffers(1, &g_blurFbo[i]);
        glBindFramebuffer(GL_FRAMEBUFFER, g_blurFbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_blurTex[i], 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            logger->Error("blur framebuffer %d incomplete", i);
            return false;
        }
    }
    return true;
}

bool InitGL() {
    GLint alphaBits = 8;
    glGetIntegerv(GL_ALPHA_BITS, &alphaBits);
    g_hasAlpha = alphaBits > 0;

    if (!Build(g_down, kDownSrc) || !Build(g_blur, kBlurSrc) || !Build(g_comp, kCompositeSrc))
        return false;

    const float quad[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glGenBuffers(1, &g_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);

    p_glBindVertexArrayOES = (void (*)(GLuint))eglGetProcAddress("glBindVertexArrayOES");
    g_hasVao = p_glBindVertexArrayOES != nullptr;
    logger->Info("GL ready (alpha=%d, vao=%d)", g_hasAlpha ? 1 : 0, g_hasVao ? 1 : 0);
    return true;
}

void ResetGL() { // the EGL context changed: every old object is gone with it
    g_down = g_blur = g_comp = Program();
    g_vbo = 0;
    g_sceneTex = 0;
    g_blurTex[0] = g_blurTex[1] = 0;
    g_blurFbo[0] = g_blurFbo[1] = 0;
    g_w = g_h = 0;
    g_glReady = false;
    g_failed = false;
}

// ---------------------------------------------------------------------------------------------------------------
// Saving and restoring the game's GL state around our draw calls
// ---------------------------------------------------------------------------------------------------------------

struct SavedState {
    GLint program, arrayBuf, elemBuf, fbo, activeTex, tex0, tex1, vao;
    GLint viewport[4];
    GLboolean colorMask[4];
    GLboolean scissor, blend, depth, cull, stencil, dither, polyOffset;
    // vertex attribute 0
    GLint a0Enabled, a0Size, a0Type, a0Norm, a0Stride, a0Buf;
    void *a0Ptr;
};

void Save(SavedState &s) {
    glGetIntegerv(GL_CURRENT_PROGRAM, &s.program);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &s.arrayBuf);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &s.elemBuf);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &s.fbo);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &s.activeTex);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.tex0);
    glActiveTexture(GL_TEXTURE1);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.tex1);
    glGetIntegerv(GL_VIEWPORT, s.viewport);
    glGetBooleanv(GL_COLOR_WRITEMASK, s.colorMask);
    s.scissor = glIsEnabled(GL_SCISSOR_TEST);
    s.blend = glIsEnabled(GL_BLEND);
    s.depth = glIsEnabled(GL_DEPTH_TEST);
    s.cull = glIsEnabled(GL_CULL_FACE);
    s.stencil = glIsEnabled(GL_STENCIL_TEST);
    s.dither = glIsEnabled(GL_DITHER);
    s.polyOffset = glIsEnabled(GL_POLYGON_OFFSET_FILL);
    s.vao = 0;
    if (g_hasVao) {
        glGetIntegerv(0x85B5 /* GL_VERTEX_ARRAY_BINDING_OES */, &s.vao);
        p_glBindVertexArrayOES(0);
    }
    glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &s.a0Enabled);
    glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_SIZE, &s.a0Size);
    glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_TYPE, &s.a0Type);
    glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, &s.a0Norm);
    glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &s.a0Stride);
    glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &s.a0Buf);
    s.a0Ptr = nullptr;
    glGetVertexAttribPointerv(0, GL_VERTEX_ATTRIB_ARRAY_POINTER, &s.a0Ptr);
}

void Restore(const SavedState &s) {
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)s.a0Buf);
    if (s.a0Enabled || s.a0Size)
        glVertexAttribPointer(0, s.a0Size ? s.a0Size : 4, (GLenum)(s.a0Type ? s.a0Type : GL_FLOAT), (GLboolean)s.a0Norm,
                              s.a0Stride, s.a0Ptr);
    if (s.a0Enabled)
        glEnableVertexAttribArray(0);
    else
        glDisableVertexAttribArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)s.arrayBuf);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, (GLuint)s.elemBuf);
    if (g_hasVao) p_glBindVertexArrayOES((GLuint)s.vao);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, (GLuint)s.tex1);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, (GLuint)s.tex0);
    glActiveTexture((GLenum)s.activeTex);

    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)s.fbo);
    glViewport(s.viewport[0], s.viewport[1], s.viewport[2], s.viewport[3]);
    glColorMask(s.colorMask[0], s.colorMask[1], s.colorMask[2], s.colorMask[3]);
    auto set = [](GLenum cap, GLboolean on) {
        if (on) glEnable(cap); else glDisable(cap);
    };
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
// The frame
// ---------------------------------------------------------------------------------------------------------------

void DrawQuad() { glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); }

void Bind(GLenum unit, GLuint tex) {
    glActiveTexture(unit);
    glBindTexture(GL_TEXTURE_2D, tex);
}

bool NeedsBlur(const Settings::Data &s) { return s.bloom || s.glow || s.tilt || s.dirt; }

void RunPasses(int w, int h) {
    const Settings::Data s = Settings::g; // snapshot: the UI thread may change values mid-frame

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

    // 1) copy the finished frame
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    Bind(GL_TEXTURE0, g_sceneTex);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);

    // 2) blur chain at quarter resolution (shared by bloom, glow, tilt-shift and lens dirt)
    GLuint blurResult = g_blurTex[0];
    if (NeedsBlur(s)) {
        glViewport(0, 0, g_bw, g_bh);
        glUseProgram(g_down.id);
        Bind(GL_TEXTURE0, g_sceneTex);
        glUniform1i(g_down.uTex, 0);
        glUniform2f(g_down.uTexel, 1.0f / w, 1.0f / h);
        glBindFramebuffer(GL_FRAMEBUFFER, g_blurFbo[0]);
        DrawQuad();

        glUseProgram(g_blur.id);
        glUniform1i(g_blur.uTex, 0);
        const float tx = s.blurRadius / g_bw, ty = s.blurRadius / g_bh;
        for (int i = 0; i < s.blurPasses; i++) {
            glBindFramebuffer(GL_FRAMEBUFFER, g_blurFbo[1]);
            Bind(GL_TEXTURE0, g_blurTex[0]);
            glUniform2f(g_blur.uDir, tx, 0.0f);
            DrawQuad();
            glBindFramebuffer(GL_FRAMEBUFFER, g_blurFbo[0]);
            Bind(GL_TEXTURE0, g_blurTex[1]);
            glUniform2f(g_blur.uDir, 0.0f, ty);
            DrawQuad();
        }
        blurResult = g_blurTex[0];
    }

    // 3) composite straight into the back buffer
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    glUseProgram(g_comp.id);
    Bind(GL_TEXTURE0, g_sceneTex);
    Bind(GL_TEXTURE1, blurResult);
    glUniform1i(g_comp.uScene, 0);
    glUniform1i(g_comp.uBlur, 1);
    glUniform2f(g_comp.uTexel, 1.0f / w, 1.0f / h);
    glUniform1f(g_comp.uTime, (float)(NowMs() * 0.001));

    glUniform4f(g_comp.uFx, s.fxaa ? s.fxaaStrength : 0.0f, s.sharpen ? s.sharpenAmount : 0.0f,
                s.chroma ? s.chromaAmount : 0.0f, s.dither ? 1.0f : 0.0f);
    glUniform4f(g_comp.uBloom, s.bloom ? s.bloomIntensity : 0.0f, s.bloomThreshold, s.bloomSaturation,
                s.glow ? s.glowStrength : 0.0f);
    glUniform4f(g_comp.uTilt, s.tilt ? s.tiltBlur : 0.0f, s.tiltFocus, s.tiltWidth, s.dirt ? s.dirtStrength : 0.0f);
    glUniform4f(g_comp.uGrade, s.exposure, s.contrast, s.brightness, s.saturation);
    glUniform4f(g_comp.uGrade2, s.hue * 0.01745329f, s.gamma, s.shadowLift, (float)s.tonemap);
    glUniform4f(g_comp.uTint, s.tintR, s.tintG, s.tintB, s.tintAmount);
    glUniform4f(g_comp.uLook, s.vignette ? s.vigStrength : 0.0f, s.vigRadius, s.vigSoft, s.grain ? s.grainAmount : 0.0f);
    glUniform4f(g_comp.uMisc, s.scan ? s.scanStrength : 0.0f, (float)w / (float)h, s.grade ? 1.0f : 0.0f, 0.0f);

    float rects[8 * 4] = {0};
    int count = 0;
    if (s.hudProtect) {
        std::lock_guard<std::mutex> lock(g_rectMutex);
        for (int i = 0; i < g_rectCount && i < 8; i++) {
            // top-left origin -> GL origin (bottom-left)
            rects[count * 4 + 0] = g_rects[i].x0;
            rects[count * 4 + 1] = 1.0f - g_rects[i].y1;
            rects[count * 4 + 2] = g_rects[i].x1;
            rects[count * 4 + 3] = 1.0f - g_rects[i].y0;
            count++;
        }
    }
    glUniform1f(g_comp.uRectCount, (float)count);
    glUniform4fv(g_comp.uRects, 8, rects);
    DrawQuad();
}

void ApplyFrame(EGLDisplay dpy, EGLSurface surf) {
    EGLContext ctx = eglGetCurrentContext();
    if (ctx == EGL_NO_CONTEXT) return;
    if (ctx != g_ctx) {
        if (g_ctx != EGL_NO_CONTEXT) logger->Info("EGL context changed -> rebuilding post-fx");
        ResetGL();
        g_ctx = ctx;
    }

    EGLint w = 0, h = 0;
    eglQuerySurface(dpy, surf, EGL_WIDTH, &w);
    eglQuerySurface(dpy, surf, EGL_HEIGHT, &h);
    if (w < 64 || h < 64) return;

    const Settings::Data &s = Settings::g;
    g_stats.active = false;
    if (!s.masterOn || g_failed) return;

    SavedState saved;
    Save(saved);

    if (!g_glReady) {
        g_glReady = InitGL();
        if (!g_glReady) {
            g_failed = true;
            logger->Error("post-fx disabled: shaders did not build on this GPU");
            Restore(saved);
            return;
        }
    }
    if (w != g_w || h != g_h) {
        if (!CreateTargets(w, h)) {
            g_failed = true;
            logger->Error("post-fx disabled: render targets failed");
            Restore(saved);
            return;
        }
        logger->Info("post-fx targets %dx%d (blur %dx%d)", w, h, g_bw, g_bh);
    }

    const double t0 = NowMs();
    RunPasses(w, h);
    g_stats.fxMs = (float)(NowMs() - t0);
    g_stats.active = true;
    g_stats.width = w;
    g_stats.height = h;
    Restore(saved);
}

// ---------------------------------------------------------------------------------------------------------------
// Hook
// ---------------------------------------------------------------------------------------------------------------

EGLBoolean (*orig_eglSwapBuffers)(EGLDisplay, EGLSurface) = nullptr;

EGLBoolean HookedSwap(EGLDisplay dpy, EGLSurface surf) {
    const double now = NowMs();
    if (g_lastSwap > 0.0) {
        const float dt = (float)(now - g_lastSwap);
        g_stats.frameMs = g_stats.frameMs * 0.9f + dt * 0.1f; // smoothed
        g_stats.fps = g_stats.frameMs > 0.01f ? 1000.0f / g_stats.frameMs : 0.0f;
    }
    g_lastSwap = now;

    ApplyFrame(dpy, surf);
    g_stats.failed = g_failed;
    return orig_eglSwapBuffers(dpy, surf);
}

} // namespace

bool Install() {
    void *egl = dlopen("libEGL.so", RTLD_NOW);
    void *target = egl ? dlsym(egl, "eglSwapBuffers") : nullptr;
    if (!target) {
        logger->Error("eglSwapBuffers not found");
        return false;
    }
    if (!aml->Hook(target, (void *)&HookedSwap, (void **)&orig_eglSwapBuffers) || !orig_eglSwapBuffers) {
        logger->Error("hooking eglSwapBuffers failed");
        return false;
    }
    logger->Info("eglSwapBuffers hooked at %p", target);
    return true;
}

void SetProtectedRects(const Rect *rects, int count) {
    std::lock_guard<std::mutex> lock(g_rectMutex);
    g_rectCount = count > 8 ? 8 : count;
    for (int i = 0; i < g_rectCount; i++) g_rects[i] = rects[i];
}

Stats GetStats() { return g_stats; }

} // namespace PostFx
