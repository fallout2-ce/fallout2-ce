// Run from the repository root on macOS:
// clang++ -std=c++17 -ffunction-sections -fdata-sections -Isrc \
//   -I/opt/homebrew/include/SDL2 tests/elevator_config_test.cc \
//   src/config.cc src/dictionary.cc -L/opt/homebrew/lib -lSDL2 -Wl,-dead_strip \
//   -o /tmp/elevator_config_test && /tmp/elevator_config_test
#include "../src/elevator.cc"

#include <cassert>
#include <cstdlib>
#include <string>

namespace fallout {
// The configuration loader does not load artwork or initialize the game.
FrmImage::FrmImage() = default;
FrmImage::~FrmImage() = default;
int debugPrint(const char*, ...) { return 0; }
int compat_stricmp(const char* lhs, const char* rhs) { return strcasecmp(lhs, rhs); }
void* internal_malloc(size_t size) { return malloc(size); }
void* internal_realloc(void* ptr, size_t size) { return realloc(ptr, size); }
void internal_free(void* ptr) { free(ptr); }
char* internal_strdup(const char* text) { return strdup(text); }

static void set(Config* config, int elevator, const char* key, int value)
{
    assert(configSetString(config, std::to_string(elevator).c_str(), key, std::to_string(value).c_str()));
}

static void expectPresentation(int elevator, int mainFrm, int buttonsFrm, int count, const char* hotkeys)
{
    assert(static_cast<int>(gElevatorBackgrounds[elevator].backgroundFrmId) == mainFrm);
    assert(static_cast<int>(gElevatorBackgrounds[elevator].panelFrmId) == buttonsFrm);
    assert(gElevatorLevels[elevator] == count);
    assert(strncmp(gElevatorLevelLabels[elevator].data(), hotkeys, ELEVATOR_LEVEL_MAX) == 0);
}
} // namespace fallout

int main()
{
    using namespace fallout;

    ScopedConfig empty;
    assert(empty);
    elevatorsLoadConfig(empty.get());
    expectPresentation(0, 143, -1, 4, "1234");
    expectPresentation(1, 143, 150, 2, "G1");
    // New definitions default to Image=0, even without a section in the file.
    expectPresentation(24, 143, -1, 4, "1234");

    ScopedConfig custom;
    assert(custom);
    set(custom.get(), 32, "Image", 32);
    set(custom.get(), 32, "ButtonCount", 3);
    set(custom.get(), 32, "MainFrm", 700);
    set(custom.get(), 32, "ButtonsFrm", 701);
    set(custom.get(), 34, "Image", 34);
    set(custom.get(), 34, "MainFrm", 710);
    set(custom.get(), 35, "MainFrm", 720);
    set(custom.get(), 35, "ButtonCount", 2);
    // A custom presentation without ButtonCount defaults to two.
    elevatorsLoadConfig(custom.get());
    expectPresentation(32, 700, 701, 3, "");
    expectPresentation(34, 710, 0, 2, "");
    expectPresentation(35, 143, -1, 4, "1234");

    set(custom.get(), 25, "Image", 4);
    set(custom.get(), 25, "ButtonCount", 2);
    set(custom.get(), 25, "MainFrm", 720);
    assert(configSetString(custom.get(), "25", "ButtonKeys", "G,1"));
    set(custom.get(), 25, "ID1", 30);
    set(custom.get(), 25, "Elevation1", 2);
    set(custom.get(), 25, "Tile1", 31475);
    // The presentation comes from Image, but destinations remain local.
    elevatorsLoadConfig(custom.get());
    expectPresentation(25, 146, -1, 3, "123");
    assert(static_cast<int>(gElevatorDescriptions[25][0].map) == 30);
    assert(gElevatorDescriptions[25][0].elevation == 2);
    assert(gElevatorDescriptions[25][0].tile == 31475);

    ScopedConfig references;
    assert(references);
    set(references.get(), 0, "Image", 1);
    set(references.get(), 0, "MainFrm", 700);
    set(references.get(), 0, "ButtonsFrm", 701);
    set(references.get(), 1, "Image", 2);
    set(references.get(), 1, "MainFrm", 710);
    set(references.get(), 1, "ButtonsFrm", 711);
    set(references.get(), 24, "Image", 0);
    set(references.get(), 25, "Image", 1);
    set(references.get(), 26, "Image", 34);
    set(references.get(), 34, "Image", 34);
    set(references.get(), 34, "ButtonCount", 3);
    set(references.get(), 34, "MainFrm", 720);
    set(references.get(), 34, "ButtonsFrm", -1);
    assert(configSetString(references.get(), "34", "ButtonKeys", "g,5,7"));
    set(references.get(), 3, "Image", 4);
    set(references.get(), 4, "Image", 3);
    elevatorsLoadConfig(references.get());
    // References select the target's own definition, without following its Image.
    expectPresentation(0, 710, 711, 2, "G1");
    expectPresentation(1, 144, -1, 3, "123");
    expectPresentation(24, 700, 701, 4, "1234");
    expectPresentation(25, 710, 711, 2, "G1");
    expectPresentation(26, 720, -1, 3, "G57");
    assert(elevatorGetLevelFromKeyCode(26, 'g') == 1);
    // Cycles swap presentations instead of overwriting the second target.
    expectPresentation(3, 146, -1, 3, "123");
    expectPresentation(4, 144, 145, 2, "34");

    ScopedConfig inheritedCount;
    assert(inheritedCount);
    set(inheritedCount.get(), 24, "Image", 24);
    set(inheritedCount.get(), 24, "ButtonCount", 3);
    set(inheritedCount.get(), 24, "MainFrm", 730);
    set(inheritedCount.get(), 25, "Image", 24);
    set(inheritedCount.get(), 26, "Image", 25);
    set(inheritedCount.get(), 25, "MainFrm", 740);
    set(inheritedCount.get(), 27, "Image", 28);
    set(inheritedCount.get(), 27, "MainFrm", 750);
    set(inheritedCount.get(), 28, "Image", 28);
    set(inheritedCount.get(), 28, "ButtonCount", 4);
    assert(configSetString(inheritedCount.get(), "28", "ButtonKeys", "3,4,5,6"));
    assert(configSetString(inheritedCount.get(), "27", "ButtonKeys", "5,7"));
    set(inheritedCount.get(), 29, "Image", 27);
    // Missing ButtonCount inherits the referenced definition's stored count.
    elevatorsLoadConfig(inheritedCount.get());
    expectPresentation(25, 730, 0, 3, "");
    expectPresentation(26, 740, 0, 3, "");
    // Section 27's own count defaults to two before section 28 is processed.
    // Its resolved count is four, but a reference to 27 uses its own count.
    expectPresentation(27, 0, 0, 4, "3456");
    expectPresentation(29, 750, 0, 2, "57");

    ScopedConfig epa;
    assert(epa);
    set(epa.get(), 24, "Image", 24);
    set(epa.get(), 24, "ButtonCount", 4);
    set(epa.get(), 24, "MainFrm", 143);
    set(epa.get(), 24, "ButtonsFrm", -1);
    assert(configSetString(epa.get(), "24", "ButtonKeys", "3,4,5,6"));
    set(epa.get(), 24, "ID2", 170);
    set(epa.get(), 24, "Tile2", 23442);
    set(epa.get(), 25, "Image", 24);
    set(epa.get(), 25, "ID2", 171);
    set(epa.get(), 25, "Tile2", 21908);
    elevatorsLoadConfig(epa.get());
    expectPresentation(24, 143, -1, 4, "3456");
    expectPresentation(25, 143, -1, 4, "3456");
    int westLevel = elevatorGetLevelFromKeyCode(25, '4');
    assert(westLevel == 2);
    assert(static_cast<int>(gElevatorDescriptions[25][westLevel - 1].map) == 171);
    assert(gElevatorDescriptions[25][westLevel - 1].tile == 21908);

    ScopedConfig startingLevels;
    assert(startingLevels);
    set(startingLevels.get(), 27, "Image", 4);
    set(startingLevels.get(), 27, "ButtonCount", 2);
    set(startingLevels.get(), 27, "ID1", 30);
    set(startingLevels.get(), 27, "Elevation1", 0);
    set(startingLevels.get(), 27, "ID2", 128);
    set(startingLevels.get(), 27, "Elevation2", 1);
    set(startingLevels.get(), 27, "ID3", 128);
    set(startingLevels.get(), 27, "Elevation3", 2);
    set(startingLevels.get(), 26, "Image", 5);
    set(startingLevels.get(), 26, "ID1", 27);
    set(startingLevels.get(), 26, "Elevation1", 2);
    set(startingLevels.get(), 26, "ID2", 28);
    set(startingLevels.get(), 26, "Elevation2", 0);
    elevatorsLoadConfig(startingLevels.get());
    assert(elevatorFindStartingLevel(27, static_cast<Map>(30), 0) == 0);
    assert(elevatorFindStartingLevel(27, static_cast<Map>(128), 1) == 1);
    // The lookup scans all three buttons selected by Image, despite ButtonCount=2.
    assert(elevatorFindStartingLevel(27, static_cast<Map>(128), 2) == 2);
    assert(elevatorFindStartingLevel(27, static_cast<Map>(128), 0) == 0);
    assert(elevatorFindStartingLevel(27, static_cast<Map>(999), 0) == 0);
    assert(elevatorFindStartingLevel(26, static_cast<Map>(27), 2) == 0);
    assert(elevatorFindStartingLevel(26, static_cast<Map>(28), 0) == 1);
    assert(elevatorFindStartingLevel(26, static_cast<Map>(28), 2) == 1);
    set(startingLevels.get(), 27, "Elevation3", 1);
    elevatorsLoadConfig(startingLevels.get());
    // Duplicate exact matches retain the first configured destination.
    assert(elevatorFindStartingLevel(27, static_cast<Map>(128), 1) == 1);

    // Reinitializing with a different or disabled config restores defaults.
    elevatorsLoadConfig(empty.get());
    expectPresentation(0, 143, -1, 4, "1234");
    expectPresentation(25, 143, -1, 4, "1234");
    assert(gElevatorDescriptions[25][0].tile == 0);
    elevatorsLoadConfig(custom.get());
    expectPresentation(32, 700, 701, 3, "");
    elevatorsLoadConfig(nullptr);
    expectPresentation(0, 143, -1, 4, "1234");
    assert(gElevatorLevels[32] == 0);
    assert(gElevatorDescriptions[25][0].tile == 0);

    // Every animation must end on the exact destination frame, in either direction.
    // In particular, three-level 3->2 travel used to stop at frame 5 instead of 6.
    for (int count = 2; count <= ELEVATOR_LEVEL_MAX; count++) {
        float unitsPerLevel = 12.0f / (count - 1);
        for (int from = 0; from < count; from++) {
            for (int to = 0; to < count; to++) {
                float position = from * unitsPerLevel;
                float target = to * unitsPerLevel;
                float step = (count - 1) / 12.0f * (to < from ? -1.0f : 1.0f);
                int updates = 0;
                while (position != target && updates < 200) {
                    float previous = position;
                    position = elevatorAdvanceGauge(position, target, step);
                    assert(position >= std::min(previous, target));
                    assert(position <= std::max(previous, target));
                    assert(static_cast<int>(position) >= 0 && static_cast<int>(position) <= 12);
                    updates++;
                }
                assert(position == target);
                assert(static_cast<int>(position) == static_cast<int>(target));
            }
        }
    }
    std::puts("Elevator configuration, lookup, reload, and gauge animation checks passed.");
}
