#ifndef FALLOUT_GAME_CONFIG_MIGRATION_H_
#define FALLOUT_GAME_CONFIG_MIGRATION_H_

#include "config.h"

namespace fallout {

bool gameConfigMigrateFromF2Res(const char* gameConfigFilePath, Config* gameConfig);
bool gameConfigMigrateFromSfall(Config* legacyConfig, Config* gameConfig);
void contentConfigTryMigrateFromF2Res(const char* contentConfigPath);
void contentConfigTryMigrateFromSfall(const char* contentConfigPath);

} // namespace fallout

#endif /* FALLOUT_GAME_CONFIG_MIGRATION_H_ */
