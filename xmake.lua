set_project("aloe")
set_xmakever("2.8.0")

set_languages("gnuxx23")
set_toolchains("clang")

add_rules("mode.debug", "mode.release")
add_rules("plugin.compile_commands.autoupdate", {outputdir = "build"})

task("format")
    set_menu {
        usage = "xmake format",
        description = "Format source files with clang-format",
    }
    on_run(function ()
        local files = {}
        for _, pattern in ipairs({"src/*.cpp", "src/*.h", "test/*.cpp"}) do
            for _, file in ipairs(os.files(pattern)) do
                table.insert(files, file)
            end
        end
        os.vexecv("clang-format", table.join({"-i"}, files))
    end)

target("aloe-lib")
    set_kind("static")
    add_files("src/*.cpp|main.cpp")
    add_headerfiles("src/*.h", {install = false})
    add_installfiles("src/aloe.h", {prefixdir = "include"})
    add_includedirs("src", {public = true})
    add_cxxflags("-Wall", "-Wextra", "-Werror", "-fno-exceptions", "-fno-rtti", {public = true})
    if is_mode("debug") then
        add_cxxflags("-fsanitize=address,undefined", {public = true})
        add_ldflags("-fsanitize=address,undefined", {public = true})
    end

target("aloe")
    set_kind("binary")
    add_files("src/main.cpp")
    add_deps("aloe-lib")
    if is_mode("release") then
        add_ldflags("-static", {force = true})
    end

target("aloe-test")
    set_kind("binary")
    add_files("test/*.cpp")
    add_deps("aloe-lib")
    add_sysincludedirs("test/include")
    add_defines("BOOST_UT_DISABLE_MODULE")
    add_defines(string.format('ALOE_TEST_DIR="%s/test/language"', os.projectdir()))
    add_defines(string.format('ALOE_CORE_DIR="%s/test/core"', os.projectdir()))
    add_tests("default")
    on_install(function () end)
