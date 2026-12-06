// Build on macOS:
// clang++ -std=c++17 -ffunction-sections -fdata-sections -Isrc -I/opt/homebrew/include/SDL2 \
//   tests/worldmap_layout_test.cc src/draw.cc -Wl,-dead_strip -o /tmp/worldmap-layout-test
#include "../src/worldmap.cc"

#include <array>
#include <cassert>
#include <cstdio>

namespace fallout {
Color intensityColorTable[COLOR_COUNT][COLOR_COUNT];
static std::vector<unsigned char> testTabs(119 * 1000, 3);
static std::vector<unsigned char> testLabel(80 * 22, 9);
static std::vector<unsigned char> testBorder(119 * 178, 0);

FrmImage::FrmImage() = default;
FrmImage::~FrmImage() = default;
bool FrmImage::lock(const FrmId& id, int, Rotation)
{
    if (id.frameId() == static_cast<int>(InterfaceFrameId::WorldMapTownTabsUnderlay)) {
        _data = testTabs.data();
        _width = 119;
        _height = 1000;
    } else if (id.frameId() == static_cast<int>(InterfaceFrameId::WorldMapTownTabsEdgingOverlay)) {
        _data = testBorder.data();
        _width = 119;
        _height = 178;
    } else {
        _data = testLabel.data();
        _width = 80;
        _height = 22;
    }
    return true;
}
} // namespace fallout

int main()
{
    using namespace fallout;
    // Enabling requires the correct art and enough logical screen and world space.
    assert(!WorldmapLayout::select(0, 1024, 768, 890, 720, 1400, 1500).expanded);
    assert(!WorldmapLayout::select(1, 889, 720, 890, 720, 1400, 1500).expanded);
    assert(!WorldmapLayout::select(1, 890, 719, 890, 720, 1400, 1500).expanded);
    assert(!WorldmapLayout::select(1, 1024, 768, 640, 480, 1400, 1500).expanded);
    assert(!WorldmapLayout::select(1, 1024, 768, 890, 720, 350, 600).expanded);
    auto expanded = WorldmapLayout::select(1, 890, 720, 890, 720, 1400, 1500);
    assert(expanded.expanded && expanded.correctTownPositions);
    assert(expanded.townX(101) == 151 && expanded.townY(101) == 151);
    auto uncorrected = WorldmapLayout::select(2, 890, 720, 890, 720, 1400, 1500);
    assert(uncorrected.expanded && uncorrected.townX(101) == 101 && uncorrected.townY(101) == 101);

    std::array<CityInfo, 40> cities { };
    std::array<int, 40> labels { };
    for (int i = 0; i < 40; i++) {
        labels[i] = i;
        cities[i].labelFid = FrmId(static_cast<InterfaceFrameId>(1)).fid();
    }
    wmAreaInfoList = cities.data();
    wmLabelList = labels.data();
    wmLabelCount = 40;
    wmGenData.tabsBackgroundFrmImage.lock(InterfaceFrameId::WorldMapTownTabsUnderlay);
    wmGenData.tabsBorderFrmImage.lock(InterfaceFrameId::WorldMapTownTabsEdgingOverlay);
    // Exercise actual list/fuel rendering through repeated mode changes.
    for (auto layout : { WorldmapLayout { }, expanded, uncorrected, WorldmapLayout { } }) {
        worldmapLayout = layout;
        for (int row = 0; row < worldmapLayout.visibleSlots(); row++) {
            assert(wmQuickDestinationRow(townListButtonEvent + row) == row);
        }
        assert(wmQuickDestinationRow(townListButtonEvent + worldmapLayout.visibleSlots()) == -1);
        assert(wmQuickDestinationRow(KEY_CTRL_F1) == 0);
        assert(wmQuickDestinationRow(KEY_CTRL_F7) == 6);
        assert(wmQuickDestinationRow(KEY_CTRL_F8) == -1);
        wmNumHorizontalTiles = 4;
        wmMaxTileNum = 20;
        wmWorldOffsetX = 9999;
        wmWorldOffsetY = 9999;
        wmUpdateViewportBounds();
        assert(wmWorldOffsetX == 1400 - worldmapLayout.viewWidth());
        assert(wmWorldOffsetY == 1500 - worldmapLayout.viewHeight());
        wmNumHorizontalTiles = 0;
        wmMaxTileNum = 0;
        wmUpdateViewportBounds();
        assert(wmWorldOffsetX == 0 && wmWorldOffsetY == 0);
        int w = worldmapLayout.width();
        int h = worldmapLayout.height();
        for (int scroll : { 0, 1, 26, 27, 540 }) {
            std::vector<unsigned char> pixels(w * h + 32, 77);
            wmBkWinBuf = pixels.data() + 16;
            wmGenData.tabsOffsetY = scroll;
            assert(wmRefreshTabs() == 0);
            // Scrolling must reveal all rows, including the 15th expanded button.
            int lastRowY = 138 + (worldmapLayout.visibleSlots() - 1) * 27 - scroll % 27;
            assert(wmBkWinBuf[lastRowY * w + worldmapLayout.rightX(530)] == 9);
            for (int i = 0; i < 16; i++) {
                assert(pixels[i] == 77 && pixels[w * h + 16 + i] == 77);
            }
            for (int fuel : { 0, CAR_FUEL_MAX / 2, CAR_FUEL_MAX }) {
                std::fill(pixels.begin(), pixels.end(), 77);
                wmGenData.carFuel = fuel;
                wmInterfaceRefreshCarFuel();
                for (int y = 0; y < h; y++) {
                    for (int x = 0; x < w; x++) {
                        bool inBar = x == worldmapLayout.fuelX() && y >= worldmapLayout.fuelY()
                            && y < worldmapLayout.fuelY() + WM_WINDOW_CAR_FUEL_BAR_HEIGHT;
                        assert((wmBkWinBuf[y * w + x] != 77) == inBar);
                    }
                }
            }
        }
    }
    wmBkWinBuf = nullptr;
    wmAreaInfoList = nullptr;
    wmLabelList = nullptr;
    std::puts("World-map layout selection, town coordinates, list rendering, and car fuel passed.");
}
