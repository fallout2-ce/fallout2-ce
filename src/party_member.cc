#include "party_member.h"
#ifdef FALLOUT_VALIDATE_SAVES
#include "save_validator.h"
#include <algorithm>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

#include "animation.h"
#include "color.h"
#include "combat.h"
#include "combat_ai.h"
#include "combat_ai_defs.h"
#include "config.h"
#include "critter.h"
#include "debug.h"
#include "display_monitor.h"
#include "game.h"
#include "game_dialog.h"
#include "inventory.h"
#include "item.h"
#include "loadsave.h"
#include "map.h"
#include "memory.h"
#include "message.h"
#include "object.h"
#include "perk.h"
#include "platform_compat.h"
#include "proto.h"
#include "proto_instance.h"
#include "queue.h"
#include "random.h"
#include "scripts.h"
#include "skill.h"
#include "stat.h"
#include "string_parsers.h"
#include "text_object.h"
#include "tile.h"
#include "window_manager.h"
#include "worldmap.h"

namespace fallout {

// SFALL: Increase the maximum party member level from vanilla's 5 to 10.
#define PARTY_MEMBER_MAX_LEVEL 10

typedef struct PartyMemberDescription {
    bool areaAttackMode[AREA_ATTACK_MODE_COUNT];
    bool runAwayMode[RUN_AWAY_MODE_COUNT];
    bool bestWeapon[BEST_WEAPON_COUNT];
    bool distanceMode[DISTANCE_COUNT];
    bool attackWho[ATTACK_WHO_COUNT];
    bool chemUse[CHEM_USE_COUNT];
    bool disposition[DISPOSITION_COUNT];
    int level_minimum;
    int level_up_every;
    int level_pids_num;
    int level_pids[PARTY_MEMBER_MAX_LEVEL];
} PartyMemberDescription;

typedef struct PartyMemberLevelUpInfo {
    int level; // party member level
    int numLevelUps; // number of PC level ups with this member in party
    int isEarly; // last level up was "early" due to successful roll
} STRU_519DBC;

typedef struct PartyMemberListItem {
    Object* object;
    Script* script;
    int* vars;
    struct PartyMemberListItem* next;
} PartyMemberListItem;

static int partyMemberGetDescription(Object* object, PartyMemberDescription** partyMemberDescriptionPtr);
static void partyMemberDescriptionInit(PartyMemberDescription* partyMemberDescription);
static int _partyMemberPrepLoadInstance(PartyMemberListItem* a1);
static int _partyMemberRecoverLoadInstance(PartyMemberListItem* a1);
static int _partyMemberNewObjID();
static int _partyMemberNewObjIDRecurseFind(Object* object, int objectId);
static int _partyMemberPrepItemSave(Object* object);
static int _partyMemberItemSave(Object* object);
static int _partyMemberItemRecover(PartyMemberListItem* a1);
static int _partyMemberClearItemList();
static int partyFixMultipleMembers();
static int _partyMemberCopyLevelInfo(Object* object, const ProtoId& stagedProtoId);

// 0x519D9C partyMemberMaxCount
int gPartyMemberDescriptionsLength = 0;

// 0x519DA0 partyMemberPidList
std::vector<ProtoId> gPartyMemberProtoIds;

static PartyMemberListItem* _itemSaveListHead = nullptr;

// List of party members, it's length is [gPartyMemberDescriptionsLength] + 20.
//
// 0x519DA8 partyMemberList
std::vector<PartyMemberListItem> gPartyMembers;

// Number of critters added to party.
//
// 0x519DAC partyMemberCount
static int gPartyMembersLength = 0;

// 0x519DB0 partyMemberItemCount
static int _partyMemberItemCount = 20000;

// 0x519DB4 partyStatePrepped
static int _partyStatePrepped = 0;

// 0x519DB8 partyMemberAIOptions
static std::vector<PartyMemberDescription> gPartyMemberDescriptions;

// 0x519DBC partyMemberLevelUpInfoList
static std::vector<PartyMemberLevelUpInfo> _partyMemberLevelUpInfoList;

// 0x519DC0 curID
static int _curID = 20000;

static bool npcEngineLevelUp = true;

// CE: extracted from partyMembersInit()
int partyMembersParseConfig(Config* config, bool reindex)
{
    if (config == nullptr) return -1;

    char section[50];
    int loopSafetyCounter = 0;

    int searchIdx = reindex ? 0 : static_cast<int>(gPartyMemberDescriptions.size());

    while (loopSafetyCounter < 1000) {
        snprintf(section, sizeof(section), "Party Member %d", searchIdx);

        int partyMemberPid;
        if (!configGetInt(config, section, "party_member_pid", &partyMemberPid)) {
            break;
        }

        gPartyMemberProtoIds.push_back(ProtoId(partyMemberPid));

        PartyMemberDescription desc;
        partyMemberDescriptionInit(&desc);

        char* string;

        if (configGetString(config, section, "area_attack_mode", &string)) {
            while (*string != '\0') {
                int areaAttackMode;
                if (strParseStrFromList(&string, &areaAttackMode, gAreaAttackModeKeys, AREA_ATTACK_MODE_COUNT) == 0) {
                    desc.areaAttackMode[areaAttackMode] = true;
                }
            }
        }

        if (configGetString(config, section, "attack_who", &string)) {
            while (*string != '\0') {
                int attackWho;
                if (strParseStrFromList(&string, &attackWho, gAttackWhoKeys, ATTACK_WHO_COUNT) == 0) {
                    desc.attackWho[attackWho] = true;
                }
            }
        }

        if (configGetString(config, section, "best_weapon", &string)) {
            while (*string != '\0') {
                int bestWeapon;
                if (strParseStrFromList(&string, &bestWeapon, gBestWeaponKeys, BEST_WEAPON_COUNT) == 0) {
                    desc.bestWeapon[bestWeapon] = true;
                }
            }
        }

        if (configGetString(config, section, "chem_use", &string)) {
            while (*string != '\0') {
                int chemUse;
                if (strParseStrFromList(&string, &chemUse, gChemUseKeys, CHEM_USE_COUNT) == 0) {
                    desc.chemUse[chemUse] = true;
                }
            }
        }

        if (configGetString(config, section, "distance", &string)) {
            while (*string != '\0') {
                int distanceMode;
                if (strParseStrFromList(&string, &distanceMode, gDistanceModeKeys, DISTANCE_COUNT) == 0) {
                    desc.distanceMode[distanceMode] = true;
                }
            }
        }

        if (configGetString(config, section, "run_away_mode", &string)) {
            while (*string != '\0') {
                int runAwayMode;
                if (strParseStrFromList(&string, &runAwayMode, gRunAwayModeKeys, RUN_AWAY_MODE_COUNT) == 0) {
                    desc.runAwayMode[runAwayMode] = true;
                }
            }
        }

        if (configGetString(config, section, "disposition", &string)) {
            while (*string != '\0') {
                int disposition;
                if (strParseStrFromList(&string, &disposition, gDispositionKeys, DISPOSITION_COUNT) == 0) {
                    desc.disposition[disposition] = true;
                }
            }
        }

        int levelUpEvery;
        if (configGetInt(config, section, "level_up_every", &levelUpEvery)) {
            desc.level_up_every = levelUpEvery;

            int levelMinimum;
            if (configGetInt(config, section, "level_minimum", &levelMinimum)) {
                desc.level_minimum = levelMinimum;
            }

            if (configGetString(config, section, "level_pids", &string)) {
                while (*string != '\0' && desc.level_pids_num < PARTY_MEMBER_MAX_LEVEL) {
                    int levelPid;
                    strParseInt(&string, &levelPid);
                    desc.level_pids[desc.level_pids_num] = levelPid;
                    desc.level_pids_num++;
                }
            }
        }

        gPartyMemberDescriptions.push_back(desc);

        PartyMemberLevelUpInfo levelUpInfo {};
        _partyMemberLevelUpInfoList.push_back(levelUpInfo);

        searchIdx++;
        loopSafetyCounter++;
    }

    gPartyMembers.resize(gPartyMemberDescriptions.size() + 20);
    gPartyMemberDescriptionsLength = static_cast<int>(gPartyMemberDescriptions.size());

    return 0;
}

// partyMember_init
// 0x493BC0 partyMember_init
int partyMembersInit()
{
    gPartyMemberDescriptionsLength = 0;

    ScopedConfig config("data\\party.txt", true);
    if (!config) {
        return -1;
    }

    if (partyMembersParseConfig(config.get(), false) == -1) {
        return -1;
    }

    return 0;
}

// 0x4940E4 partyMember_reset
void partyMembersReset()
{
    npcEngineLevelUp = true;

    for (int index = 0; index < gPartyMemberDescriptionsLength; index++) {
        _partyMemberLevelUpInfoList[index].level = 0;
        _partyMemberLevelUpInfoList[index].numLevelUps = 0;
        _partyMemberLevelUpInfoList[index].isEarly = 0;
    }
}

// 0x494134 partyMember_exit
void partyMembersExit()
{
    gPartyMemberDescriptionsLength = 0;

    gPartyMemberProtoIds.clear();
    gPartyMembers.clear();
    gPartyMemberDescriptions.clear();
    _partyMemberLevelUpInfoList.clear();
}

// 0x4941F0 partyMemberGetAIOptions
static int partyMemberGetDescription(Object* object, PartyMemberDescription** partyMemberDescriptionPtr)
{
    for (int index = 1; index < gPartyMemberDescriptionsLength; index++) {
        if (gPartyMemberProtoIds[index] == ProtoId(object)) {
            *partyMemberDescriptionPtr = &(gPartyMemberDescriptions[index]);
            return 0;
        }
    }

    return -1;
}

static constexpr int firstPartyMemberId = 18000;

static int partyMemberObjectId(const ProtoId& protoId)
{
    return (protoId.pid() & ProtoId::kMaxProtoId) + firstPartyMemberId;
}

bool partyMemberUsesSharedStats(Object* object)
{
    const ProtoId protoId(object);
    PartyMemberDescription* description;
    return protoId == CritterProtoTypeId::Dude
        || (object != nullptr && object->id == partyMemberObjectId(protoId) && partyMemberGetDescription(object, &description) == 0);
}

// 0x49425C partyMemberAISlotInit
static void partyMemberDescriptionInit(PartyMemberDescription* partyMemberDescription)
{
    for (int index = AREA_ATTACK_MODE_FIRST; index < AREA_ATTACK_MODE_COUNT; index++) {
        partyMemberDescription->areaAttackMode[index] = 0;
    }

    for (int index = RUN_AWAY_MODE_FIRST; index < RUN_AWAY_MODE_COUNT; index++) {
        partyMemberDescription->runAwayMode[index] = 0;
    }

    for (int index = BEST_WEAPON_FIRST; index < BEST_WEAPON_COUNT; index++) {
        partyMemberDescription->bestWeapon[index] = 0;
    }

    for (int index = DISTANCE_FIRST; index < DISTANCE_COUNT; index++) {
        partyMemberDescription->distanceMode[index] = 0;
    }

    for (int index = ATTACK_WHO_FIRST; index < ATTACK_WHO_COUNT; index++) {
        partyMemberDescription->attackWho[index] = 0;
    }

    for (int index = CHEM_USE_FIRST; index < CHEM_USE_COUNT; index++) {
        partyMemberDescription->chemUse[index] = 0;
    }

    for (int index = DISPOSITION_FIRST; index < DISPOSITION_COUNT; index++) {
        partyMemberDescription->disposition[index] = 0;
    }

    partyMemberDescription->level_minimum = 0;
    partyMemberDescription->level_up_every = 0;
    partyMemberDescription->level_pids_num = 0;

    partyMemberDescription->level_pids[0] = -1;

    for (int index = 0; index < gPartyMemberDescriptionsLength; index++) {
        _partyMemberLevelUpInfoList[index].level = 0;
        _partyMemberLevelUpInfoList[index].numLevelUps = 0;
        _partyMemberLevelUpInfoList[index].isEarly = 0;
    }
}

// partyMemberAdd
// 0x494378 partyMemberAdd
int partyMemberAdd(Object* object)
{
    if (gPartyMembersLength >= gPartyMemberDescriptionsLength + 20) {
        return -1;
    }

    for (int index = 0; index < gPartyMembersLength; index++) {
        PartyMemberListItem* partyMember = &(gPartyMembers[index]);
        if (partyMember->object == object || partyMember->object->pid == object->pid) {
            return 0;
        }
    }

    if (_partyStatePrepped) {
        debugPrint("\npartyMemberAdd DENIED: %s\n", critterGetName(object));
        return -1;
    }

    PartyMemberListItem* partyMember = &(gPartyMembers[gPartyMembersLength]);
    partyMember->object = object;
    partyMember->script = nullptr;
    partyMember->vars = nullptr;

    int partyMemberId = partyMemberObjectId(ProtoId(object));
    const int previousId = object->id;
    const bool usedSharedStats = partyMemberUsesSharedStats(object);
    skillsUpdateCritterId(previousId, partyMemberId);
    object->id = partyMemberId;
    const bool useSharedStats = !usedSharedStats && partyMemberUsesSharedStats(object);
    if (useSharedStats) {
        critterTransferStatsToPartyPrototype(object, previousId);
    }
    object->flags |= (OBJECT_NO_REMOVE | OBJECT_NO_SAVE);

    gPartyMembersLength++;

    Script* script;
    if (scriptGetScript(object->sid, &script) != -1) {
        script->flags |= (SCRIPT_FLAG_NO_SAVE | SCRIPT_FLAG_NO_REMOVE);
        script->ownerId = object->id;

        object->sid = partyMemberId | (object->sid & 0xFF000000);
        script->sid = object->sid;
    }

    if (useSharedStats) {
        // Armor perks take effect once the companion is in the party.
        if (Object* armor = critterGetArmor(object)) {
            perkAddEffect(object, armorGetPerk(armor));
        }
    }

    critterSetTeam(object, 0);
    queueRemoveEventsByType(object, EVENT_TYPE_SCRIPT);

    if (_gdialogActive()) {
        if (object == gGameDialogSpeaker) {
            _gdialogUpdatePartyStatus();
        }
    }

    return 0;
}

// partyMemberRemove
// 0x4944DC partyMemberRemove
int partyMemberRemove(Object* object)
{
    if (gPartyMembersLength == 0) {
        return -1;
    }

    if (object == nullptr) {
        return -1;
    }

    int index;
    for (index = 1; index < gPartyMembersLength; index++) {
        PartyMemberListItem* partyMember = &(gPartyMembers[index]);
        if (partyMember->object == object) {
            break;
        }
    }

    if (index == gPartyMembersLength) {
        return -1;
    }

    if (_partyStatePrepped) {
        debugPrint("\npartyMemberRemove DENIED: %s\n", critterGetName(object));
        return -1;
    }

    if (index < gPartyMembersLength - 1) {
        gPartyMembers[index].object = gPartyMembers[gPartyMembersLength - 1].object;
    }

    object->flags &= ~(OBJECT_NO_REMOVE | OBJECT_NO_SAVE);

    gPartyMembersLength--;

    Script* script;
    if (scriptGetScript(object->sid, &script) != -1) {
        script->flags &= ~(SCRIPT_FLAG_NO_SAVE | SCRIPT_FLAG_NO_REMOVE);
    }

    queueRemoveEventsByType(object, EVENT_TYPE_SCRIPT);

    if (_gdialogActive()) {
        if (object == gGameDialogSpeaker) {
            _gdialogUpdatePartyStatus();
        }
    }

    return 0;
}

// 0x49460C partyMemberPrepSave
int _partyMemberPrepSave()
{
    _partyStatePrepped = 1;

    for (int index = 0; index < gPartyMembersLength; index++) {
        PartyMemberListItem* ptr = &(gPartyMembers[index]);

        if (index > 0) {
            ptr->object->flags &= ~(OBJECT_NO_REMOVE | OBJECT_NO_SAVE);
        }

        Script* script;
        if (scriptGetScript(ptr->object->sid, &script) != -1) {
            script->flags &= ~(SCRIPT_FLAG_NO_SAVE | SCRIPT_FLAG_NO_REMOVE);
        }
    }

    return 0;
}

// 0x49466C partyMemberUnPrepSave
int _partyMemberUnPrepSave()
{
    for (int index = 0; index < gPartyMembersLength; index++) {
        PartyMemberListItem* ptr = &(gPartyMembers[index]);

        if (index > 0) {
            ptr->object->flags |= (OBJECT_NO_REMOVE | OBJECT_NO_SAVE);
        }

        Script* script;
        if (scriptGetScript(ptr->object->sid, &script) != -1) {
            script->flags |= (SCRIPT_FLAG_NO_SAVE | SCRIPT_FLAG_NO_REMOVE);
        }
    }

    _partyStatePrepped = 0;

    return 0;
}

// 0x4946CC partyMemberSave
int partyMembersSave(File* stream)
{
    if (fileWriteInt32(stream, gPartyMembersLength) == -1) return -1;
    if (fileWriteInt32(stream, _partyMemberItemCount) == -1) return -1;

    for (int index = 1; index < gPartyMembersLength; index++) {
        PartyMemberListItem* partyMember = &(gPartyMembers[index]);
        if (fileWriteInt32(stream, partyMember->object->id) == -1) return -1;
    }

    for (int index = 1; index < gPartyMemberDescriptionsLength; index++) {
        PartyMemberLevelUpInfo* ptr = &(_partyMemberLevelUpInfoList[index]);
        if (fileWriteInt32(stream, ptr->level) == -1) return -1;
        if (fileWriteInt32(stream, ptr->numLevelUps) == -1) return -1;
        if (fileWriteInt32(stream, ptr->isEarly) == -1) return -1;
    }

    return 0;
}

// 0x4947AC partyMemberPrepLoad
int _partyMemberPrepLoad()
{
    if (_partyStatePrepped) {
        return -1;
    }

    _partyStatePrepped = 1;

    for (int index = 0; index < gPartyMembersLength; index++) {
        PartyMemberListItem* ptr_519DA8 = &(gPartyMembers[index]);
        if (_partyMemberPrepLoadInstance(ptr_519DA8) != 0) {
            return -1;
        }
    }

    return 0;
}

// partyMemberPrepLoadInstance
// 0x49480C partyMemberPrepLoadInstance
static int _partyMemberPrepLoadInstance(PartyMemberListItem* a1)
{
    Object* obj = a1->object;

    if (obj == nullptr) {
        debugPrint("\n  Error!: partyMemberPrepLoadInstance: No Critter Object!");
        a1->script = nullptr;
        a1->vars = nullptr;
        a1->next = nullptr;
        return 0;
    }

    if (ProtoId(obj).objectType() == OBJ_TYPE_CRITTER) {
        obj->data.critter.combat.whoHitMe = nullptr;
    }

    Script* script;
    if (scriptGetScript(obj->sid, &script) == -1) {
        debugPrint("\n  Error!: partyMemberPrepLoadInstance: Can't find script!");
        debugPrint("\n          partyMemberPrepLoadInstance: script was: (%s)", critterGetName(obj));
        a1->script = nullptr;
        a1->vars = nullptr;
        a1->next = nullptr;
        return 0;
    }

    a1->script = (Script*)internal_malloc(sizeof(*script));
    if (a1->script == nullptr) {
        showMessageBox("\n  Error!: partyMemberPrepLoad: Out of memory!");
        exit(1);
    }

    memcpy(a1->script, script, sizeof(*script));

    if (script->localVarsCount != 0 && script->localVarsOffset != -1) {
        a1->vars = (int*)internal_malloc(sizeof(*a1->vars) * script->localVarsCount);
        if (a1->vars == nullptr) {
            showMessageBox("\n  Error!: partyMemberPrepLoad: Out of memory!");
            exit(1);
        }

        if (gMapLocalVars != nullptr) {
            memcpy(a1->vars, gMapLocalVars + script->localVarsOffset, sizeof(int) * script->localVarsCount);
        } else {
            debugPrint("\nWarning: partyMemberPrepLoadInstance: No map_local_vars found, but script references them!");
            memset(a1->vars, 0, sizeof(int) * script->localVarsCount);
        }
    }

    Inventory* inventory = &(obj->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        _partyMemberItemSave(inventoryItem->item);
    }

    script->flags &= ~(SCRIPT_FLAG_NO_SAVE | SCRIPT_FLAG_NO_REMOVE);

    scriptRemove(script->sid);

    if (ProtoId(obj).objectType() == OBJ_TYPE_CRITTER) {
        // SFALL: Fix for "NPC turns into a container" bug: it stands, so it
        // isn't knocked down nor loses a turn.
        obj->data.critter.combat.results &= ~(DAM_LOSE_TURN | DAM_KNOCKED_DOWN);
        _dude_stand(obj, obj->rotation, FrmId::Empty());
    }

    return 0;
}

// partyMemberRecoverLoad
// 0x4949C4 partyMemberRecoverLoad
int _partyMemberRecoverLoad()
{
    if (_partyStatePrepped != 1) {
        debugPrint("\npartyMemberRecoverLoad DENIED");
        return -1;
    }

    debugPrint("\n");

    for (int index = 0; index < gPartyMembersLength; index++) {
        if (_partyMemberRecoverLoadInstance(&(gPartyMembers[index])) != 0) {
            return -1;
        }

        debugPrint("[Party Member %d]: %s\n", index, critterGetName(gPartyMembers[index].object));
    }

    PartyMemberListItem* v6 = _itemSaveListHead;
    while (v6 != nullptr) {
        _itemSaveListHead = v6->next;

        _partyMemberItemRecover(v6);
        internal_free(v6);

        v6 = _itemSaveListHead;
    }

    _partyStatePrepped = 0;

    if (!_isLoadingGame()) {
        partyFixMultipleMembers();
    }

    return 0;
}

// partyMemberRecoverLoadInstance
// 0x494A88 partyMemberRecoverLoadInstance
static int _partyMemberRecoverLoadInstance(PartyMemberListItem* a1)
{
    if (a1->script == nullptr) {
        debugPrint("\n  Error!: partyMemberRecoverLoadInstance: No script!");
        return 0;
    }

    ScriptType scriptType = SCRIPT_TYPE_CRITTER;
    if (ProtoId(a1->object).objectType() != OBJ_TYPE_CRITTER) {
        scriptType = SCRIPT_TYPE_ITEM;
    }

    int v1 = -1;
    if (scriptAdd(&v1, scriptType) == -1) {
        showMessageBox("\n  Error!: partyMemberRecoverLoad: Can't create script!");
        exit(1);
    }

    Script* script;
    if (scriptGetScript(v1, &script) == -1) {
        showMessageBox("\n  Error!: partyMemberRecoverLoad: Can't find script!");
        exit(1);
    }

    memcpy(script, a1->script, sizeof(*script));

    int sid = (scriptType << 24) | ((a1->object->pid & ProtoId::kMaxProtoId) + 18000);
    a1->object->sid = sid;
    script->sid = sid;

    script->flags &= ~(SCRIPT_FLAG_LOADED | SCRIPT_FLAG_EXECUTED);

    internal_free(a1->script);
    a1->script = nullptr;

    script->flags |= (SCRIPT_FLAG_NO_SAVE | SCRIPT_FLAG_NO_REMOVE);

    if (a1->vars != nullptr) {
        script->localVarsOffset = mapAllocLocalVars(script->localVarsCount);
        memcpy(gMapLocalVars + script->localVarsOffset, a1->vars, sizeof(int) * script->localVarsCount);

        internal_free(a1->vars);
        a1->vars = nullptr;
    }

    return 0;
}

// 0x494BBC partyMemberLoad
int partyMembersLoad(File* stream)
{
    std::vector<int> partyMemberObjectIds(gPartyMemberDescriptionsLength + 20, 0);

    if (fileReadInt32(stream, &gPartyMembersLength) == -1) return -1;
    if (fileReadInt32(stream, &_partyMemberItemCount) == -1) return -1;
#ifdef FALLOUT_VALIDATE_SAVES
    const int maxPartyMembers = static_cast<int>(std::min(partyMemberObjectIds.size(), gPartyMembers.size()));
    if (gPartyMembersLength < 0 || gPartyMembersLength > maxPartyMembers) {
        gSaveValidator.error("party", "invalid party size %d (max %d)", gPartyMembersLength, maxPartyMembers);
        gPartyMembersLength = 0;
        return -1;
    }
#endif

    gPartyMembers.front().object = gDude;

    if (gPartyMembersLength != 0) {
        for (int index = 1; index < gPartyMembersLength; index++) {
            if (fileReadInt32(stream, &partyMemberObjectIds[index]) == -1) {
                return -1;
            }
        }

        for (int index = 1; index < gPartyMembersLength; index++) {
            int objectId = partyMemberObjectIds[index];

            Object* object = objectFindFirst();
            while (object != nullptr) {
                if (object->id == objectId) {
                    break;
                }
                object = objectFindNext();
            }

            if (object != nullptr) {
                gPartyMembers[index].object = object;
            } else {
                debugPrint("Couldn't find party member on map...trying to load anyway.\n");

                partyMemberObjectIds.erase(partyMemberObjectIds.begin() + index);
                // Amend original alloc size just in case
                // (safety push for _partyMemberLevelUpInfoList/gPartyMemberDescriptionsLength loop below)
                partyMemberObjectIds.push_back(0);

                index--;
                gPartyMembersLength--;
            }
        }

        if (_partyMemberUnPrepSave() == -1) {
            return -1;
        }
    }

    partyFixMultipleMembers();

    for (int index = 1; index < gPartyMemberDescriptionsLength; index++) {
        PartyMemberLevelUpInfo* levelUpInfo = &(_partyMemberLevelUpInfoList[index]);

        if (fileReadInt32(stream, &(levelUpInfo->level)) == -1) return -1;
        if (fileReadInt32(stream, &(levelUpInfo->numLevelUps)) == -1) return -1;
        if (fileReadInt32(stream, &(levelUpInfo->isEarly)) == -1) return -1;
    }

    return 0;
}

// 0x494D7C partyMemberClear
void _partyMemberClear()
{
    if (_partyStatePrepped) {
        _partyMemberUnPrepSave();
    }

    for (int index = gPartyMembersLength; index > 1; index--) {
        partyMemberRemove(gPartyMembers[1].object);
    }

    gPartyMembersLength = 1;

    _scr_remove_all();
    _partyMemberClearItemList();

    _partyStatePrepped = 0;
}

// SFALL: Places a multihex party member behind the dude (else in front of
// him), 2 to 7 tiles away, on a tile with the tiles around it free. False
// when there's none: the usual placement then.
static bool partyMemberPlaceMultihex(Object* critter)
{
    MapElevation elevation = gDude->elevation;
    int rotation = (gDude->rotation + 3) % ROTATION_COUNT;
    for (int side = 0; side < 2; side++) {
        for (int distance = 2; distance < 8; distance++) {
            int tile = tileGetTileInDirection(gDude->tile, static_cast<Rotation>(rotation), distance);
            if (!wmEvalTileNumForPlacement(tile)) {
                continue;
            }

            bool free = true;
            for (int around = ROTATION_COUNT - 1; around >= 0; around--) {
                if (_obj_blocking_at(critter, tileGetTileInDirection(tile, static_cast<Rotation>(around), 1), elevation) != nullptr) {
                    free = false;
                    break;
                }
            }

            if (free) {
                objectShow(critter, nullptr);
                objectSetLocation(critter, tile, elevation, nullptr);
                return true;
            }
        }
        rotation = gDude->rotation;
    }
    return false;
}

// 0x494DD0 partyMemberSyncPosition
int _partyMemberSyncPosition()
{
    Rotation clockwiseRotation = (gDude->rotation + 2) % ROTATION_COUNT;
    Rotation counterClockwiseRotation = (gDude->rotation + 4) % ROTATION_COUNT;

    int n = 0;
    int distance = 2;
    for (int index = 1; index < gPartyMembersLength; index++) {
        PartyMemberListItem* partyMember = &(gPartyMembers[index]);
        Object* partyMemberObj = partyMember->object;
        if ((partyMemberObj->flags & OBJECT_HIDDEN) == OBJECT_NONE && ProtoId(partyMemberObj).objectType() == OBJ_TYPE_CRITTER) {
            // SFALL: Fix the placement of multihex critters in the player's
            // party when entering a map or elevation.
            if ((partyMemberObj->flags & OBJECT_MULTIHEX) != OBJECT_NONE && partyMemberPlaceMultihex(partyMemberObj)) {
                continue;
            }

            Rotation rotation;
            if ((n % 2) != 0) {
                rotation = clockwiseRotation;
            } else {
                rotation = counterClockwiseRotation;
            }

            int tile = tileGetTileInDirection(gDude->tile, rotation, distance / 2);
            objectAttemptPlacementPartyMember(partyMemberObj, tile, gDude->elevation);

            distance++;
            n++;
        }
    }

    return 0;
}

// Heals party members according to their healing rate.
//
// 0x494EB8 partyMemberRestingHeal
int _partyMemberRestingHeal(int hours)
{
    int healingTicks = hours / 3;
    if (healingTicks == 0) {
        return 0;
    }

    for (int index = 0; index < gPartyMembersLength; index++) {
        PartyMemberListItem* partyMember = &(gPartyMembers[index]);
        if (ProtoId(partyMember->object).objectType() == OBJ_TYPE_CRITTER) {
            int healingRate = critterGetStat(partyMember->object, STAT_HEALING_RATE);
            critterAdjustHitPoints(partyMember->object, healingTicks * healingRate);
        }
    }

    return 1;
}

// 0x494F24 partyMemberFindObjFromPid
Object* partyMemberFindByProtoId(const ProtoId& protoId)
{
    for (int index = 0; index < gPartyMembersLength; index++) {
        Object* object = gPartyMembers[index].object;
        if (ProtoId(object) == protoId) {
            return object;
        }
    }

    return nullptr;
}

// 0x494F64 isPotentialPartyMember
bool _isPotentialPartyMember(Object* object)
{
    for (int index = 0; index < gPartyMembersLength; index++) {
        PartyMemberListItem* partyMember = &(gPartyMembers[index]);
        if (ProtoId(partyMember->object) == gPartyMemberProtoIds[index]) {
            return true;
        }
    }

    return false;
}

// Returns `true` if specified object is a party member.
//
// 0x494FC4 isPartyMember
bool objectIsPartyMember(Object* object)
{
    if (object == nullptr) {
        return false;
    }

    if (object->id < 18000) {
        return false;
    }

    bool isPartyMember = false;

    for (int index = 0; index < gPartyMembersLength; index++) {
        if (gPartyMembers[index].object == object) {
            isPartyMember = true;
            break;
        }
    }

    return isPartyMember;
}

bool partyMemberProtoIdCanEquipArmor(const ProtoId& protoId)
{
    Proto* proto;
    if (protoGetProto(protoId, &proto) == -1) {
        return false;
    }

    return proto->critter.data.bodyType == BODY_TYPE_BIPED && protoId != CritterProtoTypeId::Marcus;
}

// Returns number of active critters in the party.
//
// 0x495010 getPartyMemberCount
int _getPartyMemberCount()
{
    int count = gPartyMembersLength;

    for (int index = 1; index < gPartyMembersLength; index++) {
        Object* object = gPartyMembers[index].object;

        if (ProtoId(object).objectType() != OBJ_TYPE_CRITTER || critterIsDead(object) || (object->flags & OBJECT_HIDDEN) != OBJECT_NONE) {
            count--;
        }
    }

    return count;
}

// 0x495070 partyMemberNewObjID
static int _partyMemberNewObjID()
{
    Object* object;

    do {
        _curID++;

        object = objectFindFirst();
        while (object != nullptr) {
            if (object->id == _curID) {
                break;
            }

            Inventory* inventory = &(object->data.inventory);

            int index;
            for (index = 0; index < inventory->length; index++) {
                InventoryItem* inventoryItem = &(inventory->items[index]);
                Object* item = inventoryItem->item;
                if (item->id == _curID) {
                    break;
                }

                if (_partyMemberNewObjIDRecurseFind(item, _curID)) {
                    break;
                }
            }

            if (index < inventory->length) {
                break;
            }

            object = objectFindNext();
        }
    } while (object != nullptr);

    _curID++;

    return _curID;
}

// 0x4950F4 partyMemberNewObjIDRecurseFind
static int _partyMemberNewObjIDRecurseFind(Object* obj, int objectId)
{
    Inventory* inventory = &(obj->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        if (inventoryItem->item->id == objectId) {
            return 1;
        }

        if (_partyMemberNewObjIDRecurseFind(inventoryItem->item, objectId)) {
            return 1;
        }
    }

    return 0;
}

// 0x495140 partyMemberPrepItemSaveAll
int _partyMemberPrepItemSaveAll()
{
    for (int partyMemberIndex = 0; partyMemberIndex < gPartyMembersLength; partyMemberIndex++) {
        PartyMemberListItem* partyMember = &(gPartyMembers[partyMemberIndex]);

        Inventory* inventory = &(partyMember->object->data.inventory);
        for (int inventoryItemIndex = 0; inventoryItemIndex < inventory->length; inventoryItemIndex++) {
            InventoryItem* inventoryItem = &(inventory->items[inventoryItemIndex]);
            _partyMemberPrepItemSave(inventoryItem->item);
        }
    }

    return 0;
}

// partyMemberPrepItemSaveAll
static int _partyMemberPrepItemSave(Object* object)
{
    if (object->sid != -1) {
        Script* script;
        if (scriptGetScript(object->sid, &script) == -1) {
            showMessageBox("\n  Error!: partyMemberPrepItemSaveAll: Can't find script!");
            exit(1);
        }

        script->flags |= (SCRIPT_FLAG_NO_SAVE | SCRIPT_FLAG_NO_REMOVE);
    }

    Inventory* inventory = &(object->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        _partyMemberPrepItemSave(inventoryItem->item);
    }

    return 0;
}

// 0x495234 partyMemberItemSave
static int _partyMemberItemSave(Object* object)
{
    if (object->sid != -1) {
        Script* script;
        if (scriptGetScript(object->sid, &script) == -1) {
            showMessageBox("\n  Error!: partyMemberItemSave: Can't find script!");
            exit(1);
        }

        if (object->id < 20000) {
            script->ownerId = _partyMemberNewObjID();
            object->id = script->ownerId;
        }

        PartyMemberListItem* node = (PartyMemberListItem*)internal_malloc(sizeof(*node));
        if (node == nullptr) {
            showMessageBox("\n  Error!: partyMemberItemSave: Out of memory!");
            exit(1);
        }

        node->object = object;

        node->script = (Script*)internal_malloc(sizeof(*script));
        if (node->script == nullptr) {
            showMessageBox("\n  Error!: partyMemberItemSave: Out of memory!");
            exit(1);
        }

        memcpy(node->script, script, sizeof(*script));

        if (script->localVarsCount != 0 && script->localVarsOffset != -1) {
            node->vars = (int*)internal_malloc(sizeof(*node->vars) * script->localVarsCount);
            if (node->vars == nullptr) {
                showMessageBox("\n  Error!: partyMemberItemSave: Out of memory!");
                exit(1);
            }

            memcpy(node->vars, gMapLocalVars + script->localVarsOffset, sizeof(int) * script->localVarsCount);
        } else {
            node->vars = nullptr;
        }

        PartyMemberListItem* temp = _itemSaveListHead;
        _itemSaveListHead = node;
        node->next = temp;
    }

    Inventory* inventory = &(object->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        _partyMemberItemSave(inventoryItem->item);
    }

    return 0;
}

// partyMemberItemRecover
// 0x495388 partyMemberItemRecover
static int _partyMemberItemRecover(PartyMemberListItem* a1)
{
    int sid = -1;
    if (scriptAdd(&sid, SCRIPT_TYPE_ITEM) == -1) {
        showMessageBox("\n  Error!: partyMemberItemRecover: Can't create script!");
        exit(1);
    }

    Script* script;
    if (scriptGetScript(sid, &script) == -1) {
        showMessageBox("\n  Error!: partyMemberItemRecover: Can't find script!");
        exit(1);
    }

    memcpy(script, a1->script, sizeof(*script));

    a1->object->sid = _partyMemberItemCount | (SCRIPT_TYPE_ITEM << 24);
    script->sid = _partyMemberItemCount | (SCRIPT_TYPE_ITEM << 24);

    script->program = nullptr;
    script->flags &= ~(SCRIPT_FLAG_LOADED | SCRIPT_FLAG_EXECUTED | SCRIPT_FLAG_NO_SAVE | SCRIPT_FLAG_NO_REMOVE);

    _partyMemberItemCount++;

    internal_free(a1->script);
    a1->script = nullptr;

    if (a1->vars != nullptr) {
        script->localVarsOffset = mapAllocLocalVars(script->localVarsCount);
        memcpy(gMapLocalVars + script->localVarsOffset, a1->vars, sizeof(int) * script->localVarsCount);

        internal_free(a1->vars);
        a1->vars = nullptr;
    }

    return 0;
}

// 0x4954C4 partyMemberClearItemList
static int _partyMemberClearItemList()
{
    while (_itemSaveListHead != nullptr) {
        PartyMemberListItem* node = _itemSaveListHead;
        _itemSaveListHead = _itemSaveListHead->next;

        if (node->script != nullptr) {
            internal_free(node->script);
        }

        if (node->vars != nullptr) {
            internal_free(node->vars);
        }

        internal_free(node);
    }

    _partyMemberItemCount = 20000;

    return 0;
}

// Returns best skill of the specified party member.
//
// 0x495520 partyMemberSkill
Skill partyMemberGetBestSkill(Object* object)
{
    Skill bestSkill = SKILL_SMALL_GUNS;

    if (ProtoId(object).objectType() != OBJ_TYPE_CRITTER) {
        return bestSkill;
    }

    int bestValue = 0;
    for (Skill skill = SKILL_FIRST; skill < SKILL_COUNT; skill++) {
        int value = skillGetValue(object, skill);
        if (value > bestValue) {
            bestSkill = skill;
            bestValue = value;
        }
    }

    return bestSkill;
}

// Returns party member with highest skill level.
//
// 0x495560 partyMemberWithHighestSkill
Object* partyMemberGetBestInSkill(Skill skill)
{
    int bestValue = 0;
    Object* bestPartyMember = nullptr;

    for (int index = 0; index < gPartyMembersLength; index++) {
        Object* object = gPartyMembers[index].object;
        if ((object->flags & OBJECT_HIDDEN) == OBJECT_NONE && ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
            int value = skillGetValue(object, skill);
            if (value > bestValue) {
                bestValue = value;
                bestPartyMember = object;
            }
        }
    }

    return bestPartyMember;
}

// Returns highest skill level in party.
//
// 0x4955C8 partyMemberHighestSkillLevel
int partyGetBestSkillValue(Skill skill)
{
    int bestValue = 0;

    for (int index = 0; index < gPartyMembersLength; index++) {
        Object* object = gPartyMembers[index].object;
        if ((object->flags & OBJECT_HIDDEN) == OBJECT_NONE && ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
            int value = skillGetValue(object, skill);
            if (value > bestValue) {
                bestValue = value;
            }
        }
    }

    return bestValue;
}

// 0x495620 partyFixMultipleMembers
static int partyFixMultipleMembers()
{
    debugPrint("\n\n\n[Party Members]:");

    // NOTE: Original code is slightly different (uses two nested loops).
    int critterCount = 0;
    Object* obj = objectFindFirst();
    while (obj != nullptr) {
        if (ProtoId(obj).objectType() == OBJ_TYPE_CRITTER) {
            critterCount++;
        }

        bool isPartyMember = false;
        for (int index = 1; index < gPartyMemberDescriptionsLength; index++) {
            if (ProtoId(obj) == gPartyMemberProtoIds[index]) {
                isPartyMember = true;
                break;
            }
        }

        if (isPartyMember) {
            debugPrint("\n   PM: %s", critterGetName(obj));

            bool remove = false;
            if (obj->sid == -1) {
                remove = true;
            } else {
                // NOTE: Uninline.
                Object* partyMember = partyMemberFindByProtoId(obj);
                if (partyMember != nullptr && partyMember != obj) {
                    if (partyMember->sid == obj->sid) {
                        obj->sid = -1;
                    }
                    remove = true;
                }
            }

            // SFALL: Fix for the removal of party member's corpse when loading
            // the map. A critter's script is removed when it dies and a dead
            // party member leaves the party: its corpse was taken for a
            // doppelganger and destroyed with everything it carried.
            if (ProtoId(obj).objectType() == OBJ_TYPE_CRITTER && (obj->data.critter.combat.results & DAM_DEAD) != DAM_NONE) {
                remove = false;
            }

            if (remove) {
                // NOTE: Uninline.
                if (obj != partyMemberFindByProtoId(obj)) {
                    debugPrint("\nDestroying evil critter doppleganger!");

                    if (obj->sid != -1) {
                        scriptRemove(obj->sid);
                        obj->sid = -1;
                    } else {
                        if (queueRemoveEventsByType(obj, EVENT_TYPE_SCRIPT) == -1) {
                            debugPrint("\nERROR Removing Timed Events on FIX remove!!\n");
                        }
                    }

                    _combat_delete_critter(obj);

                    objectDestroy(obj, nullptr);

                    // Start over.
                    critterCount = 0;
                    obj = objectFindFirst();
                    continue;
                } else {
                    debugPrint("\nError: Attempting to destroy evil critter doppleganger FAILED!");
                }
            }
        }

        obj = objectFindNext();
    }

    for (int index = 0; index < gPartyMembersLength; index++) {
        PartyMemberListItem* partyMember = &(gPartyMembers[index]);

        Script* script;
        if (scriptGetScript(partyMember->object->sid, &script) != -1) {
            script->owner = partyMember->object;
        } else {
            debugPrint("\nError: Failed to fix party member critter scripts!");
        }
    }

    debugPrint("\nTotal Critter Count: %d\n\n", critterCount);

    return 0;
}

// 0x495870 partyMemberSaveProtos
void _partyMemberSaveProtos()
{
    for (int index = 1; index < gPartyMemberDescriptionsLength; index++) {
        const ProtoId protoId = gPartyMemberProtoIds[index];
        if (protoId.valid()) {
            protoSaveProtoId(protoId);
        }
    }
}

// 0x4958B0 partyMemberHasAIDisposition
bool partyMemberSupportsDisposition(Object* critter, Disposition disposition)
{
    if (ProtoId(critter).objectType() != OBJ_TYPE_CRITTER) {
        return false;
    }

    if (!dispositionIsValid(disposition)) {
        return false;
    }

    PartyMemberDescription* partyMemberDescription;
    if (partyMemberGetDescription(critter, &partyMemberDescription) == -1) {
        return false;
    }

    return partyMemberDescription->disposition[disposition + 1];
}

// 0x495920 partyMemberHasAIBurstValue
bool partyMemberSupportsAreaAttackMode(Object* object, AreaAttackMode areaAttackMode)
{
    if (ProtoId(object).objectType() != OBJ_TYPE_CRITTER) {
        return false;
    }

    if (!areaAttackModeIsValid(areaAttackMode)) {
        return false;
    }

    PartyMemberDescription* partyMemberDescription;
    if (partyMemberGetDescription(object, &partyMemberDescription) == -1) {
        return false;
    }

    return partyMemberDescription->areaAttackMode[areaAttackMode];
}

// 0x495980 partyMemberHasAIRunAwayValue
bool partyMemberSupportsRunAwayMode(Object* object, RunAwayMode runAwayMode)
{
    if (ProtoId(object).objectType() != OBJ_TYPE_CRITTER) {
        return false;
    }

    if (!runAwayModeIsValid(runAwayMode)) {
        return false;
    }

    PartyMemberDescription* partyMemberDescription;
    if (partyMemberGetDescription(object, &partyMemberDescription) == -1) {
        return false;
    }

    return partyMemberDescription->runAwayMode[runAwayMode + 1];
}

// 0x4959E0 partyMemberHasAIWeaponPrefValue
bool partyMemberSupportsBestWeapon(Object* object, BestWeapon bestWeapon)
{
    if (ProtoId(object).objectType() != OBJ_TYPE_CRITTER) {
        return false;
    }

    if (!bestWeaponIsValid(bestWeapon)) {
        return false;
    }

    PartyMemberDescription* partyMemberDescription;
    if (partyMemberGetDescription(object, &partyMemberDescription) == -1) {
        return false;
    }

    return partyMemberDescription->bestWeapon[bestWeapon];
}

// 0x495A40 partyMemberHasAIDistancePrefValue
bool partyMemberSupportsDistance(Object* object, DistanceMode distanceMode)
{
    if (ProtoId(object).objectType() != OBJ_TYPE_CRITTER) {
        return false;
    }

    if (!distanceModeIsValid(distanceMode)) {
        return false;
    }

    PartyMemberDescription* partyMemberDescription;
    if (partyMemberGetDescription(object, &partyMemberDescription) == -1) {
        return false;
    }

    return partyMemberDescription->distanceMode[distanceMode];
}

// 0x495AA0 partyMemberHasAIAttackWhoValue
bool partyMemberSupportsAttackWho(Object* object, AttackWho attackWho)
{
    if (ProtoId(object).objectType() != OBJ_TYPE_CRITTER) {
        return false;
    }

    if (!attackWhoIsValid(attackWho)) {
        return false;
    }

    PartyMemberDescription* partyMemberDescription;
    if (partyMemberGetDescription(object, &partyMemberDescription) == -1) {
        return false;
    }

    return partyMemberDescription->attackWho[attackWho];
}

// 0x495B00 partyMemberHasAIChemUseValue
bool partyMemberSupportsChemUse(Object* object, ChemUse chemUse)
{
    if (ProtoId(object).objectType() != OBJ_TYPE_CRITTER) {
        return false;
    }

    if (!chemUseIsValid(chemUse)) {
        return false;
    }

    PartyMemberDescription* partyMemberDescription;
    if (partyMemberGetDescription(object, &partyMemberDescription) == -1) {
        return false;
    }

    return partyMemberDescription->chemUse[chemUse];
}

// 0x495FF0 partyMemberGetCurLevel
int partyMemberGetCurrentLevel(Object* object)
{
    if (object == nullptr) {
        return 0;
    }

    for (int index = 1; index < gPartyMemberDescriptionsLength; index++) {
        if (gPartyMemberProtoIds[index] == ProtoId(object)) {
            return _partyMemberLevelUpInfoList[index].level;
        }
    }

    return 0;
}

// partyMemberIncLevels
// 0x495B60 partyMemberIncLevels
static int partyMemberIncLevels(Object* forcedMember)
{
    int i;
    PartyMemberListItem* listItem;
    Object* obj;
    PartyMemberDescription* memberDescription;
    const char* name;
    int j;
    int memberIndex;
    PartyMemberLevelUpInfo* levelUpInfo;
    int levelMod;
    char* text;
    MessageListItem msg;
    char str[260];
    Rect levelUpMessageRect;

    memberIndex = -1;
    for (i = 1; i < gPartyMembersLength; i++) {
        listItem = &(gPartyMembers[i]);
        obj = listItem->object;
        if (obj == nullptr || (forcedMember != nullptr && obj != forcedMember)) {
            continue;
        }

        if (partyMemberGetDescription(obj, &memberDescription) == -1) {
            // SFALL: NPC level fix.
            continue;
        }

        if (ProtoId(obj).objectType() != OBJ_TYPE_CRITTER) {
            continue;
        }

        name = critterGetName(obj);
        debugPrint("\npartyMemberIncLevels: %s", name);

        if (memberDescription->level_up_every == 0) {
            continue;
        }

        memberIndex = -1;
        for (j = 1; j < gPartyMemberDescriptionsLength; j++) {
            if (gPartyMemberProtoIds[j] == ProtoId(obj)) {
                memberIndex = j;
            }
        }

        if (memberIndex == -1) {
            continue;
        }

        if (forcedMember == nullptr && pcGetStat(PC_STAT_LEVEL) < memberDescription->level_minimum) {
            continue;
        }

        levelUpInfo = &(_partyMemberLevelUpInfoList[memberIndex]);

        if (levelUpInfo->level < 0 || levelUpInfo->level >= memberDescription->level_pids_num) {
            continue;
        }

        levelUpInfo->numLevelUps++;

        levelMod = levelUpInfo->numLevelUps % memberDescription->level_up_every;
        debugPrint("pm: levelMod: %d, Lvl: %d, Early: %d, Every: %d", levelMod, levelUpInfo->numLevelUps, levelUpInfo->isEarly, memberDescription->level_up_every);

        // Party member level up with a probability that depends on how "far" we are in the current "level_up_every" progression.
        // For example, if level_up_every is 5 and NPC observed 7 level ups with the player, 5 % 7 = 2, 2 * 100 / 5 = 40 (40% probability).
        // If levelMod is 0 (so we got 5, 10, etc. levels in the example above), probability is 100% (no roll).
        // If previous level up occured "early" (due to probability roll), then we skip until we get to levelMod = 0, to begin the next cycle.

        if (forcedMember == nullptr && levelUpInfo->isEarly != 0) {
            if (levelMod == 0) {
                levelUpInfo->isEarly = 0;
            }
            continue;
        }

        if (forcedMember == nullptr && levelMod != 0 && randomBetween(0, 100) > 100 * levelMod / memberDescription->level_up_every) {
            continue;
        }

        const ProtoId stageProtoId = ProtoId(memberDescription->level_pids[levelUpInfo->level]);
        int nextLevel = levelUpInfo->level + 1;

        if (_partyMemberCopyLevelInfo(obj, stageProtoId) == -1) {
            return -1;
        }

        levelUpInfo->level = nextLevel;
        if (levelMod != 0) {
            levelUpInfo->isEarly = 1;
        }

        name = critterGetName(obj);
        // %s has gained in some abilities.
        text = getmsg(&gMiscMessageList, &msg, 9000);
        snprintf(str, sizeof(str), text, name);
        displayMonitorAddMessage(str);

        debugPrint("%s", str);

        // Individual message
        msg.num = 9000 + 10 * memberIndex + levelUpInfo->level - 1;
        if (messageListGetItem(&gMiscMessageList, &msg)) {
            name = critterGetName(obj);
            snprintf(str, sizeof(str), msg.text, name);
            textObjectAdd(obj, str, 101, COLOR_WHITE, COLOR_BLACK, &levelUpMessageRect);
            tileWindowRefreshRect(&levelUpMessageRect, obj->elevation);
        }
    }

    return 0;
}

int _partyMemberIncLevels()
{
    return partyMemberIncLevels(nullptr);
}

bool partyMemberEngineLevelUpEnabled()
{
    return npcEngineLevelUp;
}

void partyMemberSetEngineLevelUpEnabled(bool enabled)
{
    npcEngineLevelUp = enabled;
}

// 0x495EA8 partyMemberCopyLevelInfo
static int _partyMemberCopyLevelInfo(Object* critter, const ProtoId& stagedProtoId)
{
    const ProtoId critterProtoId = critter;

    if (!critterProtoId.valid()) {
        return -1;
    }

    if (!stagedProtoId.valid()) {
        return -1;
    }

    if (stagedProtoId.objectType() != OBJ_TYPE_CRITTER) {
        debugPrint("\npartyMemberCopyLevelInfo: stage pid %d is not a critter", stagedProtoId.pid());
        return -1;
    }

    Proto* proto;
    if (protoGetProto(critterProtoId, &proto) == -1) {
        return -1;
    }

    Proto* stageProto;
    if (protoGetProto(stagedProtoId, &stageProto) == -1) {
        return -1;
    }

    Object* item2 = critterGetItem2(critter);
    inventoryUnequipFunc(critter, HAND_RIGHT, 0);

    Object* armor = critterGetArmor(critter);
    adjustCritterStatsOnArmorChange(critter, armor, nullptr);
    itemRemoveQuietly(critter, armor, 1);

    int maxHp = critterGetStat(critter, STAT_MAXIMUM_HIT_POINTS);
    critterAdjustHitPoints(critter, maxHp);

    for (Stat stat = STAT_FIRST; stat < SPECIAL_STAT_COUNT; stat++) {
        proto->critter.data.baseStats[stat] = stageProto->critter.data.baseStats[stat];
    }

    for (Stat stat = STAT_FIRST; stat < SPECIAL_STAT_COUNT; stat++) {
        proto->critter.data.bonusStats[stat] = stageProto->critter.data.bonusStats[stat];
    }

    for (Skill skill = SKILL_FIRST; skill < SKILL_COUNT; skill++) {
        proto->critter.data.skills[skill] = stageProto->critter.data.skills[skill];
    }

    critter->data.critter.hp = critterGetStat(critter, STAT_MAXIMUM_HIT_POINTS);

    if (armor != nullptr) {
        itemAdd(critter, armor, 1);
        inventoryEquip(critter, armor, HAND_LEFT);
    }

    if (item2 != nullptr) {
        // SFALL: Fix for party member's equipped weapon being placed in the
        // incorrect item slot after leveling up.
        inventoryEquipFunc(critter, item2, HAND_RIGHT, false);
    }

    return 0;
}

// Returns `true` if any party member that can be healed thru the rest is
// wounded.
//
// This function is used to determine if any party member needs healing thru
// the "Rest until party healed", therefore it excludes robots in the party
// (they cannot be healed by resting) and dude (he/she has it's own "Rest
// until healed" option).
//
// 0x496058 partyMemberNeedsHealing
bool partyIsAnyoneCanBeHealedByRest()
{
    for (int index = 1; index < gPartyMembersLength; index++) {
        PartyMemberListItem* ptr = &(gPartyMembers[index]);
        Object* object = ptr->object;

        if (ProtoId(object).objectType() != OBJ_TYPE_CRITTER) continue;
        if (critterIsDead(object)) continue;
        if ((object->flags & OBJECT_HIDDEN) != OBJECT_NONE) continue;
        if (critterGetKillType(object) == KILL_TYPE_ROBOT) continue;

        int currentHp = critterGetHitPoints(object);
        int maximumHp = critterGetStat(object, STAT_MAXIMUM_HIT_POINTS);
        if (currentHp < maximumHp) {
            return true;
        }
    }

    return false;
}

// Returns maximum amount of damage of any party member that can be healed thru
// the rest.
//
// 0x4960DC partyMemberMaxHealingNeeded
int partyGetMaxWoundToHealByRest()
{
    int maxWound = 0;

    for (int index = 1; index < gPartyMembersLength; index++) {
        PartyMemberListItem* ptr = &(gPartyMembers[index]);
        Object* object = ptr->object;

        if (ProtoId(object).objectType() != OBJ_TYPE_CRITTER) continue;
        if (critterIsDead(object)) continue;
        if ((object->flags & OBJECT_HIDDEN) != OBJECT_NONE) continue;
        if (critterGetKillType(object) == KILL_TYPE_ROBOT) continue;

        int currentHp = critterGetHitPoints(object);
        int maximumHp = critterGetStat(object, STAT_MAXIMUM_HIT_POINTS);
        int wound = maximumHp - currentHp;
        if (wound > 0) {
            if (wound > maxWound) {
                maxWound = wound;
            }
        }
    }

    return maxWound;
}

// Both opcodes accept a PID or a legacy, case-insensitive NPC name.
static Object* partyMemberFindNpc(int pid, const char* name, bool includePlayer)
{
    if (pid == kPartyMemberLookupByName && (name == nullptr || name[0] == '\0')) {
        return nullptr;
    }

    for (int index = includePlayer ? 0 : 1; index < gPartyMembersLength; index++) {
        Object* object = gPartyMembers[index].object;
        if (object == nullptr) {
            continue;
        }
        if (pid != kPartyMemberLookupByName) {
            if (ProtoId(object) == ProtoId(pid)) {
                return object;
            }
        } else if (compat_stricmp(critterGetName(object), name) == 0) {
            return object;
        }
    }
    return nullptr;
}

int partyMemberGetNpcLevel(int pid, const char* name)
{
    Object* object = partyMemberFindNpc(pid, name, true);
    if (object == nullptr) {
        debugPrint("Warning: get_npc_level: party member not found (pid=%d, name=\"%s\")\n", pid, name != nullptr ? name : "");
        return -1;
    }

    for (int index = 0; index < gPartyMemberDescriptionsLength; index++) {
        if (gPartyMemberProtoIds[index] == ProtoId(object)) {
            return _partyMemberLevelUpInfoList[index].level;
        }
    }
    return -1;
}

int partyMemberIncNpcLevel(int pid, const char* name)
{
    Object* object = partyMemberFindNpc(pid, name, false);
    if (object == nullptr) {
        debugPrint("Warning: inc_npc_level: party member not found (pid=%d, name=\"%s\")\n", pid, name != nullptr ? name : "");
        return -1;
    }

    // sfall uses the normal engine path, bypassing the minimum player level,
    // early-level suppression and random roll, but retaining the level cap,
    // level_up_every == 0 guard, counters, equipment handling and messages.
    return partyMemberIncLevels(object);
}

std::vector<Object*> get_all_party_members_objects(bool include_hidden)
{
    std::vector<Object*> value;
    value.reserve(gPartyMembersLength);
    for (int index = 0; index < gPartyMembersLength; index++) {
        auto object = gPartyMembers[index].object;
        if (include_hidden
            || (ProtoId(object).objectType() == OBJ_TYPE_CRITTER
                && !critterIsDead(object)
                && (object->flags & OBJECT_HIDDEN) == OBJECT_NONE)) {
            value.push_back(object);
        }
    }
    return value;
}

} // namespace fallout
