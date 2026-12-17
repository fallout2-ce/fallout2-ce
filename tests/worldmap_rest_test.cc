// clang++ -std=c++17 -Isrc -I/opt/homebrew/include/SDL2 \
//   -ffunction-sections -fdata-sections tests/worldmap_rest_test.cc \
//   -Wl,-dead_strip -o /tmp/worldmap_rest_test && /tmp/worldmap_rest_test
#include "../src/worldmap.cc"

#include <cassert>
#include <cstdio>

namespace fallout {
FrmImage::FrmImage() = default;
FrmImage::~FrmImage() = default;
MapHeader gMapHeader;
size_t fileRead(void* buffer, size_t size, size_t count, File* stream)
{
    return fread(buffer, size, count, stream->file);
}
size_t fileWrite(const void* buffer, size_t size, size_t count, File* stream)
{
    return fwrite(buffer, size, count, stream->file);
}
long fileTell(File* stream) { return ftell(stream->file); }
int fileGetSize(File* stream)
{
    long pos = ftell(stream->file);
    fseek(stream->file, 0, SEEK_END);
    int size = ftell(stream->file);
    fseek(stream->file, pos, SEEK_SET);
    return size;
}
} // namespace fallout

int main()
{
    using namespace fallout;
    MapInfo maps[2] {};
    maps[0].flags = MAP_CAN_REST_ELEVATION_0;
    wmMapInfoList = maps;
    gMapHeader.index = static_cast<Map>(0);
    assert(wmGetRestOverride(0, 0) == -1);
    assert(wmMapCanRestHere(0));
    assert(!wmMapCanRestHere(1));
    wmSetRestOverride(0, 0, false);
    assert(!wmMapCanRestHere(0));
    assert(wmGetRestOverride(0, 1) == -1);
    wmSetRestOverride(0, 1, true);
    assert(wmMapCanRestHere(1));
    assert(!wmMapCanRestHere(2));
    wmSetRestOverride(1, -1, true);
    for (int elevation = 0; elevation < 3; elevation++) {
        assert(wmGetRestOverride(1, elevation) == 1);
    }
    wmSetRestOverride(1, 2, false);
    assert(wmGetRestOverride(1, 1) == 1);
    assert(wmGetRestOverride(1, 2) == 0);
    assert(wmGetRestOverride(0, -1) == -1);
    assert(wmGetRestOverride(0, 3) == -1);
    assert(wmGetRestOverride(-1, 0) == -1);
    assert(!wmMapCanRestHere(-1));
    assert(!wmMapCanRestHere(3));

    fallout::File stream {};
    stream.file = tmpfile();
    assert(stream.file != nullptr);
    assert(wmRestOverridesSave(&stream));
    wmSetRestOverride(42, -1, true);
    rewind(stream.file);
    assert(wmRestOverridesLoad(&stream));
    assert(wmGetRestOverride(42, 0) == -1);
    assert(wmGetRestOverride(0, 0) == 0);
    assert(wmGetRestOverride(0, 1) == 1);
    assert(wmGetRestOverride(0, 2) == -1);
    assert(wmGetRestOverride(1, 2) == 0);
    fclose(stream.file);

    // A byte-for-byte sfall table: map 0x1234, elevations {-1, 0, 1}.
    unsigned char sfallData[] = { 1, 0, 0, 0, 0x34, 0x12, 0, 0, 0xFF, 0, 1, 0xFF };
    stream.file = tmpfile();
    assert(stream.file != nullptr);
    fwrite(sfallData, sizeof(sfallData), 1, stream.file);
    rewind(stream.file);
    assert(wmRestOverridesLoad(&stream));
    assert(wmGetRestOverride(0, 0) == -1);
    assert(wmGetRestOverride(0x1234, 0) == -1);
    assert(wmGetRestOverride(0x1234, 1) == 0);
    assert(wmGetRestOverride(0x1234, 2) == 1);
    rewind(stream.file);
    assert(wmRestOverridesSave(&stream));
    rewind(stream.file);
    unsigned char output[sizeof(sfallData)];
    assert(fread(output, sizeof(output), 1, stream.file) == 1);
    assert(memcmp(output, sfallData, sizeof(output)) == 0);
    fclose(stream.file);

    // Reject a truncated table without leaving partial overrides behind.
    stream.file = tmpfile();
    assert(stream.file != nullptr);
    fwrite(sfallData, sizeof(sfallData) - 1, 1, stream.file);
    rewind(stream.file);
    assert(!wmRestOverridesLoad(&stream));
    assert(wmGetRestOverride(0x1234, 2) == -1);
    fclose(stream.file);
    puts("worldmap_rest_test: passed");
}
