// clang++ -std=c++17 -Isrc -I/opt/homebrew/include/SDL2 -Ithird_party/lodepng
//   -ffunction-sections -fdata-sections tests/script_hooks_dispatch_test.cc
//   -Wl,-dead_strip -o /tmp/script_hooks_dispatch_test && /tmp/script_hooks_dispatch_test
//
// Calls the hook functions with fake scripts: dispatch order, arguments passed to
// a script and what each return value does.
#include "../src/sfall_script_hooks.cc"

#include <cassert>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <vector>

static std::map<fallout::Program*, std::function<void(fallout::Program*)>> scripts;

namespace fallout {

int Program::procedureCount() const { return 8; }
void programExecuteProcedure(Program* program, int) { scripts.at(program)(program); }
int debugPrint(const char*, ...) { return 0; }
bool testAgentIsActive() { return false; }
void testAgentHandleHook(int, int, const char*, const char*) { }

// Same behaviour as interpreter.cc, which is too large to link here. Strings
// are not stored in a program: every string reads as "custom_sfx".
ProgramValue::ProgramValue() : ProgramValue(0) { }
ProgramValue::ProgramValue(int value) { opcode = VALUE_TYPE_INT; integerValue = value; }
ProgramValue::ProgramValue(Object* value) { opcode = VALUE_TYPE_PTR; pointerValue = value; }
ProgramValue::ProgramValue(Attack* value) { opcode = VALUE_TYPE_PTR; pointerValue = value; }
bool ProgramValue::isInt() const { return opcode == VALUE_TYPE_INT; }
bool ProgramValue::isString() const { return opcode == VALUE_TYPE_STRING; }
bool ProgramValue::isPointer() const { return opcode == VALUE_TYPE_PTR; }
int ProgramValue::asInt() const { return isInt() ? integerValue : 0; }
Object* ProgramValue::asObject() const { return isPointer() ? static_cast<Object*>(pointerValue) : nullptr; }
const char* ProgramValue::asString(Program*) const { return "custom_sfx"; }
ProgramValue programMakeString(Program*, const char*) { return ProgramValue(0); }

} // namespace fallout

using namespace fallout;

static int arg(int index)
{
    return ScriptHookCall::current()->getArgAt(index, nullptr).asInt();
}

static void ret(Program* program, int value)
{
    ScriptHookCall::current()->addReturnValueFromScript(program, ProgramValue(value));
}

// Replaces all registered hooks with one script for [type].
static Program script {};
static void use(HookType type, std::function<void(Program*)> body)
{
    scriptHooksClear();
    scripts[&script] = body;
    assert(scriptHooksRegister(&script, type, 1));
}

static void testOrder()
{
    Program first {}, second {}, specFirst {}, specSecond {};
    std::vector<std::string> order;
    scripts[&first] = [&](Program*) { order.push_back("first"); };
    scripts[&second] = [&](Program* p) { order.push_back("second"); ret(p, 7); };
    scripts[&specFirst] = [&](Program*) { order.push_back("spec first"); };
    scripts[&specSecond] = [&](Program*) { order.push_back("spec second"); };

    scriptHooksClear();
    assert(scriptHooksRegister(&specFirst, HOOK_ADJUSTPOISON, 1, true));
    assert(scriptHooksRegister(&first, HOOK_ADJUSTPOISON, 1));
    assert(scriptHooksRegister(&specSecond, HOOK_ADJUSTPOISON, 1, true));
    assert(scriptHooksRegister(&second, HOOK_ADJUSTPOISON, 1));

    // Normal hooks last registered first, then register_hook_proc_spec in order.
    // A later script that returns nothing keeps the earlier return.
    assert(scriptHooks_AdjustPoison(nullptr, 5, nullptr) == 7);
    assert((order == std::vector<std::string> { "second", "first", "spec first", "spec second" }));
}

static void testSimpleValues()
{
    use(HOOK_ADJUSTPOISON, [](Program* p) { assert(arg(1) == 5 && arg(2) == 0); ret(p, 2); });
    assert(scriptHooks_AdjustPoison(nullptr, 5, nullptr) == 2);

    // Poison damage: arg2 is the damage, only a negative second return changes it.
    int hitPoints = -1;
    use(HOOK_ADJUSTPOISON, [](Program* p) { assert(arg(2) == -1); ret(p, -2); ret(p, -5); });
    assert(scriptHooks_AdjustPoison(nullptr, -2, &hitPoints) == -2 && hitPoints == -5);
    use(HOOK_ADJUSTPOISON, [](Program* p) { ret(p, -2); ret(p, 3); });
    scriptHooks_AdjustPoison(nullptr, -2, &hitPoints);
    assert(hitPoints == -5);

    use(HOOK_ROLLCHECK, [](Program* p) {
        assert(arg(0) == 1 && arg(2) == 50 && arg(3) == 3 && arg(4) == 20);
        ret(p, static_cast<int>(Roll::CriticalSuccess));
    });
    assert(scriptHooks_RollCheck(1, Roll::Failure, 50, 3, 20) == Roll::CriticalSuccess);
    use(HOOK_ROLLCHECK, [](Program* p) { ret(p, 99); });
    assert(scriptHooks_RollCheck(1, Roll::Failure, 50, 3, 20) == Roll::Failure);

    int intensity = 100, radius = 4;
    use(HOOK_SETLIGHTING, [](Program* p) { ret(p, 200); });
    scriptHooks_SetLighting(nullptr, &intensity, &radius);
    assert(intensity == 200 && radius == 4);
    Object* lamp = reinterpret_cast<Object*>(&intensity);
    use(HOOK_SETLIGHTING, [](Program* p) { ret(p, 300); ret(p, 6); });
    scriptHooks_SetLighting(lamp, &intensity, &radius);
    assert(intensity == 300 && radius == 6);
    // Map light has no radius, negative values become 0.
    use(HOOK_SETLIGHTING, [](Program* p) { assert(arg(0) == -1); ret(p, -9); ret(p, 2); });
    scriptHooks_SetLighting(nullptr, &intensity, &radius);
    assert(intensity == 0 && radius == 6);

    int working = 1, duration = 600;
    use(HOOK_SNEAK, [](Program* p) { assert(arg(0) == 1 && arg(1) == 600); ret(p, 0); ret(p, -1); });
    scriptHooks_Sneak(&working, &duration, nullptr);
    assert(working == 0 && duration == 600);
    use(HOOK_SNEAK, [](Program* p) { ret(p, 5); ret(p, 50); });
    scriptHooks_Sneak(&working, &duration, nullptr);
    assert(working == 1 && duration == 50);

    int speed = 3, fuel = 100;
    use(HOOK_CARTRAVEL, [](Program* p) { ret(p, -1); ret(p, 10); });
    scriptHooks_CarTravel(&speed, &fuel);
    assert(speed == 3 && fuel == 10);
}

static void testObjects()
{
    Object attacker {}, one {}, two {}, three {};
    attacker.pid = one.pid = two.pid = three.pid = -1;

    use(HOOK_ONEXPLOSION, [](Program* p) { ret(p, 0); });
    assert(scriptHooks_OnExplosion(0, &attacker, 10, 11, &one, &two, false) == nullptr);
    use(HOOK_ONEXPLOSION, [](Program*) { assert(arg(2) == 10 && arg(3) == 11 && arg(6) == 1); });
    assert(scriptHooks_OnExplosion(0, &attacker, 10, 11, &one, &two, true) == &one);

    use(HOOK_BESTWEAPON, [&](Program* p) { ScriptHookCall::current()->addReturnValueFromScript(p, ProgramValue(&two)); });
    assert(scriptHooks_BestWeapon(&attacker, &one, &two, nullptr, &one) == &two);

    Object* targets[4] = { &one, &two, &three, nullptr };
    use(HOOK_FINDTARGET, [&](Program* p) {
        ret(p, -1);
        ret(p, 0);
        ScriptHookCall::current()->addReturnValueFromScript(p, ProgramValue(&one));
    });
    scriptHooks_FindTarget(&attacker, targets);
    assert(targets[0] == &one && targets[1] == nullptr && targets[2] == &one && targets[3] == nullptr);

    use(HOOK_TARGETOBJECT, [](Program* p) { ret(p, -1); });
    assert(scriptHooks_TargetObject(1, true, &one) == nullptr);
    use(HOOK_TARGETOBJECT, [&](Program* p) { ScriptHookCall::current()->addReturnValueFromScript(p, ProgramValue(&two)); });
    assert(scriptHooks_TargetObject(0, true, &one) == &two);
    use(HOOK_TARGETOBJECT, [](Program*) { });
    assert(scriptHooks_TargetObject(1, true, &one) == &two); // hover return kept for the click
    assert(scriptHooks_TargetObject(1, true, &one) == &one);

    Attack attack {};
    attack.attacker = &attacker;
    int damage = 12;
    use(HOOK_SUBCOMBATDAMAGE, [](Program* p) {
        assert(ScriptHookCall::current()->numArgs() == 12 && arg(4) == 1 && arg(10) == 12);
        ret(p, 30);
    });
    assert(scriptHooks_SubCombatDamage(&attack, &one, 1, 2, 3, 4, 2, 100, &damage) && damage == 30);
    use(HOOK_SUBCOMBATDAMAGE, [](Program*) { });
    assert(!scriptHooks_SubCombatDamage(&attack, &one, 1, 2, 3, 4, 2, 100, &damage) && damage == 30);
}

static void testSoundAndDeath()
{
    char name[32] = "vanilla";
    use(HOOK_BUILDSFXWEAPON, [](Program*) { });
    scriptHooks_BuildSfxWeapon(1, nullptr, HIT_MODE_PUNCH, nullptr, name, sizeof(name));
    assert(strcmp(name, "vanilla") == 0);
    use(HOOK_BUILDSFXWEAPON, [](Program* p) {
        ProgramValue value;
        value.opcode = VALUE_TYPE_STRING;
        value.integerValue = 0;
        ScriptHookCall::current()->addReturnValueFromScript(p, value);
    });
    scriptHooks_BuildSfxWeapon(1, nullptr, HIT_MODE_PUNCH, nullptr, name, sizeof(name));
    assert(strcmp(name, "custom_sfx") == 0);

    // HOOK_DEATHANIM1 changes the weapon pid that HOOK_DEATHANIM2 receives.
    Program death1 {}, death2 {};
    int seenPid = 0;
    scripts[&death1] = [](Program* p) { assert(arg(0) == -1 && arg(3) == 9 && arg(4) == -1); ret(p, 8); };
    scripts[&death2] = [&](Program*) { seenPid = arg(0); };
    scriptHooksClear();
    assert(scriptHooksRegister(&death1, HOOK_DEATHANIM1, 1));
    assert(scriptHooksRegister(&death2, HOOK_DEATHANIM2, 1));
    AnimationType anim = ANIM_STAND;
    int weaponPid = -1;
    assert(scriptHooks_DeathAnimWeapon(nullptr, nullptr, nullptr, 9, &weaponPid));
    scriptHooks_DeathAnim(nullptr, nullptr, weaponPid, 9, &anim);
    assert(seenPid == 8 && anim == ANIM_STAND);
}

int main()
{
    testOrder();
    testSimpleValues();
    testObjects();
    testSoundAndDeath();
    puts("script hook dispatch: all checks passed");
}
