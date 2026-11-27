#ifndef PARTY_MEMBER_H
#define PARTY_MEMBER_H

#include <vector>

#include "combat_ai_defs.h"
#include "config.h"
#include "db.h"
#include "obj_types.h"
#include "proto_types.h"
#include "scripts.h"
#include "skill_defs.h"

namespace fallout {

constexpr int kPartyMemberLookupByName = 0;

extern int gPartyMemberDescriptionsLength;
extern std::vector<ProtoId> gPartyMemberProtoIds;

int partyMemberParseConfig(Config* config, bool reindex = false);
int partyMembersInit();
void partyMembersReset();
void partyMembersExit();
int partyMemberAdd(Object* object);
int partyMemberRemove(Object* object);
int _partyMemberPrepSave();
int _partyMemberUnPrepSave();
int partyMembersSave(File* stream);
int _partyMemberPrepLoad();
int _partyMemberRecoverLoad();
int partyMembersLoad(File* stream);
void _partyMemberClear();
int _partyMemberSyncPosition();
int _partyMemberRestingHeal(int hours);
Object* partyMemberFindByProtoId(const ProtoId& protoId);
bool _isPotentialPartyMember(Object* object);
bool objectIsPartyMember(Object* object);
bool partyMemberProtoIdCanEquipArmor(const ProtoId& protoId);
int _getPartyMemberCount();
int _partyMemberPrepItemSaveAll();
int partyMemberGetCurrentLevel(Object* object);
Skill partyMemberGetBestSkill(Object* object);
Object* partyMemberGetBestInSkill(Skill skill, bool (*isEligible)(Object*, Skill) = nullptr);
int partyGetBestSkillValue(Skill skill);
void _partyMemberSaveProtos();
bool partyMemberSupportsDisposition(Object* object, Disposition disposition);
bool partyMemberSupportsAreaAttackMode(Object* object, AreaAttackMode areaAttackMode);
bool partyMemberSupportsRunAwayMode(Object* object, RunAwayMode runAwayMode);
bool partyMemberSupportsBestWeapon(Object* object, BestWeapon bestWeapon);
bool partyMemberSupportsDistance(Object* object, DistanceMode distanceMode);
bool partyMemberSupportsAttackWho(Object* object, AttackWho attackWho);
bool partyMemberSupportsChemUse(Object* object, ChemUse chemUse);
int _partyMemberIncLevels();
bool partyMemberEngineLevelUpEnabled();
void partyMemberSetEngineLevelUpEnabled(bool enabled);
bool partyIsAnyoneCanBeHealedByRest();
int partyGetMaxWoundToHealByRest();
int partyMemberGetNpcLevel(int pid, const char* name = nullptr);
int partyMemberIncNpcLevel(int pid, const char* name = nullptr);
std::vector<Object*> get_all_party_members_objects(bool include_hidden);

} // namespace fallout

#endif /* PARTY_MEMBER_H */
