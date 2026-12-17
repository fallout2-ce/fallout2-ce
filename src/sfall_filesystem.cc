#include "sfall_filesystem.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <random>
#include <string>
#include <vector>

#include "art.h"
#include "db.h"
#include "debug.h"
#include "platform_compat.h"

namespace fallout {

struct SfallVirtualFile {
    bool active = false;
    bool hasData = false;
    bool tempDirty = true;
    bool isSave = false;
    std::string path;
    std::string source;
    std::string normalizedPath;
    std::string tempPath;
    std::vector<uint8_t> data;
    size_t pos = 0;
};

static constexpr size_t kMaxVirtualFileSize = 0xA00000; // 10 MB, matches sfall MAX_FILE_SIZE

static std::vector<SfallVirtualFile> files;
static uint64_t nextTempFileSeq = 1;

// Several game processes (for example parallel test runs) share the temp directory.
// A per-process random tag keeps their spill files apart.
static uint64_t getProcessTempTag()
{
    static const uint64_t tag = (static_cast<uint64_t>(std::random_device {}()) << 32) | std::random_device {}();
    return tag;
}

// Not std::filesystem: it does not link on the Android NDK 21 or on the macOS and
// iOS versions CE still targets.
static std::string getTempDirectory()
{
    for (const char* variable : { "TMPDIR", "TEMP", "TMP" }) {
        const char* value = getenv(variable);
        if (value != nullptr && value[0] != '\0') {
#ifdef _WIN32
            return std::string(value) + "\\";
#else
            return std::string(value) + "/";
#endif
        }
    }

#if defined(_WIN32) || defined(__ANDROID__)
    // Android has no /tmp. The game directory is writable.
    return "";
#else
    return "/tmp/";
#endif
}

static void removeTempFile(SfallVirtualFile& entry)
{
    if (!entry.tempPath.empty()) {
        remove(entry.tempPath.c_str());
        entry.tempPath.clear();
    }
    entry.tempDirty = true;
}

static bool materializeTempFile(SfallVirtualFile& entry)
{
    if (entry.tempPath.empty()) {
        char name[96];
        snprintf(name, sizeof(name), "f2ce_vfs_%016llx_%llu.bin",
            static_cast<unsigned long long>(getProcessTempTag()),
            static_cast<unsigned long long>(nextTempFileSeq++));
        entry.tempPath = getTempDirectory() + name;
        entry.tempDirty = true;
    }

    if (!entry.tempDirty) {
        return true;
    }

    FILE* fp = fopen(entry.tempPath.c_str(), "wb");
    if (fp == nullptr) {
        debugPrint("[SFALL-VFS-ERROR] failed to open temp file \"%s\" for virtual file \"%s\"\n",
            entry.tempPath.c_str(), entry.path.c_str());
        return false;
    }
    if (!entry.data.empty()) {
        if (fwrite(entry.data.data(), 1, entry.data.size(), fp) != entry.data.size()) {
            fclose(fp);
            debugPrint("[SFALL-VFS-ERROR] failed to write temp file \"%s\" for virtual file \"%s\"\n",
                entry.tempPath.c_str(), entry.path.c_str());
            return false;
        }
    }
    fclose(fp);
    entry.tempDirty = false;
    return true;
}

static std::string normalizePath(const char* path)
{
    std::string normalized = path != nullptr ? path : "";
    for (char& ch : normalized) {
        if (ch == '/') {
            ch = '\\';
        } else if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return normalized;
}

static bool isSoundEffectsPath(const std::string& normalizedPath)
{
    return normalizedPath.rfind("sound\\sfx\\", 0) == 0;
}

static int findFileIndex(const char* path)
{
    if (path == nullptr || path[0] == '\0') {
        return -1;
    }

    std::string normalized = normalizePath(path);
    for (size_t index = 0; index < files.size(); index++) {
        if (files[index].active && files[index].normalizedPath == normalized) {
            return static_cast<int>(index);
        }
    }

    return -1;
}

static SfallVirtualFile* getActiveFile(int id)
{
    if (id < 0 || id >= static_cast<int>(files.size()) || !files[id].active) {
        return nullptr;
    }
    return &files[id];
}

static bool ensureDataMaterialized(SfallVirtualFile* entry)
{
    if (entry == nullptr) {
        return false;
    }
    if (entry->hasData) {
        return true;
    }
    if (entry->source.empty()) {
        entry->hasData = true;
        return true;
    }

    File* stream = fileOpen(entry->source.c_str(), "rb");
    if (stream == nullptr) {
        return false;
    }
    int size = fileGetSize(stream);
    if (size < 0) {
        fileClose(stream);
        return false;
    }
    entry->data.resize(static_cast<size_t>(size));
    if (size > 0) {
        fileRead(entry->data.data(), 1, static_cast<size_t>(size), stream);
    }
    fileClose(stream);
    entry->pos = 0;
    entry->hasData = true;
    return true;
}

static int allocateSlot(SfallVirtualFile&& entry)
{
    for (size_t index = 0; index < files.size(); index++) {
        if (!files[index].active) {
            files[index] = std::move(entry);
            artCacheFlush();
            return static_cast<int>(index);
        }
    }

    files.push_back(std::move(entry));
    artCacheFlush();
    return static_cast<int>(files.size() - 1);
}

int sfallFileSystemCreate(const char* path, int size)
{
    if (path == nullptr || path[0] == '\0' || size < 0) {
        return -1;
    }

    if (size < 0 || static_cast<size_t>(size) > kMaxVirtualFileSize) {
        return -1;
    }

    if (findFileIndex(path) != -1) {
        return -1;
    }

    SfallVirtualFile entry;
    entry.active = true;
    entry.hasData = true;
    entry.path = path;
    entry.normalizedPath = normalizePath(path);
    entry.data.assign(static_cast<size_t>(size), 0);
    entry.pos = 0;

    return allocateSlot(std::move(entry));
}

int sfallFileSystemCopy(const char* path, const char* source)
{
    if (path == nullptr || path[0] == '\0' || source == nullptr || source[0] == '\0') {
        return -1;
    }

    int existingIndex = findFileIndex(path);
    if (existingIndex != -1) {
        return existingIndex;
    }

    int fileSize = 0;
    if (dbGetFileSize(source, &fileSize) != 0) {
        return -1;
    }

    SfallVirtualFile entry;
    entry.active = true;
    entry.hasData = false;
    entry.path = path;
    entry.source = normalizePath(source);
    entry.normalizedPath = normalizePath(path);
    entry.pos = 0;

    return allocateSlot(std::move(entry));
}

int sfallFileSystemFind(const char* path)
{
    return findFileIndex(path);
}

void sfallFileSystemDelete(int id)
{
    SfallVirtualFile* entry = getActiveFile(id);
    if (entry == nullptr) {
        return;
    }

    removeTempFile(*entry);
    entry->active = false;
    entry->hasData = false;
    entry->path.clear();
    entry->source.clear();
    entry->normalizedPath.clear();
    entry->data.clear();
    entry->pos = 0;
    artCacheFlush();
}

void sfallFileSystemReset()
{
    if (files.empty()) {
        return;
    }

    for (auto& entry : files) {
        removeTempFile(entry);
    }
    files.clear();
    artCacheFlush();
}

bool sfallFileSystemResolveAlias(const char* path, char* resolvedPath, size_t resolvedPathSize)
{
    if (path == nullptr || path[0] == '\0' || resolvedPath == nullptr || resolvedPathSize == 0) {
        return false;
    }

    std::string normalized = normalizePath(path);
    if (isSoundEffectsPath(normalized)) {
        return false;
    }

    int index = findFileIndex(path);
    if (index == -1) {
        return false;
    }

    SfallVirtualFile& entry = files[index];
    if (entry.hasData) {
        if (!materializeTempFile(entry)) {
            return false;
        }
        int written = snprintf(resolvedPath, resolvedPathSize, "%s", entry.tempPath.c_str());
        return written >= 0 && static_cast<size_t>(written) < resolvedPathSize;
    }

    if (entry.source.empty() || entry.source == path) {
        return false;
    }

    int written = snprintf(resolvedPath, resolvedPathSize, "%s", entry.source.c_str());
    return written >= 0 && static_cast<size_t>(written) < resolvedPathSize;
}

int sfallFileSystemSize(int id)
{
    SfallVirtualFile* entry = getActiveFile(id);
    if (!ensureDataMaterialized(entry)) {
        return 0;
    }
    return static_cast<int>(entry->data.size());
}

int sfallFileSystemPos(int id)
{
    SfallVirtualFile* entry = getActiveFile(id);
    if (!ensureDataMaterialized(entry)) {
        return 0;
    }
    return static_cast<int>(entry->pos);
}

void sfallFileSystemSeek(int id, int pos)
{
    SfallVirtualFile* entry = getActiveFile(id);
    if (!ensureDataMaterialized(entry)) {
        return;
    }
    if (pos < 0 || static_cast<size_t>(pos) > entry->data.size()) {
        return;
    }
    entry->pos = static_cast<size_t>(pos);
}

void sfallFileSystemResize(int id, int size)
{
    SfallVirtualFile* entry = getActiveFile(id);
    if (!ensureDataMaterialized(entry)) {
        return;
    }
    if (size == -1) {
        entry->isSave = true;
        return;
    }
    if (size < 0 || static_cast<size_t>(size) > kMaxVirtualFileSize) {
        return;
    }
    entry->data.resize(static_cast<size_t>(size), 0);
    entry->pos = 0;
    entry->tempDirty = true;
}

static void writeBytes(int id, const void* src, size_t len)
{
    SfallVirtualFile* entry = getActiveFile(id);
    if (!ensureDataMaterialized(entry) || len == 0) {
        return;
    }
    if (entry->pos + len > entry->data.size()) {
        return;
    }
    memcpy(entry->data.data() + entry->pos, src, len);
    entry->pos += len;
    entry->tempDirty = true;
}

void sfallFileSystemWriteByte(int id, uint8_t value)
{
    writeBytes(id, &value, sizeof(value));
}

void sfallFileSystemWriteShort(int id, int16_t value)
{
    uint16_t bits = static_cast<uint16_t>(value);
    uint8_t bytes[2] = {
        static_cast<uint8_t>((bits >> 8) & 0xFF),
        static_cast<uint8_t>(bits & 0xFF),
    };
    writeBytes(id, bytes, sizeof(bytes));
}

void sfallFileSystemWriteInt(int id, int32_t value)
{
    uint32_t bits = static_cast<uint32_t>(value);
    uint8_t bytes[4] = {
        static_cast<uint8_t>((bits >> 24) & 0xFF),
        static_cast<uint8_t>((bits >> 16) & 0xFF),
        static_cast<uint8_t>((bits >> 8) & 0xFF),
        static_cast<uint8_t>(bits & 0xFF),
    };
    writeBytes(id, bytes, sizeof(bytes));
}

void sfallFileSystemWriteFloat(int id, float value)
{
    uint32_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    sfallFileSystemWriteInt(id, static_cast<int32_t>(bits));
}

void sfallFileSystemWriteString(int id, const char* value)
{
    if (value == nullptr) {
        return;
    }
    writeBytes(id, value, strlen(value) + 1);
}

void sfallFileSystemWriteBString(int id, const char* value)
{
    if (value == nullptr) {
        return;
    }
    size_t len = strlen(value);
    if (len > 0) {
        writeBytes(id, value, len);
    }
}

static bool readBytes(int id, void* dst, size_t len)
{
    SfallVirtualFile* entry = getActiveFile(id);
    if (!ensureDataMaterialized(entry) || entry->pos + len > entry->data.size()) {
        return false;
    }
    memcpy(dst, entry->data.data() + entry->pos, len);
    entry->pos += len;
    return true;
}

int sfallFileSystemReadByte(int id)
{
    uint8_t value = 0;
    if (!readBytes(id, &value, sizeof(value))) {
        return 0;
    }
    return static_cast<int>(value);
}

int sfallFileSystemReadShort(int id)
{
    uint8_t bytes[2] = {};
    if (!readBytes(id, bytes, sizeof(bytes))) {
        return 0;
    }
    int16_t value = static_cast<int16_t>((static_cast<uint16_t>(bytes[0]) << 8) | static_cast<uint16_t>(bytes[1]));
    return static_cast<int>(value);
}

int sfallFileSystemReadInt(int id)
{
    uint8_t bytes[4] = {};
    if (!readBytes(id, bytes, sizeof(bytes))) {
        return 0;
    }
    int32_t value = static_cast<int32_t>(
        (static_cast<uint32_t>(bytes[0]) << 24)
        | (static_cast<uint32_t>(bytes[1]) << 16)
        | (static_cast<uint32_t>(bytes[2]) << 8)
        | static_cast<uint32_t>(bytes[3]));
    return static_cast<int>(value);
}

float sfallFileSystemReadFloat(int id)
{
    uint8_t bytes[4] = {};
    if (!readBytes(id, bytes, sizeof(bytes))) {
        return 0.0f;
    }
    uint32_t bits = (static_cast<uint32_t>(bytes[0]) << 24)
        | (static_cast<uint32_t>(bytes[1]) << 16)
        | (static_cast<uint32_t>(bytes[2]) << 8)
        | static_cast<uint32_t>(bytes[3]);
    float value = 0.0f;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

bool sfallFileSystemSave(File* stream)
{
    uint32_t count = 0;
    for (const auto& entry : files) {
        if (entry.active && entry.isSave) {
            count++;
        }
    }
    if (fileWriteUInt32(stream, count) != 0) {
        return false;
    }
    for (const auto& entry : files) {
        if (!entry.active || !entry.isSave) {
            continue;
        }
        uint32_t pathLen = static_cast<uint32_t>(entry.path.size());
        uint32_t sourceLen = static_cast<uint32_t>(entry.source.size());
        uint8_t hasData = entry.hasData ? 1 : 0;
        uint32_t dataLen = entry.hasData ? static_cast<uint32_t>(entry.data.size()) : 0;
        uint32_t pos = static_cast<uint32_t>(entry.pos);

        if (fileWriteUInt32(stream, pathLen) != 0
            || (pathLen > 0 && fileWrite(entry.path.data(), 1, pathLen, stream) != pathLen)
            || fileWriteUInt32(stream, sourceLen) != 0
            || (sourceLen > 0 && fileWrite(entry.source.data(), 1, sourceLen, stream) != sourceLen)
            || fileWriteUInt8(stream, hasData) != 0
            || fileWriteUInt32(stream, dataLen) != 0
            || (dataLen > 0 && fileWrite(entry.data.data(), 1, dataLen, stream) != dataLen)
            || fileWriteUInt32(stream, pos) != 0) {
            return false;
        }
    }
    return true;
}

bool sfallFileSystemLoad(File* stream)
{
    sfallFileSystemReset();

    uint32_t count = 0;
    if (fileReadUInt32(stream, &count) != 0) {
        return false;
    }

    files.reserve(count);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t pathLen = 0;
        uint32_t sourceLen = 0;
        uint8_t hasData = 0;
        uint32_t dataLen = 0;
        uint32_t pos = 0;

        if (fileReadUInt32(stream, &pathLen) != 0) {
            return false;
        }
        std::string path(pathLen, '\0');
        if (pathLen > 0 && fileRead(path.data(), 1, pathLen, stream) != pathLen) {
            return false;
        }

        if (fileReadUInt32(stream, &sourceLen) != 0) {
            return false;
        }
        std::string source(sourceLen, '\0');
        if (sourceLen > 0 && fileRead(source.data(), 1, sourceLen, stream) != sourceLen) {
            return false;
        }

        if (fileReadUInt8(stream, &hasData) != 0 || fileReadUInt32(stream, &dataLen) != 0) {
            return false;
        }
        std::vector<uint8_t> data(dataLen);
        if (dataLen > 0 && fileRead(data.data(), 1, dataLen, stream) != dataLen) {
            return false;
        }

        if (fileReadUInt32(stream, &pos) != 0) {
            return false;
        }

        SfallVirtualFile entry;
        entry.active = true;
        entry.isSave = true;
        entry.hasData = hasData != 0;
        entry.path = std::move(path);
        entry.source = std::move(source);
        entry.normalizedPath = normalizePath(entry.path.c_str());
        entry.data = std::move(data);
        entry.pos = std::min(static_cast<size_t>(pos), entry.data.size());
        files.push_back(std::move(entry));
    }

    artCacheFlush();
    return true;
}

} // namespace fallout
