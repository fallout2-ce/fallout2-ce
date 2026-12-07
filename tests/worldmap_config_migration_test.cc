// clang++ -std=c++17 -ffunction-sections -fdata-sections -Isrc -I/opt/homebrew/include/SDL2 \
//   tests/worldmap_config_migration_test.cc src/game_config_migration.cc src/config.cc \
//   src/dictionary.cc src/platform_compat.cc -Wl,-dead_strip -L/opt/homebrew/lib -lSDL2 -lz -o /tmp/worldmap-config-test
#include "game_config_migration.h"
#include "settings.h"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace fallout {
void* internal_malloc(size_t size) { return std::malloc(size); }
void* internal_realloc(void* ptr, size_t size) { return std::realloc(ptr, size); }
void internal_free(void* ptr) { std::free(ptr); }
char* internal_strdup(const char* text) { return ::strdup(text); }
} // namespace fallout

int main()
{
    using namespace fallout;
    assert(UISettings { }.expand_world_map == 0);
    for (int oldMode : { 0, 1 }) {
        ScopedConfig legacy;
        ScopedConfig target;
        configSetInt(legacy.get(), "Interface", "ExpandWorldMap", oldMode);
        assert(gameConfigMigrateFromSfall(legacy.get(), target.get()));
        int value;
        assert(configGetInt(target.get(), "ui", "expand_world_map", &value) && value == oldMode);
        // Later edits to ddraw.ini never overwrite the migrated CE value.
        configSetInt(legacy.get(), "Interface", "ExpandWorldMap", (oldMode + 1) % 2);
        assert(!gameConfigMigrateFromSfall(legacy.get(), target.get()));
        assert(configGetInt(target.get(), "ui", "expand_world_map", &value) && value == oldMode);
        // Resolve the former runtime fallback once as well.
        configSetInt(target.get(), "ui", "expand_world_map", -1);
        assert(gameConfigMigrateFromSfall(legacy.get(), target.get()));
        assert(configGetInt(target.get(), "ui", "expand_world_map", &value) && value == (oldMode + 1) % 2);
    }
    ScopedConfig legacy;
    ScopedConfig target;
    assert(!gameConfigMigrateFromSfall(legacy.get(), target.get()));
    configSetInt(target.get(), "ui", "expand_world_map", -1);
    assert(gameConfigMigrateFromSfall(legacy.get(), target.get()));
    int value;
    assert(configGetInt(target.get(), "ui", "expand_world_map", &value) && value == 0);
    for (int invalidMode : { -10, 2, 99 }) {
        configRemoveKey(target.get(), "ui", "expand_world_map");
        configSetInt(legacy.get(), "Interface", "ExpandWorldMap", invalidMode);
        assert(gameConfigMigrateFromSfall(legacy.get(), target.get()));
        assert(configGetInt(target.get(), "ui", "expand_world_map", &value));
        assert(value == (invalidMode < 0 ? 0 : 1));
    }
    std::puts("World-map configuration migration passed.");
}
