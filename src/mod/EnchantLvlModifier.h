#pragma once

#if defined(__ANDROID__)
#include <android/log.h>
#else
#include <cstdio>
#endif

#if defined(__linux__) && !defined(__ANDROID__)
#include <cstdarg>
#include <time.h>
#endif

#include <cstddef>
#include <cstdint>

#if defined(__ANDROID__)
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "EnchantLvlModifier", __VA_ARGS__)
#elif defined(__linux__)
inline void EnchantLvlModifierLog(const char* Format, ...) {
    timespec Time{};
    clock_gettime(CLOCK_REALTIME, &Time);

    tm LocalTime{};
    localtime_r(&Time.tv_sec, &LocalTime);

    fprintf(stderr, "[%04d-%02d-%02d %02d:%02d:%02d:%03ld INFO] [EnchantLvlModifier] ",
        LocalTime.tm_year + 1900,
        LocalTime.tm_mon + 1,
        LocalTime.tm_mday,
        LocalTime.tm_hour,
        LocalTime.tm_min,
        LocalTime.tm_sec,
        Time.tv_nsec / 1000000L
    );

    va_list Args;
    va_start(Args, Format);
    vfprintf(stderr, Format, Args);
    va_end(Args);

    fputc('\n', stderr);
}
#define LOG(...) EnchantLvlModifierLog(__VA_ARGS__)
#else
#define LOG(...) do { fprintf(stderr, "[EnchantLvlModifier] "); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } while (0)
#endif

class LevelController {
public:
    static int64_t getMinLevel(void* self);
    static int64_t getMaxLevel(void* self);
};

void HookLevels();

uintptr_t GetLibSection(const char* libname, const char* section_name, size_t* out_size);
bool SetMemoryPermission(uintptr_t addr, size_t len, int prot);
bool Unprotect(uintptr_t addr, size_t len);
bool Protect(uintptr_t addr, size_t len);
void** FindVtable(const char* typeStr);
