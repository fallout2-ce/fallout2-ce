#ifndef CE_SAVE_GAME_H
#define CE_SAVE_GAME_H

#include "sfall_ext.h"

namespace fallout {

bool ceSaveGameData(const char* path);
SfallObjectIdCounterFormat ceSaveObjectIdCounterFormat(const char* path);
void ceLoadGameData(const char* path);

} // namespace fallout

#endif /* CE_SAVE_GAME_H */
