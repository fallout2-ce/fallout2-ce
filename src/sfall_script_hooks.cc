#include "sfall_script_hooks.h"

#include <algorithm>
#include <climits>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "animation_defs.h"
#include "db.h"
#include "debug.h"
#include "game.h"
#include "interface.h"
#include "interpreter_extra.h"
#include "map.h"
#include "queue.h"
#include "random.h"
#include "scripts.h"
#include "skill.h"
#include "test_agent.h"
#include "worldmap.h"

#include <assert.h>

namespace fallout {

static int normalizeGameTimeForScript(unsigned int gameTime)
{
    // Fallout saves ticks as uint32 but scripts expect int32.  Wrapping at INT_MAX means
    // that scripts will at least see positive ticks between 6.8y and 13y of game time.
    // There isn't an elegant solution to this; scripts should use get_year instead of relying
    // on absolute tick count
    return static_cast<int>(gameTime % INT_MAX);
}

struct ScriptHook {
    Program* program = nullptr;
    int procedureIndex = -1;
};

static std::vector<ScriptHook> scriptHooks[HOOK_COUNT];
static std::vector<ScriptHook> scriptHooksSpec[HOOK_COUNT];

constexpr size_t MAX_HOOK_CALL_DEPTH = 8;

std::vector<ScriptHookCall*> ScriptHookCall::_callStack;

ScriptHookValue::ScriptHookValue(ProgramValue value)
    : _value(value)
{
}

ScriptHookValue ScriptHookValue::fromProgramValue(Program* program, ProgramValue value)
{
    ScriptHookValue hookValue(value);
    if (value.isString()) {
        assert(program != nullptr);
        hookValue._isString = true;
        hookValue._stringValue = value.asString(program);
    }
    return hookValue;
}

ProgramValue ScriptHookValue::toProgramValue(Program* program) const
{
    if (_isString) {
        if (program == nullptr) {
            debugPrint("ScriptHookValue::toProgramValue: cannot convert string without program");
            return ProgramValue(0);
        }
        return programMakeString(program, _stringValue.c_str());
    }
    return _value;
}

bool ScriptHookValue::isString() const
{
    return _isString;
}

bool ScriptHookValue::isInt() const
{
    return !_isString && _value.isInt();
}

bool ScriptHookValue::isPointer() const
{
    return !_isString && _value.isPointer();
}

int ScriptHookValue::asInt() const
{
    return _isString ? 0 : _value.asInt();
}

float ScriptHookValue::asFloat() const
{
    return _isString ? 0.0f : _value.asFloat();
}

Object* ScriptHookValue::asObject() const
{
    return _isString ? nullptr : _value.asObject();
}

const char* ScriptHookValue::asString() const
{
    return _isString ? _stringValue.c_str() : "";
}

ScriptHookCall* ScriptHookCall::current()
{
    return !_callStack.empty() ? _callStack.back() : nullptr;
}

ScriptHookCall::ScriptHookCall(HookType hookType, int maxReturnValues, std::initializer_list<ProgramValue> args)
    : _hookType(hookType)
    , _maxRetVals(maxReturnValues)
{
    assert(hookType >= 0 && hookType < HOOK_COUNT && maxReturnValues >= 0 && maxReturnValues <= HOOKS_MAX_RETURN_VALUES && args.size() <= HOOKS_MAX_ARGUMENTS);
    for (auto arg : args) {
        _args[_numArgs++] = ScriptHookValue(arg);
    }
}

void ScriptHookCall::setArgAt(int idx, Program* program, ProgramValue value)
{
    assert(idx >= 0 && idx < _numArgs);
    _args[idx] = ScriptHookValue::fromProgramValue(program, value);
}

void ScriptHookCall::addReturnValueFromScript(Program* program, ProgramValue value)
{
    assert(_scriptRetVals < HOOKS_MAX_RETURN_VALUES);
    if (_scriptRetVals >= _maxRetVals)
        return;

    _retVals[_scriptRetVals++] = ScriptHookValue::fromProgramValue(program, value);

    if (_scriptRetVals > _numRetVals) {
        _numRetVals = _scriptRetVals;
    }
}

ProgramValue ScriptHookCall::getArgAt(int idx, Program* program) const
{
    assert(idx >= 0 && idx < _numArgs);
    return _args[idx].toProgramValue(program);
}

const ScriptHookValue& ScriptHookCall::getReturnValueAt(int idx) const
{
    assert(idx >= 0 && idx < _numRetVals);
    return _retVals[idx];
}

int ScriptHookCall::numArgs() const { return _numArgs; }
int ScriptHookCall::maxReturnValues() const { return _maxRetVals; }
int ScriptHookCall::numReturnValues() const { return _numRetVals; }
int ScriptHookCall::numScriptReturnValues() const { return _scriptRetVals; }
HookType ScriptHookCall::hookType() const { return _hookType; }

// Integers as numbers, objects as their proto id (-1 for none), strings quoted.
static std::string hookValueToJson(const ScriptHookValue& value)
{
    if (value.isString()) {
        std::string text = "\"";
        for (const char* c = value.asString(); c != nullptr && *c != '\0'; c++) {
            if (*c == '"' || *c == '\\') {
                text += '\\';
            }
            text += static_cast<unsigned char>(*c) < 32 ? ' ' : *c;
        }
        return text + "\"";
    }

    if (value.isPointer()) {
        Object* object = value.asObject();
        return object != nullptr ? "{\"pid\":" + std::to_string(object->pid) + "}" : "null";
    }

    return std::to_string(value.asInt());
}

struct PerceptionTelemetryKey {
    const Object* watcher;
    const Object* target;
    int type;

    bool operator==(const PerceptionTelemetryKey& other) const
    {
        return watcher == other.watcher && target == other.target && type == other.type;
    }
};

struct PerceptionTelemetryKeyHash {
    size_t operator()(const PerceptionTelemetryKey& key) const
    {
        size_t h1 = std::hash<const void*>{}(key.watcher);
        size_t h2 = std::hash<const void*>{}(key.target);
        size_t h3 = std::hash<int>{}(key.type);
        return h1 ^ (h2 << 1) ^ (h3 << 2);
    }
};

static bool shouldEmitHookToTestAgent(HookType hookType, int scriptCount, const ScriptHookValue* args, int numArgs)
{
    // HOOK_WITHINPERCEPTION is polled on every AI tick by Fallout 2. Keep the real hook
    // running on every call for mod scripts, but only emit test-agent telemetry when:
    //   - a mod script is actively hooked on HOOK_WITHINPERCEPTION (scriptCount > 0), or
    //   - this (watcher, target, type) pair is seen for the first time on the current map/elevation, or
    //   - its perception result changed (e.g. entered or left perception range).
    if (hookType != HOOK_WITHINPERCEPTION || scriptCount > 0 || numArgs < 4) {
        return true;
    }

    static std::unordered_map<PerceptionTelemetryKey, int, PerceptionTelemetryKeyHash> lastResults;
    static int lastMap = -1;
    static int lastElevation = -1;

    int curMap = static_cast<int>(mapGetCurrentMap());
    int curElev = static_cast<int>(gElevation);
    if (curMap != lastMap || curElev != lastElevation) {
        lastResults.clear();
        lastMap = curMap;
        lastElevation = curElev;
    }

    PerceptionTelemetryKey key { args[0].asObject(), args[1].asObject(), args[3].asInt() };
    int result = args[2].asInt();
    auto it = lastResults.find(key);
    if (it != lastResults.end() && it->second == result) {
        return false;
    }
    lastResults[key] = result;
    return true;
}

void ScriptHookCall::reportToTestAgent() const
{
    int scriptCount = static_cast<int>(scriptHooks[_hookType].size() + scriptHooksSpec[_hookType].size());
    if (!shouldEmitHookToTestAgent(_hookType, scriptCount, _args, _numArgs)) {
        return;
    }

    std::string args = "[";
    for (int index = 0; index < _numArgs; index++) {
        args += (index > 0 ? "," : "") + hookValueToJson(_args[index]);
    }
    args += "]";

    std::string returns = "[";
    for (int index = 0; index < _numRetVals; index++) {
        returns += (index > 0 ? "," : "") + hookValueToJson(_retVals[index]);
    }
    returns += "]";

    testAgentHandleHook(static_cast<int>(_hookType), scriptCount, args.c_str(), returns.c_str());
}

void ScriptHookCall::call()
{
    if (_callStack.size() == MAX_HOOK_CALL_DEPTH) {
        debugPrint("! ERROR: Maximum Script Hook call depth reached! Last hook: %d", _hookType);
        return;
    }
    _callStack.push_back(this);

    const auto& hooksOfType = scriptHooks[_hookType];
    for (int i = static_cast<int>(hooksOfType.size()) - 1; i >= 0; --i) {
        const auto& hook = hooksOfType[i];
        _scriptArgs = 0;
        _scriptRetVals = 0;
        programExecuteProcedure(hook.program, hook.procedureIndex);
    }

    const auto& specHooksOfType = scriptHooksSpec[_hookType];
    for (size_t i = 0; i < specHooksOfType.size(); ++i) {
        const auto& hook = specHooksOfType[i];
        _scriptArgs = 0;
        _scriptRetVals = 0;
        programExecuteProcedure(hook.program, hook.procedureIndex);
    }

    if (testAgentIsActive()) {
        reportToTestAgent();
    }

    assert(_callStack.back() == this);
    _callStack.pop_back();
}

ProgramValue ScriptHookCall::getNextArgFromScript(Program* program)
{
    if (_scriptArgs >= _numArgs) {
        return { 0 };
    }
    return _args[_scriptArgs++].toProgramValue(program);
}

bool scriptHooksRegister(Program* program, const HookType hookType, const int procedureIndex, const bool spec)
{
    assert(program != nullptr && hookType >= 0 && hookType < HOOK_COUNT && procedureIndex >= 0 && procedureIndex < program->procedureCount());

    auto& hooksByType = scriptHooks[hookType];
    auto& specHooksByType = scriptHooksSpec[hookType];
    const bool isUnregisterRequest = procedureIndex == 0;
    // As in sfall, a script has one entry per hook. Registering again changes
    // nothing, procedure 0 removes the entry.
    for (auto* hooks : { &hooksByType, &specHooksByType }) {
        for (auto it = hooks->begin(); it != hooks->end(); ++it) {
            if (it->program == program) {
                if (isUnregisterRequest) {
                    hooks->erase(it);
                }
                return true;
            }
        }
    }
    if (isUnregisterRequest) {
        // Unregistering a hook that is not currently registered is a silent no-op in sfall.
        return true;
    }

    // Normal hooks run LIFO (iterated in reverse); spec hooks run FIFO after normal hooks.
    if (spec) {
        specHooksByType.push_back(ScriptHook { program, procedureIndex });
    } else {
        hooksByType.push_back(ScriptHook { program, procedureIndex });
    }
    return true; // register success
}

/*
Runs before/after Fallout executes a standard procedure (handler) in any script
of any object. This hook will not be executed for `start`, `critter_p_proc`,
`timed_event_p_proc`, or `map_update_p_proc`.

int     arg0 - the number of the standard script handler (see *_proc in define.h)
Obj     arg1 - the object that owns this handler (self_obj)
Obj     arg2 - the object that called this handler (source_obj, can be 0)
int     arg3 - always 0 for HOOK_STDPROCEDURE, always 1 for HOOK_STDPROCEDURE_END
Obj     arg4 - the object that is acted upon by this handler (target_obj, can be 0)
int     arg5 - the parameter of this call (fixed_param), useful for combat_proc

int     ret0 - pass -1 to cancel the execution of the handler
*/
bool scriptHooks_StdProcedure(ScriptProc procedureNumber, Object* self, Object* source, Object* target, int fixedParam, bool after)
{
    if (procedureNumber == SCRIPT_PROC_START
        || procedureNumber == SCRIPT_PROC_CRITTER
        || procedureNumber == SCRIPT_PROC_TIMED
        || procedureNumber == SCRIPT_PROC_MAP_UPDATE) {
        return false;
    }

    ScriptHookCall hook(after ? HOOK_STDPROCEDURE_END : HOOK_STDPROCEDURE, after ? 0 : 1,
        { procedureNumber, self, source, after ? 1 : 0, target, fixedParam });
    hook.call();

    if (after || hook.numReturnValues() <= 0) {
        return false;
    }

    return hook.getReturnValueAt(0).asInt() == -1;
}

static void scriptHooksClear()
{
    for (auto& hooks : scriptHooks) {
        hooks.clear();
    }
    for (auto& hooks : scriptHooksSpec) {
        hooks.clear();
    }
}

bool scriptHooksInit()
{
    return true;
}

void scriptHooksReset()
{
    scriptHooksClear();
}

void scriptHooksExit()
{
    scriptHooksClear();
}

int scriptHooks_SetGlobalVar(GameGlobalVar var, int value)
{
    if (!gGameLoaded || scriptHooks[HOOK_SETGLOBALVAR].empty() || !globalVariableIsValid(var)) {
        return value;
    }

    // A callback can set globals without directly reentering this hook.
    const auto* currentHook = ScriptHookCall::current();
    if (currentHook != nullptr && currentHook->hookType() == HOOK_SETGLOBALVAR) {
        return value;
    }

    ScriptHookCall hook(HOOK_SETGLOBALVAR, 1, { var, value });
    hook.call();

    return hook.numReturnValues() != 0 ? hook.getReturnValueAt(0).asInt() : value;
}

/*
Runs once every time when the game mode was changed, like opening/closing the inventory, character screen, pipboy, etc.

int arg0 - event type: 1 - when the player exits the game, 0 - otherwise
int arg1 - the previous game mode
*/
void scriptHooks_GameModeChange(int exit, GameMode::Flags previousGameMode)
{
    ScriptHookCall(HOOK_GAMEMODECHANGE, 0, { exit, previousGameMode }).call();
}

/*
Runs continuously while the player is resting (using pipboy alarm clock).

int arg0 - the game time in ticks
int arg1 - event type: 1 - when the resting ends normally, -1 - when pressing ESC to cancel the timer, 0 - otherwise
int arg2 - the hour part of the length of resting time
int arg3 - the minute part of the length of resting time

int ret0 - pass 1 to interrupt the resting, pass 0 to continue the rest if it was interrupted by pressing ESC key
*/
bool scriptHooks_RestTimer(unsigned int gameTime, RestEventType eventType, int hours, int minutes)
{
    assert(eventType == REST_EVENT_TYPE_CANCEL || eventType == REST_EVENT_TYPE_PROGRESS || eventType == REST_EVENT_TYPE_COMPLETE);
    assert(hours >= 0);
    assert(minutes >= 0 && minutes < 60);

    ScriptHookCall hook(HOOK_RESTTIMER, 1, { normalizeGameTimeForScript(gameTime), eventType, hours, minutes });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return eventType == REST_EVENT_TYPE_CANCEL;
    }

    const int overrideResult = hook.getReturnValueAt(0).asInt();
    if (overrideResult == 1) {
        return true;
    }
    if (overrideResult == 0) {
        if (eventType == REST_EVENT_TYPE_CANCEL) {
            return false;
        }
        debugPrint("HOOK_RESTTIMER: ignoring return value 0 for non-ESC event");
        return false;
    }

    debugPrint("HOOK_RESTTIMER: ignoring invalid return value %d", overrideResult);
    return false;
}

/*
Runs after Fallout has decided how long an explosive timer should run and whether setting it was a success or failure.
The hook can override both the queued delay and the coarse outcome. Critical success/failure collapse to success/failure,
matching sfall's queue event rewrite semantics.

int     arg0 - The explosive delay in ticks before any failure penalty is applied
Obj     arg1 - The explosive object
int     arg2 - The result of engine calculation: 1 - failure, 2 - success

int     ret0 - The new delay in ticks (maximum 18000 == 30min). Negative values use engine behavior.
int     ret1 - The new result: 0/1 - failure, 2/3 - success. Other values use engine behavior.
*/
int scriptHooks_ExplosiveTimer(Object* explosive, int delay, EventType eventType)
{
    assert(explosive != nullptr);
    assert(delay >= 0);
    assert(eventType == EVENT_TYPE_EXPLOSION || eventType == EVENT_TYPE_EXPLOSION_FAILURE);

    Roll hookResult = eventType == EVENT_TYPE_EXPLOSION_FAILURE ? Roll::Failure : Roll::Success;

    ScriptHookCall hook(HOOK_EXPLOSIVETIMER, 2, { delay, explosive, static_cast<int>(hookResult) });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return -1;
    }

    int overrideDelay = hook.getReturnValueAt(0).asInt();
    if (overrideDelay < 0) {
        return -1;
    }

    delay = std::min(overrideDelay, 18000);
    if (hook.numReturnValues() > 1) {
        Roll overrideResult = static_cast<Roll>(hook.getReturnValueAt(1).asInt());
        if (rollIsFailure(overrideResult)) {
            eventType = EVENT_TYPE_EXPLOSION_FAILURE;
        } else if (rollIsSuccess(overrideResult)) {
            eventType = EVENT_TYPE_EXPLOSION;
        }
    }

    return queueAddEvent(delay, explosive, nullptr, eventType);
}

/*
Runs when retrieving the damage rating of the used weapon. (Which may be fists.)

int     arg0 - The default minimum damage after engine bonuses are applied
int     arg1 - The default maximum damage after engine bonuses are applied
Item    arg2 - The weapon used (0 if unarmed)
Critter arg3 - The critter doing the attacking
int     arg4 - The type of attack (see ATKTYPE_* constants)
int     arg5 - 1 if this is an attack using a melee weapon, 0 otherwise

int     ret0 - Either the damage to be used, if ret1 isn't given, or the new minimum damage if it is
int     ret1 - The new maximum damage
*/
void scriptHooks_ItemDamage(Object* weapon, Object* critter, HitMode hitMode, bool isMeleeWeaponAttack, int* minDamagePtr, int* maxDamagePtr)
{
    assert(critter != nullptr);
    assert(minDamagePtr != nullptr);
    assert(maxDamagePtr != nullptr);

    ScriptHookCall hook(HOOK_ITEMDAMAGE, 2, { *minDamagePtr, *maxDamagePtr, weapon, critter, hitMode, isMeleeWeaponAttack ? 1 : 0 });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return;
    }

    *minDamagePtr = hook.getReturnValueAt(0).asInt();
    if (hook.numReturnValues() > 1) {
        *maxDamagePtr = hook.getReturnValueAt(1).asInt();
    } else {
        *maxDamagePtr = *minDamagePtr;
    }
}

/*
Runs when the player examines an object. Returning a string replaces the object's base description.

Obj    arg0 - The examined object

string ret0 - The replacement description.
*/
bool scriptHooks_DescriptionObject(Object* object, std::string& description)
{
    ScriptHookCall hook(HOOK_DESCRIPTIONOBJ, 1, { object });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return false;
    }

    const auto& value = hook.getReturnValueAt(0);
    if (!value.isString()) {
        return false;
    }

    description = value.asString();
    return true;
}

/*
Runs when calculating ammo cost for a weapon.

Item    arg0 - The weapon
int     arg1 - Number of bullets in burst or 1 for single shots
int     arg2 - The amount of ammo to be consumed, or ammo cost per round for hook type 2
int     arg3 - Type of hook:
               AMMO_COST_HOOK_SINGLE_SHOT - when subtracting ammo after single shot attack
               AMMO_COST_HOOK_CHECK_OUT_OF_AMMO - when checking for "out of ammo" before attack
               AMMO_COST_HOOK_BURST_ROUNDS - when calculating number of burst rounds
               AMMO_COST_HOOK_BURST_SHOT - when subtracting ammo after burst attack

int     ret0 - The new ammo amount/cost. Values below 0 are ignored.
*/
int scriptHooks_AmmoCost(Object* weapon, int rounds, int ammoCost, AmmoCostHookType hookType)
{
    ScriptHookCall hook(HOOK_AMMOCOST, 1, { weapon, rounds, ammoCost, hookType });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return ammoCost;
    }

    int overrideAmmoCost = hook.getReturnValueAt(0).asInt();
    return overrideAmmoCost >= 0 ? overrideAmmoCost : ammoCost;
}

/*
Runs when checking an attempt to steal or plant an item.

Critter arg0 - The thief
Obj     arg1 - The target
Item    arg2 - The item being stolen/planted
int     arg3 - 0 when stealing, 1 when planting
int     arg4 - Quantity being stolen/planted

int     ret0 - Override the handler:
               2 - fail without being caught
               1 - success
               0 - fail and get caught
              -1 - use engine handler
int     ret1 - Override XP gained for this action. Values below 0 are ignored.
*/
int scriptHooks_Steal(Object* thief, Object* target, Object* item, bool isPlanting, int quantity, int* xpOverride)
{
    assert(thief != nullptr);
    assert(target != nullptr);
    assert(item != nullptr);
    assert(quantity >= 0);
    assert(xpOverride != nullptr);

    *xpOverride = -1;

    ScriptHookCall hook(HOOK_STEAL, 2, { thief, target, item, isPlanting ? 1 : 0, quantity });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return -1;
    }

    if (hook.numReturnValues() > 1) {
        int overrideXp = hook.getReturnValueAt(1).asInt();
        if (overrideXp >= 0) {
            *xpOverride = overrideXp;
        }
    }

    int overrideResult = hook.getReturnValueAt(0).asInt();
    if (overrideResult >= 0 && overrideResult <= 2) {
        return overrideResult;
    }

    return -1;
}

/*
Runs immediately after a critter dies for any reason.

Critter arg0 - The critter that just died
*/
void scriptHooks_OnDeath(Object* critter)
{
    ScriptHookCall(HOOK_ONDEATH, 0, { critter }).call();
}

/*
Runs whenever a random encounter occurs (except the Horrigan meeting and scripted encounters), or when the player enters a local map from the world map.
You can override the map for loading or the encounter.

int     arg0 - event type: 0 - when a random encounter occurs, 1 - when the player enters from the world map
int     arg1 - the map ID that the encounter will load
int     arg2 - 1 when the encounter is a special encounter, 0 otherwise
int     arg3 - encounter table number, or -1 if not an encounter
int     arg4 - encounter index in the table, or -1 if not an encounter

int     ret0 - overrides the map ID, or pass -1 for event type 0 to cancel the encounter and continue traveling
int     ret1 - pass 1 to cancel the encounter and load the specified map from the ret0 (only for event type 0)
*/
EncounterHookResult scriptHooks_Encounter(EncounterHookEventType eventType, Map* mapIdPtr, bool isSpecial, int tableId, int entryId)
{
    assert(mapIdPtr != nullptr);

    const int maxReturnValues = eventType == EncounterHookEventType::RandomEncounter ? 2 : 1;
    ScriptHookCall hook(HOOK_ENCOUNTER, maxReturnValues,
        { static_cast<int>(eventType),
            *mapIdPtr,
            isSpecial ? 1 : 0,
            tableId,
            entryId });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return EncounterHookResult::ContinueEncounter;
    }

    Map overrideMapId = static_cast<Map>(hook.getReturnValueAt(0).asInt());
    if (eventType == EncounterHookEventType::LocalMapEnter) {
        if (mapIsValid(overrideMapId)) {
            *mapIdPtr = static_cast<Map>(overrideMapId);
        }
        return EncounterHookResult::ContinueEncounter;
    }

    if (!mapIsValid(overrideMapId)) {
        overrideMapId = MAP_INVALID;
    }
    *mapIdPtr = overrideMapId;

    if (overrideMapId <= MAP_INVALID) {
        return EncounterHookResult::ContinueTravel;
    }

    if (hook.numReturnValues() > 1 && hook.getReturnValueAt(1).asInt() == 1) {
        return EncounterHookResult::LoadMapDirectly;
    }

    return EncounterHookResult::ContinueEncounter;
}

/*
Runs before and after each turn in combat (for both PC and NPC).

int     arg0 - event type:
               1 - start of turn
               0 - normal end of turn
              -1 - combat ends abruptly (by script or by pressing Enter during PC turn)
              -2 - combat ends normally (hook always runs at the end of combat)
Critter arg1 - critter doing the turn
int     arg2 - 1 at the start/end of the player's turn after loading a game saved in combat mode, 0 otherwise

int     ret0 - pass 1 at the start of turn to skip the turn, pass -1 at the end of turn to force end of combat
*/
// returns true if turn should be skipped
bool scriptHooks_CombatTurnStart(Object* critter, bool reloadedDuringCombat)
{
    ScriptHookCall hook(HOOK_COMBATTURN, 1, { 1, critter, reloadedDuringCombat ? 1 : 0 });
    hook.call();

    return hook.numReturnValues() > 0 && hook.getReturnValueAt(0).asInt() == 1;
}

// returns true if combat should end immediately
bool scriptHooks_CombatTurnEnd(Object* critter, int turnResult, bool reloadedDuringCombat)
{
    ScriptHookCall hook(HOOK_COMBATTURN, 1, { turnResult, critter, reloadedDuringCombat ? 1 : 0 });
    hook.call();

    return hook.numReturnValues() > 0 && hook.getReturnValueAt(0).asInt() == -1;
}

void scriptHooks_CombatTurnCombatEnd(Object* critter)
{
    ScriptHookCall(HOOK_COMBATTURN, 0, { -2, critter, 0 }).call();
}

/*
Runs when a critter checks if another object is within perception range.

Critter arg0 - The watcher
Obj     arg1 - The target object
int     arg2 - The original engine result
int     arg3 - Call type:
               1 - obj_can_see_obj
               2 - obj_can_hear_obj
               3 - AI target selection
               0 - other engine checks

int     ret0 - Override the engine result:
               0 - not within perception
               1 - within perception
               2 - force detection for obj_can_see_obj
*/
PerceptionResult scriptHooks_WithinPerception(Object* watcher, Object* target, PerceptionType type, PerceptionResult result)
{
    ScriptHookCall hook(HOOK_WITHINPERCEPTION, 1, { watcher, target, result, type });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return result;
    }

    int overrideResult = hook.getReturnValueAt(0).asInt();
    switch (overrideResult) {
    case PERCEPTION_OUT_OF_RANGE:
    case PERCEPTION_IN_RANGE:
    case PERCEPTION_FORCE:
        return static_cast<PerceptionResult>(overrideResult);
    default:
        return result;
    }
}

/*
Runs whenever Fallout calculates the AP cost of using an active item in hand
(or unarmed attack). Doesn't run for moving.

Critter arg0 - The critter performing the action
int     arg1 - Attack Type / hitmode (see ATKTYPE_* constants)
int     arg2 - Is aimed attack (1 or 0)
int     arg3 - The default AP cost
Item    arg4 - The weapon for which the cost is calculated. If it is 0, the
               pointer to the weapon can still be obtained by checking item
               slot based on attack type and then calling critter_inven_obj

int     ret0 - The new AP cost
*/
int scriptHooks_CalcApCost(Object* critter, HitMode hitMode, bool aiming, int actionPoints, Object* weapon)
{
    ScriptHookCall hook(HOOK_CALCAPCOST, 1, { critter, hitMode, aiming ? 1 : 0, actionPoints, weapon });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return actionPoints;
    }

    return hook.getReturnValueAt(0).asInt();
}

/*
Runs when calculating the AP cost of movement.

The engine calls this both for full-path AP previews and for per-hex AP
deduction during movement animation. In practice, arg1 may therefore be the
full path length or 1, depending on the caller. Non-linear overrides can make
the UI preview diverge from the AP actually spent.

Critter arg0 - The critter doing the moving
int     arg1 - The number of hexes being moved
int     arg2 - The original AP cost

int     ret0 - The new AP cost
*/
int scriptHooks_MoveCost(Object* critter, int distance, int actionPoints)
{
    if (scriptHooks[HOOK_MOVECOST].empty()) {
        return actionPoints;
    }

    ScriptHookCall hook(HOOK_MOVECOST, 1, { critter, distance, actionPoints });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return actionPoints;
    }
    return hook.getReturnValueAt(0).asInt();
}

static Object* runHexBlockingHook(HookType hookType, Object* excludeObj, int tile, MapElevation elevation, Object* blockingObj)
{
    if (scriptHooks[hookType].empty() && scriptHooksSpec[hookType].empty()) {
        return blockingObj;
    }

    ScriptHookCall hook(hookType, 1, { excludeObj, tile, static_cast<int>(elevation), blockingObj });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return blockingObj;
    }
    return hook.getReturnValueAt(0).asObject();
}

Object* scriptHooks_HexMoveBlocking(Object* excludeObj, int tile, MapElevation elevation, Object* blockingObj)
{
    return runHexBlockingHook(HOOK_HEXMOVEBLOCKING, excludeObj, tile, elevation, blockingObj);
}

Object* scriptHooks_HexAiBlocking(Object* excludeObj, int tile, MapElevation elevation, Object* blockingObj)
{
    return runHexBlockingHook(HOOK_HEXAIBLOCKING, excludeObj, tile, elevation, blockingObj);
}

Object* scriptHooks_HexShootBlocking(Object* excludeObj, int tile, MapElevation elevation, Object* blockingObj)
{
    return runHexBlockingHook(HOOK_HEXSHOOTBLOCKING, excludeObj, tile, elevation, blockingObj);
}

Object* scriptHooks_HexSightBlocking(Object* excludeObj, int tile, MapElevation elevation, Object* blockingObj)
{
    return runHexBlockingHook(HOOK_HEXSIGHTBLOCKING, excludeObj, tile, elevation, blockingObj);
}

/*
Runs before moving items between inventory slots in dude interface. You can override the action.

int     arg0 - Target slot:
               0 - main backpack
               1 - left hand
               2 - right hand
               3 - armor slot
               4 - weapon, when reloading it by dropping ammo
               5 - container, like bag/backpack
               6 - dropping on the ground
               7 - picking up item
               8 - dropping item on the character portrait
Item    arg1 - Item being moved
Item    arg2 - Item being replaced, weapon being reloaded, or container being filled (can be 0)

int     ret0 - Override setting (-1 - use engine handler, any other value - prevent relocation)
*/
bool scriptHooks_InventoryMove(HookInventoryMoveType actionType, Object* item, Object* targetItem)
{
    ScriptHookCall hook(HOOK_INVENTORYMOVE, 1, { actionType, item, targetItem });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return true;
    }

    return hook.getReturnValueAt(0).asInt() == -1;
}

/*
Runs when Fallout is calculating the chances of an attack striking a target.
Runs after the hit chance is fully calculated normally, including applying the 95% cap.

int     arg0 - The hit chance (capped)
Critter arg1 - The attacker
Critter arg2 - The target of the attack
int     arg3 - The targeted bodypart
int     arg4 - Source tile (may differ from attacker's tile, when AI is considering potential fire position)
int     arg5 - Attack Type (see ATKTYPE_* constants)
int     arg6 - Ranged flag. 1 if the hit chance calculation takes into account the distance to the target. This does not mean the attack is a ranged attack
int     arg7 - The raw hit chance before applying the cap

int     ret0 - The new hit chance. The value is limited to the range of -99 to 999
*/
int scriptHooks_ToHit(Object* attacker, Object* defender, int tile, HitMode hitMode, HitLocation hitLocation, int hitChance, int hitChanceUncapped, bool useDistance)
{
    ScriptHookCall hook(HOOK_TOHIT, 1,
        { hitChance,
            attacker,
            defender,
            hitLocation,
            tile,
            hitMode,
            useDistance,
            hitChanceUncapped });

    hook.call();

    if (hook.numReturnValues() <= 0) return hitChance;

    hitChance = hook.getReturnValueAt(0).asInt();
    return std::clamp(hitChance, -99, 999);
}

/*
Runs after Fallout has decided if an attack will hit or miss.

int     arg0 - If the attack will hit: 0 - critical miss, 1 - miss, 2 - hit, 3 - critical hit
Critter arg1 - The attacker
Critter arg2 - The target of the attack
int     arg3 - The bodypart
int     arg4 - The hit chance

int     ret0 - Override the hit/miss
int     ret1 - Override the targeted bodypart
Critter ret2 - Override the target of the attack
*/
Roll scriptHooks_AfterHitRoll(Object* attacker, Object** defenderPtr, HitLocation* hitLocationPtr, int hitChance, Roll roll)
{
    assert(defenderPtr != nullptr && hitLocationPtr != nullptr);

    ScriptHookCall hook(HOOK_AFTERHITROLL, 3, { static_cast<int>(roll), attacker, *defenderPtr, *hitLocationPtr, hitChance });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return roll;
    }

    int rollOverride = hook.getReturnValueAt(0).asInt();
    if (rollIsValid(rollOverride)) {
        roll = static_cast<Roll>(rollOverride);
    } else {
        debugPrint("HOOK_AFTERHITROLL: ignoring invalid roll override %d", rollOverride);
    }

    if (hook.numReturnValues() > 1) {
        HitLocation hitLocationOverride = static_cast<HitLocation>(hook.getReturnValueAt(1).asInt());
        if (hitLocationIsValid(hitLocationOverride)) {
            *hitLocationPtr = hitLocationOverride;
        } else {
            debugPrint("HOOK_AFTERHITROLL: ignoring invalid hit location override %d", hitLocationOverride);
        }
    }
    if (hook.numReturnValues() > 2) {
        *defenderPtr = hook.getReturnValueAt(2).asObject();
    }

    return roll;
}

/*
Runs after Fallout has calculated the death animation. Lets you set your own death animation id. Performs no validation, so `art_exists` checks are advised.
When using `critter_dmg` function, this script will also run. In that case weapon pid will be -1 and attacker will point to an object with `obj_art_fid == 0x20001F5`.

Does not run for critters in the knockdown/out state.

int     arg0 - The pid of the weapon performing the attack. (-1 if the attack is unarmed)
Critter arg1 - The attacker
Critter arg2 - The target
int     arg3 - The amount of damage
int     arg4 - The death anim id calculated by Fallout

int     ret0 - The death anim id to override with
*/
bool scriptHooks_DeathAnimWeapon(Object* attacker, Object* defender, Object* weapon, int damage, int* weaponPid)
{
    ScriptHookCall hook(HOOK_DEATHANIM1, 1,
        { weapon != nullptr ? weapon->pid : -1, attacker, defender, damage, -1 });
    hook.call();
    if (hook.numReturnValues() == 0) {
        return false;
    }
    *weaponPid = hook.getReturnValueAt(0).asInt();
    return true;
}

void scriptHooks_DeathAnim(Object* attacker, Object* defender, int weaponPid, int damage, AnimationType* anim)
{
    ScriptHookCall hook(HOOK_DEATHANIM2, 1,
        { weaponPid,
            attacker,
            defender,
            damage,
            *anim });

    hook.call();

    if (hook.numReturnValues() > 0) {
        *anim = static_cast<AnimationType>(hook.getReturnValueAt(0).asInt());
    }
}

/*
Runs before using any skill on any object. Lets you override the critter that uses the skill.

NOTE: The hook runs for Steal, but return values are ignored.

Critter arg0 - the user critter (usually dude_obj)
Obj     arg1 - the target object/critter
int     arg2 - skill being used

int     ret0 - a new critter to override the user critter. Pass -1 to cancel the skill use, pass 0 to skip this return value
int     ret1 - pass 1 to allow the skill to be used in combat
*/
UseSkillOnHookResult scriptHooks_UseSkillOn(Object** userPtr, Object* target, Skill skill)
{
    assert(userPtr != nullptr);
    assert(*userPtr != nullptr);
    assert(target != nullptr);

    UseSkillOnHookResult result = { true, false, false };

    ScriptHookCall hook(HOOK_USESKILLON, 2, { *userPtr, target, skill });
    hook.call();

    // sfall still runs the hook for Steal, but ignores return values.
    if (skill == SKILL_STEAL || hook.numReturnValues() <= 0) {
        return result;
    }

    const auto& userOverride = hook.getReturnValueAt(0);
    if (userOverride.isInt()) {
        int value = userOverride.asInt();
        if (value == -1) {
            result.shouldContinue = false;
            return result;
        }

        if (value != 0) {
            debugPrint("HOOK_USESKILLON: ignoring invalid user override %d", value);
        }
    } else {
        Object* overrideUser = userOverride.asObject();
        if (overrideUser != nullptr) {
            *userPtr = overrideUser;
            result.userOverridden = true;
        }
    }

    if (hook.numReturnValues() > 1 && hook.getReturnValueAt(1).asInt() == 1) {
        result.allowInCombat = true;
    }

    return result;
}

/*
Runs when using any skill on any object.

Does not run if the script of the object calls `script_overrides` for using the skill.

Critter arg0 - The user critter
Obj     arg1 - The target object
int     arg2 - skill being used
int     arg3 - skill bonus from items such as first aid kits

int     ret0 - overrides hard-coded handler (-1 - use engine handler, any other value - override)
*/
int scriptHooks_UseSkill(Object* user, Object* target, Skill skill, int skillBonus)
{
    ScriptHookCall hook(HOOK_USESKILL, 1, { user, target, skill, skillBonus });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return -1;
    }

    int overrideResult = hook.getReturnValueAt(0).asInt();
    return overrideResult != -1 ? overrideResult : -1;
}

/*
Runs when:
- a critter uses an object from inventory which have “Use” action flag set or it’s an active flare or dynamite.
- player uses an object from main interface

This is fired before the object is used, and the relevant use_obj script procedures are run. You can disable default item behavior.

NOTE: You can’t remove and/or destroy this object during the hookscript (game will crash otherwise). To remove it, return 1.

Critter arg0 - The user
Obj     arg1 - The object used

int     ret0 - overrides hard-coded handler and selects what should happen with the item (0 - place it back, 1 - remove it, -1 - use engine handler)
*/
// TODO: there's an inconsistency with the use of rc = 2. It drops items when used from the main interface, but not from inventory context menu. This matches sfall, but should probably be improved.
int scriptHooks_UseItem(Object* user, Object* objUsed)
{
    ScriptHookCall hook(HOOK_USEOBJ, 1, { user, objUsed });
    hook.call();

    if (hook.numReturnValues() <= 0)
        return -1;

    return hook.getReturnValueAt(0).asInt();
}

/*
Runs when:
- a critter uses an object on another critter. (Or themselves)
- a critter uses an object from inventory screen AND this object does not have “Use” action flag set and it’s not active flare or explosive.
- player or AI uses any drug

This is fired before the object is used, and the relevant use_obj_on script procedures are run. You can disable default item behavior.

NOTE: You can’t remove and/or destroy this object during the hookscript (game will crash otherwise). To remove it, return 1.

Critter arg0 - The target
Critter arg1 - The user
int     arg2 - The object used

int     ret0 - overrides hard-coded handler and selects what should happen with the item (0 - place it back, 1 - remove it, -1 - use engine handler)
*/
int scriptHooks_UseItemOn(Object* user, Object* target, Object* objUsed)
{
    ScriptHookCall hook(HOOK_USEOBJON, 1, { target, user, objUsed });
    hook.call();

    if (hook.numReturnValues() <= 0)
        return -1;

    return hook.getReturnValueAt(0).asInt();
}

/*
Runs before playing the "use" animation when a critter uses a scenery/container
object on the map.

Critter arg0 - The user
Obj     arg1 - The object being used
int     arg2 - The animation code being used

int     ret0 - overrides the animation code; -1 or lower skips the animation
*/
AnimationType scriptHooks_UseAnimObj(Object* user, Object* target, AnimationType anim)
{
    ScriptHookCall hook(HOOK_USEANIMOBJ, 1, { user, target, anim });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return anim;
    }

    int overrideAnim = hook.getReturnValueAt(0).asInt();
    if (overrideAnim <= ANIM_INVALID) {
        return ANIM_INVALID;
    }

    if (overrideAnim > ANIM_CALLED_SHOT_PIC) {
        return anim;
    }

    return static_cast<AnimationType>(overrideAnim);
}

/*
Runs when a critter's radiation level is changed.

Critter arg0 - The critter (usually dude_obj)
int     arg1 - The amount of radiation being added/removed

int     ret0 - The new amount of radiation being added/removed
*/
int scriptHooks_AdjustRads(Object* critter, int amount)
{
    ScriptHookCall hook(HOOK_ADJUSTRADS, 1, { critter, amount });
    hook.call();

    if (hook.numReturnValues() > 0) {
        amount = hook.getReturnValueAt(0).asInt();
    }

    return amount;
}

int scriptHooks_AdjustPoison(Object* critter, int amount, int* hitPointsDamage)
{
    ScriptHookCall hook(HOOK_ADJUSTPOISON, 2, { critter, amount, hitPointsDamage != nullptr ? *hitPointsDamage : 0 });
    hook.call();
    if (hook.numReturnValues() > 0) {
        amount = hook.getReturnValueAt(0).asInt();
    }
    if (hook.numReturnValues() > 1 && hitPointsDamage != nullptr && hook.getReturnValueAt(1).asInt() < 0) {
        *hitPointsDamage = hook.getReturnValueAt(1).asInt();
    }

    return amount;
}

Roll scriptHooks_RollCheck(int eventType, Roll roll, int chance, int bonus, int randomChance)
{
    ScriptHookCall hook(HOOK_ROLLCHECK, 1, { eventType, static_cast<int>(roll), chance, bonus, randomChance });
    hook.call();

    if (hook.numReturnValues() > 0) {
        int overridden = hook.getReturnValueAt(0).asInt();
        if (overridden >= static_cast<int>(Roll::CriticalFailure) && overridden <= static_cast<int>(Roll::CriticalSuccess)) {
            return static_cast<Roll>(overridden);
        }
    }

    return roll;
}

Object* scriptHooks_OnExplosion(int eventType, Object* attacker, int explosionTile, int checkedTile, Object* object, Object* target, bool isThrow)
{
    ScriptHookCall hook(HOOK_ONEXPLOSION, 1, { eventType, attacker, explosionTile, checkedTile, object, target, isThrow ? 1 : 0 });
    hook.call();

    // Returns the object found on the checked tile, 0 skips it.
    if (hook.numReturnValues() > 0) {
        return hook.getReturnValueAt(0).asObject();
    }

    return object;
}

void scriptHooks_SetLighting(Object* obj, int* lightIntensity, int* lightDistance)
{
    // Map light: sfall passes -1 as the object and as the radius.
    ScriptHookCall hook(HOOK_SETLIGHTING, 2, { obj != nullptr ? ProgramValue(obj) : ProgramValue(-1), *lightIntensity, *lightDistance });
    hook.call();

    if (hook.numReturnValues() > 0) {
        *lightIntensity = std::max(0, hook.getReturnValueAt(0).asInt());
    }
    // Map light has no object and no radius.
    if (hook.numReturnValues() > 1 && obj != nullptr) {
        *lightDistance = std::max(0, hook.getReturnValueAt(1).asInt());
    }
}

void scriptHooks_Sneak(int* sneakResult, int* duration, Object* critter)
{
    ScriptHookCall hook(HOOK_SNEAK, 2, { *sneakResult, *duration, critter });
    hook.call();

    if (hook.numReturnValues() > 0) {
        *sneakResult = hook.getReturnValueAt(0).asInt() != 0 ? 1 : 0;
    }
    if (hook.numReturnValues() > 1) {
        int newDuration = hook.getReturnValueAt(1).asInt();
        if (newDuration >= 0) {
            *duration = newDuration;
        }
    }
}

void scriptHooks_CarTravel(int* carSpeed, int* fuelUsage)
{
    ScriptHookCall hook(HOOK_CARTRAVEL, 2, { *carSpeed, *fuelUsage });
    hook.call();

    // sfall: -1 as speed keeps the vanilla speed so a script can override only the fuel.
    if (hook.numReturnValues() > 0) {
        int newSpeed = hook.getReturnValueAt(0).asInt();
        if (newSpeed >= 0) {
            *carSpeed = newSpeed;
        }
    }
    if (hook.numReturnValues() > 1) {
        *fuelUsage = hook.getReturnValueAt(1).asInt();
    }
}

bool scriptHooks_SubCombatDamage(Attack* attack, Object* target, int numRounds, int damageResistance, int damageThreshold, int bonusRangedDamage, int damageMultiplier, int difficultyPercent, int* damagePtr)
{
    // sfall: attack type is arg3 and the last arg is the computed attack data.
    ScriptHookCall hook(HOOK_SUBCOMBATDAMAGE, 1,
        { attack->attacker, target, attack->weapon, static_cast<int>(attack->hitMode), numRounds, damageResistance, damageThreshold,
            bonusRangedDamage, damageMultiplier, difficultyPercent, *damagePtr, attack });
    hook.call();

    if (hook.numReturnValues() > 0) {
        *damagePtr = hook.getReturnValueAt(0).asInt();
        return true;
    }

    return false;
}

Object* scriptHooks_BestWeapon(Object* attacker, Object* weapon1, Object* weapon2, Object* defender, Object* defaultResult)
{
    // sfall order: attacker, best weapon chosen from the two, first choice, second choice, target.
    ScriptHookCall hook(HOOK_BESTWEAPON, 1, { attacker, defaultResult, weapon1, weapon2, defender });
    hook.call();

    if (hook.numReturnValues() > 0) {
        return hook.getReturnValueAt(0).asObject();
    }

    return defaultResult;
}

void scriptHooks_BuildSfxWeapon(int effectType, Object* weapon, HitMode hitMode, Object* target, char* sfxName, size_t sfxNameSize)
{
    ScriptHookCall hook(HOOK_BUILDSFXWEAPON, 1, { effectType, weapon, static_cast<int>(hitMode), target });
    hook.call();

    if (hook.numReturnValues() > 0 && hook.getReturnValueAt(0).isString()) {
        const char* overridden = hook.getReturnValueAt(0).asString();
        if (overridden != nullptr && overridden[0] != '\0') {
            snprintf(sfxName, sfxNameSize, "%s", overridden);
        }
    }
}

void scriptHooks_FindTarget(Object* attacker, Object* targets[4])
{
    ScriptHookCall hook(HOOK_FINDTARGET, 4, { attacker, targets[0], targets[1], targets[2], targets[3] });
    hook.call();

    // sfall: -1 keeps the engine's choice for that slot, 0 clears it.
    for (int index = 0; index < hook.numReturnValues() && index < 4; index++) {
        const ScriptHookValue& value = hook.getReturnValueAt(index);
        if (value.isInt() && value.asInt() == -1) {
            continue;
        }
        targets[index] = value.asObject();
    }
}

// Remembered between the hover and the click call, like sfall does.
static bool gTargetObjectHookHasReturn = false;
static bool gTargetObjectHookBlocks = false;
static Object* gTargetObjectHookObject = nullptr;

Object* scriptHooks_TargetObject(int eventType, bool isValid, Object* target)
{
    ScriptHookCall hook(HOOK_TARGETOBJECT, 1, { eventType, isValid ? 1 : 0, target });
    Object* result = isValid ? target : nullptr;

    if (eventType == 0) {
        gTargetObjectHookBlocks = false;
        gTargetObjectHookObject = nullptr;
    }

    hook.call();

    if (hook.numReturnValues() > 0) {
        const ScriptHookValue& value = hook.getReturnValueAt(0);
        // 0 keeps the default object, -1 prevents the attack, an object replaces the target.
        gTargetObjectHookBlocks = value.isInt() && value.asInt() == -1;
        gTargetObjectHookObject = (value.isInt() && value.asInt() <= 0) ? nullptr : value.asObject();
        gTargetObjectHookHasReturn = true;
    } else if (gTargetObjectHookHasReturn && eventType == 1) {
        gTargetObjectHookHasReturn = false;
    } else {
        return result;
    }

    if (gTargetObjectHookBlocks) {
        return nullptr;
    }

    return gTargetObjectHookObject != nullptr ? gTargetObjectHookObject : result;
}

/*
Runs when an object is removed from a container or critter's inventory for any reason.

Obj     arg0 - the owner that the object is being removed from
Item    arg1 - the item that is being removed
int     arg2 - the number of items to remove
int     arg3 - The reason the object is being removed (RemoveInventoryObjectHookReason / RMOBJ_* constants)
Obj     arg4 - The destination object when the item is moved to another object, 0 otherwise
*/
void scriptHooks_RemoveInventoryObject(Object* owner, Object* item, int quantity, RemoveInventoryObjectHookReason reason, Object* target)
{
    ScriptHookCall(HOOK_REMOVEINVENOBJ, 0, { owner, item, quantity, static_cast<int>(reason), target }).call();
}

/*
Runs when:

- Game calculates how much damage each target will get. This includes primary target as well as all extras (explosions and bursts). This happens BEFORE the actual attack animation.
- AI decides whether it is safe to use area attack (burst, grenades), if he might hit friendlies.

Does not run for misses, or non-combat damage like dynamite explosions.

Critter arg0  - The target
Critter arg1  - The attacker
int     arg2  - The amount of damage to the target
int     arg3  - The amount of damage to the attacker
int     arg4  - The special effect flags for the target (use bwand DAM_* to check specific flags)
int     arg5  - The special effect flags for the attacker (use bwand DAM_* to check specific flags)
Item    arg6  - The weapon used in the attack
int     arg7  - The bodypart that was struck
int     arg8  - Damage Multiplier (this is divided by 2, so a value of 3 does 1.5x damage, and 8 does 4x damage. Usually it's 2; for critical hits, the value is taken from the critical table; with Silent Death perk and the corresponding attack conditions, the value will be doubled)
int     arg9 - Number of bullets actually hit the target (1 for melee attacks)
int     arg10 - The amount of knockback to the target
int     arg11 - Attack Type (see ATKTYPE_* constants)
mixed   arg12 - computed attack data (see C_ATTACK_* for offsets and use get/set_object_data functions to get/set the data)

int     ret0 - The damage to the target
int     ret1 - The damage to the attacker
int     ret2 - The special effect flags for the target
int     ret3 - The special effect flags for the attacker
int     ret4 - The amount of knockback to the target
*/
void scriptHooks_ComputeDamage(Attack* attack, int numRounds, int baseDmgMult)
{
    ScriptHookCall hook(HOOK_COMBATDAMAGE, 5,
        {
            attack->defender,
            attack->attacker,
            attack->defenderDamage,
            attack->attackerDamage,
            attack->defenderFlags,
            attack->attackerFlags,
            attack->weapon,
            attack->defenderHitLocation,
            baseDmgMult,
            numRounds,
            attack->defenderKnockback,
            attack->hitMode,
            attack // this is how sfall did it.. TODO: make sure get/set_object_data handler is safe!
        });

    hook.call();

    int numRets = hook.numReturnValues();

    if (numRets > 0) {
        attack->defenderDamage = hook.getReturnValueAt(0).asInt();
    }

    if (numRets > 1) {
        attack->attackerDamage = hook.getReturnValueAt(1).asInt();
    }

    if (numRets > 2) {
        attack->defenderFlags = static_cast<Dam>(hook.getReturnValueAt(2).asInt());
    }

    if (numRets > 3) {
        attack->attackerFlags = static_cast<Dam>(hook.getReturnValueAt(3).asInt());
    }

    if (numRets > 4) {
        attack->defenderKnockback = hook.getReturnValueAt(4).asInt();
    }

    // SFALL: Fix zero damage instadeath criticals
    if ((attack->defenderFlags & DAM_DEAD) != DAM_NONE && attack->defenderDamage <= 0) {
        attack->defenderDamage = 1;
    }
}

/**
Runs whenever the value of goods being purchased is calculated.

NOTE: the hook is executed twice when entering the barter screen or after transaction: the first time is for the player and the second time is for NPC.

    Obj     arg0 - the critter doing the bartering (either dude_obj or inven_dude)
    Critter arg1 - the critter being bartered with
    int     arg2 - the default value of the goods
    Obj     arg3 - table of requested goods (being bought from NPC)
    int     arg4 - the number of actual caps in the barter stack (as opposed to goods)
    int     arg5 - the value of all goods being traded before skill modifications
    Obj     arg6 - table of offered goods (being sold to NPC)
    int     arg7 - the total cost of the goods offered by the player
    int     arg8 - 1 if the "offers" button was pressed (not for a party member), 0 otherwise
    int     arg9 - 1 if trading with a party member, 0 otherwise

    int     ret0 - the modified value of all of the goods (pass -1 if you just want to modify offered goods)
    int     ret1 - the modified value of all offered goods
*/
void scriptHooks_BarterPrice(BarterPriceContext* ctx)
{
    assert(ctx != nullptr);

    ScriptHookCall hook(HOOK_BARTERPRICE, 2,
        { ctx->dude,
            ctx->npc,
            ctx->value,
            ctx->requestTable,
            ctx->caps,
            ctx->rawValue,
            ctx->offerTable,
            ctx->offerValue,
            ctx->offerButton,
            ctx->partyMember });

    hook.call();

    int* fields[] = {
        &ctx->value,
        &ctx->offerValue
    };

    const int numRets = hook.numReturnValues();
    for (int i = 0; i < numRets; i++) {
        const int valueFromScript = hook.getReturnValueAt(i).asInt();
        if (valueFromScript < 0) continue;
        *fields[i] = valueFromScript;
    }
}

/*
    HOOK_ADJUSTFID

    Runs when the game calculates what FID to display for a critter in UI
    (inventory, barter).

    int     arg0 - the vanilla FID calculated by the engine
    int     arg1 - the modified FID after internal CE adjustments (currently always the same as arg0)

    int     ret0 - override FID
*/
FrmId scriptHooks_AdjustFid(const FrmId& vanillaFrmId, const FrmId& modifiedFrmId)
{
    ScriptHookCall hook(HOOK_ADJUSTFID, 1, { vanillaFrmId.fid(), modifiedFrmId.fid() });
    hook.call();

    if (hook.numReturnValues() > 0) {
        return FrmId(hook.getReturnValueAt(0).asInt());
    }

    return modifiedFrmId;
}

/*
    HOOK_INVENWIELD

    Runs before causing a critter or the player to wield/unwield an armor or a weapon (except when using the inventory by PC). An example usage would be to change critter art depending on armor being used or to dynamically customize weapon animations.

    Critter arg0 - the critter wielding/unwielding
    Item    arg1 - the item being moved
    int     arg2 - INVEN_TYPE_WORN (0), INVEN_TYPE_RIGHT_HAND (1), or
                   INVEN_TYPE_LEFT_HAND (2)
    int     arg3 - 1 on wield, 0 on unwield
    int     arg4 - 1 when removing an equipped item from inventory, 0 otherwise

    int     ret0 - overrides hard-coded handler (-1 = use engine handler) (NOT RECOMMENDED)
*/
bool scriptHooks_InvenWield(Object* critter, Object* item, InvenSlot slot, int isWield, int isRemove, bool filterInactiveHand)
{
    if (filterInactiveHand && !isWield) {
        // Sfall: NPCs only ever expose the active (right) hand here.
        if (slot == InvenSlot::LeftHand && critter != gDude) {
            return true;
        }

        // Sfall: ignore player non-active hand slot.
        if (slot != InvenSlot::Armor && critter == gDude) {
            int activeSlot = slot == InvenSlot::RightHand ? HAND_RIGHT : HAND_LEFT;
            if (activeSlot != interfaceGetCurrentHand()) {
                return true;
            }
        }
    }

    ScriptHookCall hook(HOOK_INVENWIELD, 1, { critter, item, static_cast<int>(slot), isWield, isRemove });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return true;
    }

    int result = hook.getReturnValueAt(0).asInt();
    return result == -1;
}

/*
    HOOK_CANUSEWEAPON

    Runs while the AI or interface bar checks whether a weapon can be used.

    Critter arg0 - the critter being evaluated
    Item    arg1 - the candidate weapon
    int     arg2 - attack type / hit mode, or -1 for dude_obj interface checks
    int     arg3 - original engine result: 1 if weapon can be used, 0 otherwise

    int     ret0 - overrides the result of engine function
*/
bool scriptHooks_CanUseWeapon(bool result, Object* critter, Object* weapon, HitMode hitMode)
{
    ScriptHookCall hook(HOOK_CANUSEWEAPON, 1, { critter, weapon, hitMode, result ? 1 : 0 });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return result;
    }
    return hook.getReturnValueAt(0).asInt() != 0;
}

} // namespace fallout
