// clang++ -std=c++17 -Isrc $(pkg-config --cflags sdl2)
//   tests/resolve_path_test.cc src/platform_compat.cc
//   $(pkg-config --libs sdl2) -lz -o /tmp/resolve_path_test
// Needs a case-sensitive file system.
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "platform_compat.h"

namespace fs = std::filesystem;

static std::string resolve(const fs::path& path)
{
    char buffer[COMPAT_MAX_PATH];
    snprintf(buffer, sizeof(buffer), "%s", path.c_str());
    fallout::compat_resolve_path(buffer);
    return buffer;
}

int main()
{
    char rootTemplate[] = "/tmp/resolve_path_test.XXXXXX";
    assert(mkdtemp(rootTemplate) != nullptr);
    fs::path root = rootTemplate;

    // Directory listing order depends on the file system, so create the names
    // in both orders.
    fs::create_directories(root / "upper_first/Games");
    bool caseSensitive = fs::create_directories(root / "upper_first/games");
    fs::create_directories(root / "lower_first/games");
    fs::create_directories(root / "lower_first/Games");
    fs::create_directories(root / "single/Games/FO2");

    if (caseSensitive) {
        for (const char* parent : { "upper_first", "lower_first" }) {
            // An exact match wins, including in the middle of a path.
            assert(resolve(root / parent / "games") == root / parent / "games");
            assert(resolve(root / parent / "Games") == root / parent / "Games");
            assert(resolve(root / parent / "games/new.dat") == root / parent / "games/new.dat");
            assert(resolve(root / parent / "Games/new.dat") == root / parent / "Games/new.dat");
            // Otherwise any case-insensitive match will do.
            assert(fs::exists(resolve(root / parent / "GAMES")));
        }
        assert(resolve(root / "single/games/fo2") == root / "single/Games/FO2");
    }

    fs::remove_all(root);
    puts(caseSensitive ? "ok" : "skipped: case-insensitive file system");
}
