#include "sfall_opcodes.h"

#include <algorithm>
#include <cstring>
#include <math.h>
#include <string.h>

#include "animation.h"
#include "animation_defs.h"
#include "art.h"
#include "character_editor.h"
#include "color.h"
#include "combat.h"
#include "combat_ai.h"
#include "critter.h"
#include "dbox.h"
#include "debug.h"
#include "game.h"
#include "game_dialog.h"
#include "game_movie.h"
#include "input.h"
#include "interface.h"
#include "interpreter.h"
#include "inventory.h"
#include "item.h"
#include "light.h"
#include "map.h"
#include "memory.h"
#include "message.h"
#include "mouse.h"
#include "obj_types.h"
#include "object.h"
#include "party_member.h"
#include "perk.h"
#include "pipboy.h"
#include "proto.h"
#include "proto_instance.h"
#include "script_sound.h"
#include "scripts.h"
#include "sfall_animation.h"
#include "sfall_arrays.h"
#include "sfall_filesystem.h"
#include "sfall_global_scripts.h"
#include "sfall_global_vars.h"
#include "sfall_ini.h"
#include "sfall_kb_helpers.h"
#include "sfall_lists.h"
#include "sfall_metarules.h"
#include "sfall_perks.h"
#include "sfall_script_hooks.h"
#include "skill.h"
#include "stat.h"
#include "svga.h"
#include "tile.h"
#include "trait.h"
#include "window_manager.h"
#include "worldmap.h"

namespace fallout {

typedef enum ExplosionMetarule {
    EXPL_FORCE_EXPLOSION_PATTERN = 1,
    EXPL_FORCE_EXPLOSION_ART = 2,
    EXPL_FORCE_EXPLOSION_RADIUS = 3,
    EXPL_FORCE_EXPLOSION_DMGTYPE = 4,
    EXPL_STATIC_EXPLOSION_RADIUS = 5,
    EXPL_GET_EXPLOSION_DAMAGE = 6,
    EXPL_SET_DYNAMITE_EXPLOSION_DAMAGE = 7,
    EXPL_SET_PLASTIC_EXPLOSION_DAMAGE = 8,
    EXPL_SET_EXPLOSION_MAX_TARGET = 9,
} ExplosionMetarule;

static constexpr int kVersionMajor = 4;
static constexpr int kVersionMinor = 3;
static constexpr int kVersionPatch = 4;

static void op_set_pipboy_available(Program* program)
{
    pipboySetAvailable(programStackPopInteger(program));
}

static void op_art_exists(Program* program)
{
    const FrmId frmId = FrmId(programStackPopInteger(program));
    programStackPushInteger(program, frmId.exist());
}

static void op_obj_is_carrying_obj(Program* program)
{
    Object* itemObj = static_cast<Object*>(programStackPopPointer(program));
    Object* invenObj = static_cast<Object*>(programStackPopPointer(program));

    int count = 0;
    if (invenObj != nullptr && itemObj != nullptr) {
        Inventory* inventory = &(invenObj->data.inventory);
        for (int index = 0; index < inventory->length; index++) {
            InventoryItem* inventoryItem = &(inventory->items[index]);
            if (inventoryItem->item == itemObj) {
                if (inventoryItem->quantity <= 0) {
                    debugPrint("%s: obj_is_carrying_obj found non-positive inventory quantity for item %p in owner %p",
                        program->name,
                        itemObj,
                        invenObj);
                    count = 1;
                } else {
                    count = inventoryItem->quantity;
                }
                break;
            }
        }
    }

    programStackPushInteger(program, count);
}

// read_byte
static void op_read_byte(Program* program)
{
    int addr = programStackPopInteger(program);

    int value = 0;
    switch (addr) {
    case 0x56D38C:
        value = combatGetTargetHighlight();
        break;
    default:
        debugPrint("%s: attempt to 'read_byte' at 0x%x", program->name, addr);
        break;
    }

    programStackPushInteger(program, value);
}

// set_pc_base_stat
static void op_set_pc_base_stat(Program* program)
{
    // CE: Implementation is different. Sfall changes value directly on the
    // dude's proto, without calling |critterSetBaseStat|. This function has
    // important call to update derived stats, which is not present in Sfall.
    int value = programStackPopInteger(program);
    Stat stat = programStackPopEnum<Stat>(program);
    critterSetBaseStat(gDude, stat, value);
}

static void op_set_critter_base_stat(Program* program)
{
    // CE: Implementation is different. Sfall changes value directly on the
    // dude's proto, without calling |critterSetBaseStat|. This function has
    // important call to update derived stats, which is not present in Sfall.
    int value = programStackPopInteger(program);
    Stat stat = programStackPopEnum<Stat>(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));
    critterSetBaseStat(obj, stat, value);
}

// set_pc_extra_stat
static void op_set_pc_bonus_stat(Program* program)
{
    // CE: Implementation is different. Sfall changes value directly on the
    // dude's proto, without calling |critterSetBonusStat|. This function has
    // important call to update derived stats, which is not present in Sfall.
    int value = programStackPopInteger(program);
    Stat stat = programStackPopEnum<Stat>(program);
    critterSetBonusStat(gDude, stat, value);
}

static void op_set_critter_extra_stat(Program* program)
{
    // CE: Implementation is different. Sfall changes value directly on the
    // dude's proto, without calling |critterSetBonusStat|. This function has
    // important call to update derived stats, which is not present in Sfall.
    int value = programStackPopInteger(program);
    Stat stat = programStackPopEnum<Stat>(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));
    critterSetBonusStat(obj, stat, value);
}

static void op_set_skill_max(Program* program)
{
    skillSetMaximum(programStackPopInteger(program));
}

static void op_set_critter_skill_mod(Program* program)
{
    int maximum = programStackPopInteger(program);
    Object* critter = static_cast<Object*>(programStackPopPointer(program));
    if (critter == nullptr || ProtoId(critter).objectType() != OBJ_TYPE_CRITTER) {
        programPrintError("set_critter_skill_mod: expected critter object");
        return;
    }

    skillSetCritterMaximum(critter, maximum);
}

static void op_set_critter_pickpocket_mod(Program* program)
{
    int modifier = programStackPopInteger(program);
    int maximum = programStackPopInteger(program);
    Object* critter = static_cast<Object*>(programStackPopPointer(program));
    if (critter == nullptr || ProtoId(critter).objectType() != OBJ_TYPE_CRITTER) {
        programPrintError("set_critter_pickpocket_mod: expected critter object");
        return;
    }

    skillSetCritterPickpocketModifier(critter, maximum, modifier);
}

static void op_set_base_pickpocket_mod(Program* program)
{
    int modifier = programStackPopInteger(program);
    int maximum = programStackPopInteger(program);
    skillSetBasePickpocketModifier(maximum, modifier);
}

static void op_set_pickpocket_max(Program* program)
{
    skillSetPickpocketMaximum(programStackPopInteger(program));
}

// eax_available
// NOTE: Deprecated in sfall (EAX is not supported); always returns 0.
static void op_eax_available(Program* program)
{
    programStackPushInteger(program, 0);
}

static void op_set_stat_max(Program* program)
{
    int maximum = programStackPopInteger(program);
    Stat stat = programStackPopEnum<Stat>(program);
    statSetPcMaximum(stat, maximum);
    statSetNpcMaximum(stat, maximum);
}

static void op_set_stat_min(Program* program)
{
    int minimum = programStackPopInteger(program);
    Stat stat = programStackPopEnum<Stat>(program);
    statSetPcMinimum(stat, minimum);
    statSetNpcMinimum(stat, minimum);
}

static void op_set_pc_stat_max(Program* program)
{
    int maximum = programStackPopInteger(program);
    Stat stat = programStackPopEnum<Stat>(program);
    statSetPcMaximum(stat, maximum);
}

static void op_set_pc_stat_min(Program* program)
{
    int minimum = programStackPopInteger(program);
    Stat stat = programStackPopEnum<Stat>(program);
    statSetPcMinimum(stat, minimum);
}

static void op_set_npc_stat_max(Program* program)
{
    int maximum = programStackPopInteger(program);
    Stat stat = programStackPopEnum<Stat>(program);
    statSetNpcMaximum(stat, maximum);
}

static void op_set_npc_stat_min(Program* program)
{
    int minimum = programStackPopInteger(program);
    Stat stat = programStackPopEnum<Stat>(program);
    statSetNpcMinimum(stat, minimum);
}

// get_pc_base_stat
static void op_get_pc_base_stat(Program* program)
{
    // CE: Implementation is different. Sfall obtains value directly from
    // dude's proto. This can have unforeseen consequences when dealing with
    // current stats.
    Stat stat = programStackPopEnum<Stat>(program);
    programStackPushInteger(program, critterGetBaseStat(gDude, stat));
}

static void op_get_critter_base_stat(Program* program)
{
    // CE: Implementation is different. Sfall obtains value directly from
    // dude's proto. This can have unforeseen consequences when dealing with
    // current stats.
    Stat stat = programStackPopEnum<Stat>(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));
    programStackPushInteger(program, critterGetBaseStat(obj, stat));
}

// get_pc_extra_stat
static void op_get_pc_bonus_stat(Program* program)
{
    Stat stat = programStackPopEnum<Stat>(program);
    int value = critterGetBonusStat(gDude, stat);
    programStackPushInteger(program, value);
}

static void op_get_critter_extra_stat(Program* program)
{
    Stat stat = programStackPopEnum<Stat>(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));
    int value = critterGetBonusStat(obj, stat);
    programStackPushInteger(program, value);
}

// tap_key
static void op_tap_key(Program* program)
{
    int key = programStackPopInteger(program);
    sfall_kb_press_key(key);
}

// get_year
static void op_get_year(Program* program)
{
    int year;
    gameTimeGetDate(nullptr, nullptr, &year);
    programStackPushInteger(program, year);
}

static void op_set_movie_path(Program* program)
{
    GameMovie movie = programStackPopEnum<GameMovie>(program);
    const char* fileName = programStackPopString(program);
    if (!gameMovieExtendedIsValid(movie) || fileName == nullptr) {
        programPrintError("set_movie_path: invalid argument");
        return;
    }

    if (strlen(fileName) > 64) {
        programPrintError("set_movie_path: filename exceeds 64 characters");
        return;
    }

    if (!gameMovieSetPath(movie, fileName)) {
        programPrintError("set_movie_path: invalid filename");
    }
}

static void op_mark_movie_played(Program* program)
{
    GameMovie movie = programStackPopEnum<GameMovie>(program);
    gameMovieMarkSeen(movie);
}

// game_loaded
static void op_game_loaded(Program* program)
{
    bool loaded = sfall_gl_scr_is_loaded(program);
    programStackPushInteger(program, loaded ? 1 : 0);
}

static void op_sneak_success(Program* program)
{
    programStackPushInteger(program, dudeIsSneaking() ? 1 : 0);
}

// set_global_script_repeat
static void op_set_global_script_repeat(Program* program)
{
    int frames = programStackPopInteger(program);
    sfall_gl_scr_set_repeat(program, frames);
}

static void op_get_perk_owed(Program* program)
{
    programStackPushInteger(program, characterEditorGetPerkOwed());
}

static void op_set_perk_owed(Program* program)
{
    int value = programStackPopInteger(program);
    characterEditorSetPerkOwed(value);
}

static void op_set_perk_freq(Program* program)
{
    int value = programStackPopInteger(program);
    characterEditorSetPerkFrequency(value);
}

static void opSetPerkProperty(Program* program, PerkProperty property)
{
    int value = programStackPopInteger(program);
    Perk perk = static_cast<Perk>(programStackPopInteger(program));
    if (!perkSetProperty(perk, property, value)) {
        programPrintError("set_perk_*: invalid argument");
    }
}

static void op_set_perk_image(Program* program)
{
    opSetPerkProperty(program, PerkProperty::FrmId);
}

static void op_set_perk_ranks(Program* program)
{
    opSetPerkProperty(program, PerkProperty::MaxRank);
}

static void op_set_perk_level(Program* program)
{
    opSetPerkProperty(program, PerkProperty::MinLevel);
}

static void op_set_perk_stat(Program* program)
{
    opSetPerkProperty(program, PerkProperty::Stat);
}

static void op_set_perk_stat_mag(Program* program)
{
    opSetPerkProperty(program, PerkProperty::StatModifier);
}

static void op_set_perk_skill1(Program* program)
{
    opSetPerkProperty(program, PerkProperty::Param1);
}

static void op_set_perk_skill1_mag(Program* program)
{
    opSetPerkProperty(program, PerkProperty::Value1);
}

static void op_set_perk_type(Program* program)
{
    opSetPerkProperty(program, PerkProperty::ParamMode);
}

static void op_set_perk_skill2(Program* program)
{
    opSetPerkProperty(program, PerkProperty::Param2);
}

static void op_set_perk_skill2_mag(Program* program)
{
    opSetPerkProperty(program, PerkProperty::Value2);
}

static void op_set_perk_str(Program* program)
{
    opSetPerkProperty(program, PerkProperty::Strength);
}

static void op_set_perk_per(Program* program)
{
    opSetPerkProperty(program, PerkProperty::Perception);
}

static void op_set_perk_end(Program* program)
{
    opSetPerkProperty(program, PerkProperty::Endurance);
}

static void op_set_perk_chr(Program* program)
{
    opSetPerkProperty(program, PerkProperty::Charisma);
}

static void op_set_perk_int(Program* program)
{
    opSetPerkProperty(program, PerkProperty::Intelligence);
}

static void op_set_perk_agl(Program* program)
{
    opSetPerkProperty(program, PerkProperty::Agility);
}

static void op_set_perk_lck(Program* program)
{
    opSetPerkProperty(program, PerkProperty::Luck);
}

static void op_set_perk_name(Program* program)
{
    const char* value = programStackPopString(program);
    Perk perk = static_cast<Perk>(programStackPopInteger(program));
    if (!perkSetName(perk, value)) {
        programPrintError("set_perk_name: invalid argument");
    }
}

static void op_set_perk_desc(Program* program)
{
    const char* value = programStackPopString(program);
    Perk perk = static_cast<Perk>(programStackPopInteger(program));
    if (!perkSetDescription(perk, value)) {
        programPrintError("set_perk_desc: invalid argument");
    }
}

static void op_set_available_skill_points(Program* program)
{
    int value = programStackPopInteger(program);
    pcSetStat(PC_STAT_UNSPENT_SKILL_POINTS, std::clamp(value, 0, 99));
}

static void op_get_available_skill_points(Program* program)
{
    programStackPushInteger(program, pcGetStat(PC_STAT_UNSPENT_SKILL_POINTS));
}

static void op_set_critter_skill_points(Program* program)
{
    int value = programStackPopInteger(program);
    int skill = programStackPopInteger(program);
    Object* critter = static_cast<Object*>(programStackPopPointer(program));

    if (!skillIsValid(skill)) {
        programPrintError("set_critter_skill_points: invalid skill %d", skill);
        return;
    }

    const ProtoId protoId = critter;
    if (protoId.objectType() != OBJ_TYPE_CRITTER) {
        programPrintError("set_critter_skill_points: obj is not a critter");
        return;
    }

    Proto* proto;
    if (protoGetProto(protoId, &proto) == -1) {
        programPrintError("set_critter_skill_points: failed to get proto for pid %d", protoId.pid());
        return;
    }

    proto->critter.data.skills[skill] = value;
}

static void op_get_critter_skill_points(Program* program)
{
    int skill = programStackPopInteger(program);
    Object* critter = static_cast<Object*>(programStackPopPointer(program));

    if (!skillIsValid(skill)) {
        programPrintError("get_critter_skill_points: invalid skill %d", skill);
        programStackPushInteger(program, 0);
        return;
    }

    const ProtoId protoId = critter;
    if (protoId.objectType() != OBJ_TYPE_CRITTER) {
        programPrintError("get_critter_skill_points: obj is not a critter");
        programStackPushInteger(program, 0);
        return;
    }

    Proto* proto;
    if (protoGetProto(protoId, &proto) == -1) {
        programPrintError("get_critter_skill_points: failed to get proto for pid %d", protoId.pid());
        programStackPushInteger(program, 0);
        return;
    }

    programStackPushInteger(program, proto->critter.data.skills[skill]);
}

static void op_mod_skill_points_per_level(Program* program)
{
    int value = programStackPopInteger(program);
    characterEditorSetSkillPointsPerLevelModifier(value);
}

// key_pressed
static void op_key_pressed(Program* program)
{
    int key = programStackPopInteger(program);
    bool pressed = sfall_kb_is_key_pressed(key);
    programStackPushInteger(program, pressed ? 1 : 0);
}

// in_world_map
static void op_in_world_map(Program* program)
{
    programStackPushInteger(program, GameMode::isInGameMode(GameMode::kWorldmap) ? 1 : 0);
}

// force_encounter
static void op_force_encounter(Program* program)
{
    Map map = programStackPopEnum<Map>(program);
    wmForceEncounter(map, ENCOUNTER_FLAG_NONE);
}

// set_world_map_pos
static void op_set_world_map_pos(Program* program)
{
    int y = programStackPopInteger(program);
    int x = programStackPopInteger(program);
    wmSetPartyWorldPos(x, y);
}

// get_world_map_x_pos
static void op_get_world_map_x_pos(Program* program)
{
    int x;
    wmGetPartyWorldPos(&x, nullptr);
    programStackPushInteger(program, x);
}

// get_world_map_y_pos
static void op_get_world_map_y_pos(Program* program)
{
    int y;
    wmGetPartyWorldPos(nullptr, &y);
    programStackPushInteger(program, y);
}

// set_map_time_multi
void op_set_map_time_multi(Program* program)
{
    ProgramValue value = programStackPopValue(program);
    wmSetScriptWorldMapMulti(value.asFloat());
}

// active_hand
static void op_active_hand(Program* program)
{
    programStackPushInteger(program, interfaceGetCurrentHand());
}

static void op_get_critter_current_ap(Program* program)
{
    Object* critter = static_cast<Object*>(programStackPopPointer(program));

    int actionPoints = 0;
    if (critter != nullptr && FrmId(critter).objectType() == OBJ_TYPE_CRITTER) {
        actionPoints = critter->data.critter.combat.ap;
    }

    programStackPushInteger(program, actionPoints);
}

static void op_set_critter_current_ap(Program* program)
{
    int actionPoints = programStackPopInteger(program);
    Object* critter = static_cast<Object*>(programStackPopPointer(program));

    if (critter == nullptr || FrmId(critter).objectType() != OBJ_TYPE_CRITTER) {
        programPrintError("set_critter_current_ap: expected critter object");
        return;
    }

    if (actionPoints < 0) {
        actionPoints = 0;
    }

    critter->data.critter.combat.ap = actionPoints;
    if (critter == gDude && isInCombat()) {
        interfaceRenderActionPoints(actionPoints, _combat_free_move);
    }
}

static void op_set_critter_burst_disable(Program* program)
{
    int disable = programStackPopInteger(program);
    Object* critter = static_cast<Object*>(programStackPopPointer(program));

    if (critter == nullptr || FrmId(critter).objectType() != OBJ_TYPE_CRITTER) {
        programPrintError("set_critter_burst_disable: expected critter object");
        return;
    }

    aiSetBurstDisabled(critter, disable != 0);
}

static void refreshUnspentApArmorClass()
{
    if (isInCombat() && _combat_whose_turn() != gDude) {
        interfaceRenderArmorClass(false);
    }
}

static void op_set_unspent_ap_bonus(Program* program)
{
    int multiplier = programStackPopInteger(program);
    statSetUnspentApBonus(multiplier);
    refreshUnspentApArmorClass();
}

static void op_get_unspent_ap_bonus(Program* program)
{
    programStackPushInteger(program, statGetUnspentApBonus());
}

static void op_set_unspent_ap_perk_bonus(Program* program)
{
    int multiplier = programStackPopInteger(program);
    statSetUnspentApPerkBonus(multiplier);
    refreshUnspentApArmorClass();
}

static void op_get_unspent_ap_perk_bonus(Program* program)
{
    programStackPushInteger(program, statGetUnspentApPerkBonus());
}

static void op_set_inven_ap_cost(Program* program)
{
    int cost = programStackPopInteger(program);
    cost = std::clamp(cost, 0, 100);
    inventorySetInvenApCost(cost);
}

// toggle_active_hand
static void op_toggle_active_hand(Program* program)
{
    interfaceBarSwapHands(true);
}

// set_global_script_type
static void op_set_global_script_type(Program* program)
{
    int type = programStackPopInteger(program);
    sfall_gl_scr_set_type(program, type);
}

// set_sfall_global
static void op_set_sfall_global(Program* program)
{
    ProgramValue value = programStackPopValue(program);
    ProgramValue variable = programStackPopValue(program);

    int rawValue;
    if (value.isFloat()) {
        static_assert(sizeof(rawValue) == sizeof(value.floatValue));
        std::memcpy(&rawValue, &value.floatValue, sizeof(rawValue));
    } else {
        rawValue = value.integerValue;
    }

    if ((variable.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_STRING) {
        const char* key = programGetString(program, variable.opcode, variable.integerValue);
        sfall_gl_vars_store(key, rawValue);
    } else if (variable.opcode == VALUE_TYPE_INT) {
        sfall_gl_vars_store(variable.integerValue, rawValue);
    }
}

// get_sfall_global_int
static void op_get_sfall_global_int(Program* program)
{
    ProgramValue variable = programStackPopValue(program);

    int value = 0;
    if ((variable.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_STRING) {
        const char* key = programGetString(program, variable.opcode, variable.integerValue);
        sfall_gl_vars_fetch(key, value);
    } else if (variable.opcode == VALUE_TYPE_INT) {
        sfall_gl_vars_fetch(variable.integerValue, value);
    }

    programStackPushInteger(program, value);
}

// get_sfall_global_float
static void op_get_sfall_global_float(Program* program)
{
    ProgramValue variable = programStackPopValue(program);

    int rawValue = 0;
    if ((variable.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_STRING) {
        const char* key = programGetString(program, variable.opcode, variable.integerValue);
        sfall_gl_vars_fetch(key, rawValue);
    } else if (variable.opcode == VALUE_TYPE_INT) {
        sfall_gl_vars_fetch(variable.integerValue, rawValue);
    }

    float value;
    static_assert(sizeof(value) == sizeof(rawValue));
    std::memcpy(&value, &rawValue, sizeof(value));
    programStackPushFloat(program, value);
}

// get_game_mode
static void op_get_game_mode(Program* program)
{
    programStackPushInteger(program, GameMode::getCurrentGameMode());
}

// get_uptime
static void op_get_uptime(Program* program)
{
    programStackPushInteger(program, getRealTicks());
}

// set_car_current_town
static void op_set_car_current_town(Program* program)
{
    City area = programStackPopEnum<City>(program);
    wmCarSetCurrentArea(area);
}

// get_bodypart_hit_modifier
static void op_get_bodypart_hit_modifier(Program* program)
{
    HitLocation hitLocation = programStackPopEnum<HitLocation>(program);
    programStackPushInteger(program, combat_get_hit_location_penalty(hitLocation));
}

// set_bodypart_hit_modifier
static void op_set_bodypart_hit_modifier(Program* program)
{
    int penalty = programStackPopInteger(program);
    HitLocation hitLocation = programStackPopEnum<HitLocation>(program);
    combat_set_hit_location_penalty(hitLocation, penalty);
}

static bool criticalTableArgsAreValid(Program* program, const char* opcodeName, KillType killType, HitLocation hitLocation, int effect, CriticalHitDataMember dataMember)
{
    if (!killTypeOverrideIsValid(killType)
        || !hitLocationIsValid(hitLocation)
        || !criticalEffectIsValid(effect)
        || !criticalHitDataMemberIsValid(dataMember)) {
        programPrintError("%s: argument values out of range", opcodeName);
        return false;
    }

    return true;
}

static void op_set_critical_table(Program* program)
{
    int value = programStackPopInteger(program);
    CriticalHitDataMember dataMember = programStackPopEnum<CriticalHitDataMember>(program);
    CriticalEffect effect = programStackPopEnum<CriticalEffect>(program);
    HitLocation hitLocation = programStackPopEnum<HitLocation>(program);
    KillType killType = programStackPopEnum<KillType>(program);

    if (!criticalTableArgsAreValid(program, "set_critical_table", killType, hitLocation, effect, dataMember)) {
        return;
    }

    criticalsSetValue(killType, hitLocation, effect, dataMember, value);
}

static void op_get_critical_table(Program* program)
{
    CriticalHitDataMember dataMember = programStackPopEnum<CriticalHitDataMember>(program);
    CriticalEffect effect = programStackPopEnum<CriticalEffect>(program);
    HitLocation hitLocation = programStackPopEnum<HitLocation>(program);
    KillType killType = programStackPopEnum<KillType>(program);

    if (!criticalTableArgsAreValid(program, "get_critical_table", killType, hitLocation, effect, dataMember)) {
        programStackPushInteger(program, 0);
        return;
    }

    programStackPushInteger(program, criticalsGetValue(killType, hitLocation, effect, dataMember));
}

static void op_reset_critical_table(Program* program)
{
    CriticalHitDataMember dataMember = programStackPopEnum<CriticalHitDataMember>(program);
    CriticalEffect effect = programStackPopEnum<CriticalEffect>(program);
    HitLocation hitLocation = programStackPopEnum<HitLocation>(program);
    KillType killType = programStackPopEnum<KillType>(program);

    if (!criticalTableArgsAreValid(program, "reset_critical_table", killType, hitLocation, effect, dataMember)) {
        return;
    }

    criticalsResetValue(killType, hitLocation, effect, dataMember);
}

// sqrt
static void op_sqrt(Program* program)
{
    ProgramValue programValue = programStackPopValue(program);
    programStackPushFloat(program, sqrtf(programValue.asFloat()));
}

// abs
static void op_abs(Program* program)
{
    ProgramValue programValue = programStackPopValue(program);

    if (programValue.isInt()) {
        programStackPushInteger(program, abs(programValue.integerValue));
    } else {
        programStackPushFloat(program, abs(programValue.asFloat()));
    }
}

// sin
static void op_sin(Program* program)
{
    ProgramValue programValue = programStackPopValue(program);
    programStackPushFloat(program, sinf(programValue.asFloat()));
}

// cos
static void op_cos(Program* program)
{
    ProgramValue programValue = programStackPopValue(program);
    programStackPushFloat(program, cosf(programValue.asFloat()));
}

// tan
static void op_tan(Program* program)
{
    ProgramValue programValue = programStackPopValue(program);
    programStackPushFloat(program, tanf(programValue.asFloat()));
}

// arctan
static void op_arctan(Program* program)
{
    ProgramValue xValue = programStackPopValue(program);
    ProgramValue yValue = programStackPopValue(program);
    programStackPushFloat(program, atan2f(yValue.asFloat(), xValue.asFloat()));
}

// pow (^)
static void op_power(Program* program)
{
    ProgramValue expValue = programStackPopValue(program);
    ProgramValue baseValue = programStackPopValue(program);

    // CE: Implementation is slightly different, check.
    float result = powf(baseValue.asFloat(), expValue.asFloat());

    if (baseValue.isInt() && expValue.isInt()) {
        // Note: this will truncate the result if power is negative.  Keeping it to match sfall.
        programStackPushInteger(program, static_cast<int>(result));
    } else {
        programStackPushFloat(program, result);
    }
}

// log
static void op_log(Program* program)
{
    ProgramValue programValue = programStackPopValue(program);
    programStackPushFloat(program, logf(programValue.asFloat()));
}

// ceil
static void op_ceil(Program* program)
{
    ProgramValue programValue = programStackPopValue(program);
    programStackPushInteger(program, static_cast<int>(ceilf(programValue.asFloat())));
}

// exp
static void op_exponent(Program* program)
{
    ProgramValue programValue = programStackPopValue(program);
    programStackPushFloat(program, expf(programValue.asFloat()));
}

// get_script
static void op_get_script(Program* program)
{
    Object* obj = static_cast<Object*>(programStackPopPointer(program));
    if (obj == nullptr) {
        programStackPushInteger(program, -1);
        return;
    }

    if (obj->sid == -1) {
        programStackPushInteger(program, 0);
        return;
    }

    Script* script;
    if (scriptGetScript(obj->sid, &script) == -1 || script->index < 0) {
        programStackPushInteger(program, 0);
        return;
    }

    programStackPushInteger(program, script->index + 1);
}

// remove_script
static void op_remove_script(Program* program)
{
    Object* obj = static_cast<Object*>(programStackPopPointer(program));
    if (obj == nullptr || obj->sid == -1) {
        return;
    }

    scriptRemove(obj->sid);
    obj->sid = -1;
    obj->scriptIndex = -1;
}

// set_script
static void op_set_script(Program* program)
{
    int scriptId = programStackPopInteger(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    if (obj == nullptr) {
        return;
    }

    unsigned int rawScriptId = static_cast<unsigned int>(scriptId);
    // sfall encodes set_script() ids as a 1-based script index in the low
    // 28 bits, with the upper bits reserved for flags. The top bit
    // (0x80000000) suppresses map_enter_p_proc after start().
    int scriptIndex = static_cast<int>(rawScriptId & ~0xF0000000u);
    if (scriptIndex == 0) {
        programPrintError("set_script: invalid script index number %d.", scriptIndex);
        return;
    }

    scriptIndex--;
    if (!scriptsIsValidScriptIndex(scriptIndex)) {
        programPrintError("set_script: invalid script index (engine) number %d.", scriptIndex);
        return;
    }

    if (obj->sid != -1) {
        scriptRemove(obj->sid);
        obj->sid = -1;
        obj->scriptIndex = -1;
    }

    ScriptType scriptType = (ProtoId(obj).objectType() == OBJ_TYPE_CRITTER) ? SCRIPT_TYPE_CRITTER : SCRIPT_TYPE_ITEM;
    if (objectSetScript(obj, scriptType, scriptIndex) == -1) {
        obj->sid = -1;
        obj->scriptIndex = -1;
        return;
    }

    Script* script;
    if (scriptGetScript(obj->sid, &script) == -1) {
        scriptRemove(obj->sid);
        obj->sid = -1;
        obj->scriptIndex = -1;
        return;
    }

    int sid = obj->sid;
    script->owner = obj;
    obj->scriptIndex = scriptIndex;

    scriptExecProc(sid, SCRIPT_PROC_START);
    if ((rawScriptId & 0x80000000u) == 0) {
        // note: if map_enter_p_proc is missing, START gets executed again
        scriptExecProc(sid, SCRIPT_PROC_MAP_ENTER);
    }
}

// get_proto_data
static void op_get_proto_data(Program* program)
{
    int rawOffset = programStackPopInteger(program);
    const ProtoId protoId = programStackPopProtoId(program);

    Proto* proto;
    if (protoGetProto(protoId, &proto) != 0) {
        programPrintError("get_proto_data: bad proto %d", protoId.pid());
        programStackPushInteger(program, -1);
        return;
    }

    // CE: Make sure the requested offset is within memory bounds and is
    // properly aligned.
    if (rawOffset < 0 || rawOffset % static_cast<int>(sizeof(int)) != 0) {
        programPrintError("get_proto_data: bad offset %d", rawOffset);
        programStackPushInteger(program, -1);
        return;
    }

    size_t offset = static_cast<size_t>(rawOffset);
    size_t size = proto_size(protoId.objectType());
    if (offset > size || size - offset < sizeof(int)) {
        programPrintError("get_proto_data: bad offset %zu", offset);
        programStackPushInteger(program, -1);
        return;
    }

    int value = *reinterpret_cast<int*>(reinterpret_cast<unsigned char*>(proto) + offset);
    programStackPushInteger(program, value);
}

// set_proto_data
static void op_set_proto_data(Program* program)
{
    int value = programStackPopInteger(program);
    int rawOffset = programStackPopInteger(program);
    const ProtoId protoId = programStackPopProtoId(program);

    Proto* proto;
    if (protoGetProto(protoId, &proto) != 0) {
        programPrintError("set_proto_data: bad proto %d", protoId.pid());
        return;
    }

    // CE: Make sure the requested offset is within memory bounds and is
    // properly aligned.
    if (rawOffset < 0 || rawOffset % static_cast<int>(sizeof(int)) != 0) {
        programPrintError("set_proto_data: bad offset %d", rawOffset);
        return;
    }

    size_t offset = static_cast<size_t>(rawOffset);
    size_t size = proto_size(protoId.objectType());
    if (offset > size || size - offset < sizeof(int)) {
        programPrintError("set_proto_data: bad offset %zu", offset);
        return;
    }

    *reinterpret_cast<int*>(reinterpret_cast<unsigned char*>(proto) + offset) = value;
}

// set_self
static void op_set_self(Program* program)
{
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    scriptContextSetOverrideSelf(program, obj);
}

// list_begin
static void op_list_begin(Program* program)
{
    ListType listType = programStackPopEnum<ListType>(program);
    int listId = sfallListsCreate(listType);
    programStackPushInteger(program, listId);
}

// list_next
static void op_list_next(Program* program)
{
    int listId = programStackPopInteger(program);
    Object* obj = sfallListsGetNext(listId);
    programStackPushPointer(program, obj);
}

// list_end
static void op_list_end(Program* program)
{
    int listId = programStackPopInteger(program);
    sfallListsDestroy(listId);
}

// sfall_ver_major
static void op_get_version_major(Program* program)
{
    programStackPushInteger(program, kVersionMajor);
}

// sfall_ver_minor
static void op_get_version_minor(Program* program)
{
    programStackPushInteger(program, kVersionMinor);
}

// sfall_ver_build
static void op_get_version_patch(Program* program)
{
    programStackPushInteger(program, kVersionPatch);
}

// get_weapon_ammo_pid
static void op_get_weapon_ammo_pid(Program* program)
{
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    ProtoId protoId = ProtoId::Empty();
    if (ProtoId(obj).objectType() == OBJ_TYPE_ITEM) {
        switch (itemGetType(obj)) {
        case ITEM_TYPE_WEAPON:
            protoId = weaponGetAmmoTypeProtoId(obj);
            break;
        case ITEM_TYPE_MISC:
            protoId = miscItemGetPowerTypeProtoId(obj);
            break;
        default:
            break;
        }
    }

    programStackPushInteger(program, protoId.pid());
}

// There are two problems with this function.
//
// 1. Sfall's implementation changes ammo PID of misc items, which is impossible
// since it's stored in proto, not in the object.
// 2. Changing weapon's ammo PID is done without checking for ammo
// quantity/capacity which can probably lead to bad things.
//
// set_weapon_ammo_pid
static void op_set_weapon_ammo_pid(Program* program)
{
    const ProtoId ammoTypeProtoId = programStackPopProtoId(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    if (ProtoId(obj).objectType() == OBJ_TYPE_ITEM) {
        switch (itemGetType(obj)) {
        case ITEM_TYPE_WEAPON:
            obj->data.item.weapon.ammoTypePid = ammoTypeProtoId.pid();
            break;
        default:
            break;
        }
    }
}

// get_weapon_ammo_count
static void op_get_weapon_ammo_count(Program* program)
{
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    // CE: Implementation is different.
    int ammoQuantityOrCharges = 0;
    if (ProtoId(obj).objectType() == OBJ_TYPE_ITEM) {
        switch (itemGetType(obj)) {
        case ITEM_TYPE_AMMO:
        case ITEM_TYPE_WEAPON:
            ammoQuantityOrCharges = ammoGetQuantity(obj);
            break;
        case ITEM_TYPE_MISC:
            ammoQuantityOrCharges = miscItemGetCharges(obj);
            break;
        default:
            break;
        }
    }

    programStackPushInteger(program, ammoQuantityOrCharges);
}

// set_weapon_ammo_count
static void op_set_weapon_ammo_count(Program* program)
{
    int ammoQuantityOrCharges = programStackPopInteger(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    // CE: Implementation is different.
    if (ProtoId(obj).objectType() == OBJ_TYPE_ITEM) {
        switch (itemGetType(obj)) {
        case ITEM_TYPE_AMMO:
        case ITEM_TYPE_WEAPON:
            ammoSetQuantity(obj, ammoQuantityOrCharges);
            break;
        case ITEM_TYPE_MISC:
            miscItemSetCharges(obj, ammoQuantityOrCharges);
            break;
        default:
            break;
        }
    }
}

// get_mouse_x
static void op_get_mouse_x(Program* program)
{
    int x;
    int y;
    mouseGetPosition(&x, &y);
    programStackPushInteger(program, x);
}

// get_mouse_y
static void op_get_mouse_y(Program* program)
{
    int x;
    int y;
    mouseGetPosition(&x, &y);
    programStackPushInteger(program, y);
}

// get_mouse_buttons
static void op_get_mouse_buttons(Program* program)
{
    // CE: Implementation is slightly different - it does not handle middle
    // mouse button.
    programStackPushInteger(program, static_cast<int>(mouse_get_last_buttons()));
}

static void op_get_window_under_mouse(Program* program)
{
    programStackPushInteger(program, _win_last_button_winID());
}

// get_screen_width
static void op_get_screen_width(Program* program)
{
    programStackPushInteger(program, screenGetWidth());
}

// get_screen_height
static void op_get_screen_height(Program* program)
{
    programStackPushInteger(program, screenGetHeight());
}

static void op_stop_game(Program* program)
{
    isoDisable();
}

static void op_resume_game(Program* program)
{
    isoEnable();
}

// get_light_level
static void op_get_light_level(Program* program)
{
    programStackPushInteger(program, lightGetAmbientIntensity());
}

// note: might need to be updated when Hero Appearance is implemented
static void op_refresh_pc_art(Program* program)
{
    if (gDude == nullptr) {
        return;
    }

    Rect rect;
    objectGetRect(gDude, &rect);

    const FrmId dudeFrmId = FrmId(gDude);
    AnimationType anim = dudeFrmId.animationType();
    Rotation rotation = dudeFrmId.rotation();

    _proto_dude_update_gender();

    const FrmId frmId = inventoryComputeCritterFrmId(gDude,
        gDude,
        critterGetItem2(gDude),
        critterGetItem1(gDude),
        critterGetArmor(gDude),
        interfaceGetCurrentHand(),
        anim,
        rotation);

    // CE: When changing gender, the refreshed rect can be smaller than the original one,
    // which can leave a momentary ghost.  We union with old rect to avoid that.
    Rect newRect;
    objectSetFrmId(gDude, frmId, nullptr);
    objectGetRect(gDude, &newRect);
    rectUnion(&rect, &newRect, &rect);
    tileWindowRefreshRect(&rect, gDude->elevation);
}

// create_message_window
static void op_create_message_window(Program* program)
{
    static bool showing = false;

    if (showing) {
        return;
    }

    const char* string = programStackPopString(program);
    if (string == nullptr || string[0] == '\0') {
        return;
    }

    char* copy = internal_strdup(string);

    const char* body[4];
    int count = 0;

    char* pch = strchr(copy, '\n');
    while (pch != nullptr && count < 4) {
        *pch = '\0';
        body[count++] = pch + 1;
        pch = strchr(pch + 1, '\n');
    }

    showing = true;
    showDialogBox(copy,
        body,
        count,
        192,
        116,
        COLOR_AMBER,
        nullptr,
        COLOR_AMBER,
        DialogBoxOptions::Large);
    showing = false;

    internal_free(copy);
}

// get_attack_type
static void op_get_attack_type(Program* program)
{
    HitMode hit_mode;
    if (interface_get_current_attack_mode(&hit_mode)) {
        programStackPushInteger(program, hit_mode);
    } else {
        programStackPushInteger(program, -1);
    }
}

static void op_force_aimed_shots(Program* program)
{
    const ProtoId protoId = programStackPopProtoId(program);
    forceAimedShots(protoId);
}

static void op_disable_aimed_shots(Program* program)
{
    const ProtoId protoId = programStackPopProtoId(program);
    disableAimedShots(protoId);
}

static void op_play_sfall_sound(Program* program)
{
    int mode = programStackPopInteger(program);
    const char* path = programStackPopString(program);

    int soundId = 0;
    if (mode >= 0) {
        int volumeReduction = (mode & 0x7FFF0000) >> 16;
        ScriptSoundMode soundMode = static_cast<ScriptSoundMode>(mode & 0xF);
        soundId = scriptSoundPlay(path, soundMode, volumeReduction);
    } else {
        programPrintError("play_sfall_sound: invalid script sound mode %d.", mode);
    }

    programStackPushInteger(program, soundId);
}

static void op_stop_sfall_sound(Program* program)
{
    int soundId = programStackPopInteger(program);
    scriptSoundStop(soundId);
}

// force_encounter_with_flags
static void op_force_encounter_with_flags(Program* program)
{
    EncounterFlag flags = static_cast<EncounterFlag>(programStackPopInteger(program));
    Map map = programStackPopEnum<Map>(program);
    wmForceEncounter(map, flags);
}

// list_as_array
static void op_list_as_array(Program* program)
{
    ListType type = programStackPopEnum<ListType>(program);
    int arrayId = ListAsArray(type);
    programStackPushInteger(program, arrayId);
}

// atoi
static void op_parse_int(Program* program)
{
    const char* string = programStackPopString(program);
    programStackPushInteger(program, static_cast<int>(strtol(string, nullptr, 0)));
}

// atof
static void op_atof(Program* program)
{
    const char* string = programStackPopString(program);
    programStackPushFloat(program, static_cast<float>(atof(string)));
}

// tile_under_cursor
static void op_tile_under_cursor(Program* program)
{
    int x;
    int y;
    mouseGetPosition(&x, &y);

    int tile = tileFromScreenXY(x, y);
    programStackPushInteger(program, tile);
}

// gdialog_get_barter_mod
static void op_gdialog_get_barter_mod(Program* program)
{
    programStackPushInteger(program, gameDialogGetBarterModifier());
}

// get_tile_fid
static void op_get_tile_fid(Program* program)
{
    int tileData = programStackPopInteger(program);
    int tile = tileData & 0xFFFFFF;
    MapElevation elevation = static_cast<MapElevation>((tileData >> 24) & 0x0F);
    int mode = tileData >> 28;

    if (!hexGridTileIsValid(tile) || !elevationIsValid(elevation)) {
        debugPrint("%s: op_get_tile_fid invalid tile data: tile=%d elevation=%d", program->name, tile, elevation);
        programStackPushInteger(program, 0);
        return;
    }

    int squareTile = squareTileFromTile(tile);
    if (!squareGridTileIsValid(squareTile)) {
        debugPrint("%s: op_get_tile_fid failed to map tile=%d to square index", program->name, tile);
        programStackPushInteger(program, 0);
        return;
    }

    int squareData = _square[elevation]->tileFid[squareTile];

    // Sfall's FRM Limit patch extended FrameId from 12 bits (mask 0xFFF) to 14 bits (mask 0x3FFF), but code doesn't support it yet.
    // Check the sfall versions prior 4.3.9
    switch (mode) {
    case 1:
        // roof tile frame id
        programStackPushInteger(program, RoofTileFrmId(squareData).frameId());
        break;
    case 2:
        // floor tile and roof tile fid
        programStackPushInteger(program, squareData);
        break;
    default:
        // floor tile frame id
        programStackPushInteger(program, FloorTileFrmId(squareData).frameId());
        break;
    }
}

// substr
static void op_substr(Program* program)
{
    auto length = programStackPopInteger(program);
    auto startPos = programStackPopInteger(program);
    const char* str = programStackPopString(program);

    char buf[5120] = { 0 };

    int len = static_cast<int>(strlen(str));

    if (startPos < 0) {
        startPos += len; // start from end
        if (startPos < 0) {
            startPos = 0;
        }
    }

    if (length < 0) {
        length += len - startPos; // cutoff at end
        if (length == 0) {
            programStackPushString(program, buf);
            return;
        }
        length = abs(length); // length can't be negative
    }

    // check position
    if (startPos >= len) {
        // start position is out of string length, return empty string
        programStackPushString(program, buf);
        return;
    }

    if (length == 0 || length + startPos > len) {
        length = len - startPos; // set the correct length, the length of characters goes beyond the end of the string
    }

    if (length > sizeof(buf) - 1) {
        length = sizeof(buf) - 1;
    }

    memcpy(buf, &str[startPos], length);
    buf[length] = '\0';
    programStackPushString(program, buf);
}

// strlen
static void op_get_string_length(Program* program)
{
    const char* string = programStackPopString(program);
    programStackPushInteger(program, static_cast<int>(strlen(string)));
}

// metarule2_explosions
static void op_explosions_metarule(Program* program)
{
    int param2 = programStackPopInteger(program);
    int param1 = programStackPopInteger(program);
    int metarule = programStackPopInteger(program);

    switch (metarule) {
    case EXPL_FORCE_EXPLOSION_PATTERN:
        if (param1 != 0) {
            explosionSetPattern(ROTATION_SE, ROTATION_W);
        } else {
            explosionSetPattern(ROTATION_FIRST, ROTATION_COUNT);
        }
        programStackPushInteger(program, 0);
        break;
    case EXPL_FORCE_EXPLOSION_ART:
        explosionSetFrmId(static_cast<MiscFrameId>(param1));
        programStackPushInteger(program, 0);
        break;
    case EXPL_FORCE_EXPLOSION_RADIUS:
        explosionSetRadius(param1);
        programStackPushInteger(program, 0);
        break;
    case EXPL_FORCE_EXPLOSION_DMGTYPE:
        if (!damageTypeIsValid(param1)) {
            debugPrint("\n%s: explosions_metarule: EXPL_FORCE_EXPLOSION_DMGTYPE invalid damage type %d", program->name, param1);
        }
        explosionSetDamageType(static_cast<DamageType>(param1));
        programStackPushInteger(program, 0);
        break;
    case EXPL_STATIC_EXPLOSION_RADIUS:
        weaponSetGrenadeExplosionRadius(param1);
        weaponSetRocketExplosionRadius(param2);
        programStackPushInteger(program, 0);
        break;
    case EXPL_GET_EXPLOSION_DAMAGE:
        if (1) {
            int minDamage;
            int maxDamage;
            explosiveGetDamage(ProtoId(param1), &minDamage, &maxDamage);

            ArrayId arrayId = CreateTempArray(2, 0);
            SetArray(arrayId, ProgramValue { 0 }, ProgramValue { minDamage }, false, program);
            SetArray(arrayId, ProgramValue { 1 }, ProgramValue { maxDamage }, false, program);

            programStackPushInteger(program, arrayId);
        }
        break;
    case EXPL_SET_DYNAMITE_EXPLOSION_DAMAGE:
        explosiveSetDamage(ItemProtoTypeId::Dynamite, param1, param2);
        programStackPushInteger(program, 0);
        break;
    case EXPL_SET_PLASTIC_EXPLOSION_DAMAGE:
        explosiveSetDamage(ItemProtoTypeId::PlasticExplosives, param1, param2);
        programStackPushInteger(program, 0);
        break;
    case EXPL_SET_EXPLOSION_MAX_TARGET:
        explosionSetMaxTargets(param1);
        programStackPushInteger(program, 0);
        break;
    default:
        programStackPushInteger(program, 0);
        break;
    }
}

// message_str_game
static void op_get_message(Program* program)
{
    int messageId = programStackPopInteger(program);
    int messageListId = programStackPopInteger(program);
    char* text = messageListRepositoryGetMsg(messageListId, messageId);
    programStackPushString(program, text);
}

// save_array
static void op_save_array(Program* program)
{
    auto arrayId = static_cast<ArrayId>(programStackPopInteger(program));
    auto key = programStackPopValue(program);
    auto result = SaveArray(key, arrayId, program);
    switch (result) {
    case SaveArrayResult::InvalidId:
        programPrintError("save_array: array with id %d doesn't exist.", arrayId);
        break;
    case SaveArrayResult::ReservedKey:
        programPrintError("save_array: trying to save array under reserved key.");
        break;
    case SaveArrayResult::InvalidKeyType:
        programPrintError("save_array: invalid key type: %s.", key.typeDebugString());
        break;
    default:;
        // OK
    }
}

// load_array
static void op_load_array(Program* program)
{
    auto key = programStackPopValue(program);
    programStackPushInteger(program, static_cast<int>(LoadArray(key, program)));
}

// array_key
static void op_get_array_key(Program* program)
{
    auto index = programStackPopInteger(program);
    auto arrayId = programStackPopInteger(program);
    auto value = GetArrayKey(arrayId, index, program);
    programStackPushValue(program, value);
}

// create_array
static void op_create_array(Program* program)
{
    auto flags = programStackPopInteger(program);
    auto len = programStackPopInteger(program);
    auto arrayId = CreateArray(len, flags);
    programStackPushInteger(program, arrayId);
}

// temp_array
static void op_temp_array(Program* program)
{
    auto flags = programStackPopInteger(program);
    auto len = programStackPopInteger(program);

    // Special case for array sub-expressions.
    if ((flags & SFALL_ARRAYFLAG_EXPR_POP) != 0) {
        PopExpressionArray();
        programStackPushInteger(program, 0);
        return;
    }

    auto arrayId = CreateTempArray(len, flags);
    programStackPushInteger(program, arrayId);
}

// fix_array
static void op_fix_array(Program* program)
{
    auto arrayId = programStackPopInteger(program);
    FixArray(arrayId);
}

// string_split
static void op_string_split(Program* program)
{
    auto split = programStackPopString(program);
    auto str = programStackPopString(program);
    auto arrayId = StringSplit(str, split);
    programStackPushInteger(program, arrayId);
}

// set_array
static void op_set_array(Program* program)
{
    auto value = programStackPopValue(program);
    auto key = programStackPopValue(program);
    auto arrayId = programStackPopInteger(program);
    SetArray(arrayId, key, value, true, program);
}

// This special opcode is used to implement array expressions.
// It should always push 0 on the stack.
// arrayexpr
static void op_arrayexpr(Program* program)
{
    auto value = programStackPopValue(program);
    auto key = programStackPopValue(program);
    SetArrayFromExpression(key, value, program);
    programStackPushInteger(program, 0);
}

// scan_array
static void op_scan_array(Program* program)
{
    auto value = programStackPopValue(program);
    auto arrayId = programStackPopInteger(program);
    auto returnValue = ScanArray(arrayId, value, program);
    programStackPushValue(program, returnValue);
}

// get_array
static void op_get_array(Program* program)
{
    auto key = programStackPopValue(program);
    auto arrayId = programStackPopValue(program);

    if (arrayId.isInt()) {
        auto value = GetArray(arrayId.integerValue, key, program);
        programStackPushValue(program, value);
    } else if (arrayId.isString() && key.isInt()) {
        auto pos = key.asInt();
        auto str = programGetString(program, arrayId.opcode, arrayId.integerValue);

        char buf[2] = { 0 };
        if (pos < strlen(str)) {
            buf[0] = str[pos];
            programStackPushString(program, buf);
        } else {
            programStackPushString(program, buf);
        }
    }
}

// free_array
static void op_free_array(Program* program)
{
    auto arrayId = programStackPopInteger(program);
    FreeArray(arrayId);
}

// len_array
static void op_len_array(Program* program)
{
    auto arrayId = programStackPopInteger(program);
    programStackPushInteger(program, LenArray(arrayId));
}

// resize_array
static void op_resize_array(Program* program)
{
    auto newLen = programStackPopInteger(program);
    auto arrayId = programStackPopInteger(program);
    ResizeArray(arrayId, newLen);
}

// get_npc_level
static void op_get_npc_level(Program* program)
{
    ProgramValue value = programStackPopValue(program);
    int level = -1;
    if (value.isString()) {
        level = partyMemberGetNpcLevel(kPartyMemberLookupByName, programGetString(program, value.opcode, value.integerValue));
    } else if (value.isInt()) {
        level = partyMemberGetNpcLevel(value.integerValue);
    }
    programStackPushInteger(program, level);
}

// inc_npc_level
static void op_inc_npc_level(Program* program)
{
    ProgramValue value = programStackPopValue(program);
    if (value.isString()) {
        partyMemberIncNpcLevel(kPartyMemberLookupByName, programGetString(program, value.opcode, value.integerValue));
    } else if (value.isInt()) {
        partyMemberIncNpcLevel(value.integerValue);
    }
}

// party_member_list
static void op_party_member_list(Program* program)
{
    auto includeHidden = programStackPopInteger(program);
    auto objects = get_all_party_members_objects(includeHidden);
    auto arrayId = CreateTempArray(static_cast<int>(objects.size()), SFALL_ARRAYFLAG_RESERVED);
    for (int i = 0; i < LenArray(arrayId); i++) {
        SetArray(arrayId, ProgramValue { i }, ProgramValue { objects[i] }, false, program);
    }
    programStackPushInteger(program, arrayId);
}

// typeof
static void op_type_of(Program* program)
{
    auto value = programStackPopValue(program);
    if (value.isInt()) {
        programStackPushInteger(program, 1);
    } else if (value.isFloat()) {
        programStackPushInteger(program, 2);
    } else {
        programStackPushInteger(program, 3);
    };
}

// round
static void op_round(Program* program)
{
    float floatValue = programStackPopValue(program).asFloat();
    programStackPushInteger(program, static_cast<int>(lroundf(floatValue)));
}

enum BlockType {
    BLOCKING_TYPE_BLOCK,
    BLOCKING_TYPE_SHOOT,
    BLOCKING_TYPE_AI,
    BLOCKING_TYPE_SIGHT,
    BLOCKING_TYPE_SCROLL,
};

PathBuilderCallback* get_blocking_func(int type)
{
    switch (type) {
    case BLOCKING_TYPE_SHOOT:
        return _obj_shoot_blocking_at;
    case BLOCKING_TYPE_AI:
        return _obj_ai_blocking_at;
    case BLOCKING_TYPE_SIGHT:
        return _obj_sight_blocking_at;
    default:
        return _obj_blocking_at;
    }
}

// obj_blocking_line
static void op_make_straight_path(Program* program)
{
    int type = programStackPopInteger(program);
    int dest = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    int flags = type == BLOCKING_TYPE_SHOOT ? 32 : 0;

    Object* obstacle = nullptr;
    _make_straight_path_func(object, object->tile, dest, nullptr, &obstacle, flags, get_blocking_func(type));
    programStackPushPointer(program, obstacle);
}

// obj_blocking_tile
static void op_obj_blocking_at(Program* program)
{
    int type = programStackPopInteger(program);
    MapElevation elevation = programStackPopEnum<MapElevation>(program);
    int tile = programStackPopInteger(program);

    PathBuilderCallback* func = get_blocking_func(type);
    Object* obstacle = func(nullptr, tile, elevation);
    if (obstacle != nullptr) {
        if (type == BLOCKING_TYPE_SHOOT) {
            if ((obstacle->flags & OBJECT_SHOOT_THRU) != OBJECT_NONE) {
                obstacle = nullptr;
            }
        }
    }
    programStackPushPointer(program, obstacle);
}

// create_spatial
static void op_create_spatial(Program* program)
{
    int radius = programStackPopInteger(program);
    MapElevation elevation = programStackPopEnum<MapElevation>(program);
    int tile = programStackPopInteger(program);
    int scriptId = programStackPopInteger(program);

    if (scriptId <= 0) {
        programPrintError("create_spatial: invalid script index number %d.", scriptId);
        programStackPushPointer(program, nullptr);
        return;
    }

    int scriptIndex = scriptId - 1;
    if (!scriptsIsValidScriptIndex(scriptIndex)) {
        programPrintError("create_spatial: invalid script index number %d.", scriptId);
        programStackPushPointer(program, nullptr);
        return;
    }

    if (!hexGridTileIsValid(tile)) {
        programPrintError("create_spatial: invalid tile number %d.", tile);
        programStackPushPointer(program, nullptr);
        return;
    }

    if (elevation < 0 || elevation >= ELEVATION_COUNT) {
        programPrintError("create_spatial: invalid elevation number %d.", elevation);
        programStackPushPointer(program, nullptr);
        return;
    }

    Object* spatial = scriptCreateSpatial(scriptIndex, tile, elevation, radius);
    if (spatial == nullptr) {
        programPrintError("create_spatial: failed to create spatial script.");
    }

    programStackPushPointer(program, spatial);
}

// tile_light
static void op_tile_light(Program* program)
{
    int tile = programStackPopInteger(program);
    MapElevation elevation = programStackPopEnum<MapElevation>(program);
    programStackPushInteger(program, lightGetTileIntensity(elevation, tile));
}

// tile_get_objs
static void op_tile_get_objects(Program* program)
{
    MapElevation elevation = programStackPopEnum<MapElevation>(program);
    int tile = programStackPopInteger(program);
    ArrayId arrayId = CreateTempArray(0, SFALL_ARRAYFLAG_RESERVED);

    if (!hexGridTileIsValid(tile) || !elevationIsValid(elevation)) {
        debugPrint("%s: op_tile_get_objects invalid tile data: tile=%d elevation=%d", program->name, tile, elevation);
        programStackPushInteger(program, arrayId);
        return;
    }

    int index = 0;
    for (Object* object = objectFindFirstAtLocation(elevation, tile); object != nullptr; object = objectFindNextAtLocation()) {
        ResizeArray(arrayId, index + 1);
        SetArray(arrayId, ProgramValue(index++), ProgramValue(object), false, program);
    }

    programStackPushInteger(program, arrayId);
}

// path_find_to
static void op_make_path(Program* program)
{
    int type = programStackPopInteger(program);
    int dest = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));
    ArrayId arrayId = CreateTempArray(0, 0);

    if (object == nullptr
        || !hexGridTileIsValid(dest)
        || object->elevation < 0
        || object->elevation >= ELEVATION_COUNT
        || !hexGridTileIsValid(object->tile)) {
        debugPrint("%s: op_make_path invalid input: object=%p dest=%d elevation=%d", program->name, object, dest, object != nullptr ? object->elevation : -1);
        programStackPushInteger(program, arrayId);
        return;
    }

    // sfall only requires an empty destination tile when the source object is a critter.
    int requireEmptyDest = ProtoId(object).objectType() == OBJ_TYPE_CRITTER;

    unsigned char rotations[kPathfinderMaxPathLength];
    int pathLength = pathfinderFindPath(object, object->tile, dest, rotations, requireEmptyDest, get_blocking_func(type));
    ResizeArray(arrayId, pathLength);
    for (int index = 0; index < pathLength; index++) {
        SetArray(arrayId, ProgramValue(index), ProgramValue(static_cast<int>(rotations[index])), false, program);
    }

    programStackPushInteger(program, arrayId);
}
// sfall_func0
static void op_sfall_func0(Program* program)
{
    sfall_metarule(program, 0);
}

// sfall_func1
static void op_sfall_func1(Program* program)
{
    sfall_metarule(program, 1);
}

// sfall_func2
static void op_sfall_func2(Program* program)
{
    sfall_metarule(program, 2);
}

// sfall_func3
static void op_sfall_func3(Program* program)
{
    sfall_metarule(program, 3);
}

// sfall_func4
static void op_sfall_func4(Program* program)
{
    sfall_metarule(program, 4);
}

// sfall_func5
static void op_sfall_func5(Program* program)
{
    sfall_metarule(program, 5);
}

// sfall_func6
static void op_sfall_func6(Program* program)
{
    sfall_metarule(program, 6);
}

// sfall_func7
static void op_sfall_func7(Program* program)
{
    sfall_metarule(program, 7);
}

// sfall_func8
static void op_sfall_func8(Program* program)
{
    sfall_metarule(program, 8);
}

// div (/)
static void op_div(Program* program)
{
    ProgramValue divisorValue = programStackPopValue(program);
    ProgramValue dividendValue = programStackPopValue(program);

    if (divisorValue.integerValue == 0) {
        debugPrint("Division by zero");

        // TODO: Looks like execution is not halted in Sfall's div, check.
        programStackPushInteger(program, 0);
        return;
    }

    if (dividendValue.isFloat() || divisorValue.isFloat()) {
        programStackPushFloat(program, dividendValue.asFloat() / divisorValue.asFloat());
    } else {
        // Unsigned divison.
        programStackPushInteger(program, static_cast<unsigned int>(dividendValue.integerValue) / static_cast<unsigned int>(divisorValue.integerValue));
    }
}

static void op_sprintf(Program* program)
{
    static constexpr MetaruleInfo kSprintfStringFormatScaffold = {
        "string_format",
        mf_string_format,
        2,
        2,
        0,
        { ARG_STRING, ARG_ANY },
    };

    ProgramValue args[2];
    args[0] = programStackPopValue(program);
    args[1] = programStackPopValue(program);

    OpcodeContext ctx(program, &kSprintfStringFormatScaffold, 2, args);
    if (!ctx.validateArguments()) {
        ctx.setReturn("");
        ctx.pushReturnValue();
        return;
    }

    mf_string_format(ctx);
    ctx.pushReturnValue();
}

static void op_charcode(Program* program)
{
    const char* str = programStackPopString(program);
    if (str != nullptr && str[0] != '\0') {
        programStackPushInteger(program, static_cast<int>(str[0]));
    } else {
        programStackPushInteger(program, 0);
    }
}

static void op_set_fake_perk(Program* program)
{
    char* desc = programStackPopString(program);
    int image = programStackPopInteger(program);
    int level = programStackPopInteger(program);
    char* name = programStackPopString(program);

    sfallPerksSetFakePerk(name, level, image, desc);
}

static void op_has_fake_perk(Program* program)
{
    ProgramValue value = programStackPopValue(program);
    if (value.isString()) {
        programStackPushInteger(program, sfallPerksGetFakePerkRank(value.asString(program)));
    } else {
        programStackPushInteger(program, sfallPerksGetFakePerkRankById(value.asInt()));
    }
}

static void op_set_selectable_perk(Program* program)
{
    const char* description = programStackPopString(program);
    int image = programStackPopInteger(program);
    int active = programStackPopInteger(program);
    const char* name = programStackPopString(program);
    sfallPerksSetSelectablePerk(name, active, image, description);
}

static void op_perk_add_mode(Program* program)
{
    int mode = programStackPopInteger(program);
    sfallPerksSetAddMode(mode);
}

static void op_set_perk_level_mod(Program* program)
{
    int mod = programStackPopInteger(program);
    perkSetLevelMod(mod);
}

static void op_set_fake_trait(Program* program)
{
    char* desc = programStackPopString(program);
    int image = programStackPopInteger(program);
    int active = programStackPopInteger(program);
    char* name = programStackPopString(program);

    sfallPerksSetFakeTrait(name, active, image, desc);
}

static void op_has_fake_trait(Program* program)
{
    char* name = programStackPopString(program);
    programStackPushInteger(program, sfallPerksGetFakeTraitRank(name));
}

static void op_set_perkbox_title(Program* program)
{
    char* title = programStackPopString(program);
    sfallPerksSetPerkboxTitle(title);
}

static void op_hide_real_perks(Program* program)
{
    sfallPerksSetHideRealPerks(true);
}

static void op_show_real_perks(Program* program)
{
    sfallPerksSetHideRealPerks(false);
}

static void op_get_perk_available(Program* program)
{
    int perk = programStackPopInteger(program);
    programStackPushInteger(program, (gDude != nullptr && perkCanAdd(gDude, static_cast<Perk>(perk))) ? 1 : 0);
}

static void op_remove_trait(Program* program)
{
    int traitId = programStackPopInteger(program);
    Trait t1 = static_cast<Trait>(-1);
    Trait t2 = static_cast<Trait>(-1);
    traitsGetSelected(&t1, &t2);
    bool changed = false;
    if (static_cast<int>(t1) == traitId) {
        t1 = t2;
        t2 = static_cast<Trait>(-1);
        changed = true;
    } else if (static_cast<int>(t2) == traitId) {
        t2 = static_cast<Trait>(-1);
        changed = true;
    }
    if (changed) {
        traitsSetSelected(t1, t2);
        if (gDude != nullptr) {
            critterUpdateDerivedStats(gDude);
        }
    }
}

static void op_apply_heaveho_fix(Program* program)
{
    perkApplyHeaveHoFix();
}

static void op_set_hp_per_level_mod(Program* program)
{
    int mod = programStackPopInteger(program);
    statSetHpPerLevelMod(mod);
}

static void op_set_palette(Program* program)
{
    char* path = programStackPopString(program);
    if (path != nullptr && path[0] != '\0') {
        colorPaletteLoad(path);
    }
}

static void op_set_base_hit_chance_mod(Program* program)
{
    int mod = programStackPopInteger(program);
    int maxPercentage = programStackPopInteger(program);
    combatSetBaseHitChanceMod(maxPercentage, mod);
}

static void op_set_critter_hit_chance_mod(Program* program)
{
    int mod = programStackPopInteger(program);
    int maxPercentage = programStackPopInteger(program);
    Object* critter = static_cast<Object*>(programStackPopPointer(program));
    combatSetCritterHitChanceMod(critter, maxPercentage, mod);
}

static void op_get_last_target(Program* program)
{
    Object* critter = static_cast<Object*>(programStackPopPointer(program));
    if (critter != nullptr && ProtoId(critter).objectType() == OBJ_TYPE_CRITTER) {
        programStackPushPointer(program, combatGetLastTarget(critter));
    } else {
        programStackPushInteger(program, 0);
    }
}

static void op_set_object_knockback(Program* program, int mode)
{
    ProgramValue valArg = programStackPopValue(program);
    int type = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));
    if (object == nullptr) {
        return;
    }
    if (mode != 0) {
        if (ProtoId(object).objectType() != OBJ_TYPE_CRITTER) {
            return;
        }
    } else {
        if (ProtoId(object).objectType() != OBJ_TYPE_ITEM) {
            return;
        }
    }
    double val = valArg.isFloat() ? static_cast<double>(valArg.asFloat()) : static_cast<double>(valArg.asInt());
    combatSetKnockbackMod(object, type, val, mode);
}

static void op_set_weapon_knockback(Program* program)
{
    op_set_object_knockback(program, 0);
}

static void op_set_target_knockback(Program* program)
{
    op_set_object_knockback(program, 1);
}

static void op_set_attacker_knockback(Program* program)
{
    op_set_object_knockback(program, 2);
}

static void op_remove_weapon_knockback(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));
    combatRemoveKnockbackMod(object, 0);
}

static void op_remove_target_knockback(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));
    combatRemoveKnockbackMod(object, 1);
}

static void op_remove_attacker_knockback(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));
    combatRemoveKnockbackMod(object, 2);
}

static void op_set_hit_chance_max(Program* program)
{
    int percentage = programStackPopInteger(program);
    combatSetHitChanceMax(percentage);
}

static void op_set_pyromaniac_mod(Program* program)
{
    int bonus = programStackPopInteger(program);
    perkSetPyromaniacBonus(bonus);
}

static void op_set_xp_mod(Program* program)
{
    int percentage = programStackPopInteger(program);
    statSetXpMod(percentage);
}

static void op_set_swiftlearner_mod(Program* program)
{
    int bonus = programStackPopInteger(program);
    statSetSwiftLearnerMod(bonus);
}

static void op_block_combat(Program* program)
{
    int enable = programStackPopInteger(program);
    combatSetBlocked(enable != 0);
}

static void op_force_graphics_refresh(Program* program)
{
    programStackPopInteger(program);
}

// sfall reads and writes the engine variable wmWorldOffsetX/Y (0x51DE2C), the world map scroll offset.
static void op_get_viewport_x(Program* program)
{
    int x = 0;
    int y = 0;
    wmGetWorldOffset(&x, &y);
    programStackPushInteger(program, x);
}

static void op_get_viewport_y(Program* program)
{
    int x = 0;
    int y = 0;
    wmGetWorldOffset(&x, &y);
    programStackPushInteger(program, y);
}

static void op_set_viewport_x(Program* program)
{
    int value = programStackPopInteger(program);
    int x = 0;
    int y = 0;
    wmGetWorldOffset(&x, &y);
    wmSetWorldOffset(value, y);
}

static void op_set_viewport_y(Program* program)
{
    int value = programStackPopInteger(program);
    int x = 0;
    int y = 0;
    wmGetWorldOffset(&x, &y);
    wmSetWorldOffset(x, value);
}

static void op_get_last_attacker(Program* program)
{
    Object* critter = static_cast<Object*>(programStackPopPointer(program));
    if (critter != nullptr && ProtoId(critter).objectType() == OBJ_TYPE_CRITTER) {
        programStackPushPointer(program, combatGetLastAttacker(critter));
    } else {
        programStackPushInteger(program, 0);
    }
}

static void op_graphics_funcs_available(Program* program)
{
    programStackPushInteger(program, 0);
}

static void op_available_global_script_types(Program* program)
{
    // CE supports global script modes 0..3.
    programStackPushInteger(program, 0x0F);
}

static void op_get_kill_counter(Program* program)
{
    int critterType = programStackPopInteger(program);
    programStackPushInteger(program, killsGetByType(static_cast<KillType>(critterType)));
}

static void op_mod_kill_counter(Program* program)
{
    int amount = programStackPopInteger(program);
    int critterType = programStackPopInteger(program);
    killsModByType(static_cast<KillType>(critterType), amount);
}

static void op_clear_selectable_perks(Program* program)
{
    sfallPerksClearSelectablePerks();
}

static void op_show_iface_tag(Program* program)
{
    int tag = programStackPopInteger(program);

    if (dudeStateIsValid(tag)) {
        DudeState state = static_cast<DudeState>(tag);
        switch (state) {
        case DUDE_STATE_SNEAKING:
        case DUDE_STATE_LEVEL_UP_AVAILABLE:
        case DUDE_STATE_ADDICTED:
            dudeEnableState(state);
            return;
        case DUDE_STATE_POISONED:
        case DUDE_STATE_RADIATED:
            interfaceTagShow(tag);
            return;
        default:
            programPrintError("unsupported tag %d", tag);
            return;
        }
    }

    interfaceTagShow(tag);
}

static void op_hide_iface_tag(Program* program)
{
    int tag = programStackPopInteger(program);

    if (dudeStateIsValid(tag)) {
        DudeState state = static_cast<DudeState>(tag);
        switch (state) {
        case DUDE_STATE_SNEAKING:
        case DUDE_STATE_LEVEL_UP_AVAILABLE:
        case DUDE_STATE_ADDICTED:
            dudeDisableState(state);
            return;
        case DUDE_STATE_POISONED:
        case DUDE_STATE_RADIATED:
            interfaceTagHide(tag);
            return;
        default:
            programPrintError("unsupported tag %d", tag);
            return;
        }
    }

    interfaceTagHide(tag);
}

static void op_is_iface_tag_active(Program* program)
{
    int tag = programStackPopInteger(program);
    bool isActive = false;

    if (dudeStateIsValid(tag) && tag != DUDE_STATE_POISONED && tag != DUDE_STATE_RADIATED) {
        isActive = dudeHasState(static_cast<DudeState>(tag));
    } else {
        isActive = interfaceTagIsActive(tag);
    }

    programStackPushInteger(program, isActive ? 1 : 0);
}

// TODO: move opcodes into several files
// TODO: reduce code duplication by introducing something like OpcodeContext in sfall

static void op_register_hook(Program* program)
{
    constexpr char opcodeName[] = "register_hook";

    int hookId = programStackPopInteger(program);
    if (hookId < 0 || hookId >= HOOK_COUNT) {
        programPrintError("%s: invalid hook ID: %d", opcodeName, hookId);
        return;
    }
    if (!sfall_gl_scr_is_global_script(program)) {
        programPrintError("%s: can only be called from global scripts", opcodeName);
        return;
    }
    int startProcIndex = programFindProcedure(program, gScriptProcNames[SCRIPT_PROC_START]);
    if (startProcIndex == -1) {
        programPrintError("%s: 'start' procedure not found", opcodeName);
        return;
    }
    if (!scriptHooksRegister(program, static_cast<HookType>(hookId), startProcIndex)) {
        programPrintError("%s(%d, %d): failed", opcodeName, hookId, startProcIndex);
    }
}

static void registerHookProcCommon(Program* program, const char* opcodeName, bool spec)
{
    int procedureIndex = programStackPopInteger(program);
    int hookId = programStackPopInteger(program);
    if (hookId < 0 || hookId >= HOOK_COUNT) {
        programPrintError("%s: invalid hook ID: %d", opcodeName, hookId);
        return;
    }
    if (!sfall_gl_scr_is_global_script(program)) {
        programPrintError("%s: can only be called from global scripts", opcodeName);
        return;
    }
    if (procedureIndex < 0 || procedureIndex >= program->procedureCount()) {
        programPrintError("%s: procedure index %d is out of range [0; %d]", opcodeName, procedureIndex, program->procedureCount());
        return;
    }

    if (!scriptHooksRegister(program, static_cast<HookType>(hookId), procedureIndex, spec)) {
        programPrintError("%s(%d, %d): failed", opcodeName, hookId, procedureIndex);
    }
}

static void op_register_hook_proc(Program* program)
{
    registerHookProcCommon(program, "register_hook_proc", false);
}

static void op_register_hook_proc_spec(Program* program)
{
    registerHookProcCommon(program, "register_hook_proc_spec", true);
}

// 0x81ea - int init_hook(): 1 during the first run of an hs_*.int hook script.
static void op_init_hook(Program* program)
{
    programStackPushInteger(program, sfall_gl_scr_is_running_hook_script_start() ? 1 : 0);
}

ScriptHookCall* hookOpcodeGetCurrentCall(const char* opcodeName)
{
    const auto hookCall = ScriptHookCall::current();
    if (hookCall == nullptr) {
        programPrintError("%s: called outside of a script hook", opcodeName);
    }
    return hookCall;
}

static void op_get_sfall_arg(Program* program)
{
    constexpr char opcodeName[] = "get_sfall_arg";

    const auto hookCall = hookOpcodeGetCurrentCall(opcodeName);
    programStackPushValue(program, hookCall != nullptr ? hookCall->getNextArgFromScript(program) : ProgramValue(0));
}

static void op_get_sfall_args(Program* program)
{
    constexpr char opcodeName[] = "get_sfall_args";

    const auto hookCall = hookOpcodeGetCurrentCall(opcodeName);
    ArrayId result = 0;
    if (hookCall != nullptr) {
        result = CreateTempArray(hookCall->numArgs(), 0);
        for (int i = 0; i < hookCall->numArgs(); ++i) {
            SetArray(result, i, hookCall->getArgAt(i, program), false, program);
        }
    }
    programStackPushInteger(program, static_cast<int>(result));
}

static void op_set_sfall_arg(Program* program)
{
    constexpr char opcodeName[] = "set_sfall_arg";

    const ProgramValue value = programStackPopValue(program);
    const int argNum = programStackPopInteger(program);

    const auto hookCall = hookOpcodeGetCurrentCall(opcodeName);
    if (hookCall == nullptr) return;

    if (argNum < 0 || argNum >= hookCall->numArgs()) {
        programPrintError("%s: argNum %d out of range [0, %d]", opcodeName, argNum, hookCall->numArgs() - 1);
        return;
    }
    hookCall->setArgAt(argNum, program, value);
}

static void op_set_sfall_return(Program* program)
{
    constexpr char opcodeName[] = "set_sfall_return";

    const ProgramValue value = programStackPopValue(program);

    const auto hookCall = hookOpcodeGetCurrentCall(opcodeName);
    if (hookCall == nullptr) return;

    if (hookCall->hookType() == HOOK_SETGLOBALVAR && !value.isInt()) {
        return;
    }

    if (hookCall->numScriptReturnValues() >= hookCall->maxReturnValues()) {
        programPrintError("%s: trying to add next return value while only %d is expected", opcodeName, hookCall->maxReturnValues());
        return;
    }
    hookCall->addReturnValueFromScript(program, value);
}

static void op_fs_copy(Program* program)
{
    char* source = programStackPopString(program);
    char* path = programStackPopString(program);
    programStackPushInteger(program, sfallFileSystemCopy(path, source));
}

static void op_fs_find(Program* program)
{
    char* path = programStackPopString(program);
    programStackPushInteger(program, sfallFileSystemFind(path));
}

static void op_fs_create(Program* program)
{
    int size = programStackPopInteger(program);
    char* path = programStackPopString(program);
    programStackPushInteger(program, sfallFileSystemCreate(path, size));
}

static void op_fs_delete(Program* program)
{
    int id = programStackPopInteger(program);
    sfallFileSystemDelete(id);
}

static void op_fs_size(Program* program)
{
    int id = programStackPopInteger(program);
    programStackPushInteger(program, sfallFileSystemSize(id));
}

static void op_fs_pos(Program* program)
{
    int id = programStackPopInteger(program);
    programStackPushInteger(program, sfallFileSystemPos(id));
}

static void op_fs_seek(Program* program)
{
    int pos = programStackPopInteger(program);
    int id = programStackPopInteger(program);
    sfallFileSystemSeek(id, pos);
}

static void op_fs_resize(Program* program)
{
    int size = programStackPopInteger(program);
    int id = programStackPopInteger(program);
    sfallFileSystemResize(id, size);
}

static void op_fs_write_byte(Program* program)
{
    int data = programStackPopInteger(program);
    int id = programStackPopInteger(program);
    sfallFileSystemWriteByte(id, static_cast<uint8_t>(data));
}

static void op_fs_write_short(Program* program)
{
    int data = programStackPopInteger(program);
    int id = programStackPopInteger(program);
    sfallFileSystemWriteShort(id, static_cast<int16_t>(data));
}

static void op_fs_write_int(Program* program)
{
    int data = programStackPopInteger(program);
    int id = programStackPopInteger(program);
    sfallFileSystemWriteInt(id, static_cast<int32_t>(data));
}

static void op_fs_write_float(Program* program)
{
    float data = programStackPopValue(program).asFloat();
    int id = programStackPopInteger(program);
    sfallFileSystemWriteFloat(id, data);
}

static void op_fs_write_string(Program* program)
{
    char* data = programStackPopString(program);
    int id = programStackPopInteger(program);
    sfallFileSystemWriteString(id, data);
}

static void op_fs_write_bstring(Program* program)
{
    char* data = programStackPopString(program);
    int id = programStackPopInteger(program);
    sfallFileSystemWriteBString(id, data);
}

static void op_fs_read_byte(Program* program)
{
    int id = programStackPopInteger(program);
    programStackPushInteger(program, sfallFileSystemReadByte(id));
}

static void op_fs_read_short(Program* program)
{
    int id = programStackPopInteger(program);
    programStackPushInteger(program, sfallFileSystemReadShort(id));
}

static void op_fs_read_int(Program* program)
{
    int id = programStackPopInteger(program);
    programStackPushInteger(program, sfallFileSystemReadInt(id));
}

static void op_fs_read_float(Program* program)
{
    int id = programStackPopInteger(program);
    programStackPushFloat(program, sfallFileSystemReadFloat(id));
}

static void op_set_dm_model(Program* program)
{
    const char* model = programStackPopString(program);
    artSetDefaultModel(GENDER_MALE, model);
}

static void op_set_df_model(Program* program)
{
    const char* model = programStackPopString(program);
    artSetDefaultModel(GENDER_FEMALE, model);
}

static void op_hero_select_win(Program* program)
{
    // Hero appearance modal UI requires EnableHeroAppearanceMod and AppHeroWin.frm.
    (void)programStackPopInteger(program);
}

static void op_set_hero_style(Program* program)
{
    int style = programStackPopInteger(program);
    sfall_gl_vars_store("HAp_Styl", style);
}

static void op_set_hero_race(Program* program)
{
    int race = programStackPopInteger(program);
    sfall_gl_vars_store("HAp_Race", race);
    sfall_gl_vars_store("HAp_Styl", 0);
}

// Note: opcodes should pop arguments off the stack in reverse order
void sfallOpcodesInit()
{
    // ref. https://github.com/sfall-team/sfall/blob/71ecec3d405bd5e945f157954618b169e60068fe/artifacts/scripting/sfall%20opcode%20list.txt#L145
    // Note: we can't really implement these since address space is different.
    // We can potentially special case some of them, but we should try to avoid that.
    // 0x8156 - int   read_byte(int address)
    interpreterRegisterOpcode(0x8156, op_read_byte);
    // 0x8157 - int   read_short(int address)
    // 0x8158 - int   read_int(int address)
    // 0x8159 - string read_string(int address)

    // ^ 0x81cf - void  write_byte(int address, int value)
    // ^ 0x81d0 - void  write_short(int address, int value)
    // ^ 0x81d1 - void  write_int(int address, int value)
    // ^ 0x821b - void  write_string(int address, string value)

    // ^ 0x81d2 - void  call_offset_v0(int address)
    // ^ 0x81d3 - void  call_offset_v1(int address, int arg1)
    // ^ 0x81d4 - void  call_offset_v2(int address, int arg1, int arg2)
    // ^ 0x81d5 - void  call_offset_v3(int address, int arg1, int arg2, int arg3)
    // ^ 0x81d6 - void  call_offset_v4(int address, int arg1, int arg2, int arg3, int arg4)
    // ^ 0x81d7 - int   call_offset_r0(int address)
    // ^ 0x81d8 - int   call_offset_r1(int address, int arg1)
    // ^ 0x81d9 - int   call_offset_r2(int address, int arg1, int arg2)
    // ^ 0x81da - int   call_offset_r3(int address, int arg1, int arg2, int arg3)
    // ^ 0x81db - int   call_offset_r4(int address, int arg1, int arg2, int arg3, int arg4)

    // 0x815a - void set_pc_base_stat(Stat stat, int value)
    interpreterRegisterOpcode(0x815A, op_set_pc_base_stat);
    // 0x815b - void set_pc_extra_stat(Stat stat, int value)
    interpreterRegisterOpcode(0x815B, op_set_pc_bonus_stat);
    // 0x815c - int  get_pc_base_stat(Stat stat)
    interpreterRegisterOpcode(0x815C, op_get_pc_base_stat);
    // 0x815d - int  get_pc_extra_stat(Stat stat)
    interpreterRegisterOpcode(0x815D, op_get_pc_bonus_stat);

    // 0x815e - void set_critter_base_stat(object, Stat stat, int value)
    interpreterRegisterOpcode(0x815E, op_set_critter_base_stat);
    // 0x815f - void set_critter_extra_stat(object, Stat stat, int value)
    interpreterRegisterOpcode(0x815F, op_set_critter_extra_stat);
    // 0x8160 - int  get_critter_base_stat(object, Stat stat)
    interpreterRegisterOpcode(0x8160, op_get_critter_base_stat);
    // 0x8161 - int  get_critter_extra_stat(object, Stat stat)
    interpreterRegisterOpcode(0x8161, op_get_critter_extra_stat);
    // 0x8242 - void set_critter_skill_points(object critter, Skill skill, int value)
    interpreterRegisterOpcode(0x8242, op_set_critter_skill_points);
    // 0x8243 - int  get_critter_skill_points(object critter, Skill skill)
    interpreterRegisterOpcode(0x8243, op_get_critter_skill_points);
    // 0x8244 - void set_available_skill_points(int value)
    interpreterRegisterOpcode(0x8244, op_set_available_skill_points);
    // 0x8245 - int  get_available_skill_points()
    interpreterRegisterOpcode(0x8245, op_get_available_skill_points);
    // 0x8246 - void mod_skill_points_per_level(int value)
    interpreterRegisterOpcode(0x8246, op_mod_skill_points_per_level);

    // 0x81b4 - void set_stat_max(Stat stat, int value)
    interpreterRegisterOpcode(0x81B4, op_set_stat_max);
    // 0x81b5 - void set_stat_min(Stat stat, int value)
    interpreterRegisterOpcode(0x81B5, op_set_stat_min);
    // 0x81b7 - void set_pc_stat_max(Stat stat, int value)
    interpreterRegisterOpcode(0x81B7, op_set_pc_stat_max);
    // 0x81b8 - void set_pc_stat_min(Stat stat, int value)
    interpreterRegisterOpcode(0x81B8, op_set_pc_stat_min);
    // 0x81b9 - void set_npc_stat_max(Stat stat, int value)
    interpreterRegisterOpcode(0x81B9, op_set_npc_stat_max);
    // 0x81ba - void set_npc_stat_min(Stat stat, int value)
    interpreterRegisterOpcode(0x81BA, op_set_npc_stat_min);

    // 0x816b - int  input_funcs_available() // deprecated; do not implement
    // 0x816c - int  key_pressed(int dxScancode)
    interpreterRegisterOpcode(0x816C, op_key_pressed);
    // 0x8162 - void tap_key(int dxScancode)
    interpreterRegisterOpcode(0x8162, op_tap_key);
    // 0x821c - int  get_mouse_x()
    interpreterRegisterOpcode(0x821C, op_get_mouse_x);
    // 0x821d - int  get_mouse_y()
    interpreterRegisterOpcode(0x821D, op_get_mouse_y);
    // 0x821e - int  get_mouse_buttons()
    interpreterRegisterOpcode(0x821E, op_get_mouse_buttons);
    // 0x821f - int  get_window_under_mouse()
    interpreterRegisterOpcode(0x821F, op_get_window_under_mouse);

    // 0x8163 - int get_year()
    interpreterRegisterOpcode(0x8163, op_get_year);

    // 0x8164 - bool game_loaded()
    interpreterRegisterOpcode(0x8164, op_game_loaded);

    // 0x8165 - bool graphics_funcs_available()
    interpreterRegisterOpcode(0x8165, op_graphics_funcs_available);
    // 0x8166 - int  load_shader(string path)
    // 0x8167 - void free_shader(int ID)
    // 0x8168 - void activate_shader(int ID)
    // 0x8169 - void deactivate_shader(int ID)
    // 0x816d - void set_shader_int(int ID, string param, int value)
    // 0x816e - void set_shader_float(int ID, string param, float value)
    // 0x816f - void set_shader_vector(int ID, string param, float f1, float f2, float f3, float f4)
    // 0x81ad - int get_shader_version()
    // 0x81ae - void set_shader_mode(int mode)
    // 0x81b0 - void force_graphics_refresh(bool enabled)
    interpreterRegisterOpcode(0x81B0, op_force_graphics_refresh);
    // 0x81b1 - int get_shader_texture(int ID, int texture)
    // 0x81b2 - void set_shader_texture(int ID, string param, int texID)

    // 0x816a - void set_global_script_repeat(int frames)
    interpreterRegisterOpcode(0x816A, op_set_global_script_repeat);
    // 0x819b - void set_global_script_type(int type)
    interpreterRegisterOpcode(0x819B, op_set_global_script_type);
    // 0x819c - int available_global_script_types()
    interpreterRegisterOpcode(0x819C, op_available_global_script_types);

    // 0x8170 - bool in_world_map()
    interpreterRegisterOpcode(0x8170, op_in_world_map);

    // 0x8171 - void force_encounter(int map)
    interpreterRegisterOpcode(0x8171, op_force_encounter);
    // 0x8229 - void force_encounter_with_flags(int map, int flags)
    interpreterRegisterOpcode(0x8229, op_force_encounter_with_flags);
    // 0x822a - void set_map_time_multi(float multi)
    interpreterRegisterOpcode(0x822A, op_set_map_time_multi);

    // 0x8172 - void set_world_map_pos(int x, int y)
    interpreterRegisterOpcode(0x8172, op_set_world_map_pos);
    // 0x8173 - int get_world_map_x_pos()
    interpreterRegisterOpcode(0x8173, op_get_world_map_x_pos);
    // 0x8174 - int get_world_map_y_pos()
    interpreterRegisterOpcode(0x8174, op_get_world_map_y_pos);

    // 0x8175 - void set_dm_model(string name)
    interpreterRegisterOpcode(0x8175, op_set_dm_model);
    // 0x8176 - void set_df_model(string name)
    interpreterRegisterOpcode(0x8176, op_set_df_model);
    // 0x8177 - void set_movie_path(string filename, int movieid)
    interpreterRegisterOpcode(0x8177, op_set_movie_path);

    // 0x8178 - void set_perk_image(Perk perk, int value)
    interpreterRegisterOpcode(0x8178, op_set_perk_image);
    // 0x8179 - void set_perk_ranks(Perk perk, int value)
    interpreterRegisterOpcode(0x8179, op_set_perk_ranks);
    // 0x817a - void set_perk_level(Perk perk, int value)
    interpreterRegisterOpcode(0x817A, op_set_perk_level);
    // 0x817b - void set_perk_stat(Perk perk, int value)
    interpreterRegisterOpcode(0x817B, op_set_perk_stat);
    // 0x817c - void set_perk_stat_mag(Perk perk, int value)
    interpreterRegisterOpcode(0x817C, op_set_perk_stat_mag);
    // 0x817d - void set_perk_skill1(Perk perk, int value)
    interpreterRegisterOpcode(0x817D, op_set_perk_skill1);
    // 0x817e - void set_perk_skill1_mag(Perk perk, int value)
    interpreterRegisterOpcode(0x817E, op_set_perk_skill1_mag);
    // 0x817f - void set_perk_type(Perk perk, int value)
    interpreterRegisterOpcode(0x817F, op_set_perk_type);
    // 0x8180 - void set_perk_skill2(Perk perk, int value)
    interpreterRegisterOpcode(0x8180, op_set_perk_skill2);
    // 0x8181 - void set_perk_skill2_mag(Perk perk, int value)
    interpreterRegisterOpcode(0x8181, op_set_perk_skill2_mag);
    // 0x8182 - void set_perk_str(Perk perk, int value)
    interpreterRegisterOpcode(0x8182, op_set_perk_str);
    // 0x8183 - void set_perk_per(Perk perk, int value)
    interpreterRegisterOpcode(0x8183, op_set_perk_per);
    // 0x8184 - void set_perk_end(Perk perk, int value)
    interpreterRegisterOpcode(0x8184, op_set_perk_end);
    // 0x8185 - void set_perk_chr(Perk perk, int value)
    interpreterRegisterOpcode(0x8185, op_set_perk_chr);
    // 0x8186 - void set_perk_int(Perk perk, int value)
    interpreterRegisterOpcode(0x8186, op_set_perk_int);
    // 0x8187 - void set_perk_agl(Perk perk, int value)
    interpreterRegisterOpcode(0x8187, op_set_perk_agl);
    // 0x8188 - void set_perk_lck(Perk perk, int value)
    interpreterRegisterOpcode(0x8188, op_set_perk_lck);
    // 0x8189 - void set_perk_name(Perk perk, string value)
    interpreterRegisterOpcode(0x8189, op_set_perk_name);
    // 0x818a - void set_perk_desc(Perk perk, string value)
    interpreterRegisterOpcode(0x818A, op_set_perk_desc);
    // 0x8247 - void set_perk_freq(int value)
    interpreterRegisterOpcode(0x8247, op_set_perk_freq);

    // 0x818b - void set_pipboy_available(int available)
    interpreterRegisterOpcode(0x818B, op_set_pipboy_available);

    // 0x818c - int get_kill_counter(int critterType)
    interpreterRegisterOpcode(0x818C, op_get_kill_counter);
    // 0x818d - void mod_kill_counter(int critterType, int amount)
    interpreterRegisterOpcode(0x818D, op_mod_kill_counter);

    // 0x818e - int get_perk_owed()
    interpreterRegisterOpcode(0x818E, op_get_perk_owed);
    // 0x818f - void set_perk_owed(int value)
    interpreterRegisterOpcode(0x818F, op_set_perk_owed);
    // 0x8190 - int get_perk_available(Perk perk)
    interpreterRegisterOpcode(0x8190, op_get_perk_available);

    // 0x8191 - int get_critter_current_ap(object critter)
    interpreterRegisterOpcode(0x8191, op_get_critter_current_ap);
    // 0x8192 - void set_critter_current_ap(object critter, int ap)
    interpreterRegisterOpcode(0x8192, op_set_critter_current_ap);

    // 0x8193 - int  active_hand()
    interpreterRegisterOpcode(0x8193, op_active_hand);
    // 0x8194 - void toggle_active_hand()
    interpreterRegisterOpcode(0x8194, op_toggle_active_hand);

    // 0x8195 - void set_weapon_knockback(object weapon, int type, int/float value)
    interpreterRegisterOpcode(0x8195, op_set_weapon_knockback);
    // 0x8196 - void set_target_knockback(object critter, int type, int/float value)
    interpreterRegisterOpcode(0x8196, op_set_target_knockback);
    // 0x8197 - void set_attacker_knockback(object critter, int type, int/float value)
    interpreterRegisterOpcode(0x8197, op_set_attacker_knockback);
    // 0x8198 - void remove_weapon_knockback(object weapon)
    interpreterRegisterOpcode(0x8198, op_remove_weapon_knockback);
    // 0x8199 - void remove_target_knockback(object critter)
    interpreterRegisterOpcode(0x8199, op_remove_target_knockback);
    // 0x819a - void remove_attacker_knockback(object critter)
    interpreterRegisterOpcode(0x819A, op_remove_attacker_knockback);

    // 0x819d - void  set_sfall_global(string/int varname, int/float value)
    interpreterRegisterOpcode(0x819D, op_set_sfall_global);
    // 0x819e - int   get_sfall_global_int(string/int varname)
    interpreterRegisterOpcode(0x819E, op_get_sfall_global_int);
    // 0x819f - float get_sfall_global_float(string/int varname)
    interpreterRegisterOpcode(0x819F, op_get_sfall_global_float);
    // 0x822d - int   create_array(int element_count, int flags)
    interpreterRegisterOpcode(0x822D, op_create_array);
    // 0x822e - void  set_array(int array, any element, any value)
    interpreterRegisterOpcode(0x822E, op_set_array);
    // 0x822f - any   get_array(int array, any element)
    interpreterRegisterOpcode(0x822F, op_get_array);
    // 0x8230 - void  free_array(int array)
    interpreterRegisterOpcode(0x8230, op_free_array);
    // 0x8231 - int   len_array(int array)
    interpreterRegisterOpcode(0x8231, op_len_array);
    // 0x8232 - void  resize_array(int array, int new_element_count)
    interpreterRegisterOpcode(0x8232, op_resize_array);
    // 0x8233 - int   temp_array(int element_count, int flags)
    interpreterRegisterOpcode(0x8233, op_temp_array);
    // 0x8234 - void  fix_array(int array)
    interpreterRegisterOpcode(0x8234, op_fix_array);
    // 0x8239 - int   scan_array(int array, int/float var)
    interpreterRegisterOpcode(0x8239, op_scan_array);
    // 0x8254 - void  save_array(any key, int array)
    interpreterRegisterOpcode(0x8254, op_save_array);
    // 0x8255 - int   load_array(any key)
    interpreterRegisterOpcode(0x8255, op_load_array);
    // 0x8256 - int   array_key(int array, int index)
    interpreterRegisterOpcode(0x8256, op_get_array_key);
    // 0x8257 - int   arrayexpr(any key, any value)
    interpreterRegisterOpcode(0x8257, op_arrayexpr);

    // 0x81a0 - void set_pickpocket_max(int percentage)
    interpreterRegisterOpcode(0x81A0, op_set_pickpocket_max);
    // 0x81a1 - void set_hit_chance_max(int percentage)
    interpreterRegisterOpcode(0x81A1, op_set_hit_chance_max);
    // 0x81a2 - void set_skill_max(int value)
    interpreterRegisterOpcode(0x81A2, op_set_skill_max);
    // 0x81aa - void set_xp_mod(int percentage)
    interpreterRegisterOpcode(0x81AA, op_set_xp_mod);
    // 0x81ab - void set_perk_level_mod(int levels)
    interpreterRegisterOpcode(0x81AB, op_set_perk_level_mod);

    // 0x81c5 - void set_critter_hit_chance_mod(object, int max, int mod)
    interpreterRegisterOpcode(0x81C5, op_set_critter_hit_chance_mod);
    // 0x81c6 - void set_base_hit_chance_mod(int max, int mod)
    interpreterRegisterOpcode(0x81C6, op_set_base_hit_chance_mod);
    // 0x81c7 - void set_critter_skill_mod(object, int max)
    interpreterRegisterOpcode(0x81C7, op_set_critter_skill_mod);
    // 0x81c8 - void set_base_skill_mod(int max)
    // 0x81c9 - void set_critter_pickpocket_mod(object, int max, int mod)
    interpreterRegisterOpcode(0x81C9, op_set_critter_pickpocket_mod);
    // 0x81ca - void set_base_pickpocket_mod(int max, int mod)
    interpreterRegisterOpcode(0x81CA, op_set_base_pickpocket_mod);

    // 0x81a3 - int eax_available()
    // NOTE: Deprecated in sfall (EAX is not supported); always returns 0.
    interpreterRegisterOpcode(0x81A3, op_eax_available);

    // note: this is deprecated; do not implement
    // 0x81a4 - void set_eax_environment(int environment)

    // 0x81a5 - void inc_npc_level(int pid/string name)
    interpreterRegisterOpcode(0x81A5, op_inc_npc_level);
    // 0x8241 - int  get_npc_level(int pid/string name)
    interpreterRegisterOpcode(0x8241, op_get_npc_level);

    // 0x81a6 - int get_viewport_x()
    interpreterRegisterOpcode(0x81A6, op_get_viewport_x);
    // 0x81a7 - int get_viewport_y()
    interpreterRegisterOpcode(0x81A7, op_get_viewport_y);
    // 0x81a8 - void set_viewport_x(int view_x)
    interpreterRegisterOpcode(0x81A8, op_set_viewport_x);
    // 0x81a9 - void set_viewport_y(int view_y)
    interpreterRegisterOpcode(0x81A9, op_set_viewport_y);

    // 0x81ac - int   get_ini_setting(string setting)
    interpreterRegisterOpcode(0x81AC, op_get_ini_setting);
    // 0x81eb - string get_ini_string(string setting)
    interpreterRegisterOpcode(0x81EB, op_get_ini_string);

    // 0x81af - int get_game_mode()
    interpreterRegisterOpcode(0x81AF, op_get_game_mode);

    // 0x81b3 - int get_uptime()
    interpreterRegisterOpcode(0x81B3, op_get_uptime);

    // 0x81b6 - void set_car_current_town(int town)
    interpreterRegisterOpcode(0x81B6, op_set_car_current_town);

    // 0x81bb - void set_fake_perk(string name, int level, int image, string desc)
    interpreterRegisterOpcode(0x81BB, op_set_fake_perk);
    // 0x81bc - void set_fake_trait(string name, int active, int image, string desc)
    interpreterRegisterOpcode(0x81BC, op_set_fake_trait);
    // 0x81bd - void set_selectable_perk(string name, int active, int image, string desc)
    interpreterRegisterOpcode(0x81BD, op_set_selectable_perk);
    // 0x81be - void set_perkbox_title(string title)
    interpreterRegisterOpcode(0x81BE, op_set_perkbox_title);
    // 0x81bf - void hide_real_perks()
    interpreterRegisterOpcode(0x81BF, op_hide_real_perks);
    // 0x81c0 - void show_real_perks()
    interpreterRegisterOpcode(0x81C0, op_show_real_perks);
    // 0x81c1 - int has_fake_perk(string name/int extraPerkID)
    interpreterRegisterOpcode(0x81C1, op_has_fake_perk);
    // 0x81c2 - int has_fake_trait(string name)
    interpreterRegisterOpcode(0x81C2, op_has_fake_trait);
    // 0x81c3 - void perk_add_mode(int type)
    interpreterRegisterOpcode(0x81C3, op_perk_add_mode);
    // 0x81c4 - void clear_selectable_perks()
    interpreterRegisterOpcode(0x81C4, op_clear_selectable_perks);
    // 0x8225 - void remove_trait(Trait trait)
    interpreterRegisterOpcode(0x8225, op_remove_trait);

    // 0x81cb - void set_pyromaniac_mod(int bonus)
    interpreterRegisterOpcode(0x81CB, op_set_pyromaniac_mod);
    // 0x81cc - void apply_heaveho_fix()
    interpreterRegisterOpcode(0x81CC, op_apply_heaveho_fix);
    // 0x81cd - void set_swiftlearner_mod(int bonus)
    interpreterRegisterOpcode(0x81CD, op_set_swiftlearner_mod);
    // 0x81ce - void set_hp_per_level_mod(int mod)
    interpreterRegisterOpcode(0x81CE, op_set_hp_per_level_mod);

    // 0x81dc - void show_iface_tag(int tag)
    interpreterRegisterOpcode(0x81DC, op_show_iface_tag);
    // 0x81dd - void hide_iface_tag(int tag)
    interpreterRegisterOpcode(0x81DD, op_hide_iface_tag);
    // 0x81de - int  is_iface_tag_active(int tag)
    interpreterRegisterOpcode(0x81DE, op_is_iface_tag_active);

    // 0x81df - int  get_bodypart_hit_modifier(int bodypart)
    interpreterRegisterOpcode(0x81DF, op_get_bodypart_hit_modifier);
    // 0x81e0 - void set_bodypart_hit_modifier(int bodypart, int value)
    interpreterRegisterOpcode(0x81E0, op_set_bodypart_hit_modifier);

    // 0x81e1 - void set_critical_table(int crittertype, int bodypart, int level, int valuetype, int value)
    interpreterRegisterOpcode(0x81E1, op_set_critical_table);
    // 0x81e2 - int  get_critical_table(int crittertype, int bodypart, int level, int valuetype)
    interpreterRegisterOpcode(0x81E2, op_get_critical_table);
    // 0x81e3 - void reset_critical_table(int crittertype, int bodypart, int level, int valuetype)
    interpreterRegisterOpcode(0x81E3, op_reset_critical_table);

    // 0x81e4 - int   get_sfall_arg()
    interpreterRegisterOpcode(0x81e4, op_get_sfall_arg);

    // 0x823c - array get_sfall_args()
    interpreterRegisterOpcode(0x823c, op_get_sfall_args);

    // 0x823d - void  set_sfall_arg(int argnum, int value)
    interpreterRegisterOpcode(0x823d, op_set_sfall_arg);

    // 0x81e5 - void  set_sfall_return(any value)
    interpreterRegisterOpcode(0x81e5, op_set_sfall_return);

    // 0x81ea - int   init_hook()
    interpreterRegisterOpcode(0x81EA, op_init_hook);

    // 0x81e6 - void set_unspent_ap_bonus(int multiplier)
    interpreterRegisterOpcode(0x81E6, op_set_unspent_ap_bonus);
    // 0x81e7 - int  get_unspent_ap_bonus()
    interpreterRegisterOpcode(0x81E7, op_get_unspent_ap_bonus);
    // 0x81e8 - void set_unspent_ap_perk_bonus(int multiplier)
    interpreterRegisterOpcode(0x81E8, op_set_unspent_ap_perk_bonus);
    // 0x81e9 - int  get_unspent_ap_perk_bonus()
    interpreterRegisterOpcode(0x81E9, op_get_unspent_ap_perk_bonus);

    // 0x81ec - float sqrt(float)
    interpreterRegisterOpcode(0x81EC, op_sqrt);
    // 0x81ed - int/float abs(int/float)
    interpreterRegisterOpcode(0x81ED, op_abs);
    // 0x81ee - float sin(float)
    interpreterRegisterOpcode(0x81EE, op_sin);
    // 0x81ef - float cos(float)
    interpreterRegisterOpcode(0x81EF, op_cos);
    // 0x81f0 - float tan(float)
    interpreterRegisterOpcode(0x81F0, op_tan);
    // 0x81f1 - float arctan(float x, float y)
    interpreterRegisterOpcode(0x81F1, op_arctan);
    // 0x8263 - ^ operator (exponentiation)
    interpreterRegisterOpcode(0x8263, op_power);
    // 0x8264 - float log(float)
    interpreterRegisterOpcode(0x8264, op_log);
    // 0x8265 - float exponent(float)
    interpreterRegisterOpcode(0x8265, op_exponent);
    // 0x8266 - int ceil(float)
    interpreterRegisterOpcode(0x8266, op_ceil);
    // 0x8267 - int round(float)
    interpreterRegisterOpcode(0x8267, op_round);
    // 0x827f - div operator (unsigned integer division)
    interpreterRegisterOpcode(0x827F, op_div);

    // 0x81f2 - void set_palette(string path)
    interpreterRegisterOpcode(0x81F2, op_set_palette);

    // 0x81f3 - void remove_script(object)
    interpreterRegisterOpcode(0x81F3, op_remove_script);
    // 0x81f4 - void set_script(object, int scriptid)
    interpreterRegisterOpcode(0x81F4, op_set_script);
    // 0x81f5 - int get_script(object)
    interpreterRegisterOpcode(0x81F5, op_get_script);

    // 0x81f6 - int nb_create_char() // deprecated; do not implement

    // 0x81f7 - int   fs_create(string path, int size)
    interpreterRegisterOpcode(0x81f7, op_fs_create);
    // 0x81f8 - int   fs_copy(string path, string source)
    interpreterRegisterOpcode(0x81f8, op_fs_copy);
    // 0x81f9 - int   fs_find(string path)
    interpreterRegisterOpcode(0x81f9, op_fs_find);
    // 0x81fa - void  fs_write_byte(int id, int data)
    interpreterRegisterOpcode(0x81fa, op_fs_write_byte);
    // 0x81fb - void  fs_write_short(int id, int data)
    interpreterRegisterOpcode(0x81fb, op_fs_write_short);
    // 0x81fc - void  fs_write_int(int id, int data)
    interpreterRegisterOpcode(0x81fc, op_fs_write_int);
    // 0x81fd - void  fs_write_float(int id, int data)
    interpreterRegisterOpcode(0x81fd, op_fs_write_float);
    // 0x81fe - void  fs_write_string(int id, string data)
    interpreterRegisterOpcode(0x81fe, op_fs_write_string);
    // 0x8208 - void  fs_write_bstring(int id, string data)
    interpreterRegisterOpcode(0x8208, op_fs_write_bstring);
    // 0x8209 - int   fs_read_byte(int id)
    interpreterRegisterOpcode(0x8209, op_fs_read_byte);
    // 0x820a - int   fs_read_short(int id)
    interpreterRegisterOpcode(0x820a, op_fs_read_short);
    // 0x820b - int   fs_read_int(int id)
    interpreterRegisterOpcode(0x820b, op_fs_read_int);
    // 0x820c - float fs_read_float(int id)
    interpreterRegisterOpcode(0x820c, op_fs_read_float);
    // 0x81ff - void  fs_delete(int id)
    interpreterRegisterOpcode(0x81ff, op_fs_delete);
    // 0x8200 - int   fs_size(int id)
    interpreterRegisterOpcode(0x8200, op_fs_size);
    // 0x8201 - int   fs_pos(int id)
    interpreterRegisterOpcode(0x8201, op_fs_pos);
    // 0x8202 - void  fs_seek(int id, int pos)
    interpreterRegisterOpcode(0x8202, op_fs_seek);
    // 0x8203 - void  fs_resize(int id, int size)
    interpreterRegisterOpcode(0x8203, op_fs_resize);

    // 0x8204 - int  get_proto_data(int pid, int offset)
    interpreterRegisterOpcode(0x8204, op_get_proto_data);
    // 0x8205 - void set_proto_data(int pid, int offset, int value)
    interpreterRegisterOpcode(0x8205, op_set_proto_data);

    // 0x8206 - void set_self(object)
    interpreterRegisterOpcode(0x8206, op_set_self);
    // 0x8207 - void register_hook(int hook)
    interpreterRegisterOpcode(0x8207, op_register_hook);

    // 0x820d - int   list_begin(int type)
    interpreterRegisterOpcode(0x820D, op_list_begin);
    // 0x820e - int   list_next(int listid)
    interpreterRegisterOpcode(0x820E, op_list_next);
    // 0x820f - void  list_end(int listid)
    interpreterRegisterOpcode(0x820F, op_list_end);
    // 0x8236 - array list_as_array(int type)
    interpreterRegisterOpcode(0x8236, op_list_as_array);

    // 0x8210 - int sfall_ver_major()
    interpreterRegisterOpcode(0x8210, op_get_version_major);
    // 0x8211 - int sfall_ver_minor()
    interpreterRegisterOpcode(0x8211, op_get_version_minor);
    // 0x8212 - int sfall_ver_build()
    interpreterRegisterOpcode(0x8212, op_get_version_patch);

    // 0x8213 - void hero_select_win(int)
    interpreterRegisterOpcode(0x8213, op_hero_select_win);
    // 0x8214 - void set_hero_race(int style)
    interpreterRegisterOpcode(0x8214, op_set_hero_race);
    // 0x8215 - void set_hero_style(int style)
    interpreterRegisterOpcode(0x8215, op_set_hero_style);

    // 0x8216 - void set_critter_burst_disable(object critter, int disable)
    interpreterRegisterOpcode(0x8216, op_set_critter_burst_disable);

    // 0x8217 - int  get_weapon_ammo_pid(object weapon)
    interpreterRegisterOpcode(0x8217, op_get_weapon_ammo_pid);
    // 0x8218 - void set_weapon_ammo_pid(object weapon, int pid)
    interpreterRegisterOpcode(0x8218, op_set_weapon_ammo_pid);
    // 0x8219 - int  get_weapon_ammo_count(object weapon)
    interpreterRegisterOpcode(0x8219, op_get_weapon_ammo_count);
    // 0x821a - void set_weapon_ammo_count(object weapon, int count)
    interpreterRegisterOpcode(0x821A, op_set_weapon_ammo_count);

    // 0x8220 - int get_screen_width()
    interpreterRegisterOpcode(0x8220, op_get_screen_width);
    // 0x8221 - int get_screen_height()
    interpreterRegisterOpcode(0x8221, op_get_screen_height);

    // 0x8222 - void stop_game()
    interpreterRegisterOpcode(0x8222, op_stop_game);
    // 0x8223 - void resume_game()
    interpreterRegisterOpcode(0x8223, op_resume_game);
    // 0x8224 - void create_message_window(string message)
    interpreterRegisterOpcode(0x8224, op_create_message_window);

    // 0x8226 - int get_light_level()
    interpreterRegisterOpcode(0x8226, op_get_light_level);

    // 0x8227 - void refresh_pc_art()
    interpreterRegisterOpcode(0x8227, op_refresh_pc_art);

    // 0x8228 - int get_attack_type()
    interpreterRegisterOpcode(0x8228, op_get_attack_type);

    // 0x822b - int  play_sfall_sound(string file, int mode)
    interpreterRegisterOpcode(0x822B, op_play_sfall_sound);
    // 0x822c - void stop_sfall_sound(int soundID)
    interpreterRegisterOpcode(0x822C, op_stop_sfall_sound);

    // 0x8235 - array string_split(string string, string split)
    interpreterRegisterOpcode(0x8235, op_string_split);
    // 0x8237 - int   atoi(string string)
    interpreterRegisterOpcode(0x8237, op_parse_int);
    // 0x8238 - float atof(string string)
    interpreterRegisterOpcode(0x8238, op_atof);
    // 0x824e - string substr(string string, int start, int length)
    interpreterRegisterOpcode(0x824E, op_substr);
    // 0x824f - int   strlen(string string)
    interpreterRegisterOpcode(0x824F, op_get_string_length);
    // 0x8250 - string sprintf(string format, any value)
    interpreterRegisterOpcode(0x8250, op_sprintf);
    // 0x8251 - int   charcode(string string)
    interpreterRegisterOpcode(0x8251, op_charcode);
    // 0x8253 - int   typeof(any value)
    interpreterRegisterOpcode(0x8253, op_type_of);

    // 0x823a - int get_tile_fid(int tileData)
    interpreterRegisterOpcode(0x823A, op_get_tile_fid);

    // 0x823b - int modified_ini() // deprecated: do not implement

    // 0x823e - void force_aimed_shots(int pid)
    interpreterRegisterOpcode(0x823E, op_force_aimed_shots);

    // 0x823f - void disable_aimed_shots(int pid)
    interpreterRegisterOpcode(0x823F, op_disable_aimed_shots);

    // 0x8240 - void mark_movie_played(int id)
    interpreterRegisterOpcode(0x8240, op_mark_movie_played);

    // 0x8248 - object get_last_attacker(object critter)
    interpreterRegisterOpcode(0x8248, op_get_last_attacker);
    // 0x8249 - object get_last_target(object critter)
    interpreterRegisterOpcode(0x8249, op_get_last_target);
    // 0x824a - void block_combat(int enable)
    interpreterRegisterOpcode(0x824A, op_block_combat);

    // 0x824b - int tile_under_cursor()
    interpreterRegisterOpcode(0x824B, op_tile_under_cursor);
    // 0x824c - int gdialog_get_barter_mod()
    interpreterRegisterOpcode(0x824C, op_gdialog_get_barter_mod);
    // 0x824d - void set_inven_ap_cost(int cost)
    interpreterRegisterOpcode(0x824D, op_set_inven_ap_cost);

    // 0x825a - void reg_anim_destroy(object object)
    interpreterRegisterOpcode(0x825A, op_reg_anim_destroy);
    // 0x825b - void reg_anim_animate_and_hide(object object, int animID, int delay)
    interpreterRegisterOpcode(0x825B, op_reg_anim_animate_and_hide);
    // 0x825c - void reg_anim_combat_check(int enable)
    interpreterRegisterOpcode(0x825C, op_reg_anim_combat_check);
    // 0x825d - void reg_anim_light(object object, int radius, int delay)
    interpreterRegisterOpcode(0x825D, op_reg_anim_light);
    // 0x825e - void reg_anim_change_fid(object object, int FID, int delay)
    interpreterRegisterOpcode(0x825E, op_reg_anim_change_fid);
    // 0x825f - void reg_anim_take_out(object object, int holdFrameID, int delay)
    interpreterRegisterOpcode(0x825F, op_reg_anim_take_out);
    // 0x8260 - void reg_anim_turn_towards(object object, int tile/targetObj, int delay)
    interpreterRegisterOpcode(0x8260, op_reg_anim_turn_towards);

    // 0x8261 - int metarule2_explosions(object object)
    interpreterRegisterOpcode(0x8261, op_explosions_metarule);

    // 0x8262 - void register_hook_proc(int hook, procedure proc)
    interpreterRegisterOpcode(0x8262, op_register_hook_proc);

    // 0x826b - string message_str_game(int fileId, int messageId)
    interpreterRegisterOpcode(0x826B, op_get_message);
    // 0x826c - int sneak_success()
    interpreterRegisterOpcode(0x826C, op_sneak_success);
    // 0x826d - int tile_light(int elevation, int tileNum)
    interpreterRegisterOpcode(0x826D, op_tile_light);
    // 0x826e - object obj_blocking_line(object objFrom, int tileTo, int blockingType)
    interpreterRegisterOpcode(0x826E, op_make_straight_path);
    // 0x826f - object obj_blocking_tile(int tileNum, int elevation, int blockingType)
    interpreterRegisterOpcode(0x826F, op_obj_blocking_at);
    // 0x8270 - array tile_get_objs(int tileNum, int elevation)
    interpreterRegisterOpcode(0x8270, op_tile_get_objects);
    // 0x8271 - array party_member_list(int includeHidden)
    interpreterRegisterOpcode(0x8271, op_party_member_list);
    // 0x8272 - array path_find_to(object objFrom, int tileTo, int blockingType)
    interpreterRegisterOpcode(0x8272, op_make_path);
    // 0x8273 - object create_spatial(int scriptID, int tile, int elevation, int radius)
    interpreterRegisterOpcode(0x8273, op_create_spatial);
    // 0x8274 - int art_exists(int artFID)
    interpreterRegisterOpcode(0x8274, op_art_exists);
    // 0x8275 - int obj_is_carrying_obj(object invenObj, object itemObj)
    interpreterRegisterOpcode(0x8275, op_obj_is_carrying_obj);

    // 0x8276 - any sfall_func0(string funcName)
    interpreterRegisterOpcode(0x8276, op_sfall_func0);
    // 0x8277 - any sfall_func1(string funcName, arg1)
    interpreterRegisterOpcode(0x8277, op_sfall_func1);
    // 0x8278 - any sfall_func2(string funcName, arg1, arg2)
    interpreterRegisterOpcode(0x8278, op_sfall_func2);
    // 0x8279 - any sfall_func3(string funcName, arg1, arg2, arg3)
    interpreterRegisterOpcode(0x8279, op_sfall_func3);
    // 0x827a - any sfall_func4(string funcName, arg1, arg2, arg3, arg4)
    interpreterRegisterOpcode(0x827A, op_sfall_func4);
    // 0x827b - any sfall_func5(string funcName, arg1, arg2, arg3, arg4, arg5)
    interpreterRegisterOpcode(0x827B, op_sfall_func5);
    // 0x827c - any sfall_func6(string funcName, arg1, arg2, arg3, arg4, arg5, arg6)
    interpreterRegisterOpcode(0x827C, op_sfall_func6);
    // 0x8280 - any sfall_func7(string funcName, arg1, arg2, arg3, arg4, arg5, arg6, arg7)
    interpreterRegisterOpcode(0x8280, op_sfall_func7);
    // 0x8281 - any sfall_func8(string funcName, arg1, arg2, arg3, arg4, arg5, arg6, arg7, arg8)
    interpreterRegisterOpcode(0x8281, op_sfall_func8);

    // 0x827d - void register_hook_proc_spec(int hook, procedure proc)
    interpreterRegisterOpcode(0x827d, op_register_hook_proc_spec);
    // 0x827e - void reg_anim_callback(procedure proc)
    interpreterRegisterOpcode(0x827e, op_reg_anim_callback);
}

void sfallOpcodesExit()
{
}

} // namespace fallout
