// clang++ -std=c++17 -Isrc -I/opt/homebrew/include/SDL2 -Ithird_party/lodepng
//   -ffunction-sections -fdata-sections tests/sfall_critter_opcodes_test.cc
//   -Wl,-dead_strip -o /tmp/sfall_critter_opcodes_test && /tmp/sfall_critter_opcodes_test
//
// get_last_attacker and get_last_target: a critter gives the stored object,
// anything else gives 0.
#include "../src/sfall_opcodes.cc"

#include <cassert>
#include <cstdio>

static void* input;
static void* pushedPointer;
static int pushedInteger;
static fallout::Object* lastTarget;
static fallout::Object* lastAttacker;

namespace fallout {
void* programStackPopPointer(Program*) { return input; }
void programStackPushPointer(Program*, void* value) { pushedPointer = value; }
void programStackPushInteger(Program*, int value) { pushedInteger = value; }
Object* combatGetLastTarget(Object*) { return lastTarget; }
Object* combatGetLastAttacker(Object*) { return lastAttacker; }
} // namespace fallout

int main()
{
    using namespace fallout;

    Object critter {}, other {}, item {};
    critter.pid = OBJ_TYPE_CRITTER << 24;
    item.pid = OBJ_TYPE_ITEM << 24;
    lastAttacker = &other;
    lastTarget = &other;

    for (auto opcode : { op_get_last_attacker, op_get_last_target }) {
        input = &critter;
        pushedPointer = nullptr;
        opcode(nullptr);
        assert(pushedPointer == &other);
        for (Object* wrong : { static_cast<Object*>(nullptr), &item }) {
            input = wrong;
            pushedInteger = -1;
            opcode(nullptr);
            assert(pushedInteger == 0);
        }
    }
    puts("last attacker and target: all checks passed");
}
