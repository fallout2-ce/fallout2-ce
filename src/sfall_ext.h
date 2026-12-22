#ifndef SFALL_EXT_H
#define SFALL_EXT_H

#include <cstdint>

struct XFile;
typedef XFile File;

namespace fallout {

enum class SfallObjectIdCounterFormat {
    Unknown,
    BigEndian,
    LittleEndian,
};

void sfallLoadMods();
bool sfallSaveGameData(File* stream);
bool sfallLoadGameData(File* stream);
bool sfallReadInt32LE(File* stream, int32_t* value);
bool sfallWriteInt32LE(File* stream, int32_t value);
void sfallReserveSavedObjectIds(File* stream, SfallObjectIdCounterFormat format);

} // namespace fallout

#endif /* SFALL_EXT_H */
