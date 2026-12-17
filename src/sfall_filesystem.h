#ifndef SFALL_FILESYSTEM_H
#define SFALL_FILESYSTEM_H

#include <stddef.h>
#include <stdint.h>

#include "db.h"

namespace fallout {

int sfallFileSystemCreate(const char* path, int size);
int sfallFileSystemCopy(const char* path, const char* source);
int sfallFileSystemFind(const char* path);
void sfallFileSystemDelete(int id);
void sfallFileSystemReset();
bool sfallFileSystemResolveAlias(const char* path, char* resolvedPath, size_t resolvedPathSize);

int sfallFileSystemSize(int id);
int sfallFileSystemPos(int id);
void sfallFileSystemSeek(int id, int pos);
void sfallFileSystemResize(int id, int size);

void sfallFileSystemWriteByte(int id, uint8_t value);
void sfallFileSystemWriteShort(int id, int16_t value);
void sfallFileSystemWriteInt(int id, int32_t value);
void sfallFileSystemWriteFloat(int id, float value);
void sfallFileSystemWriteString(int id, const char* value);
void sfallFileSystemWriteBString(int id, const char* value);

int sfallFileSystemReadByte(int id);
int sfallFileSystemReadShort(int id);
int sfallFileSystemReadInt(int id);
float sfallFileSystemReadFloat(int id);

bool sfallFileSystemSave(File* stream);
bool sfallFileSystemLoad(File* stream);

} // namespace fallout

#endif // SFALL_FILESYSTEM_H
