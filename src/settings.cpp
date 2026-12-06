#include "settings.h"

#include <mod/amlmod.h>
#include <mod/logger.h>
#include "mojlog.h"

#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace Settings {

Data g;

const char *const kPresetNames[PRESET_COUNT] = {"Balanced", "Ultra",      "Cinematic",  "Neon Night",
                                                "Vivid",    "Realistic+", "Wet Night",  "Off"};

void Defaults() {
#define MOJ_DEF_B(name, def) g.name = def;
#define MOJ_DEF_F(name, def, lo, hi) g.name = def;
#define MOJ_DEF_I(name, def, lo, hi) g.name = def;
    MOJ_SETTINGS(MOJ_DEF_B, MOJ_DEF_F, MOJ_DEF_I)
#undef MOJ_DEF_B
#undef MOJ_DEF_F
#undef MOJ_DEF_I
}

// A preset only touches the look; interface values stay as the player set them.
void ApplyPreset(int preset) {
    const Data keep = g;
    Defaults();
    g.uiOpacity = keep.uiOpacity;
    g.showPerf = keep.showPerf;
    g.debugView = 0;

    switch (preset) {
    case PRESET_BALANCED:
        break;
    case PRESET_ULTRA:
        g.bloomIntensity = 1.3f;
        g.bloomRadius = 1.3f;
        g.blurPasses = 4;
        g.sharpenAmount = 0.6f;
        g.glow = true;
        g.glowStrength = 0.2f;
        g.dirt = true;
        g.dirtStrength = 0.4f;
        g.flare = true;
        g.ssao = true;
        g.contrast = 1.12f;
        g.saturation = 1.18f;
        g.tonemap = 2;
        break;
    case PRESET_CINEMATIC:
        g.dof = true;
        g.dofBlur = 0.8f;
        g.bloomIntensity = 0.7f;
        g.contrast = 1.15f;
        g.saturation = 0.92f;
        g.tonemap = 2;
        g.vigStrength = 0.55f;
        g.grain = true;
        g.grainAmount = 0.05f;
        g.splitAmount = 0.35f;
        g.mblur = true;
        g.mblurAmount = 0.5f;
        break;
    case PRESET_NEON:
        g.bloomThreshold = 0.45f;
        g.bloomIntensity = 1.8f;
        g.bloomRadius = 1.4f;
        g.bloomSaturation = 1.5f;
        g.blurPasses = 4;
        g.chroma = true;
        g.chromaAmount = 1.0f;
        g.contrast = 1.2f;
        g.saturation = 1.3f;
        g.hue = 8.0f;
        g.tintAmount = 0.25f;
        g.tintR = 0.55f;
        g.tintG = 0.2f;
        g.tintB = 1.0f;
        g.vigStrength = 0.5f;
        g.flare = true;
        break;
    case PRESET_VIVID:
        g.bloomIntensity = 0.8f;
        g.contrast = 1.18f;
        g.saturation = 1.35f;
        g.vibrance = 0.3f;
        g.sharpenAmount = 0.6f;
        g.vigStrength = 0.2f;
        break;
    case PRESET_REALISTIC:
        // a filmic, physically-minded look: soft bloom, ambient occlusion, haze, light shafts, auto exposure
        g.ssao = true;
        g.ssaoStrength = 1.0f;
        g.fog = true;
        g.fogStrength = 0.55f;
        g.rays = true;
        g.raysStrength = 0.45f;
        g.flare = true;
        g.flareStrength = 0.3f;
        g.autoExp = true;
        g.mblur = true;
        g.mblurAmount = 0.5f;
        g.dof = true;
        g.dofBlur = 0.6f;
        g.bloomIntensity = 0.85f;
        g.bloomRadius = 1.2f;
        g.blurPasses = 3;
        g.tonemap = 2;
        g.contrast = 1.1f;
        g.saturation = 1.05f;
        g.splitAmount = 0.2f;
        g.grain = true;
        g.grainAmount = 0.03f;
        g.vigStrength = 0.4f;
        g.deband = true;
        break;
    case PRESET_WETNIGHT:
        g.wet = true;
        g.wetAmount = 0.8f;
        g.wetDarken = 0.4f;
        g.wetReflect = 1.3f;
        g.ssao = true;
        g.bloomThreshold = 0.5f;
        g.bloomIntensity = 1.5f;
        g.bloomRadius = 1.3f;
        g.flare = true;
        g.rays = true;
        g.fog = true;
        g.fogStrength = 0.4f;
        g.tonemap = 2;
        g.contrast = 1.15f;
        g.saturation = 1.1f;
        g.splitAmount = 0.45f;
        g.vigStrength = 0.5f;
        g.mblur = true;
        break;
    case PRESET_OFF:
        g.masterOn = false;
        break;
    default:
        break;
    }
}

const char *IniPath() {
    static char path[512];
    if (!path[0]) {
        const char *dir = aml ? aml->GetConfigPath() : nullptr;
        snprintf(path, sizeof(path), "%s/MOJFX.ini", dir ? dir : ".");
    }
    return path;
}

bool Save() {
    FILE *f = fopen(IniPath(), "w");
    if (!f) {
        LOGE("cannot write %s", IniPath());
        return false;
    }
    fprintf(f, "; AQA-MOJ v4 settings (libMOJFX)\n[MOJFX]\n");
#define MOJ_SAVE_B(name, def) fprintf(f, #name "=%d\n", g.name ? 1 : 0);
#define MOJ_SAVE_F(name, def, lo, hi) fprintf(f, #name "=%.4f\n", (double)g.name);
#define MOJ_SAVE_I(name, def, lo, hi) fprintf(f, #name "=%d\n", g.name);
    MOJ_SETTINGS(MOJ_SAVE_B, MOJ_SAVE_F, MOJ_SAVE_I)
#undef MOJ_SAVE_B
#undef MOJ_SAVE_F
#undef MOJ_SAVE_I
    fclose(f);
    return true;
}

bool Load() {
    Defaults();
    FILE *f = fopen(IniPath(), "r");
    if (!f)
        return false;

    char line[160];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq || line[0] == ';' || line[0] == '[')
            continue;
        *eq = 0;
        const char *key = line;
        const char *val = eq + 1;
#define MOJ_LOAD_B(name, def)                                                                                         \
    if (!strcmp(key, #name))                                                                                          \
        g.name = atoi(val) != 0;                                                                                      \
    else
#define MOJ_LOAD_F(name, def, lo, hi)                                                                                 \
    if (!strcmp(key, #name))                                                                                          \
        g.name = std::clamp((float)atof(val), (float)(lo), (float)(hi));                                              \
    else
#define MOJ_LOAD_I(name, def, lo, hi)                                                                                 \
    if (!strcmp(key, #name))                                                                                          \
        g.name = std::clamp(atoi(val), (int)(lo), (int)(hi));                                                         \
    else
        MOJ_SETTINGS(MOJ_LOAD_B, MOJ_LOAD_F, MOJ_LOAD_I) {}
#undef MOJ_LOAD_B
#undef MOJ_LOAD_F
#undef MOJ_LOAD_I
    }
    fclose(f);
    return true;
}

} // namespace Settings
