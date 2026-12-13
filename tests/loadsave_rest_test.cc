// clang++ -std=c++17 -Isrc -I/opt/homebrew/include/SDL2 \
//   -ffunction-sections -fdata-sections tests/loadsave_rest_test.cc \
//   -Wl,-dead_strip -o /tmp/loadsave_rest_test && /tmp/loadsave_rest_test
#include "../src/loadsave.cc"

#include <cassert>
#include <cstdio>
#include <cstring>

namespace fallout {
FrmImage::FrmImage() = default;
FrmImage::~FrmImage() = default;
MapHeader gMapHeader;
static File restFile {};
static bool filePresent = true;
static bool fileValid = true;
static bool resetCalled = false;
static bool restClosed = false;
static int restOverride = -1;

void gameReset()
{
    resetCalled = true;
    restOverride = -1;
}
File* fileOpen(const char* path, const char* mode)
{
    assert(resetCalled);
    assert(strcmp(path, "SAVEGAME\\SLOT02\\sfalldb.sav") == 0);
    assert(strcmp(mode, "rb") == 0);
    return filePresent ? &restFile : nullptr;
}
bool wmRestOverridesLoad(File* stream)
{
    assert(resetCalled);
    assert(stream == &restFile);
    assert(restOverride == -1);
    if (fileValid) restOverride = 1;
    return fileValid;
}
int fileClose(File* stream)
{
    assert(stream == &restFile);
    restClosed = true;
    return 0;
}
int gameMouseSetCursor(MouseCursorType) { return 0; }
void gameTimeSetTime(unsigned int) { }
int debugPrint(const char*, ...) { return 0; }
} // namespace fallout

int main()
{
    using namespace fallout;
    _slot_cursor = 1;
    fallout::File saveStream {};
    _flptr = &saveStream;
    restOverride = 0; // State from the previous game must be discarded.
    assert(_PrepLoad(&saveStream) == 0);
    assert(restClosed);
    assert(_flptr == &saveStream); // Keep the main save stream intact.
    assert(restOverride == 1); // Available before subsequent map-load scripts.

    filePresent = false;
    resetCalled = false;
    restClosed = false;
    restOverride = 0;
    assert(_PrepLoad(&saveStream) == 0);
    assert(restOverride == -1); // Old saves must not inherit previous overrides.
    assert(!restClosed);

    filePresent = true;
    fileValid = false;
    resetCalled = false;
    assert(_PrepLoad(&saveStream) == -1); // Use the normal handler failure path.
    assert(restClosed);
    assert(_flptr == &saveStream);
    puts("loadsave_rest_test: passed");
}
