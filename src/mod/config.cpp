#include "EnchantLvlModifier.h"
#include "config.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

#define JSMN_STATIC
#define JSMN_STRICT
#include "jsmn.h"

#if defined(__ANDROID__)
#include <dlfcn.h>
#endif

#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

EnchantmentLevel Config[42]{};

static const unsigned char DefaultConfig[] = {
#include "config.json.h"
};

const char* GetConfigPath() {
    static char Path[1024];
    if (Path[0]) return Path;

#if defined(__ANDROID__) && !defined(__x86_64__)
    char Launcher[256]{};
    Dl_info Info{};

    FILE* File = fopen("/proc/self/cmdline", "rb");

    if (!File) {
        LOG("Failed to open /proc/self/cmdline");
        return nullptr;
    }

    size_t Size = fread(Launcher, 1, sizeof(Launcher) - 1, File);
    fclose(File);

    if (!Size) {
        LOG("Failed to read launcher package");
        return nullptr;
    }

    if (!dladdr((void*)&GetConfigPath, &Info) || !Info.dli_fname) {
        LOG("Failed to get mod path");
        return nullptr;
    }

    if (!strcmp(Launcher, "io.kitsuri.mayape")) {
        snprintf(Path, sizeof(Path), "/storage/emulated/0/Android/media/%s/EnchantLvlModifier/config.json", Launcher);
        LOG("Ambient detected");
        LOG("Config file: %s", Path);
        return Path;
    }

    if (!strcmp(Launcher, "org.levimc.launcher")) {
        const char* Marker = "/native_mods/";
        const char* Start = strstr(Info.dli_fname, Marker);

        if (!Start) {
            LOG("Failed to find native_mods in mod path");
            return nullptr;
        }

        Start += strlen(Marker);

        const char* End = strchr(Start, '/');

        if (!End) {
            LOG("Failed to find Minecraft package in mod path");
            return nullptr;
        }

        char MinecraftPackage[256]{};
        size_t Length = End - Start;

        if (!Length || Length >= sizeof(MinecraftPackage)) {
            LOG("Invalid Minecraft package");
            return nullptr;
        }

        memcpy(MinecraftPackage, Start, Length);

        snprintf(Path, sizeof(Path), "/storage/emulated/0/Android/media/%s/minecraft/%s/mods/EnchantLvlModifier/config/config.json", Launcher, MinecraftPackage);
        LOG("LeviLaunchroid detected");
        LOG("Config file: %s", Path);
        return Path;
    }

    LOG("Unknown launcher: %s", Launcher);
    return nullptr;

#elif defined(__ANDROID__) && defined(__x86_64__)
    snprintf(Path, sizeof(Path), "/data/data/com.mojang.minecraftpe/EnchantLvlModifier/config.json");
    LOG("MCPELauncher x86_64 detected");
    LOG("Config file: %s", Path);
    return Path;

#elif defined(__linux__)
    char Executable[1024];
    ssize_t Size = readlink("/proc/self/exe", Executable, sizeof(Executable) - 1);

    if (Size <= 0) {
        LOG("Failed to find bedrock_server path");
        return nullptr;
    }

    Executable[Size] = '\0';

    char* Slash = strrchr(Executable, '/');

    if (!Slash) {
        LOG("Invalid bedrock_server path");
        return nullptr;
    }

    *Slash = '\0';

    snprintf(Path, sizeof(Path), "%s/EnchantLvlModifier/config.json", Executable);
    LOG("Linux detected");
    LOG("Config file: %s", Path);
    return Path;
#endif
}

bool LoadConfig(bool Quiet) {
#define CONFIG_LOG(...) do { if (!Quiet) LOG(__VA_ARGS__); } while (0)

    const char* Path = GetConfigPath();

    if (!Path) {
        CONFIG_LOG("Failed to find config path");
        return false;
    }

    char ConfigDir[1024];
    strncpy(ConfigDir, Path, sizeof(ConfigDir) - 1);
    ConfigDir[sizeof(ConfigDir) - 1] = '\0';

    char* Slash = strrchr(ConfigDir, '/');

    if (!Slash) {
        CONFIG_LOG("Invalid config path");
        return false;
    }

    *Slash = '\0';

    if (access(Path, F_OK) != 0) {
        mkdir(ConfigDir, 0755);

        FILE* File = fopen(Path, "wb");

        if (!File) {
            CONFIG_LOG("Failed to create config: %s", Path);
            return false;
        }

        fwrite(DefaultConfig, 1, sizeof(DefaultConfig) - 1, File);
        fclose(File);

        CONFIG_LOG("Created config: %s", Path);
    }

    FILE* File = fopen(Path, "rb");

    if (!File) {
        CONFIG_LOG("Failed to open config: %s", Path);
        return false;
    }

    fseek(File, 0, SEEK_END);
    long Size = ftell(File);
    fseek(File, 0, SEEK_SET);

    if (Size <= 0) {
        fclose(File);
        CONFIG_LOG("Config is empty");
        return false;
    }

    char* JSON = (char*)malloc(Size + 1);

    if (!JSON) {
        fclose(File);
        CONFIG_LOG("Failed to allocate config");
        return false;
    }

    fread(JSON, 1, Size, File);
    fclose(File);

    jsmn_parser Parser;
    jsmntok_t Tokens[256];

    jsmn_init(&Parser);

    int TokenCount = jsmn_parse(&Parser, JSON, Size, Tokens, 256);

    if (TokenCount < 1 || Tokens[0].type != JSMN_OBJECT) {
        free(JSON);
        CONFIG_LOG("Invalid config JSON");
        return false;
    }

    EnchantmentLevel NewConfig[42]{};

    struct Correction {
        int Start;
        int End;
        int Value;
    };

    Correction Corrections[84];
    int CorrectionCount{};

    int Token = 1;
    int ID{};

    while (Token < TokenCount && ID < 42) {
        jsmntok_t* Name = &Tokens[Token];
        jsmntok_t* Value = &Tokens[Token + 1];

        if (Name->type != JSMN_STRING) {
            free(JSON);
            CONFIG_LOG("Invalid config entry");
            return false;
        }

        if (Value->type != JSMN_OBJECT) {
            free(JSON);
            CONFIG_LOG("Invalid enchantment entry");
            return false;
        }

        int MinLevel{};
        int MaxLevel{};
        bool HasMinLevel{};
        bool HasMaxLevel{};
        int MinStart{};
        int MinEnd{};
        int MaxStart{};
        int MaxEnd{};

        int Child = Token + 2;

        for (int i{}; i < Value->size; i++) {
            jsmntok_t* Key = &Tokens[Child];
            jsmntok_t* Number = &Tokens[Child + 1];

            if (Key->type != JSMN_STRING || Number->type != JSMN_PRIMITIVE) {
                free(JSON);
                CONFIG_LOG("Invalid enchantment value");
                return false;
            }

            int NumberValue{};
            int Start = Number->start;
            bool Negative{};

            if (JSON[Start] == '-') {
                Negative = true;
                Start++;
            }

            for (int j = Start; j < Number->end; j++) {
                if (JSON[j] == '.') {
                    break;
                }

                if (JSON[j] < '0' || JSON[j] > '9') {
                    free(JSON);
                    CONFIG_LOG("Invalid enchantment level");
                    return false;
                }

                if (NumberValue < 32768) {
                    NumberValue = NumberValue * 10 + (JSON[j] - '0');

                    if (NumberValue > 32768) {
                        NumberValue = 32768;
                    }
                }
            }

            if (Negative) {
                NumberValue = -NumberValue;
            }

            if (Key->end - Key->start == 8 && !strncmp(JSON + Key->start, "minLevel", 8)) {
                MinLevel = NumberValue;
                HasMinLevel = true;
                MinStart = Number->start;
                MinEnd = Number->end;
            }
            else if (Key->end - Key->start == 8 && !strncmp(JSON + Key->start, "maxLevel", 8)) {
                MaxLevel = NumberValue;
                HasMaxLevel = true;
                MaxStart = Number->start;
                MaxEnd = Number->end;
            }

            Child += 2;
        }

        if (!HasMinLevel || !HasMaxLevel) {
            free(JSON);
            CONFIG_LOG("Missing level in enchantment %d", ID);
            return false;
        }

        if (MinLevel < 1) {
            MinLevel = 1;

            Corrections[CorrectionCount++] = {
                MinStart,
                MinEnd,
                MinLevel
            };
        }

        if (MaxLevel > 32767) {
            MaxLevel = 32767;

            Corrections[CorrectionCount++] = {
                MaxStart,
                MaxEnd,
                MaxLevel
            };
        }

        NewConfig[ID] = {MinLevel, MaxLevel};

        ID++;
        Token = Child;
    }

    if (ID != 42) {
        free(JSON);
        CONFIG_LOG("Expected 42 enchantments, got %d", ID);
        return false;
    }

    if (CorrectionCount > 0) {
        char* FixedJSON = (char*)malloc(Size + 1);

        if (!FixedJSON) {
            free(JSON);
            CONFIG_LOG("Failed to allocate corrected config");
            return false;
        }

        size_t OutputSize{};
        int Position{};

        for (int i{}; i < CorrectionCount; i++) {
            memcpy(FixedJSON + OutputSize, JSON + Position, Corrections[i].Start - Position);
            OutputSize += Corrections[i].Start - Position;

            char Number[16];
            int NumberSize = snprintf(Number, sizeof(Number), "%d", Corrections[i].Value);

            memcpy(FixedJSON + OutputSize, Number, NumberSize);
            OutputSize += NumberSize;

            Position = Corrections[i].End;
        }

        memcpy(FixedJSON + OutputSize, JSON + Position, Size - Position);
        OutputSize += Size - Position;

        File = fopen(Path, "wb");

        if (!File) {
            free(FixedJSON);
            free(JSON);
            CONFIG_LOG("Failed to rewrite config: %s", Path);
            return false;
        }

        fwrite(FixedJSON, 1, OutputSize, File);
        fclose(File);

        free(FixedJSON);
    }

    memcpy(Config, NewConfig, sizeof(Config));

    free(JSON);

    CONFIG_LOG("Loaded %d enchantments from config", ID);
#undef CONFIG_LOG
    return true;
}

int64_t GetConfiguredLevel(uint8_t ID, bool MinLevel) {
    if (ID >= 42) return 1;

    LoadConfig(true);

    return MinLevel ? Config[ID].minLevel : Config[ID].maxLevel;
}

