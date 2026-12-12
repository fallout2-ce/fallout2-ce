// clang++ -std=c++17 -ffunction-sections -fdata-sections -Isrc
// -I/opt/homebrew/include/SDL2 -Ithird_party/lodepng tests/proto_file_names_test.cc
// -Wl,-dead_strip -o /tmp/proto_file_names_test
#include "../src/proto.cc"

#include <cassert>
#include <cstdlib>

namespace fallout {

Settings settings;
static std::unordered_map<std::string, std::string> files;
static int opens;
static bool failReads;
static bool archiveReads;

bool SystemSettings::executableIsMapper() const { return executable == "mapper"; }
char* artGetObjectTypeName(ObjectType type)
{
    static char names[OBJ_TYPE_PROTO_COUNT][16] = {
        "items", "critters", "scenery", "walls", "tiles", "misc",
    };
    return names[type];
}
File* fileOpen(const char* name, const char*)
{
    ++opens;
    auto it = files.find(name);
    if (it == files.end()) {
        return nullptr;
    }
    File* stream = new File {};
    stream->type = archiveReads ? XFileType::DFile : XFileType::File;
    stream->file = tmpfile();
    assert(stream->file != nullptr);
    const auto& contents = it->second;
    assert(fwrite(contents.data(), 1, contents.size(), stream->file) == contents.size());
    rewind(stream->file);
    return stream;
}
char* fileReadString(char* line, size_t size, File* stream)
{
    return failReads ? nullptr : fgets(line, static_cast<int>(size), stream->file);
}
int fileEof(File* stream) { return archiveReads ? 0 : feof(stream->file); }
long fileTell(File* stream) { return ftell(stream->file); }
int fileGetSize(File* stream)
{
    long position = ftell(stream->file);
    fseek(stream->file, 0, SEEK_END);
    int size = static_cast<int>(ftell(stream->file));
    fseek(stream->file, position, SEEK_SET);
    return size;
}
int fileClose(File* stream)
{
    int result = fclose(stream->file);
    delete stream;
    return result;
}
void internal_free(void* ptr) { free(ptr); }
bool messageListFree(MessageList*) { return true; }
void messageListRepositorySetProtoMessageList(int, MessageList*) { }
void messageListRepositorySetStandardMessageList(int, MessageList*) { }

static void expectName(int pid, const char* expected)
{
    char output[256];
    assert(_proto_list_str(ProtoId(pid), output) == 0);
    assert(strcmp(output, expected) == 0);
}

} // namespace fallout

int main()
{
    using namespace fallout;
    constexpr int scenery = OBJ_TYPE_SCENERY << 24;
    constexpr int walls = OBJ_TYPE_WALL << 24;
    const std::string listPath = "proto\\scenery\\scenery.lst";
    files[listPath] = "first.pro comment\r\n\r\ncaf\xe9.pro\nlast.pro";

    expectName(scenery | 4, "last.pro");
    expectName(scenery | 1, "first.pro");
    expectName(scenery | 2, "");
    expectName(scenery | 3, "caf\xe9.pro");
    assert(opens == 1); // One complete read services every PID of this type.

    char output[256] = "unchanged";
    for (int pid : { scenery, scenery | 5, scenery | 500, -1 }) {
        assert(_proto_list_str(ProtoId(pid), output) == -1);
        assert(strcmp(output, "unchanged") == 0);
    }
    assert(_proto_list_str(ProtoId(scenery | 1), nullptr) == -1);
    assert(opens == 1);

    // Prototype eviction on map changes must keep the filename index useful.
    _proto_remove_all();
    expectName(scenery | 4, "last.pro");
    assert(opens == 1);

    // A different base path must resolve through its own virtual-file source.
    strcpy(_cd_path_base, "other\\");
    files["other\\" + listPath] = "other.pro\n";
    expectName(scenery | 1, "other.pro");
    assert(opens == 2);
    _cd_path_base[0] = '\0';
    expectName(scenery | 1, "first.pro");
    assert(opens == 2);

    // Mapper edits bypass even an existing game cache for the same path.
    settings.system.executable = "mapper";
    files[listPath] = "edited.pro\n";
    expectName(scenery | 1, "edited.pro");
    files[listPath] = "edited-again.pro\n";
    expectName(scenery | 1, "edited-again.pro");
    assert(_proto_list_str(ProtoId(scenery | 2), output) == -1);
    settings.system.executable = "game";

    // Shutdown clears indexes; a fresh session must observe replaced lists.
    protoExit();
    expectName(scenery | 1, "edited-again.pro");

    // Missing files and interrupted reads must not poison subsequent lookups.
    assert(_proto_list_str(ProtoId(walls | 1), output) == -1);
    files["proto\\walls\\walls.lst"] = "wall.pro\n";
    failReads = true;
    assert(_proto_list_str(ProtoId(walls | 1), output) == -1);
    failReads = false;
    expectName(walls | 1, "wall.pro");

    files["proto\\items\\items.lst"] = "";
    assert(_proto_list_str(ProtoId(1), output) == -1);
    const int afterEmpty = opens;
    assert(_proto_list_str(ProtoId(2), output) == -1);
    assert(opens == afterEmpty);
    protoExit();

    // DAT text readers reach the entry size without setting their EOF flag.
    archiveReads = true;
    expectName(scenery | 1, "edited-again.pro");
    assert(_proto_list_str(ProtoId(1), output) == -1); // Empty archive entry.
    protoExit();
    failReads = true;
    assert(_proto_list_str(ProtoId(scenery | 1), output) == -1);
    failReads = false;
    expectName(scenery | 1, "edited-again.pro");
    protoExit();
    puts("Prototype filename tests passed: indexing, parsing, mapper edits, lifecycle, and read failures.");
}
