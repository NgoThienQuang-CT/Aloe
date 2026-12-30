set_project("aloe")
set_xmakever("2.8.0")

set_languages("gnuxx23")
set_toolchains("clang")

add_rules("mode.debug", "mode.release")
add_rules("plugin.compile_commands.autoupdate", { outputdir = "build" })

target("aloe-lib")
    set_kind("static")
    add_files("src/*.cpp|main.cpp")
    add_headerfiles("src/*.h", { install = false })
    add_installfiles("src/aloe.h", { prefixdir = "include" })
    add_includedirs("src", { public = true })
    add_cxxflags(
        "-Wall",
        "-Wextra",
        "-Werror",
        "-Wno-c23-extensions",
        "-fno-exceptions",
        "-fno-rtti",
        { public = true }
    )
    if is_mode("debug") then
        add_cxxflags("-O1", "-fsanitize=address,undefined", { public = true })
        add_ldflags("-fsanitize=address,undefined", { public = true })
    end
    if is_mode("release") then
        set_policy("build.optimization.lto", true)
    end
target_end()

target("aloe")
    set_kind("binary")
    add_files("src/main.cpp")
    add_deps("aloe-lib")
    if is_mode("release") then
        add_ldflags("-static")
    end
target_end()

target("aloe-test")
    set_kind("binary")
    add_files("test/*.cpp")
    add_deps("aloe-lib")
    add_sysincludedirs("test/include")
    add_defines("BOOST_UT_DISABLE_MODULE")
    add_tests("default")
    on_install(function() end)
target_end()
