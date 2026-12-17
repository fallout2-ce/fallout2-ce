// clang++ -std=c++17 -Isrc -I/opt/homebrew/include/SDL2 -Ithird_party/lodepng
//   -ffunction-sections -fdata-sections tests/hook_script_files_test.cc
//   -Wl,-dead_strip -o /tmp/hook_script_files_test && /tmp/hook_script_files_test
//
// hs_*.int hook script files: which hooks they get, that they register before
// global scripts, and that init_hook is true only during their first run.
#include "../src/sfall_global_scripts.cc"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <map>

static std::map<std::string, fallout::Program*> loaded;
static std::map<fallout::Program*, std::string> names;
static std::vector<std::string> events;

namespace fallout {
int Program::procedureCount() const { return 8; }
int fileNameListInit(const char* pattern, char*** fileNames)
{
    static char gl[] = "gl_mod.int";
    static char tohit[] = "HS_ToHit.int";
    static char std_[] = "hs_stdprocedure.int";
    static char unknown[] = "hs_nothing.int";
    static char* globals[] = { gl };
    static char* hooks[] = { tohit, std_, unknown };
    bool hookFiles = strstr(pattern, "hs_") != nullptr;
    *fileNames = hookFiles ? hooks : globals;
    return hookFiles ? 3 : 1;
}
void fileNameListFree(char***, int) { }
int scriptsGetListLength() { return 0; }
int compat_stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
Program* programCreateByPath(const char* path)
{
    Program* program = static_cast<Program*>(calloc(1, sizeof(Program)));
    loaded[path] = program;
    names[program] = path;
    return program;
}
int programFindProcedure(Program*, const char* name) { return strcmp(name, "start") == 0 ? 1 : -1; }
void programInterpret(Program* program, int)
{
    events.push_back("run " + names[program] + (sfall_gl_scr_is_running_hook_script_start() ? " init" : ""));
}
bool scriptHooksRegister(Program* program, const HookType hookType, const int, const bool)
{
    events.push_back("register " + names[program] + " " + std::to_string(hookType));
    return true;
}
bool scriptDetachedContextRegister(Program*, DetachedScriptOwnerKind) { return true; }
void tickersAdd(TickerProc*) { }
void tickersRemove(TickerProc*) { }
int scriptsGetFileName(int, char*, size_t) { return -1; }
void programExecuteProcedure(Program*, int) { }
void programFree(Program*) { }
void animationResetCombatCheck() { }
void DeleteAllTempArrays() { }
unsigned int gameTimeGetTime() { return 0; }
bool scriptDetachedContextSetFixedParam(Program*, int) { return true; }
void scriptDetachedContextUnregister(Program*) { }
const char* gScriptProcNames[SCRIPT_PROC_COUNT] = {
    "no_p_proc", "start", "", "", "", "", "", "", "", "", "", "", "", "",
    "", "", "", "", "", "", "", "", "", "", "", "", "", ""
};
} // namespace fallout

int main()
{
    using namespace fallout;

    assert(sfall_gl_scr_init());
    sfall_gl_scr_exec_start_proc();

    std::string toHit = "scripts\\HS_ToHit.int";
    std::string standard = "scripts\\hs_stdprocedure.int";
    auto reg = [](const std::string& path, HookType hook) { return "register " + path + " " + std::to_string(hook); };
    std::vector<std::string> expected {
        reg(toHit, HOOK_TOHIT),
        reg(standard, HOOK_STDPROCEDURE),
        reg(standard, HOOK_STDPROCEDURE_END),
        "run " + toHit + " init",
        "run " + standard + " init",
        "run " + standard + " init",
        "run scripts\\gl_mod.int",
    };
    assert(events == expected);
    assert(names.size() == 4);
    assert(!sfall_gl_scr_is_running_hook_script_start());
    puts("hook script files: all checks passed");
}
