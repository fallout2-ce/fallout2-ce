#ifndef SFALL_EXT_H
#define SFALL_EXT_H

#include <cstdint>

namespace fallout {

struct XFile;
typedef XFile File;

enum class SfallObjectIdCounterFormat {
    Unknown,
    BigEndian,
    LittleEndian,
};

void sfallLoadMods();
bool sfallSaveGameData(File* stream);
bool sfallLoadGameData(File* stream, SfallObjectIdCounterFormat counterFormat);
bool sfallReadInt32LE(File* stream, int32_t* value);
bool sfallWriteInt32LE(File* stream, int32_t value);

} // namespace fallout

#endif /* SFALL_EXT_H */
