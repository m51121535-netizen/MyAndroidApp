#pragma once
// Logs to logcat (through AML) and to MOJFX.log next to MOJFX.ini, so problems can be sent as a file.
namespace Moj {
// <game files>/AQA.MOJ (created on first use); falls back to the AML config folder
const char *DataDir();
void Log(bool error, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
}
#define LOGI(...) Moj::Log(false, __VA_ARGS__)
#define LOGE(...) Moj::Log(true, __VA_ARGS__)
