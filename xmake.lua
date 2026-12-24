-- Dynamic Immersion UI: one DLL for every flat runtime (SE 1.5.97 and later, AE) through Address Library.

set_config("skyrim_se", true)
set_config("skyrim_ae", true)
set_config("skyrim_vr", false)

includes("lib/commonlibsse-ng")
add_requires("minhook v1.3.4")

set_project("DIUI")
set_version("0.2.0")
set_license("GPL-3.0")
set_languages("c++23")
set_warnings("allextra")

add_rules("mode.debug", "mode.releasedbg")
add_rules("plugin.vsxmake.autoupdate")

target("DIUI")
    add_rules("commonlibsse-ng.plugin", {
        name = "DIUI",
        author = "Thorium AI",
        description = "Shows each part of the gameplay UI only when it is needed."
    })

    add_files("src/**.cpp")
    add_headerfiles("src/**.h")
    add_includedirs("src")
    add_sysincludedirs("extern")
    add_packages("minhook")
    add_syslinks("user32", "psapi", "d3dcompiler")
    set_pcxxheader("src/pch.h")
