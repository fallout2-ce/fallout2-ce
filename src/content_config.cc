#include "content_config.h"

#include "game_config_migration.h"
#include "sfall_config.h"

namespace fallout {

Config gContentConfig;

constexpr char kConfigPath[] = R"(config\game.cfg)";
constexpr char kConfigPatchPath[] = R"(config\game#patch.cfg)";

void contentConfigInit()
{
    if (gContentConfig.isInitialized()) {
        return;
    }

    if (!configInit(&gContentConfig)) {
        return;
    }

    configRead(&gContentConfig, kConfigPath, true);

    // Load the base config before migrating so the new flags can respect explicit mod settings.
    contentConfigTryMigrateFromSfall(kConfigPatchPath);
    contentConfigTryMigrateFromF2Res(kConfigPatchPath);

    // Patch config allows to override only certain fields, without replacing the whole file.
    // TODO: remove this after config patching by mods is implemented inside configRead
    configRead(&gContentConfig, kConfigPatchPath, true);
}

void contentConfigExit()
{
    if (!gContentConfig.isInitialized()) return;

    configFree(&gContentConfig);
}

bool contentConfigGetBoolWithSfallFallback(const char* section, const char* key, const char* sfallKey)
{
    bool value;
    if (configGetBool(&gContentConfig, section, key, &value)) {
        return value;
    }
    return gSfallConfigInitialized && configGetBool(&gSfallConfig, SFALL_CONFIG_MISC_KEY, sfallKey, &value) && value;
}

} // namespace fallout
