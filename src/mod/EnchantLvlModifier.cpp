#include "EnchantLvlModifier.h"
#include "config.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <elf.h>
#include <link.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>


int64_t LevelController::getMinLevel(void* self) {
    if (!self) return 1;

    uint8_t ID = *(uint8_t*)((uintptr_t)self + 0x8);

    return GetConfiguredLevel(ID, true);
}

int64_t LevelController::getMaxLevel(void* self) {
    if (!self) return 1;

    uint8_t ID = *(uint8_t*)((uintptr_t)self + 0x8);

    return GetConfiguredLevel(ID, false);
}

void HookLevels() {
    static const char* Vtables[] = {
        "17ProtectionEnchant",
        "11SwimEnchant",
        "18MeleeWeaponEnchant",
        "11LootEnchant",
        "14DiggingEnchant",
        "10BowEnchant",
        "14FishingEnchant",
        "18FrostWalkerEnchant",
        "14MendingEnchant",
        "19CurseBindingEnchant",
        "21CurseVanishingEnchant",
        "21TridentImpalerEnchant",
        "21TridentRiptideEnchant",
        "21TridentLoyaltyEnchant",
        "24TridentChannelingEnchant",
        "15CrossbowEnchant",
        "16SoulSpeedEnchant",
        "17SwiftSneakEnchant",
        "16WindBurstEnchant",
        "14DensityEnchant",
        "13BreachEnchant",
        "12LungeEnchant"
    };

    const size_t VtableCount = sizeof(Vtables) / sizeof(Vtables[0]);
    uintptr_t MinHook = (uintptr_t)&LevelController::getMinLevel;
    uintptr_t MaxHook = (uintptr_t)&LevelController::getMaxLevel;
    size_t Hooked{};

    for (const char* typeStr : Vtables) {
        void** Vtable = FindVtable(typeStr);

        if (!Vtable) {
            continue;
        }

        void** MinSlot = &Vtable[5];
        void** MaxSlot = &Vtable[6];

        if ((uintptr_t)*MinSlot != MinHook) {
            if (Unprotect((uintptr_t)MinSlot, sizeof(uintptr_t))) {
                *MinSlot = (void*)MinHook;
                Protect((uintptr_t)MinSlot, sizeof(uintptr_t));
            }
        }

        if ((uintptr_t)*MaxSlot != MaxHook) {
            if (Unprotect((uintptr_t)MaxSlot, sizeof(uintptr_t))) {
                *MaxSlot = (void*)MaxHook;
                Protect((uintptr_t)MaxSlot, sizeof(uintptr_t));
            }
        }

        if ((uintptr_t)*MinSlot == MinHook && (uintptr_t)*MaxSlot == MaxHook) {
            Hooked++;
        }
    }

    LOG("Hooked %zu/%zu vtables", Hooked, VtableCount);
}

uintptr_t GetLibSection(const char* libname, const char* section_name, size_t* out_size) {
    if (!libname) return 0;
    if (!section_name) section_name = ".text";

    uintptr_t base_addr{};
    char lib_path[512] = {0};

    FILE* maps = fopen("/proc/self/maps", "r");
    if (!maps) return 0;

    char line[512];

    while (fgets(line, sizeof(line), maps)) {
        if (strstr(line, libname)) {
            char path[256] = {0};

            if (sscanf(line, "%llx-%*x %*s %*x %*s %*d %255s", (unsigned long long*)&base_addr, path) >= 1) {
                if (path[0] == '/') {
                    strncpy(lib_path, path, sizeof(lib_path) - 1);
                    break;
                }
            }
        }
    }

    fclose(maps);

    if (lib_path[0] == '\0' || base_addr == 0) return 0;

    int fd = open(lib_path, O_RDONLY);
    if (fd < 0) return 0;

    struct stat st;

    if (fstat(fd, &st) < 0) {
        close(fd);
        return 0;
    }

    void* map_base = mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);

    if (map_base == MAP_FAILED) return 0;

    uintptr_t section_runtime_addr{};

    ElfW(Ehdr)* ehdr = (ElfW(Ehdr)*)map_base;

    if (ehdr->e_ident[EI_MAG0] == ELFMAG0 && ehdr->e_ident[EI_MAG1] == ELFMAG1 && ehdr->e_ident[EI_MAG2] == ELFMAG2 && ehdr->e_ident[EI_MAG3] == ELFMAG3) {
        ElfW(Shdr)* shdr = (ElfW(Shdr)*)((uintptr_t)map_base + ehdr->e_shoff);
        const char* shstrtab = (const char*)((uintptr_t)map_base + shdr[ehdr->e_shstrndx].sh_offset);

        for (int i{}; i < ehdr->e_shnum; i++) {
            const char* current_section_name = shstrtab + shdr[i].sh_name;

            if (strcasecmp(current_section_name, section_name) == 0) {
                section_runtime_addr = base_addr + shdr[i].sh_addr;

                if (out_size) {
                    *out_size = shdr[i].sh_size;
                }

                break;
            }
        }
    }

    munmap(map_base, st.st_size);

    return section_runtime_addr;
}

bool SetMemoryPermission(uintptr_t addr, size_t len, int prot) {
    if (!addr || !len) return false;

    size_t pagesize = sysconf(_SC_PAGESIZE);
    uintptr_t aligned_addr = addr & ~(pagesize - 1);
    size_t aligned_len = ((addr + len + pagesize - 1) & ~(pagesize - 1)) - aligned_addr;

    return mprotect((void*)aligned_addr, aligned_len, prot) == 0;
}

bool Unprotect(uintptr_t addr, size_t len) {
    return SetMemoryPermission(addr, len, PROT_READ | PROT_WRITE);
}

bool Protect(uintptr_t addr, size_t len) {
    return SetMemoryPermission(addr, len, PROT_READ);
}

void** FindVtable(const char* typeStr) {
    static uintptr_t rodata{}, drr{};
    static size_t rodataSize{}, drrSize{};

    if (!rodata) {
    #if defined(__ANDROID__)
        const char* module = "libminecraftpe.so";
    #else
        const char* module = "bedrock_server";
    #endif
    
        rodata = GetLibSection(module, ".rodata", &rodataSize);
        drr = GetLibSection(module, ".data.rel.ro", &drrSize);
    }

    if (!rodata || !drr) return nullptr;

    char* ztsPtr = nullptr;
    size_t classLen = strlen(typeStr);
    size_t offset{};

    while (offset < rodataSize) {
        char* match = (char*)memmem((void*)(rodata + offset), rodataSize - offset, typeStr, classLen + 1);

        if (!match) break;

        if (match == (char*)rodata || *(match - 1) == '\0') {
            ztsPtr = match;
            break;
        }

        offset = (uintptr_t)match - rodata + 1;
    }

    if (!ztsPtr) return nullptr;

    uintptr_t zts = (uintptr_t)ztsPtr;
    uintptr_t zti{};

    for (size_t i{}; i < drrSize; i += sizeof(uintptr_t)) {
        if (*(uintptr_t*)(drr + i) == zts) {
            zti = drr + i - sizeof(uintptr_t);
            break;
        }
    }

    if (!zti) return nullptr;

    uintptr_t vtable{};

    for (size_t i{}; i < drrSize; i += sizeof(uintptr_t)) {
        if (*(uintptr_t*)(drr + i) == zti) {
            uintptr_t potential_vtable = drr + i + sizeof(uintptr_t);

            if (i >= sizeof(uintptr_t) && *(uintptr_t*)(drr + i - sizeof(uintptr_t)) == 0) {
                vtable = potential_vtable;
                break;
            }

            if (!vtable) {
                vtable = potential_vtable;
            }
        }
    }

    if (!vtable) return nullptr;

    return (void**)vtable;
}

__attribute__((constructor))
void Init() {
    if (!LoadConfig()) {
        LOG("failed to load config");
        return;
    }

    HookLevels();
}

extern "C" [[gnu::visibility("default")]] void mod_init() {
    Init();
}