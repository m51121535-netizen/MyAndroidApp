#pragma once
// AQA-MOJ v4 menu: neon theme (phosphor green, light blue, neon purple on dark violet).
namespace Ui {
// ImGui render callback (render thread). Draws launcher + menu and publishes the HUD-protect rectangles.
void Draw();
// Drop UI-owned state before RenderWare shuts down.
void Shutdown();
} // namespace Ui
