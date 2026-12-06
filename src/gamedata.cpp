#include "gamedata.h"

#include <plugin-sdk/game_sa/entity/Camera.h>
#include <plugin-sdk/game_sa/other/TimeCycle.h>
#include <plugin-sdk/renderware/RwCamera.h>
#include <plugin-sdk/renderware/RwFrame.h>

#include <math.h>

namespace GameData {
namespace {
bool Finite(float v) { return v == v && fabsf(v) < 1.0e7f; }
float Len(const RwV3d &v) { return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z); }
} // namespace

Cam Read() {
    Cam c;
    RwCamera *cam = TheCamera.m_pRwCamera;
    if (!cam)
        return c;
    RwFrame *frame = RwCameraGetFrame(cam);
    if (!frame)
        return c;

    const RwMatrix &m = frame->ltm;
    const float lr = Len(m.right), lu = Len(m.up), la = Len(m.at);
    if (!Finite(lr) || !Finite(lu) || !Finite(la) || lr < 0.5f || lu < 0.5f || la < 0.5f || lr > 1.5f || lu > 1.5f ||
        la > 1.5f)
        return c;
    c.right[0] = m.right.x; c.right[1] = m.right.y; c.right[2] = m.right.z;
    c.up[0] = m.up.x;       c.up[1] = m.up.y;       c.up[2] = m.up.z;
    c.fwd[0] = m.at.x;      c.fwd[1] = m.at.y;      c.fwd[2] = m.at.z;
    c.pos[0] = m.pos.x;     c.pos[1] = m.pos.y;     c.pos[2] = m.pos.z;

    if (Finite(cam->nearPlane) && Finite(cam->farPlane) && cam->nearPlane > 0.01f && cam->farPlane > cam->nearPlane * 2.0f) {
        c.nearPlane = cam->nearPlane;
        c.farPlane = cam->farPlane;
    }
    if (Finite(cam->viewWindow.x) && Finite(cam->viewWindow.y) && cam->viewWindow.x > 0.05f && cam->viewWindow.y > 0.05f) {
        c.tanX = cam->viewWindow.x;
        c.tanY = cam->viewWindow.y;
    }

    const CVector &s = CTimeCycle::m_vecDirnLightToSun;
    const float sl = sqrtf(s.x * s.x + s.y * s.y + s.z * s.z);
    if (Finite(sl) && sl > 0.5f && sl < 1.5f) {
        c.sun[0] = s.x / sl; c.sun[1] = s.y / sl; c.sun[2] = s.z / sl;
        c.sunValid = true;
    }
    c.valid = true;
    return c;
}

} // namespace GameData
