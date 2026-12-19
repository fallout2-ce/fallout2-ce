#ifndef FILE_UTILS_H
#define FILE_UTILS_H

#include <string>

namespace fallout {

int fileCopyDecompressed(const std::string& existingFilePath, const std::string& newFilePath);
int fileCopyCompressed(const std::string& existingFilePath, const std::string& newFilePath);
int _gzdecompress_file(const std::string& existingFilePath, const std::string& newFilePath);

} // namespace fallout

#endif /* FILE_UTILS_H */
