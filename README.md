# AQA-MOJ v1 (libMOJFX)

AML plugin for GTA San Andreas Android: post-processing graphics (FXAA, sharpen, bloom, glow, tilt-shift,
lens dirt, chromatic aberration, colour grade/tonemap/tint, vignette, grain, dither, scanlines), presets,
a HUD protector and a neon menu (phosphor green / light blue / neon purple). Written from scratch.

## Build
    ndk-build NDK_PROJECT_PATH=. APP_BUILD_SCRIPT=Android.mk NDK_APPLICATION_MK=Application.mk
Output: `libs/<abi>/libMOJFX.so` -> copy to `Android/data/com.rockstargames.gtasa/mods/` (AML).

## Use
Tap the floating **MOJ** button (drag to move). Settings save to `MOJFX.ini` in the AML config folder.

## Status
Stage 1 (no depth buffer needed). ReShade ports: Deband, Daltonize, LUT, vibrance, lift/gamma/gain, levels. Not yet included: SSAO, real DOF, volumetric fog, god rays, SSR, rain/puddles, motion blur.
HUD protector rectangles are estimates of the stock layout (see `src/ui.cpp`).
Based on the MIT template gtasa-android-plugins-base (see LICENSE, licenses/).
