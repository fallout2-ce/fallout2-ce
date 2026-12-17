// clang++ -std=c++17 -Isrc tests/sfall_filesystem_test.cc src/sfall_filesystem.cc
// -o /tmp/sfall_filesystem_test && /tmp/sfall_filesystem_test
#include "sfall_filesystem.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "db.h"

namespace fallout {

void artCacheFlush() { }
int debugPrint(const char*, ...) { return 0; }
int dbGetFileSize(const char*, int*) { return -1; }
File* fileOpen(const char*, const char*) { return nullptr; }
int fileClose(File*) { return 0; }
int fileGetSize(File*) { return 0; }
size_t fileRead(void* buffer, size_t size, size_t count, File* stream) { return fread(buffer, size, count, stream->file); }
size_t fileWrite(const void* buffer, size_t size, size_t count, File* stream) { return fwrite(buffer, size, count, stream->file); }
int fileWriteUInt8(File* stream, unsigned char value) { return fwrite(&value, 1, 1, stream->file) == 1 ? 0 : -1; }
int fileWriteUInt32(File* stream, unsigned int value) { return fwrite(&value, 4, 1, stream->file) == 1 ? 0 : -1; }
int fileReadUInt8(File* stream, unsigned char* value) { return fread(value, 1, 1, stream->file) == 1 ? 0 : -1; }
int fileReadUInt32(File* stream, unsigned int* value) { return fread(value, 4, 1, stream->file) == 1 ? 0 : -1; }

} // namespace fallout

int main()
{
    using namespace fallout;

    assert(sfallFileSystemCreate(nullptr, 4) == -1);
    assert(sfallFileSystemCreate("art/a.frm", -1) == -1);
    int id = sfallFileSystemCreate("art/a.frm", 4);
    assert(id >= 0);
    assert(sfallFileSystemCreate("ART\\A.FRM", 4) == -1);
    assert(sfallFileSystemFind("Art\\a.frm") == id);
    assert(sfallFileSystemSize(id) == 4 && sfallFileSystemPos(id) == 0);

    // Writes past the end are ignored; resize first (and resize resets pos to 0).
    sfallFileSystemSeek(id, 4);
    sfallFileSystemWriteByte(id, 0xAB);
    assert(sfallFileSystemSize(id) == 4 && sfallFileSystemPos(id) == 4);

    sfallFileSystemResize(id, 15);
    assert(sfallFileSystemSize(id) == 15 && sfallFileSystemPos(id) == 0);
    sfallFileSystemSeek(id, 4);
    sfallFileSystemWriteByte(id, 0xAB);
    sfallFileSystemWriteShort(id, -2);
    sfallFileSystemWriteInt(id, 123456);
    sfallFileSystemWriteFloat(id, 1.5f);
    assert(sfallFileSystemPos(id) == 15);
    sfallFileSystemSeek(id, 4);
    assert(sfallFileSystemReadByte(id) == 0xAB);
    assert(sfallFileSystemReadShort(id) == -2);
    assert(sfallFileSystemReadInt(id) == 123456);
    assert(sfallFileSystemReadFloat(id) == 1.5f);
    assert(sfallFileSystemReadByte(id) == 0);

    // Multi-byte values are stored big-endian (matches sfall).
    sfallFileSystemSeek(id, 5);
    assert(sfallFileSystemReadByte(id) == 0xFF && sfallFileSystemReadByte(id) == 0xFE);

    // Out-of-range seeks are ignored (matches sfall).
    sfallFileSystemSeek(id, 3);
    sfallFileSystemSeek(id, -5);
    assert(sfallFileSystemPos(id) == 3);
    sfallFileSystemSeek(id, 1000);
    assert(sfallFileSystemPos(id) == 3);
    sfallFileSystemResize(id, 5);
    assert(sfallFileSystemSize(id) == 5 && sfallFileSystemPos(id) == 0);

    // Engine reads go through a temp file with the same bytes.
    char resolved[1024];
    assert(sfallFileSystemResolveAlias("art/a.frm", resolved, sizeof(resolved)));
    FILE* spill = fopen(resolved, "rb");
    assert(spill != nullptr);
    fseek(spill, 4, SEEK_SET);
    assert(fgetc(spill) == 0xAB && fgetc(spill) == EOF);
    fclose(spill);
    int sfx = sfallFileSystemCreate("sound/sfx/x.acm", 1);
    assert(sfx >= 0);
    assert(!sfallFileSystemResolveAlias("sound/sfx/x.acm", resolved + 0, sizeof(resolved)));

    // Only files marked with fs_resize(id, -1) are persisted on save.
    sfallFileSystemResize(id, -1);
    assert(sfallFileSystemFind("art/a.frm") == id);
    sfallFileSystemSeek(id, 4);
    XFile file {};
    file.file = tmpfile();
    assert(file.file != nullptr && sfallFileSystemSave(&file));
    assert(sfallFileSystemResolveAlias("art/a.frm", resolved, sizeof(resolved)));
    sfallFileSystemReset();
    assert(fopen(resolved, "rb") == nullptr);
    assert(sfallFileSystemFind("art/a.frm") == -1);
    rewind(file.file);
    assert(sfallFileSystemLoad(&file));
    id = sfallFileSystemFind("art/a.frm");
    assert(id >= 0 && sfallFileSystemPos(id) == 4);
    assert(sfallFileSystemFind("sound/sfx/x.acm") == -1);
    assert(sfallFileSystemReadByte(id) == 0xAB);
    sfallFileSystemDelete(id);
    assert(sfallFileSystemFind("art/a.frm") == -1);

    // write_string adds the terminating zero, write_bstring does not.
    int text = sfallFileSystemCreate("data/t.txt", 5);
    sfallFileSystemWriteString(text, "ab");
    assert(sfallFileSystemPos(text) == 3);
    sfallFileSystemWriteBString(text, "cd");
    assert(sfallFileSystemSize(text) == 5);
    sfallFileSystemSeek(text, 0);
    for (char expected : { 'a', 'b', '\0', 'c', 'd' }) {
        assert(sfallFileSystemReadByte(text) == expected);
    }

    sfallFileSystemReset();
    fclose(file.file);

    puts("sfall virtual file system: all checks passed");
}
