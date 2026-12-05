#pragma once
// AQA-MOJ v1 - all user-tunable values live here.
// One X-macro list drives the struct, the defaults, the ini load/save and the slider ranges.

#define MOJ_SETTINGS(B, F, I)                                                                                         \
    /* master */                                                                                                      \
    B(masterOn, true)                                                                                                 \
    /* anti-alias / sharpen */                                                                                        \
    B(fxaa, true)                                                                                                     \
    F(fxaaStrength, 0.75f, 0.0f, 1.0f)                                                                                \
    B(sharpen, true)                                                                                                  \
    F(sharpenAmount, 0.35f, 0.0f, 1.5f)                                                                               \
    /* bloom / glow */                                                                                                \
    B(bloom, true)                                                                                                    \
    F(bloomThreshold, 0.62f, 0.0f, 0.95f)                                                                             \
    F(bloomIntensity, 0.55f, 0.0f, 2.0f)                                                                              \
    F(bloomSaturation, 1.10f, 0.0f, 2.0f)                                                                             \
    F(blurRadius, 1.2f, 0.5f, 3.0f)                                                                                   \
    I(blurPasses, 2, 1, 4)                                                                                            \
    B(glow, false)                                                                                                    \
    F(glowStrength, 0.25f, 0.0f, 1.0f)                                                                                \
    /* tilt-shift (fake depth of field, no depth buffer needed) */                                                    \
    B(tilt, false)                                                                                                    \
    F(tiltFocus, 0.55f, 0.0f, 1.0f)                                                                                   \
    F(tiltWidth, 0.22f, 0.02f, 0.6f)                                                                                  \
    F(tiltBlur, 0.90f, 0.0f, 1.0f)                                                                                    \
    /* lens */                                                                                                        \
    B(dirt, false)                                                                                                    \
    F(dirtStrength, 0.60f, 0.0f, 1.5f)                                                                                \
    B(chroma, false)                                                                                                  \
    F(chromaAmount, 0.80f, 0.0f, 3.0f)                                                                                \
    /* colour grade */                                                                                                \
    B(grade, true)                                                                                                    \
    F(exposure, 0.0f, -2.0f, 2.0f)                                                                                    \
    F(contrast, 1.08f, 0.5f, 1.8f)                                                                                    \
    F(brightness, 0.0f, -0.3f, 0.3f)                                                                                  \
    F(saturation, 1.12f, 0.0f, 2.0f)                                                                                  \
    F(hue, 0.0f, -180.0f, 180.0f)                                                                                     \
    F(gamma, 1.0f, 0.6f, 1.6f)                                                                                        \
    F(shadowLift, 0.0f, 0.0f, 0.25f)                                                                                  \
    I(tonemap, 1, 0, 2)                                                                                               \
    F(tintAmount, 0.0f, 0.0f, 1.0f)                                                                                   \
    F(tintR, 0.25f, 0.0f, 1.0f)                                                                                       \
    F(tintG, 1.00f, 0.0f, 1.0f)                                                                                       \
    F(tintB, 0.35f, 0.0f, 1.0f)                                                                                       \
    /* look */                                                                                                        \
    B(vignette, true)                                                                                                 \
    F(vigStrength, 0.35f, 0.0f, 1.0f)                                                                                 \
    F(vigRadius, 0.85f, 0.3f, 1.4f)                                                                                   \
    F(vigSoft, 0.55f, 0.05f, 1.0f)                                                                                    \
    B(grain, false)                                                                                                   \
    F(grainAmount, 0.06f, 0.0f, 0.3f)                                                                                 \
    B(dither, true)                                                                                                   \
    B(scan, false)                                                                                                    \
    F(scanStrength, 0.25f, 0.0f, 1.0f)                                                                                \
    /* HUD protector */                                                                                               \
    B(hudProtect, true)                                                                                               \
    B(protRadar, true)                                                                                                \
    B(protStats, true)                                                                                                \
    B(protTouch, false)                                                                                               \
    /* interface */                                                                                                   \
    F(uiOpacity, 0.94f, 0.5f, 1.0f)                                                                                   \
    B(showPerf, false)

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

enum Preset { PRESET_BALANCED = 0, PRESET_ULTRA, PRESET_CINEMATIC, PRESET_NEON, PRESET_VIVID, PRESET_OFF, PRESET_COUNT };
extern const char *const kPresetNames[PRESET_COUNT];

void Defaults();
void ApplyPreset(int preset);
bool Load(); // reads MOJFX.ini, missing keys keep their defaults
bool Save(); // writes MOJFX.ini
const char *IniPath();

} // namespace Settings
