// Run from the repository root on macOS:
// clang++ -std=c++17 -ffunction-sections -fdata-sections -Isrc \
//   -I/opt/homebrew/include/SDL2 -Ithird_party/lodepng \
//   tests/critter_skill_mods_test.cc -Wl,-dead_strip \
//   -o /tmp/critter_skill_mods_test && /tmp/critter_skill_mods_test
#include "../src/skill.cc"

#include <cstdio>
#include <vector>

namespace fallout {
Object* gDude;
Settings settings;
static Proto testProto {};
static std::vector<int> rollChances;
static int points = 100;

int scriptsSetUniqueObjectId(Object* obj)
{
    if (obj->id < OBJECT_ID_UNIQUE_START) {
        obj->id += OBJECT_ID_UNIQUE_START;
    }
    return obj->id;
}
int protoGetProto(const ProtoId&, Proto** proto) { *proto = &testProto; return 0; }
int critterGetStat(Object*, Stat) { return 5; }
int perkGetRank(Object*, Perk) { return 0; }
int perkGetSkillModifier(Object*, Skill) { return 0; }
int traitGetSkillModifier(Skill) { return 0; }
int pcGetStat(PcStat) { return points; }
int pcSetStat(PcStat, int value) { points = value; return 0; }
int debugPrint(const char*, ...) { return 0; }
int scriptHooks_Steal(Object*, Object*, Object*, bool, int, int*) { return -1; }
int itemGetSize(Object*) { return 0; }
bool _is_hit_from_front(const Object*, const Object*) { return false; }
bool objectIsPartyMember(Object*) { return false; }
Roll randomRoll(int chance, int, int*, RollCheckEvent)
{
    rollChances.push_back(chance);
    return Roll::CriticalSuccess;
}
bool messageListGetItem(MessageList*, MessageListItem*) { return false; }
char* objectGetName(Object*) { return nullptr; }
void displayMonitorAddMessage(const char*) {}
}

int main()
{
    using namespace fallout;
    Object player {};
    player.pid = 0x01000001;
    player.id = 1;
    Object npc = player;
    npc.id = 2;
    Object other = player;
    other.id = 3;
    gDude = &player;
    skillsInitDefaults();
    skillsReset();
    settings.preferences.game_difficulty = GAME_DIFFICULTY_NORMAL;
    testProto.critter.data.skills[SKILL_SMALL_GUNS] = 400;

    skillSetMaximum(10);
    assert(skillGetValue(&npc, SKILL_SMALL_GUNS) == 10);
    skillSetCritterMaximum(&npc, 400);
    assert(skillGetValue(&npc, SKILL_SMALL_GUNS) == 400);
    assert(skillGetValue(&other, SKILL_SMALL_GUNS) == 10);
    int id = npc.id;
    skillSetCritterMaximum(&npc, 7);
    assert(npc.id == id);
    assert(skillGetValue(&npc, SKILL_SMALL_GUNS) == 7);
    // Entries follow the ID across map object reconstruction, not the pointer.
    Object reconstructed = npc;
    assert(skillGetValue(&reconstructed, SKILL_SMALL_GUNS) == 7);

    skillSetCritterMaximum(&player, 20);
    assert(skillAdd(&player, SKILL_SMALL_GUNS) == -3);
    assert(skillAddForce(&player, SKILL_SMALL_GUNS) == -3);
    testProto.critter.data.skills[SKILL_SMALL_GUNS] = 0;
    skillSetMaximum(0);
    skillSetCritterMaximum(&player, 100);
    assert(skillAdd(&player, SKILL_SMALL_GUNS) == 0);
    assert(skillAddForce(&player, SKILL_SMALL_GUNS) == 0);

    // Negative caps are accepted, while genuinely negative skills bypass caps.
    skillSetCritterMaximum(&npc, -5);
    assert(skillGetValue(&npc, SKILL_SMALL_GUNS) == -5);
    testProto.critter.data.skills[SKILL_SMALL_GUNS] = -128;
    int negativeSkill = skillGetValue(&npc, SKILL_SMALL_GUNS);
    assert(negativeSkill < -5);
    skillSetCritterMaximum(&npc, -999);
    assert(skillGetValue(&npc, SKILL_SMALL_GUNS) == negativeSkill);

    // Exercise the actual stealing path and inspect the chance sent to RNG.
    skillsReset();
    Object target {};
    Object item {};
    int xp;
    _gStealCount = 1;
    auto stealChance = [&](Object* thief) {
        rollChances.clear();
        skillsPerformStealing(thief, &target, &item, 1, false, &xp);
        assert(rollChances.size() == 1);
        return rollChances.front();
    };
    int base = skillGetValue(&npc, SKILL_STEAL);
    assert(stealChance(&npc) == base);
    skillSetCritterPickpocketModifier(&npc, 100, 20);
    assert(stealChance(&npc) == base + 20);
    assert(stealChance(&other) == base);
    skillSetBasePickpocketModifier(100, 10);
    assert(stealChance(&other) == base + 10);
    assert(stealChance(&npc) == base + 20);
    skillSetBasePickpocketModifier(12, 100);
    assert(stealChance(&other) == 12);
    assert(stealChance(&npc) == base + 20);
    skillSetBasePickpocketModifier(100, -50);
    assert(stealChance(&other) == base - 50);
    skillSetBasePickpocketModifier(-5, 0);
    assert(stealChance(&other) == -5);
    // The max-only setter clears the global bonus and clamps to 0..999.
    skillSetPickpocketMaximum(-1);
    assert(stealChance(&other) == 0);
    skillSetBasePickpocketModifier(100, 20);
    skillSetPickpocketMaximum(100);
    assert(stealChance(&other) == base);
    assert(stealChance(&npc) == base + 20);
    skillSetCritterPickpocketModifier(&npc, 12, 100);
    assert(stealChance(&npc) == 12);
    skillSetCritterPickpocketModifier(&npc, 100, -50);
    assert(stealChance(&npc) == base - 50);
    skillSetCritterPickpocketModifier(&npc, 100, 500);
    assert(stealChance(&npc) == 100);
    assert(stealChance(&reconstructed) == 100);

    // Apply the bonus before the final cap, without an intermediate 95% cap.
    testProto.critter.data.skills[SKILL_STEAL] = 200;
    int highBase = skillGetValue(&npc, SKILL_STEAL);
    skillSetCritterPickpocketModifier(&npc, 100, -150);
    assert(stealChance(&npc) == highBase - 150);
    assert(stealChance(&other) == 100);

    // Recruitment changes the object's ID; move both overrides to that ID.
    testProto.critter.data.skills[SKILL_SMALL_GUNS] = 400;
    skillSetCritterMaximum(&npc, 42);
    int oldId = npc.id;
    skillsUpdateCritterId(oldId, 18001);
    npc.id = 18001;
    assert(skillGetValue(&npc, SKILL_SMALL_GUNS) == 42);
    assert(stealChance(&npc) == 42 - 150);
    assert(skillGetValue(&reconstructed, SKILL_SMALL_GUNS) == 300);
    assert(stealChance(&reconstructed) == 100);
    skillsUpdateCritterId(npc.id, npc.id);
    assert(skillGetValue(&npc, SKILL_SMALL_GUNS) == 42);
    assert(stealChance(&npc) == 42 - 150);

    skillSetBasePickpocketModifier(100, -150);
    assert(stealChance(&other) == highBase - 150);
    skillSetBasePickpocketModifier(1500, 2000);
    assert(stealChance(&other) == 1500);
    skillSetPickpocketMaximum(2000);
    skillSetCritterMaximum(&other, 2000);
    testProto.critter.data.skills[SKILL_STEAL] = 2000;
    assert(stealChance(&other) == 999);
    skillSetBasePickpocketModifier(1, -1000);

    skillSetMaximum(0);
    skillSetCritterMaximum(&npc, 4);
    skillSetCritterMaximum(&player, 5);
    skillsReset();
    assert(stealChance(&npc) == 95);
    testProto.critter.data.skills[SKILL_SMALL_GUNS] = 400;
    assert(skillGetValue(&npc, SKILL_SMALL_GUNS) == 300);
    assert(skillGetValue(&player, SKILL_SMALL_GUNS) == 300);
    std::puts("critter skill mods tests passed");
}
