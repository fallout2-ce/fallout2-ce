#include "sfall_global_scripts.h"

#include <algorithm>
#include <cstring>
#include <list>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "animation.h"
#include "db.h"
#include "input.h"
#include "platform_compat.h"
#include "scripts.h"
#include "sfall_arrays.h"
#include "sfall_config.h"
#include "sfall_script_hooks.h"

namespace fallout {

static constexpr int kGlobalScriptBusyFlags = PROGRAM_FLAG_FATAL_ERROR
    | PROGRAM_FLAG_CHILD_CALL
    | PROGRAM_FLAG_CHILD_SPAWN;

// sfall runs global script procs directly. CE keeps globals outside the normal
// program list, so pending callbacks are resumed here; use a large bounded burst
// to avoid stretching UI callbacks over multiple frames.
static constexpr int kGlobalScriptContinuationBurstSize = 100;

struct GlobalScript {
    Program* program = nullptr;
    int procs[SCRIPT_PROC_COUNT] = { 0 };
    int repeat = 0;
    int count = 0;
    int mode = 0;
    bool once = true;
    struct Timer {
        unsigned int id = 0;
        unsigned int dueTime = 0;
        int fixedParam = 0;
        bool isActive = true;
        bool isExecuting = false;
    };
    std::list<Timer> timers;
    unsigned int nextTimerId = 1;
    int timerProcessingDepth = 0;
};

struct GlobalScriptsState {
    std::vector<std::string> paths;
    std::vector<std::pair<std::string, HookType>> hookScripts;
    std::vector<GlobalScript> globalScripts;
    std::unordered_set<Program*> loadedNonGlobalPrograms;
};

static GlobalScriptsState* state = nullptr;

// sfall's predefined hook script files. A file may serve two hooks.
static constexpr struct {
    const char* name;
    HookType hook;
} kHookScriptFiles[] = {
    { "hs_adjustfid", HOOK_ADJUSTFID },
    { "hs_adjustpoison", HOOK_ADJUSTPOISON },
    { "hs_adjustrads", HOOK_ADJUSTRADS },
    { "hs_afterhitroll", HOOK_AFTERHITROLL },
    { "hs_ammocost", HOOK_AMMOCOST },
    { "hs_barterprice", HOOK_BARTERPRICE },
    { "hs_bestweapon", HOOK_BESTWEAPON },
    { "hs_buildsfxweapon", HOOK_BUILDSFXWEAPON },
    { "hs_calcapcost", HOOK_CALCAPCOST },
    { "hs_canuseweapon", HOOK_CANUSEWEAPON },
    { "hs_cartravel", HOOK_CARTRAVEL },
    { "hs_combatdamage", HOOK_COMBATDAMAGE },
    { "hs_combatturn", HOOK_COMBATTURN },
    { "hs_deathanim1", HOOK_DEATHANIM1 },
    { "hs_deathanim2", HOOK_DEATHANIM2 },
    { "hs_descriptionobj", HOOK_DESCRIPTIONOBJ },
    { "hs_encounter", HOOK_ENCOUNTER },
    { "hs_explosivetimer", HOOK_EXPLOSIVETIMER },
    { "hs_findtarget", HOOK_FINDTARGET },
    { "hs_gamemodechange", HOOK_GAMEMODECHANGE },
    { "hs_hexaiblocking", HOOK_HEXAIBLOCKING },
    { "hs_hexmoveblocking", HOOK_HEXMOVEBLOCKING },
    { "hs_hexshootblocking", HOOK_HEXSHOOTBLOCKING },
    { "hs_hexsightblocking", HOOK_HEXSIGHTBLOCKING },
    { "hs_inventorymove", HOOK_INVENTORYMOVE },
    { "hs_invenwield", HOOK_INVENWIELD },
    { "hs_itemdamage", HOOK_ITEMDAMAGE },
    { "hs_keypress", HOOK_KEYPRESS },
    { "hs_mouseclick", HOOK_MOUSECLICK },
    { "hs_movecost", HOOK_MOVECOST },
    { "hs_ondeath", HOOK_ONDEATH },
    { "hs_onexplosion", HOOK_ONEXPLOSION },
    { "hs_removeinvenobj", HOOK_REMOVEINVENOBJ },
    { "hs_resttimer", HOOK_RESTTIMER },
    { "hs_rollcheck", HOOK_ROLLCHECK },
    { "hs_setglobalvar", HOOK_SETGLOBALVAR },
    { "hs_setlighting", HOOK_SETLIGHTING },
    { "hs_sneak", HOOK_SNEAK },
    { "hs_steal", HOOK_STEAL },
    { "hs_stdprocedure", HOOK_STDPROCEDURE },
    { "hs_stdprocedure", HOOK_STDPROCEDURE_END },
    { "hs_subcombatdmg", HOOK_SUBCOMBATDAMAGE },
    { "hs_targetobject", HOOK_TARGETOBJECT },
    { "hs_tohit", HOOK_TOHIT },
    { "hs_useanimobj", HOOK_USEANIMOBJ },
    { "hs_useobj", HOOK_USEOBJ },
    { "hs_useobjon", HOOK_USEOBJON },
    { "hs_useskill", HOOK_USESKILL },
    { "hs_useskillon", HOOK_USESKILLON },
    { "hs_withinperception", HOOK_WITHINPERCEPTION },
};

static bool runningHookScriptStart = false;

bool sfall_gl_scr_is_running_hook_script_start()
{
    return runningHookScriptStart;
}

static bool sfall_gl_scr_is_game_script(const char* fileName)
{
    // sfall only skips scripts listed in scripts.lst if their base name is <= 8 chars.
    const char* dot = strchr(fileName, '.');
    size_t baseLen = dot != nullptr ? static_cast<size_t>(dot - fileName) : strlen(fileName);
    if (baseLen > 8) {
        return false;
    }

    for (int index = 0; index < scriptsGetListLength(); index++) {
        char gameScriptFileName[100];
        if (scriptsGetFileName(index, gameScriptFileName, sizeof(gameScriptFileName)) == -1) {
            continue;
        }

        if (compat_stricmp(fileName, gameScriptFileName) == 0) {
            return true;
        }
    }

    return false;
}

bool sfall_gl_scr_init()
{
    state = new (std::nothrow) GlobalScriptsState();
    if (state == nullptr) {
        return false;
    }

    // CE: always use "scripts\gl*.int" as global script path
    const char* scriptPath = "scripts\\gl*.int";
    const char* dir = "scripts";
    char** files;
    int filesLength = fileNameListInit(scriptPath, &files);
    if (filesLength != 0) {
        for (int index = 0; index < filesLength; index++) {
            if (sfall_gl_scr_is_game_script(files[index])) {
                continue;
            }

            char path[COMPAT_MAX_PATH];
            snprintf(path, sizeof(path), "%s\\%s", dir, files[index]);
            state->paths.push_back(std::string { path });
        }

        fileNameListFree(&files, 0);
    }

    std::sort(state->paths.begin(), state->paths.end());

    filesLength = fileNameListInit("scripts\\hs_*.int", &files);
    if (filesLength != 0) {
        for (int index = 0; index < filesLength; index++) {
            std::string name { files[index] };
            name.resize(name.find_last_of('.'));
            for (const auto& hookScript : kHookScriptFiles) {
                if (compat_stricmp(name.c_str(), hookScript.name) == 0) {
                    state->hookScripts.push_back({ std::string { dir } + "\\" + files[index], hookScript.hook });
                }
            }
        }

        fileNameListFree(&files, 0);
    }

    // sfall starts them in hook ID order.
    std::sort(state->hookScripts.begin(), state->hookScripts.end(), [](const auto& left, const auto& right) {
        return left.second < right.second;
    });

    return true;
}

void sfall_gl_scr_reset()
{
    if (state != nullptr) {
        sfall_gl_scr_remove_all();
    }
}

void sfall_gl_scr_exit()
{
    if (state != nullptr) {
        sfall_gl_scr_remove_all();

        delete state;
        state = nullptr;
    }
}

// Returns the program, or nullptr when the script cannot be loaded.
static Program* sfall_gl_scr_load(const std::string& path)
{
    Program* program = programCreateByPath(path.c_str());
    if (program != nullptr) {
        scriptDetachedContextRegister(program, DetachedScriptOwnerKind::GlobalScript);

        GlobalScript scr;
        scr.program = program;

        for (ScriptProc action = SCRIPT_PROC_FIRST; action < SCRIPT_PROC_COUNT; action++) {
            scr.procs[action] = programFindProcedure(program, gScriptProcNames[action]);
        }

        state->globalScripts.push_back(std::move(scr));
    }
    return program;
}

void sfall_gl_scr_exec_start_proc()
{
    // Hook script files load first, so they run after the hooks that global
    // scripts register (last registered runs first), as in sfall. A file that
    // serves two hooks is loaded once for each.
    std::vector<Program*> hookPrograms;
    for (const auto& [path, hook] : state->hookScripts) {
        Program* program = sfall_gl_scr_load(path);
        if (program == nullptr) {
            continue;
        }

        int startProc = programFindProcedure(program, gScriptProcNames[SCRIPT_PROC_START]);
        if (startProc > 0) {
            scriptHooksRegister(program, hook, startProc);
        }
        hookPrograms.push_back(program);
    }

    runningHookScriptStart = true;
    for (Program* program : hookPrograms) {
        programInterpret(program, -1);
    }
    runningHookScriptStart = false;

    for (auto& path : state->paths) {
        Program* globalScript = sfall_gl_scr_load(path);
        if (globalScript != nullptr) {
            programInterpret(globalScript, -1);
        }
    }

    tickersAdd(sfall_gl_scr_process_input);
}

void sfall_gl_scr_remove_all()
{
    tickersRemove(sfall_gl_scr_process_input);

    for (auto& scr : state->globalScripts) {
        scriptDetachedContextUnregister(scr.program);
        programFree(scr.program);
    }

    state->globalScripts.clear();
    state->loadedNonGlobalPrograms.clear();
}

static bool sfall_gl_scr_can_execute_proc(Program* program, int proc)
{
    // matches check in scriptExecProc()
    return proc != -1 && (program->flags & kGlobalScriptBusyFlags) == 0;
}

// Execute proc if it is found and not "busy".  Returns true if proc was executed
static bool sfall_gl_scr_execute_proc_if_ready(Program* program, int proc)
{
    if (!sfall_gl_scr_can_execute_proc(program, proc)) {
        return false;
    }

    programExecuteProcedure(program, proc);
    return true;
}

static void sfall_gl_scr_cleanup_timers(GlobalScript& scr)
{
    if (scr.timerProcessingDepth != 0) {
        return;
    }

    scr.timers.remove_if([](const GlobalScript::Timer& timer) {
        return !timer.isActive && !timer.isExecuting;
    });
}

static GlobalScript::Timer* sfall_gl_scr_find_timer(GlobalScript& scr, unsigned int timerId)
{
    for (auto& timer : scr.timers) {
        if (timer.id == timerId) {
            return &timer;
        }
    }

    return nullptr;
}

static GlobalScript::Timer* sfall_gl_scr_find_due_timer(GlobalScript& scr, unsigned int now)
{
    for (auto& timer : scr.timers) {
        if (!timer.isActive) {
            continue;
        }

        if (now < timer.dueTime) {
            return nullptr;
        }

        return &timer;
    }

    return nullptr;
}

static void sfall_gl_scr_execute_due_timers(GlobalScript& scr)
{
    unsigned int now = gameTimeGetTime();
    scr.timerProcessingDepth++;

    while (GlobalScript::Timer* timer = sfall_gl_scr_find_due_timer(scr, now)) {
        if (!sfall_gl_scr_can_execute_proc(scr.program, scr.procs[SCRIPT_PROC_TIMED])) {
            break;
        }

        unsigned int timerId = timer->id;
        int fixedParam = timer->fixedParam;
        timer->isActive = false;
        timer->isExecuting = true;

        scriptDetachedContextSetFixedParam(scr.program, fixedParam);
        programExecuteProcedure(scr.program, scr.procs[SCRIPT_PROC_TIMED]);
        // TODO: If the timed procedure starts a child script or other suspended
        // flow, keep fixedParam until the procedure actually completes.
        scriptDetachedContextSetFixedParam(scr.program, 0);

        timer = sfall_gl_scr_find_timer(scr, timerId);
        if (timer != nullptr) {
            timer->isExecuting = false;
        }
    }

    scr.timerProcessingDepth--;
    sfall_gl_scr_cleanup_timers(scr);
}

void sfall_gl_scr_exec_map_update_scripts(ScriptProc proc)
{
    for (auto& scr : state->globalScripts) {
        if (scr.mode == 0 || scr.mode == 3) {
            sfall_gl_scr_execute_proc_if_ready(scr.program, scr.procs[proc]);
        }
    }
}

static void sfall_gl_scr_process_simple(int mode1, int mode2)
{
    for (auto& scr : state->globalScripts) {
        sfall_gl_scr_execute_due_timers(scr);

        if (scr.repeat != 0 && (scr.mode == mode1 || scr.mode == mode2)) {
            scr.count++;
            if (scr.count >= scr.repeat) {
                if (sfall_gl_scr_execute_proc_if_ready(scr.program, scr.procs[SCRIPT_PROC_START])) {
                    scr.count = 0;
                } else {
                    scr.count = scr.repeat;
                }
            }
        }
    }

    // reg_anim_combat_check flips the global gRegAnimCombatCheck flag in
    // animation.cc. Resetting it only once after the whole loop means one
    // global script can disable the combat check and leak that setting into
    // later global scripts executed in the same tick. Might be better to save/restore.
    DeleteAllTempArrays();
    animationResetCombatCheck();
}

void sfall_gl_scr_process_main()
{
    sfall_gl_scr_process_simple(0, 3);
}

void sfall_gl_scr_process_input()
{
    sfall_gl_scr_process_simple(1, 1);
}

void sfall_gl_scr_process_worldmap()
{
    sfall_gl_scr_process_simple(2, 3);
}

static GlobalScript* sfall_gl_scr_map_program_to_scr(Program* program)
{
    auto it = std::find_if(state->globalScripts.begin(),
        state->globalScripts.end(),
        [&program](const GlobalScript& scr) {
            return scr.program == program;
        });
    return it != state->globalScripts.end() ? &(*it) : nullptr;
}

bool sfall_gl_scr_add_timer_event(Program* program, int delay, int fixedParam)
{
    GlobalScript* scr = sfall_gl_scr_map_program_to_scr(program);
    if (scr == nullptr) {
        return false;
    }

    GlobalScript::Timer timer;
    timer.id = scr->nextTimerId++;
    if (scr->nextTimerId == 0) {
        scr->nextTimerId = 1;
    }
    timer.dueTime = gameTimeGetTime() + static_cast<unsigned int>(delay);
    timer.fixedParam = fixedParam;
    scr->timers.push_back(timer);
    // TODO: Insert into the ordered position instead of sorting the whole list
    // after every timer add.
    scr->timers.sort([](const GlobalScript::Timer& a, const GlobalScript::Timer& b) {
        return a.dueTime < b.dueTime;
    });
    return true;
}

bool sfall_gl_scr_remove_timer_events(Program* program, int fixedParam)
{
    GlobalScript* scr = sfall_gl_scr_map_program_to_scr(program);
    if (scr == nullptr) {
        return false;
    }

    for (auto& timer : scr->timers) {
        if (timer.fixedParam == fixedParam) {
            timer.isActive = false;
        }
    }

    sfall_gl_scr_cleanup_timers(*scr);
    return true;
}

bool sfall_gl_scr_remove_all_timer_events(Program* program)
{
    GlobalScript* scr = sfall_gl_scr_map_program_to_scr(program);
    if (scr == nullptr) {
        return false;
    }

    for (auto& timer : scr->timers) {
        timer.isActive = false;
    }

    sfall_gl_scr_cleanup_timers(*scr);
    return true;
}

bool sfall_gl_scr_is_global_script(Program* program)
{
    return state != nullptr && sfall_gl_scr_map_program_to_scr(program) != nullptr;
}

void sfall_gl_scr_set_repeat(Program* program, int frames)
{
    GlobalScript* scr = sfall_gl_scr_map_program_to_scr(program);
    if (scr != nullptr) {
        if (frames == -1) {
            // sfall: -1 flips the script type (0 and 1), not the repeat rate.
            scr->mode = (scr->mode == 0) ? 1 : 0;
        } else {
            scr->repeat = frames;
        }
    }
}

void sfall_gl_scr_set_type(Program* program, int type)
{
    if (type < 0 || type > 3) {
        return;
    }

    GlobalScript* scr = sfall_gl_scr_map_program_to_scr(program);
    if (scr != nullptr) {
        scr->mode = type;
    }
}

bool sfall_gl_scr_is_loaded(Program* program)
{
    GlobalScript* scr = sfall_gl_scr_map_program_to_scr(program);
    if (scr != nullptr) {
        if (scr->once) {
            scr->once = false;
            return true;
        }

        return false;
    }

    // Not a global script: track per-program load state until game reset.
    if (state != nullptr) {
        return state->loadedNonGlobalPrograms.insert(program).second;
    }

    return true;
}

void sfall_gl_scr_update(int burstSize)
{
    int globalScriptBurstSize = std::max(burstSize, kGlobalScriptContinuationBurstSize);
    for (auto& scr : state->globalScripts) {
        programInterpret(scr.program, globalScriptBurstSize);
        programProcessProcedureEvents(scr.program);
    }
}

} // namespace fallout
