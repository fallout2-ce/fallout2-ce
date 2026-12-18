#include "platform/android/controller_state.h"
#include <cassert>
using namespace fallout;
int main()
{
    ControllerState p;
    p.update(.12f, .05f, 0, 0, 0, 0, false, 16);
    for (int i = 0; i < 100; i++)
        assert(p.read(i * 10, 1280).dx == 0);
    p.update(1, 0, 0, 1, 1, 1, false, 16);
    auto a = p.read(1000, 1280);
    assert(a.panY == 1 && a.buttons == 1 && a.wheel == 1 && a.dx == 12);
    auto b = p.read(1010, 1280);
    assert(!b.panY && b.buttons == 1 && !b.wheel);
    p.update(1, 0, 0, 0, 0, 0, true, 16);
    auto c = p.read(1020, 1280);
    assert(!c.buttons && c.dx > 0 && c.dx < a.dx);
    p.update(0, 0, 0, 0, 2, 0, false, 16);
    p.update(0, 0, 0, 0, 0, 0, false, 16);
    assert(p.read(1030, 1280).buttons == 2);
    assert(!p.read(1040, 1280).buttons);
    p.update(1, 1, 1, 1, 3, 0, false, 16);
    p.reset();
    auto d = p.read(9000, 1280);
    assert(!d.dx && !d.dy && !d.panX && !d.panY && !d.buttons);
}
