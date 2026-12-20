set_project("EnchantLvlModifier")

set_languages("cxx23")

add_rules("mode.release")

add_cxflags("-Oz", "-fno-exceptions", "-fvisibility=hidden", "-ffunction-sections", "-fdata-sections", "-flto", "-w")
add_ldflags("-Wl,--gc-sections", "-Wl,--strip-all", "-s")

target("EnchantLvlModifier")
    set_kind("shared")
    add_rules("utils.bin2c", {extensions = {".json"}})
    add_files("src/mod/*.cpp")
    add_files("config/config.json")
    add_includedirs("src")

    if is_plat("android") then
        add_links("android", "log")
    end