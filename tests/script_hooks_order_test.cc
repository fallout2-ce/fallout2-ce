// clang++ -std=c++17 -Isrc -I/opt/homebrew/include/SDL2 -Ithird_party/lodepng
//   -ffunction-sections -fdata-sections tests/script_hooks_order_test.cc
//   -Wl,-dead_strip -o /tmp/script_hooks_order_test && /tmp/script_hooks_order_test
#include "../src/sfall_script_hooks.cc"

#include <cassert>
#include <cstdio>

namespace fallout {
int Program::procedureCount() const { return 8; }
} // namespace fallout

int main()
{
    using namespace fallout;
    Program first {};
    Program second {};
    auto& normal = scriptHooks[HOOK_TOHIT];
    auto& spec = scriptHooksSpec[HOOK_TOHIT];

    assert(scriptHooksRegister(&first, HOOK_TOHIT, 1));
    assert(scriptHooksRegister(&second, HOOK_TOHIT, 2));
    assert(normal.size() == 2 && spec.empty());
    assert(normal[0].program == &first && normal[1].program == &second);

    // Registering again changes nothing, as in sfall: same procedure, same list.
    assert(scriptHooksRegister(&first, HOOK_TOHIT, 3));
    assert(scriptHooksRegister(&first, HOOK_TOHIT, 4, true));
    assert(normal.size() == 2 && spec.empty() && normal[0].procedureIndex == 1);

    // Procedure 0 unregisters. Unknown programs are a no-op.
    assert(scriptHooksRegister(&first, HOOK_TOHIT, 0));
    assert(normal.size() == 1 && normal[0].program == &second);
    assert(scriptHooksRegister(&first, HOOK_TOHIT, 0));
    assert(normal.size() == 1);

    puts("script hook registration: all checks passed");
}
