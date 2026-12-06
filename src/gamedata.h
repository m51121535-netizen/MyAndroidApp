#pragma once
// Reads the camera and sun from the game so the depth effects (fog, wet roads, motion blur, light shafts) can work
// in world space. Every value is validated; if anything looks wrong `valid` stays false and sane defaults are used.
namespace GameData {

struct Cam {
    bool valid = false;
    float nearPlane = 0.9f, farPlane = 1000.0f;
    float tanX = 0.8f, tanY = 0.45f;        // half-extent of the view window at z = 1
    float right[3] = {1, 0, 0}, up[3] = {0, 0, 1}, fwd[3] = {0, 1, 0}, pos[3] = {0, 0, 0}; // RenderWare camera axes, world space
    bool sunValid = false;
    float sun[3] = {0, 0, 1};               // world-space direction towards the sun
};

Cam Read();

} // namespace GameData
