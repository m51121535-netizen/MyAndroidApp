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
const ImVec4 kGreen(0.224f, 1.000f, 0.078f, 1.0f);  // phosphor green  #39FF14
const ImVec4 kBlue(0.302f, 0.824f, 1.000f, 1.0f);   // light blue      #4DD2FF
const ImVec4 kPurple(0.690f, 0.149f, 1.000f, 1.0f); // neon purple     #B026FF
const ImVec4 kBg(0.035f, 0.016f, 0.075f, 1.0f);     // dark violet
const ImVec4 kPanel(0.075f, 0.035f, 0.140f, 1.0f);
const ImVec4 kText(0.88f, 0.96f, 1.0f, 1.0f);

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

const char *kPages[] = {"GRAPHICS", "COLOR", "LOOK", "PRESETS", "HUD", "SYSTEM"};
const char *kTonemap[] = {"Off", "Soft (Reinhard)", "Filmic (ACES)"};

void ApplyStyle(float s) {
    ImGuiStyle &st = ImGui::GetStyle();
    st = ImGuiStyle();
    st.WindowRounding = 14.0f * s;
    st.ChildRounding = 10.0f * s;
    st.FrameRounding = 8.0f * s;
    st.GrabRounding = 8.0f * s;
    st.PopupRounding = 8.0f * s;
    st.WindowBorderSize = 1.5f * s;
    st.FrameBorderSize = 1.0f * s;
    st.WindowPadding = ImVec2(12 * s, 12 * s);
    st.FramePadding = ImVec2(10 * s, 8 * s);
    st.ItemSpacing = ImVec2(10 * s, 10 * s);
    st.GrabMinSize = 28.0f * s;
    st.ScrollbarSize = 20.0f * s;
    st.ScrollbarRounding = 10.0f * s;

    ImVec4 *c = st.Colors;
    c[ImGuiCol_Text] = kText;
    c[ImGuiCol_TextDisabled] = A(kBlue, 0.45f);
    c[ImGuiCol_WindowBg] = kBg;
    c[ImGuiCol_ChildBg] = kPanel;
    c[ImGuiCol_PopupBg] = kBg;
    c[ImGuiCol_Border] = A(kPurple, 0.85f);
    c[ImGuiCol_FrameBg] = A(kPurple, 0.18f);
    c[ImGuiCol_FrameBgHovered] = A(kPurple, 0.30f);
    c[ImGuiCol_FrameBgActive] = A(kPurple, 0.42f);
    c[ImGuiCol_TitleBg] = kBg;
    c[ImGuiCol_TitleBgActive] = kPanel;
    c[ImGuiCol_CheckMark] = kGreen;
    c[ImGuiCol_SliderGrab] = kGreen;
    c[ImGuiCol_SliderGrabActive] = kBlue;
    c[ImGuiCol_Button] = A(kPurple, 0.35f);
    c[ImGuiCol_ButtonHovered] = A(kPurple, 0.55f);
    c[ImGuiCol_ButtonActive] = A(kBlue, 0.65f);
    c[ImGuiCol_Header] = A(kBlue, 0.25f);
    c[ImGuiCol_HeaderHovered] = A(kBlue, 0.40f);
    c[ImGuiCol_HeaderActive] = A(kBlue, 0.55f);
    c[ImGuiCol_Separator] = A(kPurple, 0.6f);
    c[ImGuiCol_ScrollbarBg] = A(kBg, 0.6f);
    c[ImGuiCol_ScrollbarGrab] = A(kPurple, 0.8f);
    c[ImGuiCol_ScrollbarGrabHovered] = kBlue;
    c[ImGuiCol_ScrollbarGrabActive] = kGreen;
}

// ---- widgets ---------------------------------------------------------------------------------------------------

void SectionTitle(const char *t, ImVec4 col = kBlue) {
    ImGui::Spacing();
    ImGui::TextColored(col, "%s", t);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    dl->AddRectFilledMultiColor(ImVec2(p.x, p.y - 4 * g_scale), ImVec2(p.x + w, p.y - 2 * g_scale), U(kGreen),
                                U(kBlue), U(kPurple), U(kPurple));
}

bool Toggle(const char *label, bool *v) {
    ImGui::PushStyleColor(ImGuiCol_Text, *v ? kGreen : kText);
    bool r = ImGui::Checkbox(label, v);
    ImGui::PopStyleColor();
    return r;
}

bool Slider(const char *label, float *v, float lo, float hi, const char *fmt = "%.2f") {
    ImGui::SetNextItemWidth(-1);
    char id[96];
    snprintf(id, sizeof(id), "%s##s", label);
    ImGui::TextUnformatted(label);
    ImGui::SetNextItemWidth(-1);
    snprintf(id, sizeof(id), "##%s", label);
    return ImGui::SliderFloat(id, v, lo, hi, fmt);
}

bool SliderI(const char *label, int *v, int lo, int hi) {
    char id[96];
    ImGui::TextUnformatted(label);
    ImGui::SetNextItemWidth(-1);
    snprintf(id, sizeof(id), "##%s", label);
    return ImGui::SliderInt(id, v, lo, hi);
}

#define SL(name, label) Slider(label, &s.name, Settings::Lo_##name, Settings::Hi_##name)

// ---- pages -------------------------------------------------------------------------------------------------------

void PageGraphics(Settings::Data &s) {
    SectionTitle("ANTI-ALIAS & SHARPNESS", kGreen);
    Toggle("FXAA anti-aliasing", &s.fxaa);
    if (s.fxaa) SL(fxaaStrength, "Strength");
    Toggle("Sharpen", &s.sharpen);
    if (s.sharpen) SL(sharpenAmount, "Amount");

    SectionTitle("BLOOM", kBlue);
    Toggle("Bloom", &s.bloom);
    if (s.bloom) {
        SL(bloomThreshold, "Threshold");
        SL(bloomIntensity, "Intensity");
        SL(bloomSaturation, "Bloom colour");
    }
    Toggle("Soft glow", &s.glow);
    if (s.glow) SL(glowStrength, "Glow strength");
    if (s.bloom || s.glow || s.tilt || s.dirt) {
        SL(blurRadius, "Blur radius");
        SliderI("Blur passes", &s.blurPasses, Settings::Lo_blurPasses, Settings::Hi_blurPasses);
    }

    SectionTitle("RESHADE PORTS", kGreen);
    Toggle("Deband (haasn / JPulowski)", &s.deband);
    if (s.deband) {
        SL(debandRange, "Radius");
        SliderI("Iterations", &s.debandIter, Settings::Lo_debandIter, Settings::Hi_debandIter);
        SL(debandT1, "Std-dev threshold");
        SL(debandT2, "Weber threshold");
    }
    Toggle("Daltonize (colour-blind correction)", &s.dalton);
    if (s.dalton) {
        static const char *types[] = {"Protanopia", "Deuteranopia", "Tritanopia"};
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##dtype", &s.daltonType, types, 3);
    }
    Toggle("LUT colour lookup", &s.lut);
    if (s.lut) {
        SL(lutChroma, "LUT chroma amount");
        SL(lutLuma, "LUT luma amount");
        ImGui::TextColored(A(kText, 0.6f), "Default LUT is neutral. Put a 1024x32 PNG named MOJFX_lut.png in the AML config folder to use your own.");
    }

    SectionTitle("LENS", kPurple);
    Toggle("Tilt-shift (miniature depth of field)", &s.tilt);
    if (s.tilt) {
        SL(tiltFocus, "Focus line");
        SL(tiltWidth, "Sharp band");
        SL(tiltBlur, "Blur amount");
    }
    Toggle("Lens dirt", &s.dirt);
    if (s.dirt) SL(dirtStrength, "Dirt strength");
    Toggle("Chromatic aberration", &s.chroma);
    if (s.chroma) SL(chromaAmount, "Aberration");
}

void PageColor(Settings::Data &s) {
    Toggle("Colour grading", &s.grade);
    if (s.grade) {
        SectionTitle("TONE", kGreen);
        SL(exposure, "Exposure (EV)");
        SL(contrast, "Contrast");
        SL(brightness, "Brightness");
        SL(saturation, "Saturation");
        SL(hue, "Hue shift");
        SL(gamma, "Gamma");
        SL(shadowLift, "Shadow lift");
        SL(vibrance, "Vibrance");
        SL(lift, "Lift");
        SL(gammaLgg, "Gamma (LGG)");
        SL(gain, "Gain");
        SL(levelBlack, "Levels: black point");
        SL(levelWhite, "Levels: white point");
        ImGui::TextUnformatted("Tonemapper");
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##tonemap", &s.tonemap, kTonemap, 3);
    }
    SectionTitle("TINT", kBlue);
    SL(tintAmount, "Tint amount");
    if (s.tintAmount > 0.0f) {
        ImVec4 c(s.tintR, s.tintG, s.tintB, 1.0f);
        float rgb[3] = {s.tintR, s.tintG, s.tintB};
        ImGui::ColorButton("##tintprev", c, 0, ImVec2(-1, 28 * g_scale));
        bool ch = Slider("Red", &rgb[0], 0, 1);
        ch = Slider("Green", &rgb[1], 0, 1) || ch;
        ch = Slider("Blue", &rgb[2], 0, 1) || ch;
        if (ch) {
            s.tintR = rgb[0]; s.tintG = rgb[1]; s.tintB = rgb[2];
        }
        ImGui::TextUnformatted("Quick colours");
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
    ImGui::TextColored(A(kText, 0.7f), "A preset replaces the look only. HUD protector and menu opacity stay as set.");
    const ImVec4 cols[] = {kGreen, kBlue, kPurple};
    for (int i = 0; i < Settings::PRESET_COUNT; i++) {
        ImGui::PushStyleColor(ImGuiCol_Border, A(cols[i % 3], 0.9f));
        if (ImGui::Button(Settings::kPresetNames[i], ImVec2(-1, 56 * g_scale))) Settings::ApplyPreset(i);
        ImGui::PopStyleColor();
    }
}

void PageHud(Settings::Data &s) {
    SectionTitle("HUD PROTECTOR", kGreen);
    ImGui::TextColored(A(kText, 0.7f), "Protected areas are drawn without any effect so the radar and stats stay crisp. "
                                       "The menu itself is always protected.");
    Toggle("Enable protector", &s.hudProtect);
    if (s.hudProtect) {
        Toggle("Radar / minimap area", &s.protRadar);
        Toggle("Stats area (money, health, wanted)", &s.protStats);
        Toggle("Touch-control areas", &s.protTouch);
        ImGui::TextColored(A(kText, 0.7f), "Adjust the rectangles (fractions of the screen, from the top-left).");
        struct R { const char *name; float *v[4]; } rs[] = {
            {"Radar", {&s.radX0, &s.radY0, &s.radX1, &s.radY1}},
            {"Stats", {&s.stX0, &s.stY0, &s.stX1, &s.stY1}},
            {"Touch right", {&s.trX0, &s.trY0, &s.trX1, &s.trY1}},
            {"Touch left", {&s.tlX0, &s.tlY0, &s.tlX1, &s.tlY1}}};
        for (auto &r : rs) {
            if (ImGui::TreeNode(r.name)) {
                Slider("Left", r.v[0], 0, 1);
                Slider("Top", r.v[1], 0, 1);
                Slider("Right", r.v[2], 0, 1);
                Slider("Bottom", r.v[3], 0, 1);
                ImGui::TreePop();
            }
        }
    }
}

void PageSystem(Settings::Data &s) {
    SectionTitle("PROFILE", kGreen);
    if (ImGui::Button("Save settings", ImVec2(-1, 56 * g_scale))) {
        if (Settings::Save()) g_saveFlash = 180;
    }
    if (g_saveFlash > 0) { g_saveFlash--; ImGui::TextColored(kGreen, "Saved to MOJFX.ini"); }
    if (ImGui::Button("Reset to defaults", ImVec2(-1, 48 * g_scale))) Settings::ApplyPreset(Settings::PRESET_BALANCED);

    SectionTitle("INTERFACE", kBlue);
    SL(uiOpacity, "Menu opacity");
    Toggle("Show performance overlay", &s.showPerf);

    SectionTitle("INFO", kPurple);
    PostFx::Stats st = PostFx::GetStats();
    ImGui::Text("AQA-MOJ v1  -  libMOJFX");
    ImGui::Text("Resolution: %d x %d", st.width, st.height);
    ImGui::Text("FPS: %.0f   Frame: %.1f ms", st.fps, st.frameMs);
    ImGui::Text("Post-FX cost (CPU): %.2f ms", st.fxMs);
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
    ImGui::SetNextWindowSize(ImVec2(std::min(W * 0.78f, 880.0f * g_scale), std::min(H * 0.86f, 560.0f * g_scale)),
                             ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, A(kBg, s.uiOpacity));
    bool open = g_open;
    if (ImGui::Begin("AQA-MOJ v1###moj_menu", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        g_menuPos = ImGui::GetWindowPos();
        g_menuSize = ImGui::GetWindowSize();
        g_haveMenuRect = true;

        // header glow strip
        ImDrawList *dl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos();
        dl->AddRectFilledMultiColor(ImVec2(wp.x + 14 * g_scale, wp.y + ImGui::GetFrameHeight() + 2),
                                    ImVec2(wp.x + g_menuSize.x - 14 * g_scale, wp.y + ImGui::GetFrameHeight() + 5),
                                    U(kGreen), U(kBlue), U(kPurple), U(kPurple));

        const float side = 150.0f * g_scale;
        ImGui::BeginChild("##side", ImVec2(side, 0), true);
        const ImVec4 pageCol[] = {kGreen, kBlue, kPurple, kGreen, kBlue, kPurple};
        for (int i = 0; i < 6; i++) {
            const bool sel = g_page == i;
            ImGui::PushStyleColor(ImGuiCol_Button, sel ? A(pageCol[i], 0.30f) : A(kPurple, 0.12f));
            ImGui::PushStyleColor(ImGuiCol_Text, sel ? pageCol[i] : kText);
            ImGui::PushStyleColor(ImGuiCol_Border, sel ? pageCol[i] : A(kPurple, 0.3f));
            if (ImGui::Button(kPages[i], ImVec2(-1, 56 * g_scale))) g_page = i;
            ImGui::PopStyleColor(3);
        }
        ImGui::Spacing();
        Toggle("Master", &s.masterOn);
        ImGui::EndChild();

        ImGui::SameLine();
        ImGui::BeginChild("##page", ImVec2(0, 0), true);
        // finger-drag scrolling on empty space (ImGui only scrolls by scrollbar otherwise)
        if (ImGui::IsWindowHovered() && !ImGui::IsAnyItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 6.0f))
            ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
        switch (g_page) {
        case 0: PageGraphics(s); break;
        case 1: PageColor(s); break;
        case 2: PageLook(s); break;
        case 3: PagePresets(s); break;
        case 4: PageHud(s); break;
        default: PageSystem(s); break;
        }
        ImGui::EndChild();
    } else {
        g_haveMenuRect = false;
    }
    ImGui::End();
    ImGui::PopStyleColor();
    g_open = open;
}

} // namespace

namespace Ui {

void Draw() {
    // Gameplay only: nothing over the title/pause/settings menus, so their taps reach the game.
    if (gMobileMenu.screenStack.Count() > 0 || gMobileMenu.pendingScreen) {
        PostFx::SetProtectedRects(nullptr, 0);
        return;
    }

    g_scale = std::clamp((float)RsGlobal.maximumHeight / 720.0f, 0.8f, 2.0f);
    if (!g_styled) {
        ApplyStyle(g_scale);
        g_styled = true;
    }
    Settings::Data &s = Settings::g;
    const float W = (float)RsGlobal.maximumWidth, H = (float)RsGlobal.maximumHeight;

    if (DrawLauncher()) g_open = !g_open;
    g_haveMenuRect = false;
    if (g_open) DrawMenu(s);
    g_havePerf = false;
    if (s.showPerf) DrawPerfOverlay();

    // publish protected rectangles (normalised, top-left origin)
    PostFx::Rect r[8];
    int n = 0;
    auto add = [&](float x0, float y0, float x1, float y1) {
        if (n < 8) r[n++] = {std::clamp(x0, 0.f, 1.f), std::clamp(y0, 0.f, 1.f), std::clamp(x1, 0.f, 1.f), std::clamp(y1, 0.f, 1.f)};
    };
    add(g_btnRectMin.x / W, g_btnRectMin.y / H, g_btnRectMax.x / W, g_btnRectMax.y / H); // launcher
    if (g_haveMenuRect) add(g_menuPos.x / W, g_menuPos.y / H, (g_menuPos.x + g_menuSize.x) / W, (g_menuPos.y + g_menuSize.y) / H);
    if (g_havePerf) add(g_perfPos.x / W, g_perfPos.y / H, (g_perfPos.x + g_perfSize.x) / W, (g_perfPos.y + g_perfSize.y) / H);
    if (s.hudProtect) {
        if (s.protRadar) add(s.radX0, s.radY0, s.radX1, s.radY1);
        if (s.protStats) add(s.stX0, s.stY0, s.stX1, s.stY1);
        if (s.protTouch) {
            add(s.trX0, s.trY0, s.trX1, s.trY1);
            add(s.tlX0, s.tlY0, s.tlX1, s.tlY1);
        }
    }
    PostFx::SetProtectedRects(r, n);
}

void Shutdown() {
    g_styled = false; // style lives in the ImGui context, which is rebuilt on restart
    PostFx::SetProtectedRects(nullptr, 0);
}

} // namespace Ui
