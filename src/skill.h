#ifndef SKILL_H
#define SKILL_H

#include "art.h"
#include "db.h"
#include "enums.h"
#include "obj_types.h"
#include "proto_types.h"

namespace fallout {

extern int _gIsSteal;
extern int _gStealCount;
extern int _gStealSize;

enum class SkillStealResult {
    Caught = 0,
    Success = 1,
    Fail = 2,
};

int skillsInit();
void skillsReset();
void skillsExit();
int skillsLoad(File* stream);
int skillsSave(File* stream);
void protoCritterDataResetSkills(CritterProtoData* data);
void skillsSetTagged(Skill* skills, int count);
void skillsGetTagged(Skill* skills, int count);
bool skillIsTagged(Skill skill);
int skillGetValue(Object* critter, Skill skill);
void skillSetMaximum(int maximum);
void skillSetCritterMaximum(Object* critter, int maximum);
void skillSetCritterPickpocketModifier(Object* critter, int maximum, int modifier);
void skillSetBasePickpocketModifier(int maximum, int modifier);
void skillSetPickpocketMaximum(int maximum);
void skillsUpdateCritterId(int oldId, int newId);
int skillGetDefaultValue(Skill skill);
int skillAdd(Object* critter, Skill skill);
int skillAddForce(Object* critter, Skill skill);
int skillsGetCost(int skillValue);
int skillSub(Object* critter, Skill skill);
int skillSubForce(Object* critter, Skill skill);
Roll skillRoll(Object* critter, Skill skill, int modifier, int* howMuch);
char* skillGetName(Skill skill);
char* skillGetDescription(Skill skill);
char* skillGetAttributes(Skill skill);
SkillDexFrmId skillGetFrmId(Skill skill);
int skillUse(Object* obj, Object* target, Skill skill, int skillBonus);
SkillStealResult skillsPerformStealing(Object* thief, Object* target, Object* item, int quantity, bool isPlanting, int* xpOverride);
int skillGetGameDifficultyModifier(Skill skill);
int skillUpdateLastUse(Skill skill);
int skillsUsageSave(File* stream);
int skillsUsageLoad(File* stream);
char* skillsGetGenericResponse(Object* critter, bool isDude);

} // namespace fallout

#endif /* SKILL_H */
