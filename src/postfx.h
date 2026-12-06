#pragma once
// AQA-MOJ v6 post-processing engine (OpenGL ES, ES 3.x needed only for the depth buffer copy).
//
// Primary mode: runs just before the game starts drawing the HUD (hook on Render2dStuff), so the 3D scene is
// processed while the HUD, radar, text and this menu stay untouched. If that hook cannot run on the GL thread, it
// falls back to processing the finished frame in eglSwapBuffers.

namespace PostFx {

bool Install();

struct Stats {
    float frameMs;   // smoothed time between two swaps
    float fxMs;      // CPU time spent submitting the post-fx passes
    float fps;
    bool active;     // post-fx ran last frame
    bool failed;     // shaders did not build -> effects stay off, the game keeps running
    bool preHud;     // true: effects run before the HUD; false: swap-time fallback
    bool depthOk;    // depth buffer copy works (needed by SSAO, fog, DOF, motion blur, wet roads)
    bool camOk;      // camera data read from the game looks valid
    int width, height;
    int programs;    // composite shader variants compiled so far
};
Stats GetStats();

} // namespace PostFx
