#ifndef SCRIPTS_H
#define SCRIPTS_H

#include <unordered_map>

#include "combat_defs.h"
#include "db.h"
#include "enums.h"
#include "interpreter.h"
#include "obj_types.h"

namespace fallout {

enum ScriptFlags : unsigned int {
    SCRIPT_FLAG_NONE = 0x00,
    SCRIPT_FLAG_LOADED = 0x01,
    SCRIPT_FLAG_NO_SPATIAL = 0x02,
    SCRIPT_FLAG_EXECUTED = 0x04,
    SCRIPT_FLAG_NO_SAVE = 0x08,
    SCRIPT_FLAG_NO_REMOVE = 0x10,
};

constexpr inline ScriptFlags operator&(ScriptFlags lhs, ScriptFlags rhs)
{
    return static_cast<ScriptFlags>(static_cast<unsigned int>(lhs) & static_cast<unsigned int>(rhs));
}

constexpr inline ScriptFlags operator|(ScriptFlags lhs, ScriptFlags rhs)
{
    return static_cast<ScriptFlags>(static_cast<unsigned int>(lhs) | static_cast<unsigned int>(rhs));
}

constexpr inline ScriptFlags operator~(ScriptFlags rhs)
{
    return static_cast<ScriptFlags>(~static_cast<unsigned int>(rhs));
}

inline ScriptFlags& operator&=(ScriptFlags& lhs, ScriptFlags rhs)
{
    lhs = lhs & rhs;
    return lhs;
}

inline ScriptFlags& operator|=(ScriptFlags& lhs, ScriptFlags rhs)
{
    lhs = lhs | rhs;
    return lhs;
}

// 60 * 60 * 10
#define GAME_TIME_TICKS_PER_HOUR 36000

// 24 * 60 * 60 * 10
#define GAME_TIME_TICKS_PER_DAY (864000)

// 365 * 24 * 60 * 60 * 10
#define GAME_TIME_TICKS_PER_YEAR (315360000)

constexpr int OBJECT_ID_UNIQUE_START = 0x0FFFFFFF;

enum ScriptRequests : unsigned int {
    SCRIPT_REQUEST_NONE = 0x00,
    SCRIPT_REQUEST_COMBAT = 0x01,
    SCRIPT_REQUEST_TOWN_MAP = 0x02,
    SCRIPT_REQUEST_WORLD_MAP = 0x04,
    SCRIPT_REQUEST_ELEVATOR = 0x08,
    SCRIPT_REQUEST_EXPLOSION = 0x10,
    SCRIPT_REQUEST_DIALOG = 0x20,
    SCRIPT_REQUEST_COMBAT_NO_DATA = 0x40,
    SCRIPT_REQUEST_ENDGAME = 0x80,
    SCRIPT_REQUEST_LOOTING = 0x100,
    SCRIPT_REQUEST_STEALING = 0x200,
    SCRIPT_REQUEST_COMBAT_LOCKED = 0x400,
};

constexpr inline ScriptRequests operator&(ScriptRequests lhs, ScriptRequests rhs)
{
    return static_cast<ScriptRequests>(static_cast<unsigned int>(lhs) & static_cast<unsigned int>(rhs));
}

constexpr inline ScriptRequests operator|(ScriptRequests lhs, ScriptRequests rhs)
{
    return static_cast<ScriptRequests>(static_cast<unsigned int>(lhs) | static_cast<unsigned int>(rhs));
}

constexpr inline ScriptRequests operator~(ScriptRequests rhs)
{
    return static_cast<ScriptRequests>(~static_cast<unsigned int>(rhs));
}

inline ScriptRequests& operator&=(ScriptRequests& lhs, ScriptRequests rhs)
{
    lhs = lhs & rhs;
    return lhs;
}

inline ScriptRequests& operator|=(ScriptRequests& lhs, ScriptRequests rhs)
{
    lhs = lhs | rhs;
    return lhs;
}

enum ScriptType : int {
    SCRIPT_TYPE_INVALID = -1,
    SCRIPT_TYPE_SYSTEM, // s_system
    SCRIPT_TYPE_SPATIAL, // s_spatial
    SCRIPT_TYPE_TIMED, // s_time
    SCRIPT_TYPE_ITEM, // s_item
    SCRIPT_TYPE_CRITTER, // s_critter
    SCRIPT_TYPE_COUNT,
    SCRIPT_TYPE_FIRST = SCRIPT_TYPE_SYSTEM
};

inline ScriptType operator++(ScriptType& e, int)
{
    ScriptType result = e;
    e = static_cast<ScriptType>(static_cast<int>(e) + 1);
    return result;
}

inline constexpr ScriptType scriptTypeFromSid(int sid)
{
    return static_cast<ScriptType>(sid >> 24);
}

inline constexpr int scriptIdFromSid(int sid)
{
    return sid & 0xFFFFFF;
}

enum ScriptProc : int {
    SCRIPT_PROC_NO_PROC = 0,
    SCRIPT_PROC_START = 1,
    SCRIPT_PROC_SPATIAL = 2,
    SCRIPT_PROC_DESCRIPTION = 3,
    SCRIPT_PROC_PICKUP = 4,
    SCRIPT_PROC_DROP = 5,
    SCRIPT_PROC_USE = 6,
    SCRIPT_PROC_USE_OBJ_ON = 7,
    SCRIPT_PROC_USE_SKILL_ON = 8,
    SCRIPT_PROC_9 = 9, // use_ad_on_proc
    SCRIPT_PROC_10 = 10, // use_disad_on_proc
    SCRIPT_PROC_TALK = 11,
    SCRIPT_PROC_CRITTER = 12,
    SCRIPT_PROC_COMBAT = 13,
    SCRIPT_PROC_DAMAGE = 14,
    SCRIPT_PROC_MAP_ENTER = 15,
    SCRIPT_PROC_MAP_EXIT = 16,
    SCRIPT_PROC_CREATE = 17,
    SCRIPT_PROC_DESTROY = 18,
    SCRIPT_PROC_19 = 19, // barter_init_proc
    SCRIPT_PROC_20 = 20, // barter_proc
    SCRIPT_PROC_LOOK_AT = 21,
    SCRIPT_PROC_TIMED = 22,
    SCRIPT_PROC_MAP_UPDATE = 23,
    SCRIPT_PROC_PUSH = 24,
    SCRIPT_PROC_IS_DROPPING = 25,
    SCRIPT_PROC_COMBAT_IS_STARTING = 26,
    SCRIPT_PROC_COMBAT_IS_OVER = 27,
    SCRIPT_PROC_COUNT,
    SCRIPT_PROC_FIRST = SCRIPT_PROC_NO_PROC
};

inline ScriptProc operator++(ScriptProc& e, int)
{
    ScriptProc result = e;
    e = static_cast<ScriptProc>(static_cast<int>(e) + 1);
    return result;
}

enum class DetachedScriptOwnerKind {
    GlobalScript,
};

enum class ScriptContextKind {
    NormalScript,
    DetachedProgram,
};

struct DetachedScriptContext {
    Program* program = nullptr;
    DetachedScriptOwnerKind ownerKind = DetachedScriptOwnerKind::GlobalScript;
    int returnValue = 0;
    int fixedParam = 0;
    int howMuch = 0;
    std::unordered_map<int, int> localVars;
};

typedef struct Script {
    // scr_id
    int sid;

    // scr_next
    int field_4;

    union {
        struct {
            // scr_udata.sp.built_tile
            int built_tile;
            // scr_udata.sp.radius
            int radius;
        } sp;
        struct {
            // scr_udata.tm.time
            int time;
        } tm;
    };

    // scr_flags
    ScriptFlags flags;

    // scr_script_idx
    int index;

    Program* program;

    // scr_oid
    int ownerId;

    // scr_local_var_offset
    int localVarsOffset;

    // scr_num_local_vars
    int localVarsCount;

    // set by scr_return opcode
    int returnValue;

    // Currently executed action.
    //
    // See [opGetScriptAction].
    int action;
    int fixedParam;
    Object* owner;

    // source_obj
    Object* source;

    // target_obj
    Object* target;
    int actionBeingUsed;
    int scriptOverrides;
    int field_48;
    int howMuch;
    int field_50;
    int procs[SCRIPT_PROC_COUNT];
    int field_C4;
    int field_C8;
    int field_CC;
    int field_D0;
    int field_D4;
    int field_D8;
    int field_DC;

    Object* overriddenSelf;
} Script;

struct ScriptContextRef {
    ScriptContextKind kind;
    Script* script = nullptr;
    DetachedScriptContext* detached = nullptr;
};

extern const char* gScriptProcNames[SCRIPT_PROC_COUNT];

unsigned int gameTimeGetTime();
void gameTimeGetDate(int* monthPtr, int* dayPtr, int* yearPtr);
int gameTimeGetHour();
char* gameTimeGetTimeString();
void gameTimeAddTicks(int ticks);
void gameTimeAddSeconds(int seconds);
void gameTimeSetTime(unsigned int time);
int gameTimeScheduleUpdateEvent();
int gameTimeEventProcess(Object* obj, void* data);
int _scriptsCheckGameEvents(GameMovie* moviePtr, int window);
int mapUpdateEventProcess(Object* obj, void* data);
int scriptsNewObjectId();
bool scriptsIsUniqueObjectId(int objectId);
int scriptsNewUniqueObjectId();
int scriptsSetUniqueObjectId(Object* object);
void scriptsSyncObjectId(Object* object);
bool scriptIsSavable(const Script* script);
int scriptsGetUniqueObjectIdCounter();
void scriptsResetUniqueObjectIdCounter();
void scriptsRestoreUniqueObjectIdCounter(int savedCounter);
int scriptGetSid(Program* program);
Object* scriptGetSelf(Program* program);
bool scriptDetachedContextRegister(Program* program, DetachedScriptOwnerKind ownerKind);
void scriptDetachedContextUnregister(Program* program);
bool scriptDetachedContextSetFixedParam(Program* program, int fixedParam);
bool scriptContextResolve(Program* program, ScriptContextRef* out);
bool scriptContextSetOverrideSelf(Program* program, Object* object);
bool scriptContextConsumeOverrideSelf(Program* program, Object** objectPtr);
bool scriptContextSetReturnValue(Program* program, int value);
bool scriptContextTakeReturnValue(Program* program, int* valuePtr);
bool scriptContextGetLocalVar(Program* program, int variable, ProgramValue& value);
bool scriptContextSetLocalVar(Program* program, int variable, const ProgramValue& value);
int scriptSetObjects(int sid, Object* source, Object* target);
void scriptSetFixedParam(int sid, int value);
int scriptSetActionBeingUsed(int sid, int value);
void _scrSetQueueTestVals(Object* obj, int value);
int _scrQueueRemoveFixed(Object* obj, void* data);
int scriptAddTimerEvent(int sid, int delay, int param);
int scriptRemoveTimerEvents(int sid, int fixedParam);
int scriptRemoveAllTimerEvents(int sid);
int scriptEventWrite(File* stream, void* data);
int scriptEventRead(File* stream, void** dataPtr);
int scriptEventProcess(Object* obj, void* data);
int _scripts_clear_combat_requests(Script* script);
int scriptsHandleRequests();
bool scriptsHandlePendingEndgameSlideshow();
int _scripts_check_state_in_combat();
int scriptsRequestCombat(CombatStartData* combat);
void _scripts_request_combat_locked(CombatStartData* combat);
void scripts_request_townmap();
void scriptsRequestWorldMap();
int scriptsRequestElevator(Object* obj, int elevatorType);
int scriptsRequestExplosion(int tile, MapElevation elevation, int minDamage, int maxDamage);
void scriptsRequestDialog(Object* obj);
void scriptsRequestEndgame();
int scriptsRequestLooting(Object* looter, Object* container);
int scriptsRequestStealing(Object* thief, Object* target);
void _script_make_path(char* path);
int scriptExecProc(int sid, ScriptProc proc);
bool scriptHasProc(int sid, ScriptProc proc);
int _scr_find_str_run_info(int scriptIndex, int* unused, int sid);
int scriptsSetDudeScript();
int scriptsClearDudeScript();
int scriptsInit();
int _scr_reset();
int _scr_game_init();
int scriptsReset();
int scriptsExit();
int _scr_message_free();
int _scr_game_exit();
int scriptsEnable();
int scriptsDisable();
void _scr_enable_critters();
void _scr_disable_critters();
int scriptsSaveGameGlobalVars(File* stream);
int scriptsLoadGameGlobalVars(File* stream);
int scriptsSkipGameGlobalVars(File* stream);
int scriptSaveAll(File* stream);
int scriptLoadAll(File* stream);
int scriptGetScript(int sid, Script** script);
int scriptAdd(int* sidPtr, ScriptType scriptType);
Object* scriptCreateSpatial(int scriptIndex, int tile, MapElevation elevation, int radius);
int scriptGetSpatialRadius(Object* obj);
int scriptsGetFileName(int scriptIndex, char* name, size_t size);
int scriptsGetListLength();
bool scriptsIsValidScriptIndex(int scriptIndex);
int scriptRemove(int index);
int _scr_remove_all();
int _scr_remove_all_force();
Script* scriptGetFirstSpatialScript(MapElevation elevation);
Script* scriptGetNextSpatialScript();
void _scr_spatials_enable();
void _scr_spatials_disable();
bool scriptsExecSpatialProc(Object* obj, int tile, MapElevation elevation);
int scriptsExecStartProc();
void scriptsExecMapEnterProc();
void scriptsExecMapUpdateProc();
void scriptsExecMapUpdateScripts(ScriptProc proc);
void scriptsExecMapExitProc();
char* _scr_get_msg_str(int messageListId, int messageId);
char* _scr_get_msg_str_speech(int messageListId, int messageId, int shouldStartSpeech, Object* speaker = nullptr);
int scriptGetLocalVar(int sid, int var, ProgramValue& value);
int scriptSetLocalVar(int sid, int var, ProgramValue& value);
bool _scr_end_combat();
int _scr_explode_scenery(Object* explosionSource, int tile, int radius, MapElevation elevation);

} // namespace fallout

#endif /* SCRIPTS_H */
