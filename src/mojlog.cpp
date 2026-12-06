#include "mojlog.h"

#include <mod/amlmod.h>
#include <mod/logger.h>

#include <mutex>
#include <stdarg.h>
#include <stdio.h>

namespace Moj {

void Log(bool error, const char *fmt, ...) {
    char msg[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    if (error) logger->Error("%s", msg); else logger->Info("%s", msg);

    static std::mutex mtx;
    static FILE *file = nullptr;
    static bool tried = false;
    static int lines = 0;
    std::lock_guard<std::mutex> lock(mtx);
    if (!tried) {
        tried = true;
        const char *dir = aml ? aml->GetConfigPath() : nullptr;
        char path[600];
        snprintf(path, sizeof(path), "%s/MOJFX.log", dir ? dir : ".");
        file = fopen(path, "w");
    }
    if (file && lines < 400) { // never let the log grow without bound
        fprintf(file, "%s%s\n", error ? "[ERROR] " : "", msg);
        fflush(file);
        lines++;
    }
}

} // namespace Moj
