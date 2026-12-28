// clang++ -std=c++17 -Isrc $(pkg-config --cflags sdl2) \
//   -ffunction-sections -fdata-sections tests/sfall_palette_test.cc \
//   -Wl,--gc-sections -o /tmp/sfall_palette_test && /tmp/sfall_palette_test
#include "../src/sfall_opcodes.cc"
#include "../src/palette.cc"

#include <array>
#include <cassert>
#include <cstdio>
#include <string>

namespace fallout {

Settings settings;
unsigned char _cmap[COLOR_MAP_SIZE];
static std::array<unsigned char, COLOR_MAP_SIZE> filePalette;
static std::array<unsigned char, COLOR_MAP_SIZE> displayPalette;
static std::array<unsigned char, COLOR_MAP_SIZE> fadeStart;
static std::string argument;
static std::string loadedPath;
static int argumentsPopped;
static bool loadSucceeds = true;
static bool cycling = true;

char* programStackPopString(Program*)
{
    ++argumentsPopped;
    return argument.data();
}

bool colorPaletteLoad(const char* path)
{
    loadedPath = path;
    if (!loadSucceeds) return false;
    std::copy(filePalette.begin(), filePalette.end(), _cmap);
    return true;
}

void _setSystemPalette(unsigned char* palette)
{
    std::copy_n(palette, displayPalette.size(), displayPalette.begin());
}

bool colorCycleEnabled() { return cycling; }
void colorCycleDisable() { cycling = false; }
void colorCycleEnable() { cycling = true; }
int backgroundSoundIsEnabled() { return 0; }
int speechIsEnabled() { return 0; }
void soundContinueAll() { }

void colorPaletteFadeBetween(const unsigned char* oldPalette, const unsigned char* newPalette, unsigned int, ColorTransitionCallback*)
{
    assert(!cycling);
    std::copy_n(oldPalette, fadeStart.size(), fadeStart.begin());
    std::copy_n(newPalette, displayPalette.size(), displayPalette.begin());
}

} // namespace fallout

int main()
{
    using namespace fallout;
    paletteInit();
    const std::array<unsigned char, COLOR_MAP_SIZE> black {};

    for (const char* path : { "rwred1.pal", "rwred10.pal", "color.pal" }) {
        paletteSetEntries(gPaletteBlack);
        for (size_t index = 0; index < filePalette.size(); ++index) {
            filePalette[index] = (index + argumentsPopped + 1) % 64;
        }
        argument = path;
        const int previousPops = argumentsPopped;
        op_set_palette(nullptr);
        assert(argumentsPopped == previousPops + 1);
        assert(loadedPath == path);
        assert(displayPalette == filePalette); // Visible immediately, without a fade.
        assert(std::equal(filePalette.begin(), filePalette.end(), _cmap));

        // Subsequent fades must start from the newly applied palette, not black.
        paletteFadeTo(gPaletteBlack);
        assert(fadeStart == filePalette);
        assert(displayPalette == black);
        assert(cycling);
        paletteFadeTo(_cmap);
        assert(fadeStart == black);
        assert(displayPalette == filePalette);
    }

    // sfall still applies the existing color table if a requested file is absent.
    loadSucceeds = false;
    argument = "missing.pal";
    paletteSetEntries(gPaletteBlack);
    const int previousPops = argumentsPopped;
    op_set_palette(nullptr);
    assert(argumentsPopped == previousPops + 1);
    assert(loadedPath == argument);
    assert(displayPalette == filePalette);
    paletteFadeTo(gPaletteBlack);
    assert(fadeStart == filePalette);
    assert(cycling);

    puts("set_palette: immediate apply, subsequent fades, and missing-file fallback passed.");
}
