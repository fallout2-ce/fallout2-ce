#ifndef CRITTER_H
#define CRITTER_H

#include "animation_defs.h"
#include "art.h"
#include "art_defs.h"
#include "combat_defs.h"
#include "db.h"
#include "obj_types.h"
#include "proto_types.h"

namespace fallout {

// Radiation levels.
//
// The names of levels are taken from Fallout 3, comments from Fallout 2.
enum RadiationLevel : int {
    // Very nauseous.
    RADIATION_LEVEL_NONE,

    // Slightly fatigued.
    RADIATION_LEVEL_MINOR,

    // Vomiting does not stop.
    RADIATION_LEVEL_ADVANCED,

    // Hair is falling out.
    RADIATION_LEVEL_CRITICAL,

    // Skin is falling off.
    RADIATION_LEVEL_DEADLY,

    // Intense agony.
    RADIATION_LEVEL_FATAL,

    // The number of radiation levels.
    RADIATION_LEVEL_COUNT,
};

inline RadiationLevel operator++(RadiationLevel& e, int)
{
    RadiationLevel result = e;
    e = static_cast<RadiationLevel>(static_cast<int>(e) + 1);
    return result;
}

const CritterFrameId kGorisCombatBaseFrameId = CritterFrameId(100);
const CritterFrameId kGorisRobeBaseFrameId = CritterFrameId(99);

int critterInit();
void critterReset();
void critterExit();
int critterLoad(File* stream);
int critterSave(File* stream);
char* critterGetName(Object* obj);
void critterProtoDataCopy(CritterProtoData* dest, CritterProtoData* src);
int dudeSetName(const char* name);
void dudeResetName();
int critterGetHitPoints(Object* critter);
int critterAdjustHitPoints(Object* critter, int hp);
int critterGetPoison(Object* critter);
// [hitPointsDamage] is set only for the poison timer; HOOK_ADJUSTPOISON can change it.
int critterAdjustPoison(Object* obj, int amount, int* hitPointsDamage = nullptr);
int poisonEventProcess(Object* obj, void* data);
int critterGetRadiation(Object* critter);
int critterAdjustRadiation(Object* obj, int amount);
int critterCheckRadiationEvent(Object* critter);
int radiationClearDamage(Object* obj, void* data);
void radiationProcess(Object* obj, RadiationLevel radiationLevel, bool direction);
int radiationEventProcess(Object* obj, void* data);
int radiationEventRead(File* stream, void** dataPtr);
int radiationEventWrite(File* stream, void* data);
DamageType critterGetDamageType(Object* critter);
int killsIncByType(KillType killType);
int killsModByType(KillType killType, int amount);
int killsGetByType(KillType killType);
int killsLoad(File* stream);
int killsSave(File* stream);
KillType critterGetKillType(Object* critter);
char* killTypeGetName(KillType killType);
char* killTypeGetDescription(KillType killType);
int critterHealByHours(Object* obj, int hours);
void critterKill(Object* critter, AnimationType anim, bool refreshRect);
int critterGetExp(Object* critter);
bool critterIsActive(Object* critter);
bool critterIsDead(Object* critter);
bool critterIsCrippled(Object* critter);
bool critterIsProne(Object* critter);
BodyType critterGetBodyType(Object* critter);
// Checks physical/art capability only. Callers that expose weapon usability
// decisions must still call scriptHooks_CanUseWeapon with the final result.
bool critterCanUseWeapon(Object* critter, Object* weapon, HitMode hitMode);
CritterFrmId critterBuildGorisFrmId(Object* critter, CritterFrameId frameId);
int gcdLoad(const char* path);
int protoCritterDataRead(File* stream, CritterProtoData* critterData);
int gcdSave(const char* path);
int protoCritterDataWrite(File* stream, CritterProtoData* critterData);
void dudeDisableState(DudeState state);
void dudeEnableState(DudeState state);
void dudeToggleState(DudeState state);
bool dudeHasState(DudeState state);
int sneakEventProcess(Object* obj, void* data);
int critterDisableSneak(Object* obj, void* data);
bool dudeIsSneaking();
int knockoutEventProcess(Object* obj, void* data);
int knockoutClear(Object* obj, void* data);
int critterSetWhoHitMe(Object* critter, Object* hitMe);
bool critterCanDudeRest();
int critterGetMovementPointCostAdjustedForCrippledLegs(Object* critter, int distance);
bool critterIsEncumbered(Object* critter);
bool critterIsFleeing(Object* critter);
bool critterFlagCheck(const ProtoId& protoId, CritterFlags flag);
void critterFlagSet(const ProtoId& protoId, CritterFlags flag);
void critterFlagUnset(const ProtoId& protoId, CritterFlags flag);

} // namespace fallout

#endif /* CRITTER_H */
