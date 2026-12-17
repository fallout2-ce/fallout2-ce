// clang++ -std=c++17 -Isrc -I/opt/homebrew/include/SDL2 -Ithird_party/lodepng
//   -ffunction-sections -fdata-sections tests/special_areas_test.cc
//   -Wl,-dead_strip -o /tmp/special_areas_test && /tmp/special_areas_test
//
// World map areas 45 and 46: swapped by the engine unless ddraw.ini sets
// [Misc] DisableSpecialAreas.
#include "../src/worldmap.cc"

#include <cassert>
#include <cstdio>

static int disableSpecialAreas;

namespace fallout {
bool gSfallConfigInitialized = true;
Config gSfallConfig;
FrmImage::FrmImage() { }
FrmImage::~FrmImage() { }
Object* gDude = nullptr;
int perkGetRank(Object*, Perk) { return 0; }
bool configGetInt(Config*, const char*, const char*, int* valuePtr)
{
    *valuePtr = disableSpecialAreas;
    return true;
}
} // namespace fallout

int main()
{
    using namespace fallout;

    static CityInfo areas[CITY_FAKE_VAULT_13_B + 1];
    wmAreaInfoList = areas;
    wmMaxAreaNum = CITY_FAKE_VAULT_13_B + 1;
    wmGenData.currentAreaId = CITY_FAKE_VAULT_13_A;
    // Marking an area visited looks up the world map tile under it.
    static TileInfo tile;
    wmTileInfoList = &tile;
    wmNumHorizontalTiles = 1;

    areas[CITY_FAKE_VAULT_13_A].state = CITY_STATE_KNOWN;
    areas[CITY_FAKE_VAULT_13_B].state = CITY_STATE_UNKNOWN;
    disableSpecialAreas = 1;
    wmCheckGameAreaEvents();
    assert(areas[CITY_FAKE_VAULT_13_A].state == CITY_STATE_KNOWN);
    assert(areas[CITY_FAKE_VAULT_13_B].state == CITY_STATE_UNKNOWN);

    disableSpecialAreas = 0;
    wmCheckGameAreaEvents();
    assert(areas[CITY_FAKE_VAULT_13_A].state == CITY_STATE_UNKNOWN);
    assert(areas[CITY_FAKE_VAULT_13_B].state == CITY_STATE_KNOWN);
    puts("special areas: all checks passed");
}
