#include <chrono>
#include <functional>
// Control deadlines deterministically without timing-sensitive sleeps.
#define private public
#include "../src/scheduler.h"
#undef private
#include "../src/scheduler.cc"

#include <cassert>
#include <cstdio>

namespace fallout {
Settings settings;
static int frames;
int screenGetRefreshRate() { return 60; }
SDL_Point mouseGetCursorDrawPosition() { return { 0, 0 }; }
void renderFrame(SDL_Point) { ++frames; }
}

int main()
{
    using namespace fallout;
    Scheduler timer;
    int cursorUpdates = 0;
    timer._nextPresent = Scheduler::Clock::now() + std::chrono::hours(1);
    for (int i = 0; i < 1000; ++i) {
        timer.presentIfDue([&] { ++cursorUpdates; });
    }
    assert(frames == 0 && cursorUpdates == 0);

    timer._nextPresent = Scheduler::Clock::now() - std::chrono::seconds(1);
    const auto beforePresent = Scheduler::Clock::now();
    timer.presentIfDue([&] { ++cursorUpdates; });
    assert(frames == 1 && cursorUpdates == 1);
    assert(timer._nextPresent > beforePresent);

    // Explicit immediate presentations still bypass the loading throttle.
    timer._nextPresent = Scheduler::Clock::now() + std::chrono::hours(1);
    timer.presentNow();
    assert(frames == 2);
    timer._nextPresent = Scheduler::Clock::now() - std::chrono::seconds(1);
    timer.presentIfDue();
    assert(frames == 3);
    puts("Loading presentation tests passed: deadline gating, cursor updates, and explicit presents.");
}
