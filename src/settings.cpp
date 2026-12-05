#include "settings.h"

#include <mod/amlmod.h>
#include <mod/logger.h>

#include <algorithm>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace Settings {

Data g;

const char *const kPresetNames[PRESET_COUNT] = {"Balanced", "Ultra", "Cinematic", "Neon Night", "Vivid", "Off"};

void Defaults() {
#define MOJ_DEF_B(name, def) g.name = def;
#define MOJ_DEF_F(name, def, lo, hi) g.name = def;
#define MOJ_DEF_I(name, def, lo, hi) g.name = def;
    MOJ_SETTINGS(MOJ_DEF_B, MOJ_DEF_F, MOJ_DEF_I)
#undef MOJ_DEF_B
#undef MOJ_DEF_F
#undef MOJ_DEF_I
}

// A preset only touches the look; HUD protector and interface values stay as the player set them.
void ApplyPreset(int preset) {
    const Data keep = g;
    Defaults();
    // everything from hudProtect to the end of the struct (HUD protector, interface, rectangles) is kept
    const size_t tail = offsetof(Data, hudProtect);
    memcpy(reinterpret_cast<char *>(&g) + tail, reinterpret_cast<const char *>(&keep) + tail, sizeof(Data) - tail);

    switch (preset) {
    case PRESET_BALANCED:
        break;
    case PRESET_ULTRA:
        g.bloomIntensity = 0.75f;
        g.blurPasses = 3;
        g.sharpenAmount = 0.5f;
        g.glow = true;
        g.glowStrength = 0.2f;
        g.dirt = true;
        g.dirtStrength = 0.4f;
        g.chroma = true;
        g.chromaAmount = 0.5f;
        g.contrast = 1.12f;
        g.saturation = 1.18f;
        g.tonemap = 2;
        break;
    case PRESET_CINEMATIC:
        g.tilt = true;
        g.tiltBlur = 0.7f;
        g.bloomIntensity = 0.4f;
        g.contrast = 1.15f;
        g.saturation = 0.92f;
        g.tonemap = 2;
        g.vigStrength = 0.55f;
        g.grain = true;
        g.grainAmount = 0.05f;
        g.tintAmount = 0.12f;
        g.tintR = 1.0f;
        g.tintG = 0.62f;
        g.tintB = 0.25f;
        break;
    case PRESET_NEON:
        g.bloomThreshold = 0.5f;
        g.bloomIntensity = 0.95f;
        g.bloomSaturation = 1.4f;
        g.blurPasses = 3;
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
        break;
    case PRESET_VIVID:
        g.bloomIntensity = 0.45f;
        g.contrast = 1.18f;
        g.saturation = 1.35f;
        g.sharpenAmount = 0.5f;
        g.vigStrength = 0.2f;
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
        logger->Error("cannot write %s", IniPath());
        return false;
    }
    fprintf(f, "; AQA-MOJ v1 settings (libMOJFX)\n[MOJFX]\n");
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
