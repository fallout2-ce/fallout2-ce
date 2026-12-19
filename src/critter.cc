#include "critter.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "animation.h"
#include "animation_defs.h"
#include "art.h"
#include "character_editor.h"
#include "combat.h"
#include "combat_defs.h"
#include "debug.h"
#include "display_monitor.h"
#include "endgame.h"
#include "game.h"
#include "geometry.h"
#include "interface.h"
#include "item.h"
#include "map.h"
#include "memory.h"
#include "message.h"
#include "obj_types.h"
#include "object.h"
#include "party_member.h"
#include "platform_compat.h"
#include "proto.h"
#include "queue.h"
#include "random.h"
#include "reaction.h"
#include "scripts.h"
#include "sfall_object_name.h"
#include "sfall_script_hooks.h"
#include "skill.h"
#include "stat.h"
#include "tile.h"
#include "trait.h"
#include "worldmap.h"

namespace fallout {

#define DUDE_NAME_MAX_LENGTH (32)
#define RADIATION_EFFECT_COUNT 8

static int _get_rad_damage_level(Object* obj, void* data);
static int critter_kill_count_clear();
static int _critterClearObjDrugs(Object* obj, void* data);

static char _aCorpse[] = "corpse";
static char empty[] = "";
static char* _name_critter = _aCorpse;

static const int gRadiationEnduranceModifiers[RADIATION_LEVEL_COUNT] = {
    2,
    0,
    -2,
    -4,
    -6,
    -8,
};

static const Stat gRadiationEffectStats[RADIATION_EFFECT_COUNT] = {
    STAT_STRENGTH,
    STAT_PERCEPTION,
    STAT_ENDURANCE,
    STAT_CHARISMA,
    STAT_INTELLIGENCE,
    STAT_AGILITY,
    STAT_CURRENT_HIT_POINTS,
    STAT_HEALING_RATE,
};

#define RADIATION_EFFECT_PRIMARY_STAT_COUNT 6

static const int gRadiationEffectPenalties[RADIATION_LEVEL_COUNT][RADIATION_EFFECT_COUNT] = {
    // clang-format off
    {   0,   0,   0,   0,   0,   0,   0,   0 },
    {  -1,   0,   0,   0,   0,   0,   0,   0 },
    {  -1,   0,   0,   0,   0,  -1,   0,  -3 },
    {  -2,   0,  -1,   0,   0,  -2,  -5,  -5 },
    {  -4,  -3,  -3,  -3,  -1,  -5, -15, -10 },
    {  -6,  -5,  -5,  -5,  -3,  -6, -20, -10 },
    // clang-format on
};

static Object* _critterClearObj = nullptr;
static MessageList gCritterMessageList;
static char gDudeName[DUDE_NAME_MAX_LENGTH];
static int _sneak_working;
static int gKillsByType[KILL_TYPE_DEFAULT_COUNT];
static RadiationLevel oldRadLevel;

namespace {

    inline bool isCritter(const Object* obj)
    {
        return ProtoId(obj).objectType() == OBJ_TYPE_CRITTER;
    }

    inline Proto* getCritterProto(const ProtoId& protoId)
    {
        if (protoId.objectType() != OBJ_TYPE_CRITTER) {
            return nullptr;
        }

        Proto* proto = nullptr;
        if (protoGetProto(protoId, &proto) == -1) {
            return nullptr;
        }

        return proto;
    }

    inline RadiationEvent* asRadiationEvent(void* data)
    {
        return static_cast<RadiationEvent*>(data);
    }

    void showMiscMessage(int messageId)
    {
        MessageListItem messageListItem;
        messageListItem.num = messageId;
        if (messageListGetItem(&gMiscMessageList, &messageListItem)) {
            displayMonitorAddMessage(messageListItem.text);
        }
    }

    char* nameFromScript(Object* obj)
    {
        if (obj->scriptIndex == -1 && obj->sid != -1) {
            Script* script = nullptr;
            if (scriptGetScript(obj->sid, &script) != -1) {
                obj->scriptIndex = script->index;
            }
        }

        if (obj->scriptIndex == -1) {
            return nullptr;
        }

        MessageListItem messageListItem;
        messageListItem.num = 101 + obj->scriptIndex;
        if (!messageListGetItem(&gCritterMessageList, &messageListItem)) {
            return nullptr;
        }
        return messageListItem.text;
    }

    CritterFlags dudeStateToFlag(DudeState state)
    {
        switch (state) {
        case DUDE_STATE_SNEAKING:
            return CRITTER_DUDE_SNEAKING;
        case DUDE_STATE_LEVEL_UP_AVAILABLE:
            return CRITTER_DUDE_LEVEL_UP_AVAILABLE;
        case DUDE_STATE_ADDICTED:
            return CRITTER_DUDE_ADDICTED;
        default:
            return CRITTER_NONE;
        }
    }

    bool setDudeFlag(DudeState state, bool enable)
    {
        const CritterFlags flags = dudeStateToFlag(state);
        if (flags == CRITTER_NONE) {
            return false;
        }

        Proto* proto = nullptr;
        if (protoGetProto(gDude, &proto) == -1) {
            return false;
        }

        if (enable) {
            proto->critter.data.flags |= flags;
        } else {
            proto->critter.data.flags &= ~flags;
        }
        return true;
    }

    Object* findActiveGeigerCounter(Object* critter)
    {
        for (int slot = 1; slot <= 2; slot++) {
            Object* item = (slot == 1) ? critterGetItem1(critter) : critterGetItem2(critter);
            const ProtoId itemProtoId = ProtoId(item);
            if (itemProtoId == ItemProtoTypeId::GeigerCounter
                || itemProtoId == ItemProtoTypeId::ActivatedGeigerCounter) {
                return item;
            }
        }
        return nullptr;
    }

    RadiationLevel radiationLevelFromAmount(int radiation)
    {
        if (radiation > 999) return RADIATION_LEVEL_FATAL;
        if (radiation > 599) return RADIATION_LEVEL_DEADLY;
        if (radiation > 399) return RADIATION_LEVEL_CRITICAL;
        if (radiation > 199) return RADIATION_LEVEL_ADVANCED;
        if (radiation > 99) return RADIATION_LEVEL_MINOR;
        return RADIATION_LEVEL_NONE;
    }

    void applyRadiationEffects(Object* obj, RadiationLevel level, bool healing)
    {
        const int levelIndex = level - 1;
        const int modifier = healing ? -1 : 1;

        for (int effect = 0; effect < RADIATION_EFFECT_COUNT; effect++) {
            const Stat stat = gRadiationEffectStats[effect];
            int value = critterGetBonusStat(obj, stat);
            value += modifier * gRadiationEffectPenalties[levelIndex][effect];
            critterSetBonusStat(obj, stat, value);
        }
    }

    bool isKilledByRadiation(Object* obj)
    {
        for (int effect = 0; effect < RADIATION_EFFECT_PRIMARY_STAT_COUNT; effect++) {
            const Stat stat = gRadiationEffectStats[effect];
            const int base = critterGetBaseStatWithTraitModifier(obj, stat);
            const int bonus = critterGetBonusStat(obj, stat);
            if (base + bonus < PRIMARY_STAT_MIN) {
                return true;
            }
        }
        return false;
    }

    bool chooseDeathFrmId(Object* critter, AnimationType anim, FrmId& outFrmId)
    {
        if (critterIsProne(critter)) {
            const AnimationType current = FrmId(critter).animationType();
            if (current != ANIM_FALL_BACK && current != ANIM_FALL_FRONT) {
                return false;
            }

            bool back = (current == ANIM_FALL_BACK);
            if (!back) {
                FrmId front = FrmId(critter, ANIM_FALL_FRONT_SF, critter->rotation + 1);
                back = !front.exist();
            }
            outFrmId = back
                ? FrmId(critter, ANIM_FALL_BACK_SF, critter->rotation + 1)
                : FrmId(critter, ANIM_FALL_FRONT_SF, critter->rotation + 1);
            return true;
        }

        if (anim < 0) {
            anim = LAST_SF_DEATH_ANIM;
        }
        if (anim > LAST_SF_DEATH_ANIM) {
            debugPrint("\nError: Critter Kill: death_frame out of range!");
            anim = LAST_SF_DEATH_ANIM;
        }

        FrmId frmId = FrmId(critter, anim, critter->rotation + 1);
        int violenceFixedFid = frmId.fid();
        _obj_fix_violence_settings(&violenceFixedFid);
        frmId = FrmId(violenceFixedFid);
        if (!frmId.exist()) {
            debugPrint("\nError: Critter Kill: Can't match fid!");
            frmId = FrmId(critter, ANIM_FALL_BACK_BLOOD_SF, critter->rotation + 1);
            violenceFixedFid = frmId.fid();
            _obj_fix_violence_settings(&violenceFixedFid);
            frmId = FrmId(violenceFixedFid);
        }
        outFrmId = frmId;
        return true;
    }

    int sneakFailureTime(int sneak)
    {
        if (sneak > 250) return 100;
        if (sneak > 200) return 120;
        if (sneak > 170) return 150;
        if (sneak > 135) return 200;
        if (sneak > 100) return 300;
        if (sneak > 80) return 400;
        return 600;
    }

    bool critterPreventsRest(Object* critter, bool mapDisallowsRest)
    {
        if (critter == gDude) {
            return false;
        }
        if ((critter->data.critter.combat.results & DAM_DEAD) != DAM_NONE) {
            return false;
        }
        if (critter->data.critter.combat.whoHitMe == gDude) {
            return true;
        }
        if (!mapDisallowsRest) {
            return false;
        }
        return critter->data.critter.combat.team != gDude->data.critter.combat.team;
    }

    void clearKnockedOutFlag(Object* obj)
    {
        obj->data.critter.combat.results &= ~(DAM_KNOCKED_OUT | DAM_KNOCKED_DOWN);
        obj->data.critter.combat.results |= DAM_KNOCKED_DOWN;
    }

} // namespace

int critterInit()
{
    dudeResetName();

    critter_kill_count_clear();

    if (!messageListInit(&gCritterMessageList)) {
        debugPrint("\nError: Initing critter name message file!");
        return -1;
    }

    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "%sscrname.msg", gGameMsgPath);

    if (!messageListLoad(&gCritterMessageList, path)) {
        debugPrint("\nError: Loading critter name message file!");
        return -1;
    }

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_SCRNAME, &gCritterMessageList);

    return 0;
}

void critterReset()
{
    dudeResetName();

    critter_kill_count_clear();
}

void critterExit()
{
    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_SCRNAME, nullptr);
    messageListFree(&gCritterMessageList);
}

int critterLoad(File* stream)
{
    if (fileReadInt32(stream, &_sneak_working) == -1) {
        return -1;
    }

    Proto* proto;
    protoGetProto(gDude, &proto);

    return protoCritterDataRead(stream, &(proto->critter.data));
}

int critterSave(File* stream)
{
    if (fileWriteInt32(stream, _sneak_working) == -1) {
        return -1;
    }

    Proto* proto;
    protoGetProto(gDude, &proto);

    return protoCritterDataWrite(stream, &(proto->critter.data));
}

void critterProtoDataCopy(CritterProtoData* dest, CritterProtoData* src)
{
    memcpy(dest, src, sizeof(CritterProtoData));
}

char* critterGetName(Object* obj)
{
    if (obj == gDude) {
        return gDudeName;
    }

    char* overrideName = sfallObjectNameGet(obj);
    if (overrideName != nullptr) {
        _name_critter = overrideName;
        return overrideName;
    }

    char* name = nameFromScript(obj);
    if (name == nullptr || *name == '\0') {
        name = protoGetName(obj);
    }

    _name_critter = name;

    return name;
}

int dudeSetName(const char* name)
{
    if (strlen(name) <= DUDE_NAME_MAX_LENGTH) {
        strncpy(gDudeName, name, DUDE_NAME_MAX_LENGTH);
        return 0;
    }

    return -1;
}

void dudeResetName()
{
    strncpy(gDudeName, "None", DUDE_NAME_MAX_LENGTH);
}

int critterGetHitPoints(Object* critter)
{
    return isCritter(critter) ? critter->data.critter.hp : 0;
}

int critterAdjustHitPoints(Object* critter, int hp)
{
    if (!isCritter(critter)) {
        return 0;
    }

    int maximumHp = critterGetStat(critter, STAT_MAXIMUM_HIT_POINTS);
    int newHp = critter->data.critter.hp + hp;

    critter->data.critter.hp = newHp;
    if (maximumHp >= newHp) {
        if (newHp <= 0 && (critter->data.critter.combat.results & DAM_DEAD) == DAM_NONE) {
            critterKill(critter, ANIM_INVALID, true);
        }
    } else {
        critter->data.critter.hp = maximumHp;
    }

    return 0;
}

int critterGetPoison(Object* critter)
{
    return isCritter(critter) ? critter->data.critter.poison : 0;
}

int critterAdjustPoison(Object* critter, int amount)
{
    if (critter != gDude) {
        return -1;
    }

    if (amount > 0) {
        amount -= amount * critterGetStat(critter, STAT_POISON_RESISTANCE) / 100;
    } else {
        if (gDude->data.critter.poison <= 0) {
            return 0;
        }
    }

    int newPoison = critter->data.critter.poison + amount;
    int messageId;
    if (newPoison > 0) {
        critter->data.critter.poison = newPoison;

        queueClearByEventType(EVENT_TYPE_POISON, nullptr);
        queueAddEvent(10 * (505 - 5 * newPoison), gDude, nullptr, EVENT_TYPE_POISON);

        messageId = (amount < 0) ? 3002 : 3000;
    } else {
        critter->data.critter.poison = 0;
        messageId = 3003;
    }

    showMiscMessage(messageId);

    if (critter == gDude) {
        indicatorBarRefresh();
    }

    return 0;
}

int poisonEventProcess(Object* obj, void* data)
{
    if (obj != gDude) {
        return 0;
    }

    critterAdjustPoison(obj, -2);
    critterAdjustHitPoints(obj, -1);

    interfaceRenderHitPoints(false);

    showMiscMessage(3001);

    int hitPoints = critterGetHitPoints(obj);
    if (hitPoints > 5) {
        return 0;
    }

    return 1;
}

int critterGetRadiation(Object* obj)
{
    return isCritter(obj) ? obj->data.critter.radiation : 0;
}

int critterAdjustRadiation(Object* obj, int amount)
{
    if (obj != gDude) {
        return -1;
    }

    amount = scriptHooks_AdjustRads(obj, amount);

    Proto* proto;
    protoGetProto(gDude, &proto);

    if (amount > 0) {
        amount -= critterGetStat(obj, STAT_RADIATION_RESISTANCE) * amount / 100;
        proto->critter.data.flags |= CRITTER_DUDE_RADIATED;
    }

    if (amount > 0) {
        Object* geigerCounter = findActiveGeigerCounter(gDude);
        if (geigerCounter != nullptr && miscItemIsOn(geigerCounter)) {
            showMiscMessage(amount > 5 ? 1009 : 1008);
        }
    }

    if (amount >= 10) {
        showMiscMessage(1007);
    }

    obj->data.critter.radiation += amount;
    if (obj->data.critter.radiation < 0) {
        obj->data.critter.radiation = 0;
    }

    if (obj == gDude) {
        indicatorBarRefresh();
    }

    return 0;
}

int critterCheckRadiationEvent(Object* obj)
{
    if (obj != gDude) {
        return 0;
    }

    Proto* proto;
    protoGetProto(obj, &proto);
    if ((proto->critter.data.flags & CRITTER_DUDE_RADIATED) == CRITTER_NONE) {
        return 0;
    }

    oldRadLevel = RADIATION_LEVEL_NONE;

    queueClearByEventType(EVENT_TYPE_RADIATION, _get_rad_damage_level);

    RadiationLevel radiationLevel = radiationLevelFromAmount(critterGetRadiation(obj));
    if (rollIsFailure(statRoll(obj, STAT_ENDURANCE, gRadiationEnduranceModifiers[radiationLevel], nullptr))) {
        radiationLevel++;
    }

    if (radiationLevel > oldRadLevel) {
        RadiationEvent* radiationEvent = (RadiationEvent*)internal_malloc(sizeof(*radiationEvent));
        if (radiationEvent == nullptr) {
            return 0;
        }

        radiationEvent->radiationLevel = radiationLevel;
        radiationEvent->isHealing = 0;
        queueAddEvent(GAME_TIME_TICKS_PER_HOUR * randomBetween(4, 18), obj, radiationEvent, EVENT_TYPE_RADIATION);
    }

    proto->critter.data.flags &= ~CRITTER_DUDE_RADIATED;

    return 0;
}

static int _get_rad_damage_level(Object* obj, void* data)
{
    RadiationEvent* radiationEvent = asRadiationEvent(data);

    oldRadLevel = radiationEvent->radiationLevel;

    return 0;
}

int radiationClearDamage(Object* obj, void* data)
{
    RadiationEvent* radiationEvent = asRadiationEvent(data);

    if (radiationEvent->isHealing) {
        radiationProcess(obj, radiationEvent->radiationLevel, true);
    }

    return 1;
}

void radiationProcess(Object* obj, RadiationLevel radiationLevel, bool isHealing)
{
    if (radiationLevel == RADIATION_LEVEL_NONE) {
        return;
    }

    if (obj == gDude) {
        showMiscMessage(isHealing ? 3003 : 1000 + (radiationLevel - 1));
    }

    applyRadiationEffects(obj, radiationLevel, isHealing);

    if (!isHealing
        && (obj->data.critter.combat.results & DAM_DEAD) == DAM_NONE
        && isKilledByRadiation(obj)) {
        critterKill(obj, ANIM_INVALID, 1);
    }

    if ((obj->data.critter.combat.results & DAM_DEAD) != DAM_NONE && obj == gDude) {
        MessageListItem messageListItem;
        messageListItem.num = 1006;
        if (messageListGetItem(&gMiscMessageList, &messageListItem)) {
            gameShowDeathDialog(messageListItem.text);
        }
    }
}

int radiationEventProcess(Object* obj, void* data)
{
    RadiationEvent* radiationEvent = asRadiationEvent(data);
    if (!radiationEvent->isHealing) {
        RadiationEvent* newRadiationEvent = (RadiationEvent*)internal_malloc(sizeof(*newRadiationEvent));
        if (newRadiationEvent != nullptr) {
            queueClearByEventType(EVENT_TYPE_RADIATION, radiationClearDamage);
            newRadiationEvent->radiationLevel = radiationEvent->radiationLevel;
            newRadiationEvent->isHealing = 1;
            queueAddEvent(GAME_TIME_TICKS_PER_DAY * 7, obj, newRadiationEvent, EVENT_TYPE_RADIATION);
        }
    }

    radiationProcess(obj, radiationEvent->radiationLevel, radiationEvent->isHealing);

    return 1;
}

int radiationEventRead(File* stream, void** dataPtr)
{
    RadiationEvent* radiationEvent = (RadiationEvent*)internal_malloc(sizeof(*radiationEvent));
    if (radiationEvent == nullptr) {
        return -1;
    }

    if (fileReadInt32Enum<RadiationLevel>(stream, &(radiationEvent->radiationLevel)) == -1) goto err;
    if (fileReadInt32(stream, &(radiationEvent->isHealing)) == -1) goto err;

    *dataPtr = radiationEvent;
    return 0;

err:

    internal_free(radiationEvent);
    return -1;
}

int radiationEventWrite(File* stream, void* data)
{
    RadiationEvent* radiationEvent = asRadiationEvent(data);

    if (fileWriteInt32Enum<RadiationLevel>(stream, radiationEvent->radiationLevel) == -1) return -1;
    if (fileWriteInt32(stream, radiationEvent->isHealing) == -1) return -1;

    return 0;
}

DamageType critterGetDamageType(Object* obj)
{
    Proto* proto = getCritterProto(ProtoId(obj));
    return proto != nullptr ? proto->critter.data.damageType : DAMAGE_TYPE_NORMAL;
}

static int critter_kill_count_clear()
{
    memset(gKillsByType, 0, sizeof(gKillsByType));
    return 0;
}

int killsIncByType(KillType killType)
{
    if (killTypeIsValid(killType)) {
        gKillsByType[killType]++;
        return 0;
    }

    return -1;
}

int killsGetByType(KillType killType)
{
    if (killTypeIsValid(killType)) {
        return gKillsByType[killType];
    }

    return 0;
}

int killsLoad(File* stream)
{
    if (fileReadInt32List(stream, gKillsByType, KILL_TYPE_DEFAULT_COUNT) == -1) {
        fileClose(stream);
        return -1;
    }

    return 0;
}

int killsSave(File* stream)
{
    if (fileWriteInt32List(stream, gKillsByType, KILL_TYPE_DEFAULT_COUNT) == -1) {
        fileClose(stream);
        return -1;
    }

    return 0;
}

KillType critterGetKillType(Object* obj)
{
    if (obj == gDude) {
        Gender gender = static_cast<Gender>(critterGetStat(obj, STAT_GENDER));
        if (gender == GENDER_FEMALE) {
            return KILL_TYPE_WOMAN;
        }
        return KILL_TYPE_MAN;
    }

    const ProtoId protoId(obj);
    if (protoId.objectType() != OBJ_TYPE_CRITTER) {
        return KILL_TYPE_INVALID;
    }

    Proto* proto;
    protoGetProto(protoId, &proto);

    return proto->critter.data.killType;
}

char* killTypeGetName(KillType killType)
{
    if (killTypeIsValid(killType)) {
        MessageListItem messageListItem;
        return getmsg(&gProtoMessageList, &messageListItem, 1450 + killType);
    }

    return empty;
}

char* killTypeGetDescription(KillType killType)
{
    if (killTypeIsValid(killType)) {
        MessageListItem messageListItem;
        return getmsg(&gProtoMessageList, &messageListItem, 1469 + killType);
    }

    return empty;
}

int critterHealByHours(Object* critter, int hours)
{
    if (!isCritter(critter)) {
        return -1;
    }

    if (critter->data.critter.hp < critterGetStat(critter, STAT_MAXIMUM_HIT_POINTS)) {
        critterAdjustHitPoints(critter, 14 * (hours / 3));
    }

    critter->data.critter.combat.maneuver &= ~CRITTER_MANUEVER_FLEEING;

    return 0;
}

static int _critterClearObjDrugs(Object* obj, void* data)
{
    return obj == _critterClearObj;
}

void critterKill(Object* critter, AnimationType anim, bool refreshRect)
{
    if (!isCritter(critter)) {
        return;
    }

    MapElevation elevation = critter->elevation;

    critter->data.critter.hp = 0;
    critter->data.critter.combat.results |= DAM_DEAD;

    partyMemberRemove(critter);
    scriptHooks_OnDeath(critter);

    Rect updatedRect;
    Rect tempRect;

    FrmId deathFrmId;
    if (chooseDeathFrmId(critter, anim, deathFrmId)) {
        objectSetFrame(critter, 0, &updatedRect);

        objectSetFrmId(critter, deathFrmId, &tempRect);
        rectUnion(&updatedRect, &tempRect, &updatedRect);
    }

    if (!critterFlagCheck(critter, CRITTER_FLAT)) {
        critter->flags |= OBJECT_NO_BLOCK;
        if ((critter->flags & OBJECT_FLAT) == OBJECT_NONE) {
            _obj_toggle_flat(critter, &tempRect);
            rectUnion(&updatedRect, &tempRect, &updatedRect);
        }
    }

    _obj_turn_off_light(critter, &tempRect);
    rectUnion(&updatedRect, &tempRect, &updatedRect);

    if (critter->sid != -1) {
        scriptRemove(critter->sid);
        critter->sid = -1;
    }

    _critterClearObj = critter;
    queueClearByEventType(EVENT_TYPE_DRUG, _critterClearObjDrugs);

    itemDestroyAllHidden(critter);

    if (refreshRect) {
        tileWindowRefreshRect(&updatedRect, elevation);
    }

    if (critter == gDude) {
        endgameSetupDeathEnding(ENDGAME_DEATH_ENDING_REASON_DEATH);
        _game_user_wants_to_quit = GAME_QUIT_REQUEST_MAIN_MENU;
    }
}

int critterGetExp(Object* critter)
{
    Proto* proto;
    protoGetProto(critter, &proto);
    return proto->critter.data.experience;
}

bool critterIsActive(Object* critter)
{
    if (!isCritter(critter)) {
        return false;
    }

    if ((critter->data.critter.combat.results & (DAM_KNOCKED_OUT | DAM_DEAD)) != 0) {
        return false;
    }

    if ((critter->data.critter.combat.results & (DAM_KNOCKED_OUT | DAM_DEAD | DAM_LOSE_TURN)) != 0) {
        return false;
    }

    return (critter->data.critter.combat.results & DAM_DEAD) == DAM_NONE;
}

bool critterIsDead(Object* critter)
{
    if (!isCritter(critter)) {
        return false;
    }

    if (critterGetStat(critter, STAT_CURRENT_HIT_POINTS) <= 0) {
        return true;
    }

    if ((critter->data.critter.combat.results & DAM_DEAD) != DAM_NONE) {
        return true;
    }

    return false;
}

bool critterIsCrippled(Object* critter)
{
    if (!isCritter(critter)) {
        return false;
    }

    return (critter->data.critter.combat.results & DAM_CRIP) != DAM_NONE;
}

bool critterIsProne(Object* critter)
{
    if (!isCritter(critter)) {
        return false;
    }

    AnimationType anim = FrmId(critter).animationType();

    return (critter->data.critter.combat.results & (DAM_KNOCKED_OUT | DAM_KNOCKED_DOWN)) != 0
        || (anim >= FIRST_KNOCKDOWN_AND_DEATH_ANIM && anim <= LAST_KNOCKDOWN_AND_DEATH_ANIM)
        || (anim >= FIRST_SF_DEATH_ANIM && anim <= LAST_SF_DEATH_ANIM);
}

BodyType critterGetBodyType(Object* critter)
{
    if (critter == nullptr) {
        debugPrint("\nError: critter_body_type: pobj was NULL!");
        return BODY_TYPE_BIPED;
    }

    Proto* proto = getCritterProto(ProtoId(critter));
    return proto != nullptr ? proto->critter.data.bodyType : BODY_TYPE_BIPED;
}

bool critterCanUseWeapon(Object* critter, Object* weapon, HitMode hitMode)
{
    if (critter == nullptr || weapon == nullptr || itemGetType(weapon) != ITEM_TYPE_WEAPON) {
        return false;
    }

    const int damageFlags = critter->data.critter.combat.results;
    if ((damageFlags & DAM_CRIP_ARM_ANY) == DAM_CRIP_ARM_ANY) {
        return false;
    }

    if ((damageFlags & DAM_CRIP_ARM_ANY) != DAM_NONE && weaponIsTwoHanded(weapon)) {
        return false;
    }

    Rotation rotation = critter->rotation + 1;
    WeaponAnimation animationCode = weaponGetAnimationCode(weapon);
    AnimationType weaponAnimationCode = weaponGetAnimationForHitMode(weapon, hitMode);
    const FrmId frmId = FrmId(critter, weaponAnimationCode, animationCode, rotation);
    return frmId.exist();
}

CritterFrmId critterBuildGorisFrmId(Object* critter, CritterFrameId frameId)
{
    if (critter == nullptr || frameId == CritterFrameId::Invalid) {
        return CritterFrameId::Invalid;
    }

    assert(ProtoId(critter) == CritterProtoTypeId::Goris);

    const FrmId frmId = FrmId(critter);

    return CritterFrmId(frameId, frmId.animationType(), frmId.weaponAnimation(), frmId.rotation());
}

int gcdLoad(const char* path)
{
    File* stream = fileOpen(path, "rb");
    if (stream == nullptr) {
        return -1;
    }

    Proto* proto;
    protoGetProto(gDude, &proto);

    int rc = -1;
    if (protoCritterDataRead(stream, &(proto->critter.data)) == -1) goto done;
    fileRead(gDudeName, DUDE_NAME_MAX_LENGTH, 1, stream);
    if (skillsLoad(stream) == -1) goto done;
    if (traitsLoad(stream) == -1) goto done;
    if (fileReadInt32(stream, &gCharacterEditorRemainingCharacterPoints) == -1) goto done;

    proto->critter.data.baseStats[STAT_DAMAGE_RESISTANCE_EMP] = 100;
    proto->critter.data.bodyType = BODY_TYPE_BIPED;
    proto->critter.data.experience = 0;
    proto->critter.data.killType = KILL_TYPE_MAN;
    rc = 0;

done:
    fileClose(stream);
    return rc;
}

int protoCritterDataRead(File* stream, CritterProtoData* critterData)
{
    if (fileReadInt32Enum<CritterFlags>(stream, &(critterData->flags)) == -1) return -1;
    if (fileReadInt32List(stream, critterData->baseStats, SAVEABLE_STAT_COUNT) == -1) return -1;
    if (fileReadInt32List(stream, critterData->bonusStats, SAVEABLE_STAT_COUNT) == -1) return -1;
    if (fileReadInt32List(stream, critterData->skills, SKILL_COUNT) == -1) return -1;
    if (fileReadInt32Enum<BodyType>(stream, &(critterData->bodyType)) == -1) return -1;
    if (fileReadInt32(stream, &(critterData->experience)) == -1) return -1;
    if (fileReadInt32Enum<KillType>(stream, &(critterData->killType)) == -1) return -1;

    if (fileReadInt32Enum<DamageType>(stream, &(critterData->damageType)) == -1) {
        critterData->damageType = DAMAGE_TYPE_NORMAL;
    }

    return 0;
}

int gcdSave(const char* path)
{
    File* stream = fileOpen(path, "wb");
    if (stream == nullptr) {
        return -1;
    }

    Proto* proto;
    protoGetProto(gDude, &proto);

    int rc = -1;
    if (protoCritterDataWrite(stream, &(proto->critter.data)) == -1) goto done;
    fileWrite(gDudeName, DUDE_NAME_MAX_LENGTH, 1, stream);
    if (skillsSave(stream) == -1) goto done;
    if (traitsSave(stream) == -1) goto done;
    if (fileWriteInt32(stream, gCharacterEditorRemainingCharacterPoints) == -1) goto done;
    rc = 0;

done:
    fileClose(stream);
    return rc;
}

int protoCritterDataWrite(File* stream, CritterProtoData* critterData)
{
    if (fileWriteInt32Enum<CritterFlags>(stream, critterData->flags) == -1) return -1;
    if (fileWriteInt32List(stream, critterData->baseStats, SAVEABLE_STAT_COUNT) == -1) return -1;
    if (fileWriteInt32List(stream, critterData->bonusStats, SAVEABLE_STAT_COUNT) == -1) return -1;
    if (fileWriteInt32List(stream, critterData->skills, SKILL_COUNT) == -1) return -1;
    if (fileWriteInt32Enum<BodyType>(stream, critterData->bodyType) == -1) return -1;
    if (fileWriteInt32(stream, critterData->experience) == -1) return -1;
    if (fileWriteInt32Enum<KillType>(stream, critterData->killType) == -1) return -1;
    if (fileWriteInt32Enum<DamageType>(stream, critterData->damageType) == -1) return -1;

    return 0;
}

void dudeDisableState(DudeState state)
{
    if (!setDudeFlag(state, false)) {
        return;
    }

    if (state == DUDE_STATE_SNEAKING) {
        queueRemoveEventsByType(gDude, EVENT_TYPE_SNEAK);
    }

    indicatorBarRefresh();
}

void dudeEnableState(DudeState state)
{
    if (!setDudeFlag(state, true)) {
        return;
    }

    if (state == DUDE_STATE_SNEAKING) {
        sneakEventProcess(nullptr, nullptr);
    }

    indicatorBarRefresh();
}

void dudeToggleState(DudeState state)
{
    if (!dudeStateIsValid(state)) {
        return;
    }

    if (dudeHasState(state)) {
        dudeDisableState(state);
    } else {
        dudeEnableState(state);
    }
}

bool dudeHasState(DudeState state)
{
    if (!dudeStateIsValid(state)) {
        return false;
    }

    if (state == DUDE_STATE_POISONED) {
        return critterGetPoison(gDude) > POISON_INDICATOR_THRESHOLD;
    }
    if (state == DUDE_STATE_RADIATED) {
        return critterGetRadiation(gDude) > RADATION_INDICATOR_THRESHOLD;
    }

    const CritterFlags flags = dudeStateToFlag(state);
    if (flags == CRITTER_NONE) {
        return false;
    }

    Proto* proto = nullptr;
    if (protoGetProto(gDude, &proto) == -1) {
        return false;
    }

    return (proto->critter.data.flags & flags) != CRITTER_NONE;
}

int sneakEventProcess(Object* obj, void* data)
{
    int time;
    const int sneak = skillGetValue(gDude, SKILL_SNEAK);
    if (rollIsFailure(skillRoll(gDude, SKILL_SNEAK, 0, nullptr))) {
        time = sneakFailureTime(sneak);
        _sneak_working = false;
    } else {
        time = 600;
        _sneak_working = true;
    }

    queueAddEvent(time, gDude, nullptr, EVENT_TYPE_SNEAK);

    return 0;
}

int critterDisableSneak(Object* obj, void* data)
{
    dudeDisableState(DUDE_STATE_SNEAKING);
    return 1;
}

bool dudeIsSneaking()
{
    if (dudeHasState(DUDE_STATE_SNEAKING)) {
        return _sneak_working;
    }

    return false;
}

int knockoutEventProcess(Object* obj, void* data)
{
    if ((obj->data.critter.combat.results & DAM_DEAD) != DAM_NONE) {
        return 0;
    }

    const bool wasKnockedOut = (obj->data.critter.combat.results & DAM_KNOCKED_OUT) != DAM_NONE;
    clearKnockedOutFlag(obj);

    if (isInCombat()) {
        obj->data.critter.combat.maneuver |= CRITTER_MANEUVER_ENGAGING;
        if (wasKnockedOut) {
            obj->data.critter.combat.results |= DAM_KNOCKOUT_WOKEN;
        }
    } else if (mapExitScriptsRunning()) {
        obj->data.critter.combat.results &= ~(DAM_KNOCKED_OUT | DAM_KNOCKED_DOWN);

        const FrmId frmId = FrmId(obj, ANIM_STAND, obj->rotation + 1);
        objectSetFrmId(obj, frmId, nullptr);
    } else {
        _dude_standup(obj);
    }

    return 0;
}

int knockoutClear(Object* obj, void* data)
{
    if (isCritter(obj) && (obj->data.critter.combat.results & DAM_DEAD) == DAM_NONE) {
        obj->data.critter.combat.results &= ~DAM_KNOCKED_OUT;
        obj->data.critter.combat.results |= DAM_KNOCKED_DOWN;
    }

    return 1;
}

int critterSetWhoHitMe(Object* critter, Object* hitMe)
{
    if (critter == nullptr) {
        return -1;
    }

    if (hitMe != nullptr && FrmId(hitMe).objectType() != OBJ_TYPE_CRITTER) {
        return -1;
    }

    if (isCritter(critter)) {
        if (hitMe == nullptr || critter->data.critter.combat.team != hitMe->data.critter.combat.team || (rollIsFailure(statRoll(critter, STAT_INTELLIGENCE, -1, nullptr)) && (!objectIsPartyMember(critter) || !objectIsPartyMember(hitMe)))) {
            critter->data.critter.combat.whoHitMe = hitMe;
            if (hitMe == gDude) {
                reactionSetValue(critter, -3);
            }
        }
    }

    return 0;
}

bool critterCanDudeRest()
{
    if (wmRestModeIsDisabled()) {
        return false;
    }

    const bool mapDisallowsRest = !wmMapCanRestHere(gElevation);
    if (mapDisallowsRest && wmRestModeIsStrict()) {
        return false;
    }

    Object** critterList = nullptr;
    const int critterListLength = objectListCreate(-1, gElevation, OBJ_TYPE_CRITTER, &critterList);

    bool result = true;
    for (int index = 0; index < critterListLength; index++) {
        if (critterPreventsRest(critterList[index], mapDisallowsRest)) {
            result = false;
            break;
        }
    }

    if (critterListLength != 0) {
        objectListFree(critterList);
    }

    return result;
}

int critterGetMovementPointCostAdjustedForCrippledLegs(Object* critter, int distance)
{
    if (!isCritter(critter)) {
        return 0;
    }

    int flags = critter->data.critter.combat.results;
    int actionPoints = 0;
    if ((flags & DAM_CRIP_LEG_LEFT) != DAM_NONE && (flags & DAM_CRIP_LEG_RIGHT) != DAM_NONE) {
        actionPoints = 8 * distance;
    } else if ((flags & DAM_CRIP_LEG_ANY) != DAM_NONE) {
        actionPoints = 4 * distance;
    } else {
        actionPoints = distance;
    }

    return scriptHooks_MoveCost(critter, distance, actionPoints);
}

bool critterIsEncumbered(Object* critter)
{
    int maxWeight = critterGetStat(critter, STAT_CARRY_WEIGHT);
    int currentWeight = objectGetInventoryWeight(critter);
    return maxWeight < currentWeight;
}

bool critterIsFleeing(Object* critter)
{
    return critter != nullptr
        ? (critter->data.critter.combat.maneuver & CRITTER_MANUEVER_FLEEING) != CRITTER_MANEUVER_NONE
        : false;
}

bool critterFlagCheck(const ProtoId& protoId, CritterFlags flag)
{
    Proto* proto = getCritterProto(protoId);
    return proto != nullptr && (proto->critter.data.flags & flag) != CRITTER_NONE;
}

void critterFlagSet(const ProtoId& protoId, CritterFlags flag)
{
    Proto* proto = getCritterProto(protoId);
    if (proto != nullptr) {
        proto->critter.data.flags |= flag;
    }
}

void critterFlagUnset(const ProtoId& protoId, CritterFlags flag)
{
    Proto* proto = getCritterProto(protoId);
    if (proto != nullptr) {
        proto->critter.data.flags &= ~flag;
    }
}

} // namespace fallout
