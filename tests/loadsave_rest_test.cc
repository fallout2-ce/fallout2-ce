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
static File globalsFile {};
static File restFile {};
static bool globalsPresent = true;
static bool globalsValid = true;
static bool globalsClosed = false;
static bool globalsLoaded = false;
static bool idsReserved = false;
static bool globalsRewound = false;
static bool filePresent = true;
static bool fileValid = true;
static bool resetCalled = false;
static bool restClosed = false;
static int restOverride = -1;

void gameReset()
{
    resetCalled = true;
    restOverride = -1;
    globalsLoaded = false;
    idsReserved = false;
    globalsRewound = false;
}
File* fileOpen(const char* path, const char* mode)
{
    assert(resetCalled);
    assert(strcmp(mode, "rb") == 0);
    if (strcmp(path, "SAVEGAME\\SLOT02\\sfallgv.sav") == 0) {
        return globalsPresent ? &globalsFile : nullptr;
    }
    assert(strcmp(path, "SAVEGAME\\SLOT02\\sfalldb.sav") == 0);
    assert(!globalsPresent || (globalsClosed && globalsLoaded));
    return filePresent ? &restFile : nullptr;
}
SfallObjectIdCounterFormat ceSaveObjectIdCounterFormat(const char*)
{
    return SfallObjectIdCounterFormat::LittleEndian;
}
void sfallReserveSavedObjectIds(File* stream, SfallObjectIdCounterFormat format)
{
    assert(stream == &globalsFile);
    assert(format == SfallObjectIdCounterFormat::LittleEndian);
    idsReserved = true;
}
int fileSeek(File* stream, long offset, int origin)
{
    assert(stream == &globalsFile);
    assert(idsReserved);
    assert(offset == 0 && origin == SEEK_SET);
    globalsRewound = true;
    return 0;
}
bool sfallLoadGameData(File* stream)
{
    assert(stream == &globalsFile);
    assert(globalsRewound);
    globalsLoaded = globalsValid;
    return globalsValid;
}
bool wmRestOverridesLoad(File* stream)
{
    assert(resetCalled);
    assert(stream == &restFile);
    assert(restOverride == -1);
    if (fileValid) restOverride = 1;
    return fileValid;
}
bool critterLoadPersistentStats(File* stream)
{
    assert(stream == &restFile);
    return true;
}
int fileClose(File* stream)
{
    if (stream == &globalsFile) {
        globalsClosed = true;
        return 0;
    }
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
    assert(globalsClosed && globalsLoaded);
    assert(restClosed);
    assert(_flptr == &saveStream); // Keep the main save stream intact.
    assert(restOverride == 1); // Available before subsequent map-load scripts.

    globalsPresent = false;
    globalsClosed = false;
    filePresent = false;
    resetCalled = false;
    restClosed = false;
    restOverride = 0;
    assert(_PrepLoad(&saveStream) == 0);
    assert(!globalsClosed && !globalsLoaded);
    assert(restOverride == -1); // Old saves must not inherit previous overrides.
    assert(!restClosed);

    filePresent = true;
    fileValid = false;
    resetCalled = false;
    assert(_PrepLoad(&saveStream) == -1); // Use the normal handler failure path.
    assert(restClosed);
    assert(_flptr == &saveStream);

    globalsPresent = true;
    globalsValid = false;
    resetCalled = false;
    restClosed = false;
    assert(_PrepLoad(&saveStream) == -1);
    assert(globalsClosed && !globalsLoaded);
    assert(!restClosed);
    assert(_flptr == &saveStream);
    puts("loadsave_rest_test: passed");
}
