#include "ui.h"

#include "postfx.h"
#include "settings.h"

#include <mod/logger.h>
#include <mod/thirdparty/imgui/imgui.h>
#include <plugin-sdk/game_sa/engine/MobileMenu.h>
#include <plugin-sdk/game_sa/engine/RsGlobal.h>

#include <algorithm>
#include <math.h>
#include <stdio.h>

namespace {

// ---- palette -------------------------------------------------------------------------------------------------
const ImVec4 kGreen(0.224f, 1.000f, 0.078f, 1.0f);  // phosphor green  #39FF14 (accent)
const ImVec4 kBlue(0.930f, 0.960f, 0.930f, 1.0f);   // soft white (secondary text / highlights)
const ImVec4 kPurple(0.300f, 0.340f, 0.300f, 1.0f); // grey-green (borders / inactive)
const ImVec4 kBg(0.030f, 0.032f, 0.034f, 1.0f);     // near black
const ImVec4 kPanel(0.050f, 0.054f, 0.056f, 1.0f);
const ImVec4 kText(0.93f, 0.95f, 0.93f, 1.0f);

ImVec4 A(ImVec4 c, float a) { c.w = a; return c; }
ImU32 U(ImVec4 c) { return ImGui::ColorConvertFloat4ToU32(c); }

bool g_open = false;
bool g_styled = false;
int g_page = 0;
float g_scale = 1.0f;
ImVec2 g_btnPos(-1, -1);
bool g_btnDragging = false;
ImVec2 g_menuPos, g_menuSize, g_btnRectMin, g_btnRectMax, g_perfPos, g_perfSize;
bool g_havePerf = false;
bool g_haveMenuRect = false;
int g_saveFlash = 0;

const char *kPages[] = {"GRAPHICS", "REALISM", "COLOR", "LOOK", "PRESETS", "SYSTEM"};
const char *kTonemap[] = {"Off", "Soft (Reinhard)", "Filmic (ACES)", "Filmic (Hable)"};

void ApplyStyle(float s) {
    ImGuiStyle &st = ImGui::GetStyle();
    st = ImGuiStyle();
    st.WindowRounding = 16.0f * s;
    st.ChildRounding = 10.0f * s;
    st.FrameRounding = 8.0f * s;
    st.GrabRounding = 8.0f * s;
    st.PopupRounding = 8.0f * s;
    st.WindowBorderSize = 1.5f * s;
    st.FrameBorderSize = 1.0f * s;
    st.WindowPadding = ImVec2(12 * s, 12 * s);
    st.FramePadding = ImVec2(10 * s, 8 * s);
    st.ItemSpacing = ImVec2(10 * s, 10 * s);
    st.GrabMinSize = 22.0f * s;
    st.ScrollbarSize = 20.0f * s;
    st.ScrollbarRounding = 10.0f * s;

    ImVec4 *c = st.Colors;
    c[ImGuiCol_Text] = kText;
    c[ImGuiCol_TextDisabled] = A(kBlue, 0.45f);
    c[ImGuiCol_WindowBg] = kBg;
    c[ImGuiCol_ChildBg] = ImVec4(0,0,0,0);
    c[ImGuiCol_PopupBg] = kBg;
    c[ImGuiCol_Border] = A(kPurple, 0.55f);
    c[ImGuiCol_FrameBg] = A(kBlue, 0.10f);
    c[ImGuiCol_FrameBgHovered] = A(kBlue, 0.16f);
    c[ImGuiCol_FrameBgActive] = A(kBlue, 0.22f);
    c[ImGuiCol_TitleBg] = kBg;
    c[ImGuiCol_TitleBgActive] = kPanel;
    c[ImGuiCol_CheckMark] = kGreen;
    c[ImGuiCol_SliderGrab] = kBlue;
    c[ImGuiCol_SliderGrabActive] = kGreen;
    c[ImGuiCol_Button] = A(kBlue, 0.10f);
    c[ImGuiCol_ButtonHovered] = A(kGreen, 0.25f);
    c[ImGuiCol_ButtonActive] = A(kGreen, 0.45f);
    c[ImGuiCol_Header] = A(kGreen, 0.18f);
    c[ImGuiCol_HeaderHovered] = A(kGreen, 0.28f);
    c[ImGuiCol_HeaderActive] = A(kGreen, 0.40f);
    c[ImGuiCol_Separator] = A(kPurple, 0.6f);
    c[ImGuiCol_ScrollbarBg] = A(kBg, 0.6f);
    c[ImGuiCol_ScrollbarGrab] = A(kPurple, 0.8f);
    c[ImGuiCol_ScrollbarGrabHovered] = kBlue;
    c[ImGuiCol_ScrollbarGrabActive] = kGreen;
}

// ---- widgets ---------------------------------------------------------------------------------------------------

void SectionTitle(const char *t, ImVec4 col = kBlue) {
    (void)col;
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, A(kGreen, 0.95f));
    ImGui::TextUnformatted(t);
    ImGui::PopStyleColor();
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    dl->AddRectFilled(ImVec2(p.x, p.y - 3 * g_scale), ImVec2(p.x + w, p.y - 2 * g_scale), U(A(kPurple, 0.6f)));
}

// A full-width row: label on the left, "<  On  >" style value on the right. The whole row is the tap target.
bool Toggle(const char *label, bool *v) {
    ImGui::PushID(label);
    const float w = ImGui::GetContentRegionAvail().x, h = 46.0f * g_scale;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("##row", ImVec2(w, h));
    if (clicked) *v = !*v;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    if (ImGui::IsItemActive() || ImGui::IsItemHovered())
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), U(A(kBlue, ImGui::IsItemActive() ? 0.12f : 0.06f)), 8 * g_scale);
    const float ty = p.y + (h - ImGui::GetFontSize()) * 0.5f;
    dl->AddText(ImVec2(p.x + 12 * g_scale, ty), U(kText), label);
    const char *val = *v ? "On" : "Off";
    const ImVec2 vs = ImGui::CalcTextSize(val);
    const float cx = p.x + w - 70 * g_scale;
    dl->AddText(ImVec2(cx - vs.x * 0.5f, ty), U(*v ? kGreen : A(kText, 0.5f)), val);
    dl->AddText(ImVec2(cx - 42 * g_scale, ty), U(A(kText, 0.4f)), "<");
    dl->AddText(ImVec2(cx + 36 * g_scale, ty), U(A(kText, 0.4f)), ">");
    if (*v) dl->AddRectFilled(ImVec2(p.x, p.y + 8 * g_scale), ImVec2(p.x + 3 * g_scale, p.y + h - 8 * g_scale), U(kGreen));
    ImGui::PopID();
    return clicked;
}

bool Slider(const char *label, float *v, float lo, float hi, const char *fmt = "%.2f") {
    ImGui::PushID(label);
    const float w = ImGui::GetContentRegionAvail().x;
    ImGui::AlignTextToFramePadding();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 12 * g_scale);
    ImGui::TextUnformatted(label);
    ImGui::SameLine(w * 0.46f);
    ImGui::SetNextItemWidth(-1);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, A(kBlue, 0.14f));
    const bool r = ImGui::SliderFloat("##v", v, lo, hi, fmt);
    ImGui::PopStyleColor();
    ImGui::PopID();
    return r;
}

bool SliderI(const char *label, int *v, int lo, int hi) {
    ImGui::PushID(label);
    const float w = ImGui::GetContentRegionAvail().x;
    ImGui::AlignTextToFramePadding();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 12 * g_scale);
    ImGui::TextUnformatted(label);
    ImGui::SameLine(w * 0.46f);
    ImGui::SetNextItemWidth(-1);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, A(kBlue, 0.14f));
    const bool r = ImGui::SliderInt("##v", v, lo, hi);
    ImGui::PopStyleColor();
    ImGui::PopID();
    return r;
}

#define SL(name, label) Slider(label, &s.name, Settings::Lo_##name, Settings::Hi_##name)

// ---- pages -------------------------------------------------------------------------------------------------------

void DepthNote() {
    if (!PostFx::GetStats().depthOk)
        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.3f, 1.0f), "Needs the depth buffer (not available yet / not supported).");
}

void PageGraphics(Settings::Data &s) {
    SectionTitle("ANTI-ALIAS & SHARPNESS", kGreen);
    Toggle("FXAA (edge search)", &s.fxaa);
    if (s.fxaa) {
        SL(fxaaStrength, "Strength");
        SliderI("Quality (0 fast - 2 best)", &s.fxaaQuality, Settings::Lo_fxaaQuality, Settings::Hi_fxaaQuality);
    }
    Toggle("Sharpen (contrast adaptive)", &s.sharpen);
    if (s.sharpen) SL(sharpenAmount, "Amount");
    Toggle("Deband (ReShade)", &s.deband);
    if (s.deband) {
        SL(debandRange, "Radius");
        SliderI("Iterations", &s.debandIter, Settings::Lo_debandIter, Settings::Hi_debandIter);
        SL(debandT1, "Std-dev threshold");
        SL(debandT2, "Weber threshold");
    }

    SectionTitle("BLOOM & BLUR", kBlue);
    Toggle("Bloom (multi-level, wide)", &s.bloom);
    if (s.bloom) {
        SL(bloomThreshold, "Threshold");
        SL(bloomIntensity, "Intensity");
        SL(bloomRadius, "Spread");
        SL(bloomSaturation, "Bloom colour");
    }
    Toggle("Soft glow", &s.glow);
    if (s.glow) SL(glowStrength, "Glow strength");
    SL(blurRadius, "Blur radius");
    SliderI("Blur passes", &s.blurPasses, Settings::Lo_blurPasses, Settings::Hi_blurPasses);

    SectionTitle("LENS", kPurple);
    Toggle("Lens flare", &s.flare);
    if (s.flare) SL(flareStrength, "Flare strength");
    Toggle("Lens dirt", &s.dirt);
    if (s.dirt) SL(dirtStrength, "Dirt strength");
    Toggle("Chromatic aberration", &s.chroma);
    if (s.chroma) SL(chromaAmount, "Aberration");
    Toggle("Tilt-shift", &s.tilt);
    if (s.tilt) {
        SL(tiltFocus, "Focus line");
        SL(tiltWidth, "Sharp band");
        SL(tiltBlur, "Blur amount");
    }
}

void PageRealism(Settings::Data &s) {
    DepthNote();
    SectionTitle("WET ROADS & REFLECTIONS", kGreen);
    Toggle("Wet roads + screen-space reflections", &s.wet);
    if (s.wet) {
        SL(wetAmount, "Wetness / puddle coverage");
        SL(wetDarken, "Wet darkening");
        SL(wetReflect, "Reflection strength");
        SL(wetRipple, "Ripples");
        SL(wetPuddleScale, "Puddle size (smaller = bigger)");
        SL(wetMaxDist, "Reflection distance (m)");
        SliderI("Ray steps (quality)", &s.wetSteps, Settings::Lo_wetSteps, Settings::Hi_wetSteps);
        SL(wetNormalMin, "Flat-ground threshold");
        Toggle("Roads only (dark, low-colour surfaces)", &s.wetRoadOnly);
    }

    SectionTitle("DEPTH EFFECTS", kBlue);
    Toggle("SSAO (contact shadows)", &s.ssao);
    if (s.ssao) {
        SL(ssaoStrength, "Strength");
        SL(ssaoRadius, "Radius (m)");
    }
    Toggle("Atmospheric fog / haze", &s.fog);
    if (s.fog) {
        SL(fogDensity, "Density");
        SL(fogStart, "Start distance (m)");
        SL(fogStrength, "Strength");
        Toggle("Colour from the sky", &s.fogAutoColor);
        if (!s.fogAutoColor) {
            SL(fogR, "Fog red");
            SL(fogG, "Fog green");
            SL(fogB, "Fog blue");
        }
    }
    Toggle("Depth of field", &s.dof);
    if (s.dof) {
        Toggle("Auto focus (screen centre)", &s.dofAuto);
        if (!s.dofAuto) SL(dofFocus, "Focus distance (m)");
        SL(dofRange, "Sharp range (m)");
        SL(dofBlur, "Blur amount");
    }
    Toggle("Camera motion blur", &s.mblur);
    if (s.mblur) {
        SL(mblurAmount, "Amount");
        SliderI("Samples", &s.mblurSamples, Settings::Lo_mblurSamples, Settings::Hi_mblurSamples);
    }

    SectionTitle("LIGHT", kPurple);
    Toggle("Sun light shafts", &s.rays);
    if (s.rays) {
        SL(raysStrength, "Strength");
        SL(raysLength, "Length");
    }
    Toggle("Auto exposure (eye adaptation)", &s.autoExp);
    if (s.autoExp) {
        SL(eyeTarget, "Target brightness");
        SL(eyeSpeed, "Adaptation speed");
        SL(eyeMinEv, "Darkest correction (EV)");
        SL(eyeMaxEv, "Brightest correction (EV)");
    }
}

void PageColor(Settings::Data &s) {
    Toggle("Colour grading", &s.grade);
    if (s.grade) {
        SectionTitle("TONE", kGreen);
        SL(exposure, "Exposure (EV)");
        SL(contrast, "Contrast");
        SL(brightness, "Brightness");
        SL(saturation, "Saturation");
        SL(vibrance, "Vibrance");
        SL(hue, "Hue shift");
        SL(gamma, "Gamma");
        SL(shadowLift, "Shadow lift");
        ImGui::TextUnformatted("Tonemapper");
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##tonemap", &s.tonemap, kTonemap, 4);
        SectionTitle("LIFT / GAMMA / GAIN & LEVELS", kBlue);
        SL(lift, "Lift");
        SL(gammaLgg, "Gamma (LGG)");
        SL(gain, "Gain");
        SL(levelBlack, "Levels: black point");
        SL(levelWhite, "Levels: white point");
    }
    SectionTitle("FILM LOOKS", kPurple);
    SL(splitAmount, "Split toning");
    if (s.splitAmount > 0.0f) {
        SL(splitBalance, "Balance");
        SL(shadowR, "Shadow red");
        SL(shadowG, "Shadow green");
        SL(shadowB, "Shadow blue");
        SL(highR, "Highlight red");
        SL(highG, "Highlight green");
        SL(highB, "Highlight blue");
    }
    SL(bleach, "Bleach bypass");
    SL(sepia, "Sepia");
    SL(mono, "Black & white");
    Toggle("Daltonize (colour-blind help)", &s.dalton);
    if (s.dalton) {
        static const char *types[] = {"Protanopia", "Deuteranopia", "Tritanopia"};
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##dtype", &s.daltonType, types, 3);
    }

    SectionTitle("TINT", kBlue);
    SL(tintAmount, "Tint amount");
    if (s.tintAmount > 0.0f) {
        ImGui::ColorButton("##tintprev", ImVec4(s.tintR, s.tintG, s.tintB, 1.0f), 0, ImVec2(-1, 28 * g_scale));
        SL(tintR, "Red");
        SL(tintG, "Green");
        SL(tintB, "Blue");
        const struct { const char *n; float r, g, b; } q[] = {{"Phosphor", 0.22f, 1.0f, 0.08f},
                                                              {"Sky", 0.30f, 0.82f, 1.0f},
                                                              {"Neon", 0.69f, 0.15f, 1.0f},
                                                              {"Sunset", 1.0f, 0.55f, 0.2f}};
        for (int i = 0; i < 4; i++) {
            if (i) ImGui::SameLine();
            if (ImGui::Button(q[i].n, ImVec2(0, 38 * g_scale))) { s.tintR = q[i].r; s.tintG = q[i].g; s.tintB = q[i].b; }
        }
    }
}

void PageLook(Settings::Data &s) {
    SectionTitle("VIGNETTE", kGreen);
    Toggle("Vignette", &s.vignette);
    if (s.vignette) {
        SL(vigStrength, "Strength");
        SL(vigRadius, "Radius");
        SL(vigSoft, "Softness");
    }
    SectionTitle("FILM", kBlue);
    Toggle("Film grain", &s.grain);
    if (s.grain) SL(grainAmount, "Grain amount");
    Toggle("Anti-banding dither", &s.dither);
    Toggle("CRT scanlines", &s.scan);
    if (s.scan) SL(scanStrength, "Scanline strength");
}

void PagePresets(Settings::Data &) {
    SectionTitle("QUICK LOOKS", kGreen);
    ImGui::TextColored(A(kText, 0.7f), "A preset replaces the look. Menu opacity and the FPS overlay stay as set.");
    const ImVec4 cols[] = {kGreen, kBlue, kPurple};
    for (int i = 0; i < Settings::PRESET_COUNT; i++) {
        ImGui::PushStyleColor(ImGuiCol_Border, A(cols[i % 3], 0.9f));
        if (ImGui::Button(Settings::kPresetNames[i], ImVec2(-1, 56 * g_scale))) Settings::ApplyPreset(i);
        ImGui::PopStyleColor();
    }
}

void PageSystem(Settings::Data &s) {
    SectionTitle("PROFILE", kGreen);
    if (ImGui::Button("Save settings", ImVec2(-1, 56 * g_scale))) {
        if (Settings::Save()) g_saveFlash = 180;
    }
    if (g_saveFlash > 0) { g_saveFlash--; ImGui::TextColored(kGreen, "Saved to AQA.MOJ/MOJFX.ini"); }
    if (ImGui::Button("Reset to defaults", ImVec2(-1, 48 * g_scale))) Settings::ApplyPreset(Settings::PRESET_BALANCED);

    SectionTitle("INTERFACE", kBlue);
    SL(uiOpacity, "Menu opacity");
    Toggle("Show performance overlay", &s.showPerf);

    SectionTitle("DEBUG VIEW", kPurple);
    static const char *dbg[] = {"Off", "Linear depth", "Ground / normals", "SSAO buffer", "Reflection buffer"};
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##dbg", &s.debugView, dbg, 5);
    ImGui::TextColored(A(kText, 0.6f), "Use these to check that depth and the ground mask look right on your device.");

    SectionTitle("INFO", kGreen);
    PostFx::Stats st = PostFx::GetStats();
    ImGui::Text("AQA-MOJ v7  -  libMOJFX");
    ImGui::Text("Resolution: %d x %d", st.width, st.height);
    ImGui::Text("FPS: %.0f   Frame: %.1f ms", st.fps, st.frameMs);
    ImGui::Text("Post-FX cost (CPU): %.2f ms", st.fxMs);
    ImGui::Text("Mode: %s", st.preHud ? "before HUD (clean HUD)" : "full frame fallback (HUD affected)");
    ImGui::Text("Depth buffer: %s", st.depthOk ? "yes" : "no");
    ImGui::Text("Camera data: %s", st.camOk ? "ok" : "not available");
    ImGui::Text("Shader variants: %d", st.programs);
    if (st.failed) ImGui::TextColored(ImVec4(1, 0.3f, 0.3f, 1), "Shaders failed on this GPU: effects disabled.");
    else ImGui::TextColored(st.active ? kGreen : kBlue, st.active ? "Post-FX: running" : "Post-FX: idle");
}

void DrawPerfOverlay() {
    PostFx::Stats st = PostFx::GetStats();
    ImGui::SetNextWindowPos(ImVec2(RsGlobal.maximumWidth * 0.5f, 8 * g_scale), ImGuiCond_Always, ImVec2(0.5f, 0));
    ImGui::SetNextWindowBgAlpha(0.55f);
    if (ImGui::Begin("##perf", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing)) {
        ImGui::TextColored(kGreen, "%.0f FPS", st.fps);
        ImGui::SameLine();
        ImGui::TextColored(kBlue, "%.1f ms", st.frameMs);
        ImGui::SameLine();
        ImGui::TextColored(kPurple, "fx %.2f", st.fxMs);
        g_perfPos = ImGui::GetWindowPos();
        g_perfSize = ImGui::GetWindowSize();
        g_havePerf = true;
    }
    ImGui::End();
}

// Draggable floating "MOJ" button
bool DrawLauncher() {
    const float sz = 74.0f * g_scale;
    if (g_btnPos.x < 0) g_btnPos = ImVec2(18.0f * g_scale, RsGlobal.maximumHeight * 0.42f);
    ImGui::SetNextWindowPos(g_btnPos);
    ImGui::SetNextWindowSize(ImVec2(sz, sz));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    bool toggled = false;
    if (ImGui::Begin("##moj_btn", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImVec2 p = ImGui::GetWindowPos();
        ImGui::InvisibleButton("##hit", ImVec2(sz, sz));
        const bool active = ImGui::IsItemActive();
        if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 10.0f * g_scale)) {
            g_btnDragging = true;
            ImVec2 d = ImGui::GetIO().MouseDelta;
            g_btnPos.x = std::clamp(g_btnPos.x + d.x, 0.0f, (float)RsGlobal.maximumWidth - sz);
            g_btnPos.y = std::clamp(g_btnPos.y + d.y, 0.0f, (float)RsGlobal.maximumHeight - sz);
        }
        if (ImGui::IsItemDeactivated()) {
            if (!g_btnDragging) toggled = true;
            g_btnDragging = false;
        }
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 c(p.x + sz * 0.5f, p.y + sz * 0.5f);
        const float t = (float)ImGui::GetTime();
        const float pulse = 0.5f + 0.5f * sinf(t * 2.6f);
        dl->AddCircleFilled(c, sz * 0.5f, U(A(kBg, 0.92f)), 40);
        dl->AddCircle(c, sz * 0.5f - 2, U(g_open ? kGreen : kPurple), 40, 4.0f * g_scale);
        dl->AddCircle(c, sz * 0.5f + 1, U(A(kBlue, 0.35f + 0.35f * pulse)), 40, 2.0f * g_scale);
        const char *txt = "MOJ";
        ImVec2 ts = ImGui::CalcTextSize(txt);
        dl->AddText(ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), U(g_open ? kGreen : kBlue), txt);
        g_btnRectMin = p;
        g_btnRectMax = ImVec2(p.x + sz, p.y + sz);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return toggled;
}

void DrawMenu(Settings::Data &s) {
    const float W = (float)RsGlobal.maximumWidth, H = (float)RsGlobal.maximumHeight;
    ImGui::SetNextWindowSize(ImVec2(std::min(W * 0.62f, 760.0f * g_scale), std::min(H * 0.92f, 620.0f * g_scale)),
                             ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(W * 0.04f, H * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.0f, 0.5f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, A(kBg, std::max(0.55f, s.uiOpacity)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * g_scale, 14 * g_scale));
    bool open = g_open;
    if (ImGui::Begin("AQA-MOJ v7###moj_menu", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        g_menuPos = ImGui::GetWindowPos();
        g_menuSize = ImGui::GetWindowSize();
        g_haveMenuRect = true;
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 wp = ImGui::GetWindowPos();
        const float innerW = ImGui::GetContentRegionAvail().x;

        // header: logo badge, title, close button
        {
            const float bs = 54.0f * g_scale;
            const ImVec2 c0 = ImGui::GetCursorScreenPos();
            dl->AddRectFilled(c0, ImVec2(c0.x + bs, c0.y + bs), U(A(kGreen, 0.14f)), 12 * g_scale);
            dl->AddRect(c0, ImVec2(c0.x + bs, c0.y + bs), U(kGreen), 12 * g_scale, 0, 2.0f * g_scale);
            const ImVec2 ts = ImGui::CalcTextSize("MOJ");
            dl->AddText(ImVec2(c0.x + (bs - ts.x) * 0.5f, c0.y + (bs - ts.y) * 0.5f), U(kGreen), "MOJ");
            dl->AddText(ImVec2(c0.x + bs + 14 * g_scale, c0.y + 2 * g_scale), U(kText), "AQA-MOJ Gfx");
            dl->AddText(ImVec2(c0.x + bs + 14 * g_scale, c0.y + 6 * g_scale + ImGui::GetFontSize()), U(A(kText, 0.5f)),
                        "Graphics  -  v7.0");
            ImGui::SetCursorScreenPos(ImVec2(c0.x + innerW - bs, c0.y));
            ImGui::PushStyleColor(ImGuiCol_Button, A(kBlue, 0.12f));
            if (ImGui::Button("X", ImVec2(bs, bs))) open = false;
            ImGui::PopStyleColor();
            ImGui::SetCursorScreenPos(ImVec2(c0.x, c0.y + bs + 10 * g_scale));
        }

        // tab row with an underline on the selected tab
        {
            const float tabH = 40.0f * g_scale;
            float x = ImGui::GetCursorScreenPos().x;
            const float y = ImGui::GetCursorScreenPos().y;
            const float gap = 6.0f * g_scale;
            for (int i = 0; i < 6; i++) {
                const ImVec2 ts = ImGui::CalcTextSize(kPages[i]);
                const float tw = ts.x + 26 * g_scale;
                ImGui::SetCursorScreenPos(ImVec2(x, y));
                ImGui::PushID(i);
                if (ImGui::InvisibleButton("##tab", ImVec2(tw, tabH))) g_page = i;
                ImGui::PopID();
                const bool sel = g_page == i;
                dl->AddText(ImVec2(x + 13 * g_scale, y + (tabH - ts.y) * 0.5f), U(sel ? kText : A(kText, 0.45f)), kPages[i]);
                if (sel) dl->AddRectFilled(ImVec2(x + 6 * g_scale, y + tabH - 3 * g_scale), ImVec2(x + tw - 6 * g_scale, y + tabH), U(kGreen));
                x += tw + gap;
            }
            dl->AddRectFilled(ImVec2(wp.x + 18 * g_scale, y + tabH), ImVec2(wp.x + g_menuSize.x - 18 * g_scale, y + tabH + 1),
                              U(A(kPurple, 0.5f)));
            ImGui::SetCursorScreenPos(ImVec2(wp.x + 18 * g_scale, y + tabH + 8 * g_scale));
        }

        const float footH = 64.0f * g_scale;
        ImGui::BeginChild("##page", ImVec2(0, ImGui::GetContentRegionAvail().y - footH), false);
        // finger-drag scrolling on empty space (ImGui only scrolls by scrollbar otherwise)
        if (ImGui::IsWindowHovered() && !ImGui::IsAnyItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 6.0f))
            ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
        switch (g_page) {
        case 0: PageGraphics(s); break;
        case 1: PageRealism(s); break;
        case 2: PageColor(s); break;
        case 3: PageLook(s); break;
        case 4: PagePresets(s); break;
        default: PageSystem(s); break;
        }
        ImGui::EndChild();

        // footer: master switch, save, reset
        ImGui::Separator();
        const float bw = 140.0f * g_scale, bh = 46.0f * g_scale;
        ImGui::BeginGroup();
        ImGui::AlignTextToFramePadding();
        ImGui::Checkbox("Master", &s.masterOn);
        ImGui::EndGroup();
        ImGui::SameLine(innerW - 2 * bw - 10 * g_scale);
        if (ImGui::Button("SAVE", ImVec2(bw, bh))) { if (Settings::Save()) g_saveFlash = 180; }
        ImGui::SameLine();
        if (ImGui::Button("RESET", ImVec2(bw, bh))) Settings::ApplyPreset(Settings::PRESET_BALANCED);
        if (g_saveFlash > 0) { g_saveFlash--; }
    } else {
        g_haveMenuRect = false;
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    g_open = open;
}

} // namespace

namespace Ui {

void Draw() {
    // Gameplay only: nothing over the title/pause/settings menus, so their taps reach the game.
    if (gMobileMenu.screenStack.Count() > 0 || gMobileMenu.pendingScreen) {
            return;
    }

    g_scale = std::clamp((float)RsGlobal.maximumHeight / 720.0f, 0.8f, 2.0f);
    if (!g_styled) {
        ApplyStyle(g_scale);
        g_styled = true;
    }
    Settings::Data &s = Settings::g;
    if (DrawLauncher()) g_open = !g_open;
    g_haveMenuRect = false;
    if (g_open) DrawMenu(s);
    g_havePerf = false;
    if (s.showPerf) DrawPerfOverlay();

}

void Shutdown() {
    g_styled = false; // style lives in the ImGui context, which is rebuilt on restart
}

} // namespace Ui
