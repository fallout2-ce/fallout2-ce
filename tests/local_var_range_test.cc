// clang++ -std=c++17 -Isrc -I/opt/homebrew/include/SDL2 -Ithird_party/lodepng
//   -ffunction-sections -fdata-sections tests/local_var_range_test.cc
//   -Wl,-dead_strip -o /tmp/local_var_range_test && /tmp/local_var_range_test
//
// local_var in a map script reads as -1, as in the original game.
#include "../src/scripts.cc"

#include <cassert>
#include <cstdio>

namespace fallout {
ProgramValue::ProgramValue() { opcode = VALUE_TYPE_INT; integerValue = 0; }
int debugPrint(const char*, ...) { return 0; }
// Linked but not reached: the map script path returns first.
int mapAllocLocalVars(int) { return -1; }
int mapGetLocalVar(int, ProgramValue&) { return -1; }
} // namespace fallout

int main()
{
    using namespace fallout;

    ProgramValue value;
    value.integerValue = 5;
    assert(scriptGetLocalVar(SCRIPT_TYPE_SYSTEM << 24, 0, value) == -1);
    assert(value.integerValue == -1);
    puts("local var range: all checks passed");
}
