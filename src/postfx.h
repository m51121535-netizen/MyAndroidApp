#pragma once
// AQA-MOJ v1 post-processing engine (OpenGL ES 2.0, no depth buffer required).
// Hooks eglSwapBuffers; every frame it copies the finished back buffer, runs the enabled passes and draws
// the result back. The ImGui menu is drawn by the game before the swap, so it is part of the copied frame:
// the HUD protector simply shows the untouched copy inside the protected rectangles.

namespace PostFx {

struct Rect { // normalised screen rectangle, origin top-left, 0..1
    float x0, y0, x1, y1;
};

// Install the eglSwapBuffers hook. Safe to call once from OnModLoad.
bool Install();

// Rectangles (top-left origin, 0..1) that must stay unprocessed this frame. Thread-safe.
void SetProtectedRects(const Rect *rects, int count);

// Frame statistics for the performance page (updated on the render thread).
struct Stats {
    float frameMs;   // time between two swaps
    float fxMs;      // CPU time spent submitting the post-fx passes
    float fps;
    bool active;     // post-fx ran last frame
    bool failed;     // shaders did not build -> effects stay off, the game keeps running
    int width, height;
};
Stats GetStats();

} // namespace PostFx
