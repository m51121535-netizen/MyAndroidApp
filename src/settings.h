#pragma once
// AQA-MOJ v7 - all user-tunable values live here.
// One X-macro list drives the struct, the defaults, the ini load/save and the slider ranges.

#define MOJ_SETTINGS(B, F, I)  \
    B(masterOn, true) \
    B(fxaa, true) \
    F(fxaaStrength, 1.0f, 0.0f, 1.0f) \
    I(fxaaQuality, 2, 0, 2) \
    B(sharpen, true) \
    F(sharpenAmount, 0.45f, 0.0f, 1.0f) \
    B(bloom, true) \
    F(bloomThreshold, 0.68f, 0.0f, 0.95f) \
    F(bloomIntensity, 0.5f, 0.0f, 3.0f) \
    F(bloomRadius, 1.0f, 0.4f, 2.0f) \
    F(bloomSaturation, 0.65f, 0.0f, 2.0f) \
    B(glow, false) \
    F(glowStrength, 0.25f, 0.0f, 1.0f) \
    F(blurRadius, 1.6f, 0.5f, 4.0f) \
    I(blurPasses, 3, 1, 6) \
    B(ssao, false) \
    F(ssaoStrength, 1.0f, 0.0f, 2.0f) \
    F(ssaoRadius, 1.2f, 0.2f, 4.0f) \
    B(fog, false) \
    F(fogDensity, 0.012f, 0.0f, 0.06f) \
    F(fogStart, 25.0f, 0.0f, 300.0f) \
    F(fogStrength, 0.65f, 0.0f, 1.0f) \
    B(fogAutoColor, true) \
    F(fogR, 0.70f, 0.0f, 1.0f) \
    F(fogG, 0.78f, 0.0f, 1.0f) \
    F(fogB, 0.90f, 0.0f, 1.0f) \
    B(dof, false) \
    F(dofFocus, 14.0f, 1.0f, 200.0f) \
    F(dofRange, 22.0f, 1.0f, 300.0f) \
    F(dofBlur, 1.0f, 0.0f, 1.0f) \
    B(dofAuto, false) \
    B(mblur, false) \
    F(mblurAmount, 0.6f, 0.0f, 1.5f) \
    I(mblurSamples, 8, 4, 16) \
    B(rays, false) \
    F(raysStrength, 0.55f, 0.0f, 1.5f) \
    F(raysLength, 0.65f, 0.2f, 1.0f) \
    B(flare, false) \
    F(flareStrength, 0.45f, 0.0f, 1.5f) \
    B(autoExp, false) \
    F(eyeTarget, 0.42f, 0.15f, 0.8f) \
    F(eyeSpeed, 0.05f, 0.005f, 0.3f) \
    F(eyeMinEv, -1.0f, -3.0f, 0.0f) \
    F(eyeMaxEv, 1.5f, 0.0f, 3.0f) \
    B(tilt, false) \
    F(tiltFocus, 0.55f, 0.0f, 1.0f) \
    F(tiltWidth, 0.22f, 0.02f, 0.6f) \
    F(tiltBlur, 0.9f, 0.0f, 1.0f) \
    B(dirt, false) \
    F(dirtStrength, 0.6f, 0.0f, 1.5f) \
    B(chroma, false) \
    F(chromaAmount, 0.8f, 0.0f, 3.0f) \
    B(wet, false) \
    F(wetAmount, 0.65f, 0.0f, 1.0f) \
    F(wetDarken, 0.35f, 0.0f, 0.7f) \
    F(wetReflect, 1.0f, 0.0f, 2.0f) \
    F(wetRipple, 0.5f, 0.0f, 1.0f) \
    F(wetPuddleScale, 0.12f, 0.03f, 0.5f) \
    B(wetRoadOnly, true) \
    I(wetSteps, 24, 8, 48) \
    F(wetMaxDist, 60.0f, 10.0f, 200.0f) \
    F(wetNormalMin, 0.85f, 0.6f, 0.99f) \
    B(grade, true) \
    F(exposure, 0.0f, -2.0f, 2.0f) \
    F(contrast, 1.08f, 0.5f, 1.8f) \
    F(brightness, 0.0f, -0.3f, 0.3f) \
    F(saturation, 1.12f, 0.0f, 2.0f) \
    F(hue, 0.0f, -180.0f, 180.0f) \
    F(gamma, 1.0f, 0.6f, 1.6f) \
    F(shadowLift, 0.0f, 0.0f, 0.25f) \
    I(tonemap, 1, 0, 3) \
    F(vibrance, 0.0f, -1.0f, 1.0f) \
    F(lift, 0.0f, -0.2f, 0.2f) \
    F(gammaLgg, 1.0f, 0.5f, 1.8f) \
    F(gain, 1.0f, 0.5f, 1.6f) \
    F(levelBlack, 0.0f, 0.0f, 0.4f) \
    F(levelWhite, 1.0f, 0.6f, 1.0f) \
    F(tintAmount, 0.0f, 0.0f, 1.0f) \
    F(tintR, 0.25f, 0.0f, 1.0f) \
    F(tintG, 1.0f, 0.0f, 1.0f) \
    F(tintB, 0.35f, 0.0f, 1.0f) \
    F(splitAmount, 0.0f, 0.0f, 1.0f) \
    F(splitBalance, 0.5f, 0.0f, 1.0f) \
    F(shadowR, 0.10f, 0.0f, 1.0f) \
    F(shadowG, 0.45f, 0.0f, 1.0f) \
    F(shadowB, 0.60f, 0.0f, 1.0f) \
    F(highR, 1.0f, 0.0f, 1.0f) \
    F(highG, 0.70f, 0.0f, 1.0f) \
    F(highB, 0.40f, 0.0f, 1.0f) \
    F(bleach, 0.0f, 0.0f, 1.0f) \
    F(sepia, 0.0f, 0.0f, 1.0f) \
    F(mono, 0.0f, 0.0f, 1.0f) \
    B(deband, false) \
    F(debandRange, 24.0f, 1.0f, 32.0f) \
    I(debandIter, 1, 1, 4) \
    F(debandT1, 0.007f, 0.0f, 0.1f) \
    F(debandT2, 0.04f, 0.0f, 0.5f) \
    B(dalton, false) \
    I(daltonType, 0, 0, 2) \
    B(vignette, true) \
    F(vigStrength, 0.35f, 0.0f, 1.0f) \
    F(vigRadius, 0.85f, 0.3f, 1.4f) \
    F(vigSoft, 0.55f, 0.05f, 1.0f) \
    B(grain, false) \
    F(grainAmount, 0.06f, 0.0f, 0.3f) \
    B(dither, true) \
    B(scan, false) \
    F(scanStrength, 0.25f, 0.0f, 1.0f) \
    F(uiOpacity, 0.94f, 0.5f, 1.0f) \
    B(showPerf, false) \
    I(debugView, 0, 0, 4)

namespace Settings {

#define MOJ_DECL_B(name, def) bool name;
#define MOJ_DECL_F(name, def, lo, hi) float name;
#define MOJ_DECL_I(name, def, lo, hi) int name;
struct Data {
    MOJ_SETTINGS(MOJ_DECL_B, MOJ_DECL_F, MOJ_DECL_I)
};
#undef MOJ_DECL_B
#undef MOJ_DECL_F
#undef MOJ_DECL_I

// Slider ranges: Settings::Lo_<name> / Settings::Hi_<name>
#define MOJ_RANGE_B(name, def)
#define MOJ_RANGE_F(name, def, lo, hi)                                                                                \
    constexpr float Lo_##name = lo;                                                                                   \
    constexpr float Hi_##name = hi;
#define MOJ_RANGE_I(name, def, lo, hi)                                                                                \
    constexpr int Lo_##name = lo;                                                                                     \
    constexpr int Hi_##name = hi;
MOJ_SETTINGS(MOJ_RANGE_B, MOJ_RANGE_F, MOJ_RANGE_I)
#undef MOJ_RANGE_B
#undef MOJ_RANGE_F
#undef MOJ_RANGE_I

extern Data g; // live values (written by the UI thread, read by the render thread; tearing is harmless)

enum Preset { PRESET_BALANCED = 0, PRESET_ULTRA, PRESET_CINEMATIC, PRESET_NEON, PRESET_VIVID, PRESET_REALISTIC, PRESET_WETNIGHT, PRESET_OFF, PRESET_COUNT };
extern const char *const kPresetNames[PRESET_COUNT];

void Defaults();
void ApplyPreset(int preset);
bool Load(); // reads MOJFX.ini, missing keys keep their defaults
bool Save(); // writes MOJFX.ini
const char *IniPath();

} // namespace Settings
