// clang++ -std=c++17 -Isrc -I/opt/homebrew/include/SDL2 \
//   -ffunction-sections -fdata-sections tests/pipboy_availability_test.cc \
//   -Wl,-dead_strip -o /tmp/pipboy_availability_test && /tmp/pipboy_availability_test
#include "../src/pipboy.cc"

#include <cassert>
#include <cstdio>

namespace fallout {
FrmImage::FrmImage() = default;
FrmImage::~FrmImage() = default;
Config gContentConfig;
static int configuredMode;
static bool movieSeen;
bool configGetInt(Config*, const char*, const char*, int* value, int)
{
    *value = configuredMode;
    return true;
}
bool wmMapPipboyActive() { return movieSeen; }
} // namespace fallout

int main()
{
    using namespace fallout;
    for (int mode : { -1, 0, 1, 2, 3 }) {
        configuredMode = mode;
        pipboyInit();
        for (bool seen : { false, true }) {
            movieSeen = seen;
            pipboyReset();
            const bool enabledByConfig = mode == 1 || mode == 2;
            assert(pipboyIsAvailable() == (seen || enabledByConfig));
            assert(pipboyIsVaultSuitAvailable() == (mode == 1));

            pipboySetAvailable(0);
            assert(!pipboyIsAvailable()); // Disable even after acquiring the suit.
            assert(pipboyIsVaultSuitAvailable() == (mode == 1));
            pipboySetAvailable(-1);
            pipboySetAvailable(3);
            assert(!pipboyIsAvailable()); // Invalid values have no effect.
            pipboySetAvailable(2);
            assert(pipboyIsAvailable());
            assert(pipboyIsVaultSuitAvailable() == (mode == 1));
            pipboySetAvailable(1);
            assert(pipboyIsAvailable() && pipboyIsVaultSuitAvailable());
            pipboySetAvailable(2);
            assert(pipboyIsAvailable() && pipboyIsVaultSuitAvailable());
            pipboySetAvailable(0);
            assert(!pipboyIsAvailable() && pipboyIsVaultSuitAvailable());
            assert(movieSeen == seen);

            pipboyReset();
            assert(pipboyIsAvailable() == (seen || enabledByConfig));
            assert(pipboyIsVaultSuitAvailable() == (mode == 1));
        }
    }
    puts("Pip-Boy config, script overrides, and reset tests passed.");
}
