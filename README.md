# AQA-MOJ v6 (libMOJFX)

AML plugin for GTA San Andreas Android: post-processing graphics (FXAA, sharpen, bloom, glow, tilt-shift,
lens dirt, chromatic aberration, colour grade/tonemap/tint, vignette, grain, dither, scanlines), presets,
a HUD protector and a neon menu (phosphor green / light blue / neon purple). Written from scratch.

## Build
    ndk-build NDK_PROJECT_PATH=. APP_BUILD_SCRIPT=Android.mk NDK_APPLICATION_MK=Application.mk
Output: `libs/<abi>/libMOJFX.so` -> copy to `Android/data/com.rockstargames.gtasa/mods/` (AML).

## Use
Tap the floating **MOJ** button (drag to move). Settings save to `MOJFX.ini` in the AML config folder.

## Status
Pre-HUD post-processing (Render2dStuff hook, swap fallback). Effects: FXAA, CAS sharpen, multi-level bloom, glow, lens flare, dirt, chroma, tilt-shift, deband, daltonize, colour grading, split toning, SSAO, fog, DOF, motion blur, light shafts, auto exposure, wet roads with SSR. Depth effects need an ES 3 context (depth copy via glBlitFramebuffer).
HUD protector rectangles are estimates of the stock layout (see `src/ui.cpp`).
Based on the MIT template gtasa-android-plugins-base (see LICENSE, licenses/).
