// Run from the repository root
// clang++ -std=c++17 -Isrc tests/android_controller_test.cc -o /tmp/controller_test && /tmp/controller_test
#include "platform/android/action_wheel.h"
#include "platform/android/controller_state.h"

#include <cassert>
#include <cstdio>

namespace fallout {

constexpr int kScreenWidth = 1280;
constexpr int kDeadzone = 16;

static void testStickDrift()
{
    ControllerState pad;
    pad.update(0.12f, 0.05f, 0, 0, 0, 0, false, kDeadzone);

    // Small movements inside the dead zone must not accumulate over time.
    for (int time = 0; time < 1000; time += 10) {
        auto cursor = pad.read(time, kScreenWidth);
        assert(cursor.dx == 0 && cursor.dy == 0);
    }
}

static void testPrecisionCursor()
{
    ControllerState pad;
    pad.update(1, 0, 0, 0, 0, 0, false, kDeadzone);
    auto normal = pad.read(10, kScreenWidth);
    assert(normal.dx == 12);

    pad.update(1, 0, 0, 0, 0, 0, true, kDeadzone);
    auto precise = pad.read(20, kScreenWidth);
    assert(precise.dx > 0 && precise.dx < normal.dx);
}

static void testPanAndScroll()
{
    ControllerState pad;
    pad.update(0, 0, 0, 1, 0, 1, false, kDeadzone);
    auto first = pad.read(10, kScreenWidth);
    assert(pad.readPan(10).y == 1 && first.wheel == 1);

    // Holding the stick repeats the pan, but the scroll only happens once.
    auto next = pad.read(20, kScreenWidth);
    assert(pad.readPan(20).y == 0 && next.wheel == 0);
    assert(pad.readPan(58).y == 1);
    pad.update(0, 0, .2f, -.2f, 0, 0, false, kDeadzone);
    auto diagonal = pad.readPan(106);
    assert(diagonal.x == 1 && diagonal.y == -1);
    pad.update(0, 0, -.4f, .05f, 0, 0, false, kDeadzone);
    auto left = pad.readPan(154);
    assert(left.x == -1 && left.y == 0);
}

static void testHeldTriggerAndShortcut()
{
    ControllerState pad;
    pad.update(0, 0, 0, 0, kPrimary | kInventory, 0, false, kDeadzone);
    assert(pad.read(10, kScreenWidth).buttons == (kPrimary | kInventory));
    assert(pad.read(20, kScreenWidth).buttons == kPrimary);

    pad.update(0, 0, 0, 0, 0, 0, false, kDeadzone);
    assert(pad.read(30, kScreenWidth).buttons == 0);
}

static void testTapBetweenFrames()
{
    ControllerState pad;
    pad.update(0, 0, 0, 0, kSecondary, 0, false, kDeadzone);
    pad.update(0, 0, 0, 0, 0, 0, false, kDeadzone);
    assert(pad.read(10, kScreenWidth).buttons == kSecondary);
    assert(pad.read(20, kScreenWidth).buttons == 0);
}

static void testResetClearsPendingInput()
{
    ControllerState pad;
    pad.update(1, 1, 1, 1, kPrimary | kSecondary | kInventory, 1, false, kDeadzone);
    pad.reset();

    auto afterReset = pad.read(10, kScreenWidth);
    assert(afterReset.dx == 0 && afterReset.dy == 0);
    auto pan = pad.readPan(10);
    assert(pan.x == 0 && pan.y == 0);
    assert(afterReset.buttons == 0 && afterReset.wheel == 0);
}

static void testR1Shortcuts()
{
    ControllerState pad;
    auto press = [&](unsigned button) {
        pad.update(0, 0, 0, 0, button, 0, false, kDeadzone);
    };

    press(kR1Down);
    assert(pad.read(10, kScreenWidth).buttons == 0);
    press(kR1Up);
    assert(pad.read(20, kScreenWidth).buttons == kCycleAttack);

    press(kR1Down);
    press(kInventory);
    press(kR1Up);
    assert(pad.read(30, kScreenWidth).buttons == kSwapHands);
    assert(pad.read(40, kScreenWidth).buttons == 0);

    press(kR1Down);
    press(kR1Cancel);
    press(kInventory);
    assert(pad.read(50, kScreenWidth).buttons == kInventory);

    press(kR1Down);
    pad.reset();
    press(kR1Up);
    assert(pad.read(60, kScreenWidth).buttons == 0);

    press(kR1Down);
    assert(pad.read(70, kScreenWidth).waitingForChord);
    press(kSkilldex);
    auto map = pad.read(80, kScreenWidth);
    assert(map.buttons == kMap && !map.waitingForChord);
    press(kR1Up);
    assert(pad.read(90, kScreenWidth).buttons == 0);

    press(kR1Down);
    press(kConfirm);
    press(kR1Up);
    assert(pad.read(100, kScreenWidth).buttons == kPipBoy);
    press(kConfirm);
    assert(pad.read(110, kScreenWidth).buttons == kConfirm);
}

static void testActionWheel()
{
    ActionWheel wheel(4);
    wheel.point(0.1f, 0);
    assert(wheel.selected == -1);
    wheel.point(0, -1);
    assert(wheel.selected == 0);
    wheel.point(1, 0);
    assert(wheel.selected == 1);
    wheel.point(0, 1);
    assert(wheel.selected == 2);
    wheel.point(-1, 0);
    assert(wheel.selected == 3);
    wheel.point(-0.4f, 0);
    assert(wheel.selected == 3);
    wheel.point(0, 0);
    assert(wheel.selected == -1);

    ActionWheel three(3);
    three.step(-1);
    three.point(0, 0);
    assert(three.selected == 2);
    three.step(1);
    assert(three.selected == 0);
    three.point(0.85f, 0.5f);
    assert(three.selected == 1);
}

} // namespace fallout

int main()
{
    using namespace fallout;
    testActionWheel();
    testR1Shortcuts();
    testStickDrift();
    testPrecisionCursor();
    testPanAndScroll();
    testHeldTriggerAndShortcut();
    testTapBetweenFrames();
    testResetClearsPendingInput();
    puts("Android controller tests passed.");
}
