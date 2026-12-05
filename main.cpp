#include <mod/amlmod.h>
#include <mod/logger.h>
#include <plugin-sdk/game_sa/Events.h>
#include <plugin-sdk/renderware/imgui/imgui_impl_renderware.h>
#include <src/postfx.h>
#include <src/settings.h>
#include <src/ui.h>

MYMOD(net.aqa.mojfx, AQA-MOJ v1, 1.0, AQA)
NEEDGAME(com.rockstargames.gtasa)

ON_MOD_LOAD() {
    logger->SetTag("AQA-MOJ");
    logger->Info("AQA-MOJ v1 loading...");

    Settings::Load();
    ImGui_ImplRenderWare_Init(Ui::Draw);
    PostFx::Install();
    Events::shutdownRwEvent += Ui::Shutdown;

    logger->Info("AQA-MOJ v1 loaded");
}
