#include "mojlog.h"

#include <mod/amlmod.h>
#include <mod/logger.h>

#include <mutex>
#include <stdarg.h>
#include <stdio.h>

#include <sys/stat.h>
namespace Moj {
const char *DataDir() {
    static char dir[512];
    if (!dir[0]) {
        const char *base = aml ? aml->GetAndroidDataPath() : nullptr;
        if (base) {
            snprintf(dir, sizeof(dir), "%s/AQA.MOJ", base);
            mkdir(dir, 0777);
            struct stat st;
            if (stat(dir, &st) != 0) dir[0] = 0;
        }
        if (!dir[0]) snprintf(dir, sizeof(dir), "%s", aml && aml->GetConfigPath() ? aml->GetConfigPath() : ".");
    }
    return dir;
}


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
        const char *dir = DataDir();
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
