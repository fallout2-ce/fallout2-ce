// clang++ -std=c++17 -Isrc -I/opt/homebrew/include/SDL2 -Ithird_party/lodepng
//   -ffunction-sections -fdata-sections tests/global_script_repeat_test.cc
//   -Wl,-dead_strip -o /tmp/global_script_repeat_test && /tmp/global_script_repeat_test
//
// set_global_script_repeat(-1) flips the script type and keeps the repeat rate,
// as sfall's SetGlobalScriptRepeat does.
#include "../src/sfall_global_scripts.cc"

#include <cassert>
#include <cstdio>

int main()
{
    using namespace fallout;

    static GlobalScriptsState scripts;
    state = &scripts;
    Program program {};
    GlobalScript script;
    script.program = &program;
    scripts.globalScripts.push_back(script);
    GlobalScript& added = scripts.globalScripts.front();

    sfall_gl_scr_set_repeat(&program, 30);
    assert(added.repeat == 30 && added.mode == 0);
    sfall_gl_scr_set_repeat(&program, -1);
    assert(added.repeat == 30 && added.mode == 1);
    sfall_gl_scr_set_repeat(&program, -1);
    assert(added.repeat == 30 && added.mode == 0);
    added.mode = 3;
    sfall_gl_scr_set_repeat(&program, -1);
    assert(added.mode == 0);
    puts("global script repeat: all checks passed");
}
