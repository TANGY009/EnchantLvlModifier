#pragma once

#include <cstdint>

struct EnchantmentLevel {
    int minLevel;
    int maxLevel;
};

extern EnchantmentLevel Config[42];

const char* GetConfigPath();
bool LoadConfig(bool Quiet = false);
int64_t GetConfiguredLevel(uint8_t ID, bool MinLevel);
