// clang++ -std=c++17 -Isrc -I/opt/homebrew/include/SDL2 -Ithird_party/lodepng
//   -ffunction-sections -fdata-sections tests/map_var_range_test.cc
//   src/map.cc -Wl,-dead_strip -o /tmp/map_var_range_test && /tmp/map_var_range_test
//
// map_var and local map vars outside their range read as 0, as in the original game.
#include "../src/interpreter_extra.cc"

#include <cassert>
#include <cstdio>

static int requested;
static int pushed;

namespace fallout {
int programStackPopInteger(Program*) { return requested; }
void programStackPushValue(Program*, const ProgramValue& value) { pushed = value.integerValue; }
ProgramValue::ProgramValue() { opcode = VALUE_TYPE_INT; integerValue = 0; }
int debugPrint(const char*, ...) { return 0; }
} // namespace fallout

int main()
{
    using namespace fallout;

    ProgramValue value;
    for (int var : { -1, 9999 }) {
        value.opcode = VALUE_TYPE_INT;
        value.integerValue = 5;
        assert(mapGetGlobalVar(var, value) == -1 && value.integerValue == 0);
        value.integerValue = 5;
        assert(mapGetLocalVar(var, value) == -1 && value.integerValue == 0);

        // The map_var opcode, what a script sees.
        requested = var;
        pushed = 5;
        opGetMapVar(nullptr);
        assert(pushed == 0);
    }
    puts("map var range: all checks passed");
}
