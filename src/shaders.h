#pragma once
// GLSL ES 1.00 sources for AQA-MOJ v1. All written for this project.
// The composite shader is compiled per feature set (#define FX_*), so unused effects cost nothing.

namespace Shaders {

static const char *kVertex = R"(
attribute vec2 aPos;
varying vec2 vUV;
void main() {
    vUV = aPos * 0.5 + 0.5;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

static const char *kPrecision = R"(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
)";

// shared helpers
static const char *kCommon = R"(
varying vec2 vUV;
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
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
float fbm(vec2 p) {
    float a = 0.5;
    float s = 0.0;
    for (int i = 0; i < 4; i++) {
        s += a * vnoise(p);
        p = p * 2.03 + 17.1;
        a *= 0.5;
    }
    return s;
}
)";

// depth helpers (uProj = near, far, tan(half fov x), tan(half fov y)); view space: x right, y up, z forward
static const char *kDepth = R"(
uniform sampler2D uDepth;
uniform vec4 uProj;
float linZ(vec2 uv) {
    float d = texture2D(uDepth, uv).r;
    float zn = d * 2.0 - 1.0;
    return 2.0 * uProj.x * uProj.y / (uProj.y + uProj.x - zn * (uProj.y - uProj.x));
}
vec3 vpos(vec2 uv) {
    float z = linZ(uv);
    vec2 n = uv * 2.0 - 1.0;
    return vec3(n * uProj.zw * z, z);
}
vec3 vnormal(vec2 uv, vec2 t) {
    vec3 p = vpos(uv);
    vec3 xp = vpos(uv + vec2(t.x, 0.0));
    vec3 xm = vpos(uv - vec2(t.x, 0.0));
    vec3 yp = vpos(uv + vec2(0.0, t.y));
    vec3 ym = vpos(uv - vec2(0.0, t.y));
    vec3 dx = abs(xp.z - p.z) < abs(p.z - xm.z) ? xp - p : p - xm;
    vec3 dy = abs(yp.z - p.z) < abs(p.z - ym.z) ? yp - p : p - ym;
    return normalize(cross(dy, dx));
}
)";

static const char *kDown = R"(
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

// dual-filter downsample (centre weighted)
static const char *kDownKawase = R"(
uniform sampler2D uTex;
uniform vec2 uTexel;
void main() {
    vec3 c = texture2D(uTex, vUV).rgb * 4.0
           + texture2D(uTex, vUV + uTexel * vec2(-1.0, -1.0)).rgb
           + texture2D(uTex, vUV + uTexel * vec2( 1.0, -1.0)).rgb
           + texture2D(uTex, vUV + uTexel * vec2(-1.0,  1.0)).rgb
           + texture2D(uTex, vUV + uTexel * vec2( 1.0,  1.0)).rgb;
    gl_FragColor = vec4(c * 0.125, 1.0);
}
)";

// dual-filter upsample, added onto the level below with ONE/ONE blending
static const char *kUp = R"(
uniform sampler2D uTex;
uniform vec2 uTexel;
uniform float uW;
void main() {
    vec2 t = uTexel;
    vec3 s = texture2D(uTex, vUV + vec2(-t.x * 2.0, 0.0)).rgb;
    s += texture2D(uTex, vUV + vec2(-t.x, t.y)).rgb * 2.0;
    s += texture2D(uTex, vUV + vec2(0.0, t.y * 2.0)).rgb;
    s += texture2D(uTex, vUV + vec2(t.x, t.y)).rgb * 2.0;
    s += texture2D(uTex, vUV + vec2(t.x * 2.0, 0.0)).rgb;
    s += texture2D(uTex, vUV + vec2(t.x, -t.y)).rgb * 2.0;
    s += texture2D(uTex, vUV + vec2(0.0, -t.y * 2.0)).rgb;
    s += texture2D(uTex, vUV + vec2(-t.x, -t.y)).rgb * 2.0;
    gl_FragColor = vec4(s * (uW / 12.0), 1.0);
}
)";

// bright pass with soft knee; also the first downsample of the bloom chain
static const char *kBright = R"(
uniform sampler2D uTex;
uniform vec2 uTexel;
uniform vec4 uBr; // threshold, knee, saturation
vec3 thr(vec3 c) {
    float l = max(c.r, max(c.g, c.b));
    float soft = clamp(l - uBr.x + uBr.y, 0.0, 2.0 * uBr.y);
    soft = soft * soft / (4.0 * uBr.y + 0.0001);
    float k = max(soft, l - uBr.x) / max(l, 0.0001);
    return c * k;
}
void main() {
    vec3 c = thr(texture2D(uTex, vUV + uTexel * vec2(-1.0, -1.0)).rgb)
           + thr(texture2D(uTex, vUV + uTexel * vec2( 1.0, -1.0)).rgb)
           + thr(texture2D(uTex, vUV + uTexel * vec2(-1.0,  1.0)).rgb)
           + thr(texture2D(uTex, vUV + uTexel * vec2( 1.0,  1.0)).rgb);
    c *= 0.25;
    c = mix(vec3(luma(c)), c, uBr.z);
    gl_FragColor = vec4(c, 1.0);
}
)";

static const char *kBlur = R"(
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

// screen-space ambient occlusion (half resolution, 12 hemisphere samples)
static const char *kAo = R"(
uniform vec2 uTexel;
uniform vec4 uAO; // radius (m), strength
void main() {
    vec2 uv = vUV;
    if (texture2D(uDepth, uv).r >= 0.99999) { gl_FragColor = vec4(1.0); return; }
    vec3 p = vpos(uv);
    vec3 n = vnormal(uv, uTexel);
    vec3 upv = abs(n.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 t = normalize(cross(upv, n));
    vec3 b = cross(n, t);
    float rot = hash12(gl_FragCoord.xy) * 6.2831853;
    float bias = 0.02 + 0.002 * p.z;
    float occ = 0.0;
    for (int i = 0; i < 12; i++) {
        float fi = float(i);
        float a = fi * 2.399963 + rot;
        float h = (fi + 0.5) / 12.0;
        float rr = sqrt(1.0 - h * h);
        vec3 d = vec3(cos(a) * rr, sin(a) * rr, h);
        float k = (fi + 1.0) / 12.0;
        float sc = 0.2 + 0.8 * k * k;
        vec3 s = p + (t * d.x + b * d.y + n * d.z) * uAO.x * sc;
        if (s.z < uProj.x) continue;
        vec2 suv = (s.xy / s.z) / uProj.zw * 0.5 + 0.5;
        if (suv.x < 0.0 || suv.x > 1.0 || suv.y < 0.0 || suv.y > 1.0) continue;
        float sd = linZ(suv);
        float diff = s.z - sd;
        float range = smoothstep(0.0, 1.0, uAO.x / max(abs(p.z - sd), 0.001));
        if (diff > bias) occ += range;
    }
    float ao = clamp(1.0 - occ / 12.0, 0.0, 1.0);
    ao = pow(ao, uAO.y);
    gl_FragColor = vec4(ao, ao, ao, 1.0);
}
)";

// screen-space reflections on wet ground (half resolution)
// output: rgb = reflected light already weighted by fresnel and wetness, a = wetness (used for darkening)
static const char *kRefl = R"(
uniform sampler2D uScene;
uniform sampler2D uBlur;
uniform vec2 uTexel;
uniform vec3 uUpV;
uniform vec3 uCamR;
uniform vec3 uCamU;
uniform vec3 uCamF;
uniform vec3 uCamP;
uniform vec4 uWet; // coverage, ripple, puddle scale, road only
uniform vec4 uSSR; // steps, max distance, min ground normal, time
void main() {
    vec2 uv = vUV;
    gl_FragColor = vec4(0.0);
    if (texture2D(uDepth, uv).r >= 0.99999) return;
    vec3 p = vpos(uv);
    if (p.z > uSSR.y * 1.6) return;
    vec3 n = vnormal(uv, uTexel);
    float upd = dot(n, uUpV);
    if (upd < uSSR.z - 0.05) return;
    float ground = smoothstep(uSSR.z - 0.05, uSSR.z + 0.03, upd);

    vec3 col = texture2D(uScene, uv).rgb;
    float road = 1.0;
    if (uWet.w > 0.5) {
        float mx = max(col.r, max(col.g, col.b));
        float mn = min(col.r, min(col.g, col.b));
        float sat = (mx - mn) / max(mx, 0.001);
        road = (1.0 - smoothstep(0.22, 0.45, sat)) * (1.0 - smoothstep(0.6, 0.85, luma(col)));
    }
    vec3 wp = uCamP + uCamR * p.x + uCamU * p.y + uCamF * p.z;
    float nz = fbm(wp.xy * uWet.z);
    float thr = 1.0 - uWet.x * 0.9;
    float puddle = smoothstep(thr - 0.10, thr + 0.10, nz);
    float wetness = clamp(max(puddle, uWet.x * 0.45), 0.0, 1.0) * ground * road;
    if (wetness < 0.01) return;

    // animated ripples; puddles are calmer than the merely damp road
    float t = uSSR.w;
    vec2 rp = wp.xy * 3.1;
    vec2 g = vec2(sin(rp.x * 2.1 + t * 3.0) + sin(rp.y * 1.7 - t * 2.3) * 0.7,
                  cos(rp.y * 2.3 + t * 2.7) + cos(rp.x * 1.9 - t * 2.0) * 0.7);
    g += (vec2(vnoise(wp.xy * 9.0 + t * 0.7), vnoise(wp.yx * 9.0 - t * 0.6)) - 0.5) * 2.0;
    vec3 pw = vec3(g, 0.0) * uWet.y * 0.05 * (1.0 - 0.55 * puddle);
    vec3 pv = vec3(dot(pw, uCamR), dot(pw, uCamU), dot(pw, uCamF));
    vec3 nn = normalize(n + pv);

    vec3 v = normalize(p);
    vec3 r = reflect(v, nn);
    float fres = 0.04 + 0.96 * pow(1.0 - clamp(dot(-v, nn), 0.0, 1.0), 5.0);

    vec3 sky = texture2D(uBlur, vec2(0.5, 0.92)).rgb;
    vec3 refl = sky * 0.6;
    if (r.z > 0.02) {
        float steps = uSSR.x;
        float stepL = uSSR.y / steps;
        float jitter = hash12(gl_FragCoord.xy + t);
        float prevT = 0.0;
        float tt = 0.0;
        float hitW = 0.0;
        vec2 huv = uv;
        bool hit = false;
        for (int i = 0; i < 48; i++) {
            if (float(i) >= steps) break;
            tt = stepL * (float(i) + jitter);
            vec3 s = p + r * tt;
            if (s.z <= uProj.x) break;
            vec2 suv = (s.xy / s.z) / uProj.zw * 0.5 + 0.5;
            if (suv.x < 0.0 || suv.x > 1.0 || suv.y < 0.0 || suv.y > 1.0) break;
            float dz = s.z - linZ(suv);
            float thick = max(0.4, stepL * 1.6 + s.z * 0.02);
            if (dz > 0.0 && dz < thick) {
                hit = true;
                huv = suv;
                float lo = prevT;
                float hi = tt;
                for (int k = 0; k < 4; k++) {
                    float mid = (lo + hi) * 0.5;
                    vec3 m = p + r * mid;
                    vec2 muv = (m.xy / m.z) / uProj.zw * 0.5 + 0.5;
                    if (m.z - linZ(muv) > 0.0) { hi = mid; huv = muv; } else { lo = mid; }
                }
                break;
            }
            prevT = tt;
        }
        if (hit) {
            vec2 e = min(huv, 1.0 - huv);
            float ef = smoothstep(0.0, 0.08, min(e.x, e.y));
            float df = 1.0 - smoothstep(0.6, 1.0, tt / uSSR.y);
            hitW = ef * df;
            refl = mix(refl, texture2D(uScene, huv).rgb, hitW);
        }
    }
    float f = fres * mix(0.45, 1.0, puddle);
    gl_FragColor = vec4(refl * f * wetness, wetness);
}
)";

// eye adaptation: average brightness -> exposure (EV), smoothed over time in a 1x1 texture (16 bit packed in RG)
static const char *kExp = R"(
uniform sampler2D uBlur;
uniform sampler2D uPrev;
uniform vec4 uExp; // target, speed, min EV, max EV
float dec(vec4 c) { return (c.r * 255.0 * 256.0 + c.g * 255.0) / 65535.0; }
void main() {
    float sum = 0.0;
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            vec2 uv = 0.1 + 0.8 * ((vec2(float(x), float(y)) + 0.5) / 4.0);
            sum += log2(max(luma(texture2D(uBlur, uv).rgb), 0.002));
        }
    }
    float avg = exp2(sum / 16.0);
    float ev = clamp(log2(uExp.x / avg), uExp.z, uExp.w);
    float prev = dec(texture2D(uPrev, vec2(0.5))) * 8.0 - 4.0;
    float nev = mix(prev, ev, uExp.y);
    float e = clamp((nev + 4.0) / 8.0, 0.0, 1.0);
    float v = floor(e * 65535.0 + 0.5);
    float hi = floor(v / 256.0);
    float lo = v - hi * 256.0;
    gl_FragColor = vec4(hi / 255.0, lo / 255.0, 0.0, 1.0);
}
)";

// final composite: every effect is behind a FX_* define
static const char *kComposite = R"(
uniform sampler2D uScene;
uniform sampler2D uBlur;
uniform sampler2D uBloom;
uniform sampler2D uAOTex;
uniform sampler2D uReflTex;
uniform sampler2D uExpTex;
uniform vec2 uTexel;
uniform float uTime;
uniform float uDbg;
uniform vec4 uFx;     // fxaa strength, sharpen, chroma, fxaa steps
uniform vec4 uBloomP; // bloom intensity, -, glow, dirt
uniform vec4 uTilt;   // blur, focus, width
uniform vec4 uGrade;  // exposure EV, contrast, brightness, saturation
uniform vec4 uGrade2; // hue(rad), gamma, shadow lift, tonemap
uniform vec4 uTint;   // rgb, amount
uniform vec4 uLook;   // vignette, radius, softness, grain
uniform vec4 uMisc;   // scanlines, aspect, -, -
uniform vec4 uLvl;    // black, white
uniform vec4 uCol;    // vibrance, lift, gamma, gain
uniform vec4 uDeb;    // range, iterations, std-dev threshold, weber threshold
uniform vec4 uSplit;  // amount, balance, bleach, sepia
uniform vec4 uMono;   // mono, daltonize type
uniform vec4 uSplitS;
uniform vec4 uSplitH;
uniform vec4 uFog;    // density, start, strength, auto colour
uniform vec4 uFogC;
uniform vec4 uDof;    // focus, range, blur, auto
uniform vec4 uMB;     // amount, samples
uniform vec4 uRays;   // strength, length, flare strength
uniform vec4 uSunS;   // sun uv.xy, visibility
uniform vec3 uSunV;   // sun direction in view space
uniform vec4 uWetC;   // darken, reflection gain
uniform vec3 uUpV;
uniform vec3 uCamR;
uniform vec3 uCamU;
uniform vec3 uCamF;
uniform vec3 uCamP;
uniform vec3 uPrR;
uniform vec3 uPrU;
uniform vec3 uPrF;
uniform vec3 uPrP;
uniform vec4 uAOP;    // ao strength

vec3 scene(vec2 uv) { return texture2D(uScene, uv).rgb; }

#ifdef FX_DEBAND
float permute(float x) { return mod((34.0 * x + 1.0) * x, 289.0); }
float rand41(float x) { return fract(x / 41.0); }
// Deband: algorithm by haasn, ReShade adaptation by JPulowski
vec3 deband(vec2 uv, vec3 ori) {
    vec3 m = vec3(uv + 1.0, fract(uTime) + 1.0);
    float h = permute(permute(permute(m.x) + m.y) + m.z);
    float dir = rand41(permute(h)) * 6.2831853;
    vec2 o = vec2(cos(dir), sin(dir));
    vec2 pt = vec2(0.0);
    for (int i = 1; i <= 4; i++) {
        if (float(i) > uDeb.y) break;
        pt = rand41(h) * uDeb.x * float(i) * uTexel;
        h = permute(h);
    }
    vec3 r0 = scene(uv + pt * o);
    vec3 r1 = scene(uv - pt * o);
    vec3 r2 = scene(uv + pt * vec2(-o.y, o.x));
    vec3 r3 = scene(uv + pt * vec2(o.y, -o.x));
    vec3 mean = (ori + r0 + r1 + r2 + r3) * 0.2;
    vec3 k = abs(ori - mean) + abs(r0 - mean) + abs(r1 - mean) + abs(r2 - mean) + abs(r3 - mean);
    k = k * 0.2 / max(mean, vec3(0.0001));
    vec3 d0 = r0 - ori; vec3 d1 = r1 - ori; vec3 d2 = r2 - ori; vec3 d3 = r3 - ori;
    vec3 sd = sqrt((d0 * d0 + d1 * d1 + d2 * d2 + d3 * d3) * 0.25);
    vec3 outc = (r0 + r1 + r2 + r3) * 0.25;
    bool isFlat = all(lessThanEqual(k, vec3(uDeb.w * uDeb.y))) && all(lessThanEqual(sd, vec3(uDeb.z * uDeb.y)));
    if (!isFlat) return ori;
    float grid = fract(dot(uv, (vec2(1.0) / uTexel) * vec2(1.0 / 16.0, 10.0 / 36.0) + 0.25));
    float shift = 0.25 / 255.0;
    vec3 s = mix(2.0 * vec3(shift, -shift, shift), -2.0 * vec3(shift, -shift, shift), grid);
    return outc + s;
}
#endif

#ifdef FX_FXAA
// edge-aware anti-aliasing in the spirit of FXAA 3.11: edge detection, end-of-edge search, sub-pixel blend
vec3 fxaa(vec2 uv, vec3 rgbM) {
    vec2 t = uTexel;
    float lM = luma(rgbM);
    float lN = luma(scene(uv + vec2(0.0, t.y)));
    float lS = luma(scene(uv - vec2(0.0, t.y)));
    float lE = luma(scene(uv + vec2(t.x, 0.0)));
    float lW = luma(scene(uv - vec2(t.x, 0.0)));
    float mn = min(lM, min(min(lN, lS), min(lE, lW)));
    float mx = max(lM, max(max(lN, lS), max(lE, lW)));
    float range = mx - mn;
    if (range < max(0.0312, mx * 0.125)) return rgbM;
    float lNW = luma(scene(uv + vec2(-t.x, t.y)));
    float lNE = luma(scene(uv + vec2(t.x, t.y)));
    float lSW = luma(scene(uv + vec2(-t.x, -t.y)));
    float lSE = luma(scene(uv + vec2(t.x, -t.y)));
    float eH = abs((lNW + lNE) - 2.0 * lN) + 2.0 * abs((lW + lE) - 2.0 * lM) + abs((lSW + lSE) - 2.0 * lS);
    float eV = abs((lNW + lSW) - 2.0 * lW) + 2.0 * abs((lN + lS) - 2.0 * lM) + abs((lNE + lSE) - 2.0 * lE);
    bool horz = eH >= eV;
    float lNeg = horz ? lS : lW;
    float lPos = horz ? lN : lE;
    float stepLen = horz ? t.y : t.x;
    float g1 = abs(lNeg - lM);
    float g2 = abs(lPos - lM);
    float gradScaled = 0.25 * max(g1, g2);
    float lAvg;
    if (g1 >= g2) { stepLen = -stepLen; lAvg = 0.5 * (lNeg + lM); } else { lAvg = 0.5 * (lPos + lM); }
    vec2 cuv = uv;
    if (horz) cuv.y += stepLen * 0.5; else cuv.x += stepLen * 0.5;
    vec2 off = horz ? vec2(t.x, 0.0) : vec2(0.0, t.y);
    vec2 uv1 = cuv - off;
    vec2 uv2 = cuv + off;
    float e1 = luma(scene(uv1)) - lAvg;
    float e2 = luma(scene(uv2)) - lAvg;
    bool r1 = abs(e1) >= gradScaled;
    bool r2 = abs(e2) >= gradScaled;
    if (!r1) uv1 -= off;
    if (!r2) uv2 += off;
    for (int i = 0; i < 14; i++) {
        if (float(i) >= uFx.w) break;
        if (r1 && r2) break;
        float sp = 1.0 + 0.35 * max(float(i) - 1.0, 0.0);
        if (!r1) { e1 = luma(scene(uv1)) - lAvg; r1 = abs(e1) >= gradScaled; if (!r1) uv1 -= off * sp; }
        if (!r2) { e2 = luma(scene(uv2)) - lAvg; r2 = abs(e2) >= gradScaled; if (!r2) uv2 += off * sp; }
    }
    float d1 = horz ? (uv.x - uv1.x) : (uv.y - uv1.y);
    float d2 = horz ? (uv2.x - uv.x) : (uv2.y - uv.y);
    bool dir1 = d1 < d2;
    float dFinal = min(d1, d2);
    float span = max(d1 + d2, 0.00001);
    float pixelOffset = 0.5 - dFinal / span;
    bool centerSmaller = lM < lAvg;
    bool correct = ((dir1 ? e1 : e2) < 0.0) != centerSmaller;
    float finalOffset = correct ? pixelOffset : 0.0;
    float lAvg2 = (2.0 * (lN + lS + lW + lE) + (lNW + lNE + lSW + lSE)) / 12.0;
    float sub = clamp(abs(lAvg2 - lM) / range, 0.0, 1.0);
    sub = smoothstep(0.0, 1.0, sub);
    sub = sub * sub * 0.75;
    float fo = max(finalOffset, sub);
    vec2 fuv = uv;
    if (horz) fuv.y += fo * stepLen; else fuv.x += fo * stepLen;
    return mix(rgbM, scene(fuv), uFx.x);
}
#endif

#ifdef FX_CAS
// contrast adaptive sharpening (AMD FidelityFX CAS idea: less sharpening where contrast is already high)
vec3 cas(vec2 uv, vec3 c) {
    vec3 a = scene(uv - vec2(0.0, uTexel.y));
    vec3 b = scene(uv - vec2(uTexel.x, 0.0));
    vec3 d = scene(uv + vec2(uTexel.x, 0.0));
    vec3 e = scene(uv + vec2(0.0, uTexel.y));
    vec3 mn = min(min(min(d, e), min(a, b)), c);
    vec3 mx = max(max(max(d, e), max(a, b)), c);
    vec3 amp = sqrt(clamp(min(mn, 2.0 - mx) / max(mx, vec3(0.0001)), 0.0, 1.0));
    float peak = -1.0 / mix(8.0, 5.0, clamp(uFx.y, 0.0, 1.0));
    vec3 w = amp * peak;
    vec3 rcp = 1.0 / (1.0 + 4.0 * w);
    return clamp((c + (a + b + d + e) * w) * rcp, 0.0, 1.0);
}
#endif

#ifdef FX_MBLUR
// camera motion blur: reproject the pixel with last frame's camera
vec3 motionBlur(vec2 uv, vec3 c) {
    vec3 p = vpos(uv);
    vec3 wp = uCamP + uCamR * p.x + uCamU * p.y + uCamF * p.z;
    vec3 q = wp - uPrP;
    vec3 pv = vec3(dot(q, uPrR), dot(q, uPrU), dot(q, uPrF));
    if (pv.z < 0.1) return c;
    vec2 puv = (pv.xy / pv.z) / uProj.zw * 0.5 + 0.5;
    vec2 vel = (uv - puv) * uMB.x;
    float len = length(vel);
    if (len < 0.0006) return c;
    if (len > 0.06) vel *= 0.06 / len;
    vec3 sum = c;
    float w = 1.0;
    for (int i = 1; i < 16; i++) {
        if (float(i) >= uMB.y) break;
        float f = float(i) / uMB.y - 0.5;
        sum += scene(uv + vel * f);
        w += 1.0;
    }
    return sum / w;
}
#endif

#ifdef FX_DALTON
// Daltonize (LMS algorithm from daltonize.org, as ported to ReShade)
vec3 daltonize(vec3 c, float type) {
    float L = 17.8824 * c.r + 43.5161 * c.g + 4.11935 * c.b;
    float M = 3.45565 * c.r + 27.1554 * c.g + 3.86714 * c.b;
    float S = 0.0299566 * c.r + 0.184309 * c.g + 1.46709 * c.b;
    float l; float mm; float s;
    if (type < 1.5)      { l = 2.02344 * M - 2.52581 * S; mm = M; s = S; }
    else if (type < 2.5) { l = L; mm = 0.494207 * L + 1.24827 * S; s = S; }
    else                 { l = L; mm = M; s = -0.395913 * L + 0.801109 * M; }
    vec3 e;
    e.r = 0.0809444479 * l - 0.130504409 * mm + 0.116721066 * s;
    e.g = -0.0102485335 * l + 0.0540193266 * mm - 0.113614708 * s;
    e.b = -0.000365296938 * l - 0.00412161469 * mm + 0.693511405 * s;
    e = c - e;
    return c + vec3(0.0, e.r * 0.7 + e.g, e.r * 0.7 + e.b);
}
#endif

vec3 hable(vec3 x) {
    return ((x * (0.15 * x + 0.05) + 0.004) / (x * (0.15 * x + 0.5) + 0.06)) - 0.0666667;
}

void main() {
    vec2 uv = vUV;
    vec3 orig = scene(uv);
    vec3 c = orig;

#ifdef FX_AUTOEXP
    vec4 et = texture2D(uExpTex, vec2(0.5));
    float ev = ((et.r * 255.0 * 256.0 + et.g * 255.0) / 65535.0) * 8.0 - 4.0;
    c *= exp2(ev);
#endif
#ifdef FX_DEBAND
    c = deband(uv, c);
#endif
#ifdef FX_CHROMA
    {
        vec2 d = uv - 0.5;
        vec2 off = d * dot(d, d) * uFx.z * 0.06;
        c = vec3(scene(uv - off).r, c.g, scene(uv + off).b);
    }
#endif
#ifdef FX_FXAA
    c = fxaa(uv, c);
#endif
#ifdef FX_CAS
    c = cas(uv, c);
#endif
#ifdef FX_MBLUR
    c = motionBlur(uv, c);
#endif
#ifdef FX_SSAO
    {
        vec2 a = uTexel * 2.0;
        float ao = texture2D(uAOTex, uv).r * 0.4 + (texture2D(uAOTex, uv + a).r + texture2D(uAOTex, uv - a).r +
                   texture2D(uAOTex, uv + vec2(a.x, -a.y)).r + texture2D(uAOTex, uv + vec2(-a.x, a.y)).r) * 0.15;
        c *= ao;
    }
#endif
#ifdef FX_WET
    {
        vec4 rf = texture2D(uReflTex, uv);
        c *= 1.0 - uWetC.x * rf.a;
        c += rf.rgb * uWetC.y;
    }
#endif
#ifdef FX_FOG
    {
        float zl = linZ(uv);
        bool sky = texture2D(uDepth, uv).r >= 0.99999;
        float f = sky ? 0.0 : (1.0 - exp(-uFog.x * max(zl - uFog.y, 0.0))) * uFog.z;
        vec3 skyc = texture2D(uBlur, vec2(0.5, 0.92)).rgb;
        vec3 fc = uFog.w > 0.5 ? mix(vec3(luma(skyc)), skyc, 0.8) * 1.05 : uFogC.rgb;
        vec3 vd = normalize(vpos(uv));
        float sd = max(dot(vd, uSunV), 0.0);
        fc += vec3(1.0, 0.82, 0.55) * pow(sd, 6.0) * 0.35 * uSunS.z;
        c = mix(c, fc, clamp(f, 0.0, 1.0));
    }
#endif
#ifdef FX_DOF
    {
        float zl = linZ(uv);
        float focus = uDof.x;
        if (uDof.w > 0.5) {
            focus = (linZ(vec2(0.5)) + linZ(vec2(0.5, 0.53)) + linZ(vec2(0.5, 0.47)) + linZ(vec2(0.53, 0.5)) +
                     linZ(vec2(0.47, 0.5))) * 0.2;
        }
        float coc = smoothstep(0.0, 1.0, abs(zl - focus) / uDof.y) * uDof.z;
        c = mix(c, texture2D(uBlur, uv).rgb, clamp(coc, 0.0, 1.0));
    }
#endif
#ifdef FX_TILT
    {
        float vy = 1.0 - uv.y;
        float m = smoothstep(uTilt.z, uTilt.z + 0.25, abs(vy - uTilt.y)) * uTilt.x;
        c = mix(c, texture2D(uBlur, uv).rgb, m);
    }
#endif
#ifdef FX_BLOOMANY
    vec3 bloomC = texture2D(uBloom, uv).rgb;
#endif
#ifdef FX_BLOOM
    c = 1.0 - (1.0 - clamp(c, 0.0, 1.0)) * (1.0 - clamp(bloomC * uBloomP.x, 0.0, 1.0));
#endif
#ifdef FX_DIRT
    {
        float dirt = vnoise(uv * vec2(7.0, 4.0)) * vnoise(uv * 19.0 + 3.7);
        dirt = smoothstep(0.18, 0.55, dirt);
        c += bloomC * dirt * uBloomP.w * 1.6;
    }
#endif
#ifdef FX_GLOW
    c += texture2D(uBlur, uv).rgb * uBloomP.z * (1.0 - clamp(c, 0.0, 1.0));
#endif
#ifdef FX_RAYS
    {
        vec2 dir = (uSunS.xy - uv) * uRays.y;
        vec3 acc = vec3(0.0);
        float decay = 1.0;
        for (int i = 0; i < 12; i++) {
            acc += texture2D(uBloom, uv + dir * (float(i) / 12.0)).rgb * decay;
            decay *= 0.9;
        }
        float fall = 1.0 - smoothstep(0.0, 1.4, length(uv - uSunS.xy));
        c += acc / 12.0 * uRays.x * uSunS.z * fall * vec3(1.0, 0.9, 0.7) * 2.0;
    }
#endif
#ifdef FX_FLARE
    {
        vec2 ctr = vec2(0.5);
        vec3 fl = vec3(0.0);
        vec2 gv = (ctr - uv) * 0.6;
        for (int i = 0; i < 4; i++) {
            vec2 suv = uv + gv * float(i + 1);
            float w = pow(clamp(1.0 - length(suv - ctr) * 1.4, 0.0, 1.0), 3.0);
            vec3 tint = i == 0 ? vec3(1.0, 0.7, 0.5) : (i == 1 ? vec3(0.5, 0.8, 1.0) : (i == 2 ? vec3(0.8, 1.0, 0.6) : vec3(1.0, 0.6, 0.9)));
            fl += vec3(texture2D(uBloom, suv + vec2(0.003, 0.0)).r, texture2D(uBloom, suv).g, texture2D(uBloom, suv - vec2(0.003, 0.0)).b) * w * tint;
        }
        vec2 hv = normalize(ctr - uv + 0.00001) * 0.42;
        float hw = pow(clamp(1.0 - length(ctr - uv - hv) * 2.2, 0.0, 1.0), 2.0);
        fl += texture2D(uBloom, uv + hv).rgb * hw * 0.6;
        c += fl * uRays.z;
    }
#endif

#ifdef FX_GRADE
    {
        c *= exp2(uGrade.x);
        if (uGrade2.w > 0.5 && uGrade2.w < 1.5) {
            c = c * (1.0 + c / 2.25) / (1.0 + c) * 1.385;
        } else if (uGrade2.w >= 1.5 && uGrade2.w < 2.5) {
            c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14) / 0.804;
        } else if (uGrade2.w >= 2.5) {
            c = hable(c * 2.0) / hable(vec3(6.0));
        }
        c = clamp(c, 0.0, 1.0);
        c = clamp((c - uLvl.x) / max(uLvl.y - uLvl.x, 0.01), 0.0, 1.0);
        c = c * (1.0 - uGrade2.z) + uGrade2.z;
        c = pow(c, vec3(1.0 / uGrade2.y));
        c = (c - 0.5) * uGrade.y + 0.5 + uGrade.z;
        float l = luma(c);
        c = mix(vec3(l), c, uGrade.w);
        if (uCol.x != 0.0) {
            float mx = max(c.r, max(c.g, c.b));
            float sat = mx - min(c.r, min(c.g, c.b));
            c = mix(vec3(luma(c)), c, 1.0 + uCol.x * (1.0 - sat));
        }
        c = pow(clamp(c * uCol.w + uCol.y, 0.0, 1.0), vec3(1.0 / uCol.z));
        float cs = cos(uGrade2.x);
        float sn = sin(uGrade2.x);
        vec3 k = vec3(0.57735);
        c = c * cs + cross(k, c) * sn + k * dot(k, c) * (1.0 - cs);
    }
#endif
#ifdef FX_LOOKS
    {
        float l = luma(c);
        if (uSplit.z > 0.0) { // bleach bypass
            vec3 ov = mix(2.0 * c * l, 1.0 - 2.0 * (1.0 - c) * (1.0 - l), step(0.5, l));
            c = mix(c, ov, uSplit.z);
        }
        if (uSplit.x > 0.0) { // split toning: cool shadows, warm highlights by default
            float wS = 1.0 - smoothstep(uSplit.y - 0.35, uSplit.y + 0.35, l);
            c += ((uSplitS.rgb - 0.5) * wS + (uSplitH.rgb - 0.5) * (1.0 - wS)) * uSplit.x * 0.5;
        }
        if (uSplit.w > 0.0) c = mix(c, vec3(l) * vec3(1.2, 1.0, 0.75), uSplit.w);
        if (uMono.x > 0.0) c = mix(c, vec3(l), uMono.x);
    }
#endif
#ifdef FX_TINT
    c = mix(c, c * (uTint.rgb / max(luma(uTint.rgb), 0.05)), uTint.a);
#endif
#ifdef FX_DALTON
    c = daltonize(clamp(c, 0.0, 1.0), uMono.y);
#endif
#ifdef FX_VIGN
    {
        float dist = length((uv - 0.5) * vec2(uMisc.y, 1.0));
        float v = 1.0 - smoothstep(uLook.y - uLook.z, uLook.y, dist);
        c *= mix(1.0, v, uLook.x);
    }
#endif
#ifdef FX_GRAIN
    c += (hash12(uv * (1.0 / uTexel) + fract(uTime) * 91.7) - 0.5) * uLook.w * (1.0 - 0.5 * luma(c));
#endif
#ifdef FX_SCAN
    c *= 1.0 - uMisc.x * (1.0 - (0.5 + 0.5 * sin(uv.y / uTexel.y * 3.14159))) * 0.5;
#endif
#ifdef FX_DITHER
    c += (hash12(gl_FragCoord.xy) - 0.5) * (1.0 / 255.0);
#endif

#ifdef FX_DEBUG
    if (uDbg > 0.5 && uDbg < 1.5) c = vec3(clamp(linZ(uv) / 80.0, 0.0, 1.0));
    else if (uDbg < 2.5) {
        vec3 n = vnormal(uv, uTexel);
        float up = dot(n, uUpV);
        c = vec3(smoothstep(0.5, 0.95, up)) * vec3(0.3, 1.0, 0.5) + n * 0.1;
    }
    else if (uDbg < 3.5) c = vec3(texture2D(uAOTex, uv).r);
    else c = texture2D(uReflTex, uv).rgb * 2.0 + vec3(texture2D(uReflTex, uv).a * 0.15);
#endif

    gl_FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

} // namespace Shaders
