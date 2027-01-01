// clang++ -std=c++17 -Isrc $(pkg-config --cflags sdl2) \
//   tests/resolve_path_test.cc src/platform_compat.cc \
//   $(pkg-config --libs sdl2) -lz -o /tmp/resolve_path_test
// Needs a case-sensitive file system.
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

static bool failed = false;

static void expect(const fs::path& path, const fs::path& expected)
{
    std::string actual = resolve(path);
    if (actual != expected) {
        fprintf(stderr, "%s: expected %s, got %s\n", path.c_str(), expected.c_str(), actual.c_str());
        failed = true;
    }
}

int main()
{
    char rootTemplate[] = "/tmp/resolve_path_test.XXXXXX";
    if (mkdtemp(rootTemplate) == nullptr) {
        perror("mkdtemp");
        return 1;
    }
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
            expect(root / parent / "games", root / parent / "games");
            expect(root / parent / "Games", root / parent / "Games");
            expect(root / parent / "games/new.dat", root / parent / "games/new.dat");
            expect(root / parent / "Games/new.dat", root / parent / "Games/new.dat");
            // Otherwise any case-insensitive match will do.
            if (!fs::exists(resolve(root / parent / "GAMES"))) {
                fprintf(stderr, "%s/GAMES: no match\n", parent);
                failed = true;
            }
        }
        expect(root / "single/games/fo2", root / "single/Games/FO2");
    }

    fs::remove_all(root);
    if (failed) {
        return 1;
    }
    puts(caseSensitive ? "ok" : "skipped: case-insensitive file system");
}
