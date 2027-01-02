#include "dfile.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include "fpattern_windows.h"

#include "platform_compat.h"

namespace fallout {

// The size of decompression buffer for reading compressed [DFile]s.
#define DFILE_DECOMPRESSION_BUFFER_SIZE (0x1000)

// Specifies that [DFile] has unget character.
//
// NOTE: There is an unused function at 0x4E5894 which ungets one character and
// stores it in [ungotten]. Since that function is not used, this flag will
// never be set.
#define DFILE_HAS_UNGETC (0x01)

// Specifies that [DFile] has reached end of stream.
#define DFILE_EOF (0x02)

// Specifies that [DFile] is in error state.
//
// [dfileRewind] can be used to clear this flag.
#define DFILE_ERROR (0x04)

// Specifies that [DFile] was opened in text mode.
#define DFILE_TEXT (0x08)

// Specifies that [DFile] has unget compressed character.
#define DFILE_HAS_COMPRESSED_UNGETC (0x10)

static int dbaseFindEntryByFilePath(const void* file, const void* entryName);
static int dbaseFindEntryByFilePathForSort(const void* a, const void* b);
static bool dbaseZipIsEocd(const unsigned char* p);

enum class ZipSignature : int {
    NOT_ZIP = 0,
    ZIP = 1,
    EMPTY = 2
};
static ZipSignature dbaseCheckZipSignature(FILE* stream);
static bool dfileDecompressInit(z_streamp stream, DBaseFormat format, unsigned char* buffer);
static bool dbaseParseZip(DBase* dbase, FILE* stream, DBaseErrorFlags& errorFlags);
static DFile* dfileOpenInternal(DBase* dbase, const std::string& filename, const std::string& mode, DFile* dfile);
static int dfileReadCharInternal(DFile* stream);
static bool dfileReadCompressed(DFile* stream, void* ptr, size_t size);
static void dfileUngetCompressed(DFile* stream, int ch);

// Reads .DAT or .ZIP file contents.
//
// 0x4E4F58 dbase_open
DBase* dbaseOpen(const std::string& filePath, DBaseErrorFlags* errorFlags)
{
    assert(!filePath.empty()); // "filename", "dfile.c", 74

    FILE* stream = compat_fopen(filePath.c_str(), "rb");
    if (stream == nullptr) {
        return nullptr;
    }

    ZipSignature zipStatus = dbaseCheckZipSignature(stream);
    if (zipStatus == ZipSignature::EMPTY) {
        if (errorFlags) {
            *errorFlags = DBaseErrorFlags::Empty;
        }
        fclose(stream);
        return nullptr;
    }

    DBase* dbase = (DBase*)malloc(sizeof(*dbase));
    if (dbase == nullptr) {
        fclose(stream);
        return nullptr;
    }
    memset(dbase, 0, sizeof(*dbase));

    if (zipStatus == ZipSignature::ZIP) {
        dbase->format = DBaseFormat::ZIP;
        dbase->dataOffset = 0;
        dbase->path = compat_strdup(filePath.c_str());

        DBaseErrorFlags zipErrorFlags = DBaseErrorFlags::None;
        if (!dbaseParseZip(dbase, stream, zipErrorFlags)
            || zipErrorFlags != DBaseErrorFlags::None) {
            if (errorFlags) {
                *errorFlags = zipErrorFlags;
            }
            dbaseClose(dbase);
            fclose(stream);
            return nullptr;
        }

        fclose(stream);
        return dbase;
    }

    dbase->format = DBaseFormat::DAT;

    // DAT format: parse footer.
    // Reposition stream to read footer, which contains two 32-bit ints.
    int fileSize = getFileSize(stream);
    if (fseek(stream, fileSize - sizeof(int) * 2, SEEK_SET) != 0) {
        goto err;
    }

    // Read the size of entries table.
    int entriesDataSize;
    if (fread(&entriesDataSize, sizeof(entriesDataSize), 1, stream) != 1) {
        goto err;
    }

    // Read the size of entire dbase content.
    //
    // NOTE: It appears that this approach allows existence of arbitrary data in
    // the beginning of the .DAT file.
    int dbaseDataSize;
    if (fread(&dbaseDataSize, sizeof(dbaseDataSize), 1, stream) != 1) {
        goto err;
    }

    // Reposition stream to the beginning of the entries table.
    if (fseek(stream, fileSize - entriesDataSize - sizeof(int) * 2, SEEK_SET) != 0) {
        goto err;
    }

    if (fread(&(dbase->entriesLength), sizeof(dbase->entriesLength), 1, stream) != 1) {
        goto err;
    }

    dbase->entries = (DBaseEntry*)malloc(sizeof(*dbase->entries) * dbase->entriesLength);
    if (dbase->entries == nullptr) {
        goto err;
    }

    memset(dbase->entries, 0, sizeof(*dbase->entries) * dbase->entriesLength);

    // Read entries one by one, stopping on any error.
    int entryIndex;
    for (entryIndex = 0; entryIndex < dbase->entriesLength; entryIndex++) {
        DBaseEntry* entry = &(dbase->entries[entryIndex]);

        int pathLength;
        if (fread(&pathLength, sizeof(pathLength), 1, stream) != 1) {
            break;
        }

        entry->path = (char*)malloc(pathLength + 1);
        if (entry->path == nullptr) {
            break;
        }

        if (fread(entry->path, pathLength, 1, stream) != 1) {
            break;
        }

        entry->path[pathLength] = '\0';

        if (fread(&(entry->compressed), sizeof(entry->compressed), 1, stream) != 1) {
            break;
        }

        if (fread(&(entry->uncompressedSize), sizeof(entry->uncompressedSize), 1, stream) != 1) {
            break;
        }

        if (fread(&(entry->dataSize), sizeof(entry->dataSize), 1, stream) != 1) {
            break;
        }

        if (fread(&(entry->dataOffset), sizeof(entry->dataOffset), 1, stream) != 1) {
            break;
        }
    }

    if (entryIndex < dbase->entriesLength) {
        // We haven't reached the end, which means there was an error while
        // reading entries.
        goto err;
    }

    dbase->path = compat_strdup(filePath.c_str());
    dbase->dataOffset = fileSize - dbaseDataSize;

    fclose(stream);

    return dbase;

err:

    dbaseClose(dbase);

    fclose(stream);

    return nullptr;
}

// Closes [dbase], all open file handles, frees all associated resources,
// including the [dbase] itself.
//
// 0x4E5270 dbase_close
bool dbaseClose(DBase* dbase)
{
    assert(dbase); // "dbase", "dfile.c", 173

    DFile* curr = dbase->dfileHead;
    while (curr != nullptr) {
        DFile* next = curr->next;
        dfileClose(curr);
        curr = next;
    }

    if (dbase->entries != nullptr) {
        for (int index = 0; index < dbase->entriesLength; index++) {
            DBaseEntry* entry = &(dbase->entries[index]);
            char* entryName = entry->path;
            if (entryName != nullptr) {
                free(entryName);
            }
        }
        free(dbase->entries);
    }

    if (dbase->path != nullptr) {
        free(dbase->path);
    }

    memset(dbase, 0, sizeof(*dbase));

    free(dbase);

    return true;
}

// 0x4E5308 dbase_findfirst
bool dbaseFindFirstEntry(DBase* dbase, DFileFindData* findFileData, const std::string& pattern)
{
    // .dat files always have windows style paths
    for (int index = 0; index < dbase->entriesLength; index++) {
        DBaseEntry* entry = &(dbase->entries[index]);
        if (fpattern_windows_match(pattern.c_str(), entry->path)) {
            strcpy(findFileData->fileName, entry->path);
            strcpy(findFileData->pattern, pattern.c_str());
            findFileData->index = index;
            return true;
        }
    }

    return false;
}

// 0x4E53A0 dbase_findnext
bool dbaseFindNextEntry(DBase* dbase, DFileFindData* findFileData)
{
    for (int index = findFileData->index + 1; index < dbase->entriesLength; index++) {
        DBaseEntry* entry = &(dbase->entries[index]);
        if (fpattern_windows_match(findFileData->pattern, entry->path)) {
            strcpy(findFileData->fileName, entry->path);
            findFileData->index = index;
            return true;
        }
    }

    return false;
}

// 0x4E541C dbase_findclose
bool dbaseFindClose(DBase* dbase, DFileFindData* findFileData)
{
    return true;
}

// [filelength].
//
// 0x4E5424 dfile_filelength
long dfileGetSize(DFile* stream)
{
    return stream->entry->uncompressedSize;
}

// [fclose].
//
// 0x4E542C dfile_fclose
int dfileClose(DFile* stream)
{
    assert(stream); // "stream", "dfile.c", 253

    int rc = 0;

    if (stream->entry->compressed == 1) {
        if (inflateEnd(stream->decompressionStream) != Z_OK) {
            rc = -1;
        }
    }

    if (stream->decompressionStream != nullptr) {
        free(stream->decompressionStream);
    }

    if (stream->decompressionBuffer != nullptr) {
        free(stream->decompressionBuffer);
    }

    if (stream->stream != nullptr) {
        fclose(stream->stream);
    }

    // Loop thru open file handles and find previous to remove current handle
    // from linked list.
    //
    // NOTE: Compiled code is slightly different.
    DFile* curr = stream->dbase->dfileHead;
    DFile* prev = nullptr;
    while (curr != nullptr) {
        if (curr == stream) {
            break;
        }

        prev = curr;
        curr = curr->next;
    }

    if (curr != nullptr) {
        if (prev == nullptr) {
            stream->dbase->dfileHead = stream->next;
        } else {
            prev->next = stream->next;
        }
    }

    memset(stream, 0, sizeof(*stream));

    free(stream);

    return rc;
}

// [fopen].
//
// 0x4E5504 dfile_fopen
DFile* dfileOpen(DBase* dbase, const std::string& filePath, const std::string& mode)
{
    assert(dbase); // dfile.c, 295
    assert(!filePath.empty()); // dfile.c, 296
    assert(!mode.empty()); // dfile.c, 297

    return dfileOpenInternal(dbase, filePath, mode, nullptr);
}

// [vfprintf].
//
// 0x4E56C0 dfile_vfprintf
int dfilePrintFormattedArgs(DFile* stream, const std::string& format, va_list args)
{
    assert(stream); // "stream", "dfile.c", 368
    assert(!format.empty()); // "format", "dfile.c", 369

    return -1;
}

// [fgetc].
//
// This function reports \r\n sequence as one character \n, even though it
// consumes two characters from the underlying stream.
//
// 0x4E5700 dfile_fgetc
int dfileReadChar(DFile* stream)
{
    assert(stream); // "stream", "dfile.c", 384

    if ((stream->flags & DFILE_EOF) != 0 || (stream->flags & DFILE_ERROR) != 0) {
        return -1;
    }

    if ((stream->flags & DFILE_HAS_UNGETC) != 0) {
        stream->flags &= ~DFILE_HAS_UNGETC;
        return stream->ungotten;
    }

    int ch = dfileReadCharInternal(stream);
    if (ch == -1) {
        stream->flags |= DFILE_EOF;
    }

    return ch;
}

// [fgets].
//
// Both Windows (\r\n) and Unix (\n) line endings are recognized. Windows
// line ending is reported as \n.
//
// 0x4E5764 dfile_fgets
char* dfileReadString(char* string, int size, DFile* stream)
{
    assert(string); // "s", "dfile.c", 407
    assert(size); // "n", "dfile.c", 408
    assert(stream); // "stream", "dfile.c", 409

    if ((stream->flags & DFILE_EOF) != 0 || (stream->flags & DFILE_ERROR) != 0) {
        return nullptr;
    }

    char* pch = string;

    if ((stream->flags & DFILE_HAS_UNGETC) != 0) {
        *pch++ = stream->ungotten & 0xFF;
        size--;
        stream->flags &= ~DFILE_HAS_UNGETC;
    }

    // Read up to size - 1 characters one by one saving space for the null
    // terminator.
    for (int index = 0; index < size - 1; index++) {
        int ch = dfileReadCharInternal(stream);
        if (ch == -1) {
            break;
        }

        *pch++ = ch & 0xFF;

        if (ch == '\n') {
            break;
        }
    }

    if (pch == string) {
        // No character was set into the buffer.
        return nullptr;
    }

    *pch = '\0';

    return string;
}

// [fputc].
//
// 0x4E5830 dfile_fputc
int dfileWriteChar(int ch, DFile* stream)
{
    assert(stream); // "stream", "dfile.c", 437

    // not implemented

    return -1;
}

// [fputs].
//
// 0x4E5854 dfile_fputs
int dfileWriteString(const std::string& string, DFile* stream)
{
    assert(!string.empty()); // "s", "dfile.c", 448
    assert(stream); // "stream", "dfile.c", 449

    // not implemented

    return -1;
}

// [fread].
//
// 0x4E58FC dfile_fread
size_t dfileRead(void* ptr, size_t size, size_t count, DFile* stream)
{
    assert(ptr); // "ptr", "dfile.c", 499
    assert(stream); // "stream", dfile.c, 500

    if ((stream->flags & DFILE_EOF) != 0 || (stream->flags & DFILE_ERROR) != 0) {
        return 0;
    }

    size_t remainingSize = stream->entry->uncompressedSize - stream->position;
    if ((stream->flags & DFILE_HAS_UNGETC) != 0) {
        remainingSize++;
    }

    size_t bytesToRead = size * count;
    if (remainingSize < bytesToRead) {
        bytesToRead = remainingSize;
        stream->flags |= DFILE_EOF;
    }

    size_t extraBytesRead = 0;
    if ((stream->flags & DFILE_HAS_UNGETC) != 0) {
        unsigned char* byteBuffer = (unsigned char*)ptr;
        *byteBuffer++ = stream->ungotten & 0xFF;
        ptr = byteBuffer;

        bytesToRead--;

        stream->flags &= ~DFILE_HAS_UNGETC;
        extraBytesRead = 1;
    }

    size_t bytesRead;
    if (stream->entry->compressed == 1) {
        if (!dfileReadCompressed(stream, ptr, bytesToRead)) {
            stream->flags |= DFILE_ERROR;
            return false;
        }

        bytesRead = bytesToRead;
    } else {
        bytesRead = fread(ptr, 1, bytesToRead, stream->stream) + extraBytesRead;
        stream->position += bytesRead;
    }

    return bytesRead / size;
}

// [fwrite].
//
// 0x4E59F8 dfile_fwrite
size_t dfileWrite(const void* ptr, size_t size, size_t count, DFile* stream)
{
    assert(ptr); // "ptr", "dfile.c", 538
    assert(stream); // "stream", "dfile.c", 539

    // not implemented

    return count - 1;
}

// [fseek].
//
// 0x4E5A74 dfile_fseek
int dfileSeek(DFile* stream, long offset, int origin)
{
    assert(stream); // "stream", "dfile.c", 569

    if ((stream->flags & DFILE_ERROR) != 0) {
        return 1;
    }

    if ((stream->flags & DFILE_TEXT) != 0) {
        if (offset != 0 && origin != SEEK_SET) {
            // NOTE: For unknown reason this function does not allow arbitrary
            // seeks in text streams, whether compressed or not. It only
            // supports rewinding. Probably because of reading functions which
            // handle \r\n sequence as \n.
            return 1;
        }
    }

    long offsetFromBeginning;
    switch (origin) {
    case SEEK_SET:
        offsetFromBeginning = offset;
        break;
    case SEEK_CUR:
        offsetFromBeginning = stream->position + offset;
        break;
    case SEEK_END:
        offsetFromBeginning = stream->entry->uncompressedSize + offset;
        break;
    default:
        return 1;
    }

    if (offsetFromBeginning >= stream->entry->uncompressedSize) {
        return 1;
    }

    long pos = stream->position;
    if (offsetFromBeginning == pos) {
        stream->flags &= ~(DFILE_HAS_UNGETC | DFILE_EOF);
        return 0;
    }

    if (offsetFromBeginning != 0) {
        if (stream->entry->compressed == 1) {
            if (offsetFromBeginning < pos) {
                // We cannot go backwards in compressed stream, so the only way
                // is to start from the beginning.
                dfileRewind(stream);
            }

            // Consume characters one by one until we reach specified offset.
            while (offsetFromBeginning > stream->position) {
                if (dfileReadCharInternal(stream) == -1) {
                    return 1;
                }
            }
        } else {
            if (fseek(stream->stream, offsetFromBeginning - pos, SEEK_CUR) != 0) {
                stream->flags |= DFILE_ERROR;
                return 1;
            }

            // FIXME: I'm not sure what this assignment means. This field is
            // only meaningful when reading compressed streams.
            stream->compressedBytesRead = offsetFromBeginning;

            // The position the stream is at now: the next seek counts from it,
            // reads stop at the entry's end by it.
            stream->position = offsetFromBeginning;
        }

        stream->flags &= ~(DFILE_HAS_UNGETC | DFILE_EOF);
        return 0;
    }

    if (fseek(stream->stream, stream->dbase->dataOffset + stream->entry->dataOffset, SEEK_SET) != 0) {
        stream->flags |= DFILE_ERROR;
        return 1;
    }

    if (stream->entry->compressed == 1) {
        if (inflateEnd(stream->decompressionStream) != Z_OK) {
            stream->flags |= DFILE_ERROR;
            return 1;
        }

        if (!dfileDecompressInit(stream->decompressionStream, stream->dbase->format, stream->decompressionBuffer)) {
            stream->flags |= DFILE_ERROR;
            return 1;
        }
    } else {
        // FIXME: I'm not sure what this assignment means. This field is
        // only meaningful when reading compressed streams.
        stream->compressedBytesRead = 0;
    }

    stream->position = 0;
    stream->compressedBytesRead = 0;
    stream->flags &= ~(DFILE_HAS_UNGETC | DFILE_EOF);

    return 0;
}

// [ftell].
//
// 0x4E5C88 dfile_ftell
long dfileTell(DFile* stream)
{
    assert(stream); // "stream", "dfile.c", 654

    return stream->position;
}

// [rewind].
//
// 0x4E5CB0 dfile_rewind
void dfileRewind(DFile* stream)
{
    assert(stream); // "stream", "dfile.c", 664

    dfileSeek(stream, 0, SEEK_SET);

    stream->flags &= ~DFILE_ERROR;
}

// [feof].
//
// 0x4E5D10 dfile_feof
int dfileEof(DFile* stream)
{
    assert(stream); // "stream", "dfile.c", 685

    return stream->flags & DFILE_EOF;
}

// The [bsearch] comparison callback, which is used to find [DBaseEntry] for
// specified [filePath].
//
// 0x4E5D70 dinfo_bsearch_compare
static int dbaseFindEntryByFilePath(const void* file, const void* entryName)
{
    const char* filePath = (const char*)file;
    DBaseEntry* entry = (DBaseEntry*)entryName;

    return compat_stricmp(filePath, entry->path);
}

// qsort comparison callback for sorting ZIP entries ascending by path.
static int dbaseFindEntryByFilePathForSort(const void* a, const void* b)
{
    const auto* ea = static_cast<const DBaseEntry*>(a);
    const auto* eb = static_cast<const DBaseEntry*>(b);

    return compat_stricmp(ea->path, eb->path);
}

static bool dfileDecompressInit(z_streamp stream, DBaseFormat format, unsigned char* buffer)
{
    stream->zalloc = Z_NULL;
    stream->zfree = Z_NULL;
    stream->opaque = Z_NULL;
    stream->next_in = buffer;
    stream->avail_in = 0;

    int inflateResult = format == DBaseFormat::ZIP
        ? inflateInit2(stream, -15)
        : inflateInit(stream);

    return inflateResult == Z_OK;
}

template <typename T>
static bool dbaseReadValue(FILE* stream, T* value)
{
    return fread(value, sizeof(T), 1, stream) == 1;
}

static ZipSignature dbaseCheckZipSignature(FILE* stream)
{
    unsigned char magic[4];
    if (fread(magic, 1, 4, stream) != 4 || magic[0] != 0x50 || magic[1] != 0x4B) {
        return ZipSignature::NOT_ZIP;
    }
    if (magic[2] == 0x03 && magic[3] == 0x04) {
        return ZipSignature::ZIP;
    }
    if (magic[2] == 0x05 && magic[3] == 0x06) {
        return ZipSignature::EMPTY;
    }
    return ZipSignature::NOT_ZIP;
}

static bool dbaseZipIsEocd(const unsigned char* p)
{
    return p[0] == 0x50 && p[1] == 0x4b && p[2] == 0x05 && p[3] == 0x06;
}

// Parses a ZIP archive's central directory and builds the DBaseEntry array.
static bool dbaseParseZip(DBase* dbase, FILE* stream, DBaseErrorFlags& errorFlags)
{
    constexpr unsigned int kCentralDirSignature = 0x02014b50;
    constexpr int kMaxEocdSearch = 65557;

    int fileSize = getFileSize(stream);
    if (fileSize < 22) {
        return false;
    }

    // Try the common case first: no comment, EOCD is the last 22 bytes.
    unsigned char tail[22];
    if (fseek(stream, -22, SEEK_END) != 0
        || fread(tail, sizeof(tail), 1, stream) != 1) {
        return false;
    }

    int eocdOffset = fileSize - 22;
    bool found = dbaseZipIsEocd(tail);

    // ZIP allows a variable-length comment between the EOCD and end of file.
    // Search backwards through the last 65557 bytes if not at the expected spot.
    if (!found) {
        int searchStart = std::max(0, fileSize - kMaxEocdSearch);
        int searchSize = fileSize - searchStart;

        if (fseek(stream, searchStart, SEEK_SET) != 0) {
            return false;
        }
        auto* buf = static_cast<unsigned char*>(malloc(searchSize));
        if (!buf) {
            return false;
        }

        if (fread(buf, searchSize, 1, stream) != 1) {
            free(buf);
            return false;
        }

        for (int i = searchSize - 22; i >= 0; i--) {
            if (dbaseZipIsEocd(buf + i)) {
                eocdOffset = searchStart + i;
                found = true;
                break;
            }
        }
        free(buf);
    }

    if (!found) {
        return false;
    }

    // Read EOCD: skip signature (4) + disk number (2) + disk with CD (2) + entries on this disk (2).
    if (fseek(stream, eocdOffset + 10, SEEK_SET) != 0) {
        return false;
    }

    unsigned short totalEntries;
    unsigned int centralDirSize, centralDirOffset;
    if (!dbaseReadValue(stream, &totalEntries)
        || !dbaseReadValue(stream, &centralDirSize)
        || !dbaseReadValue(stream, &centralDirOffset)) {
        return false;
    }

    if (totalEntries == 0xFFFF || centralDirSize == 0xFFFFFFFF || centralDirOffset == 0xFFFFFFFF) {
        errorFlags |= DBaseErrorFlags::Zip64;
        return false;
    }

    // There is no point loading empty ZIP since DBase is read-only.
    if (totalEntries == 0) {
        errorFlags |= DBaseErrorFlags::Empty;
        return false;
    }

    // If any entry is skipped, entries will contain unused elements at the end. But this is acceptable because DBaseEntry is small and both qsort and bsearch use entriesLength.
    dbase->entries = static_cast<DBaseEntry*>(malloc(sizeof(*dbase->entries) * totalEntries));
    if (!dbase->entries) {
        return false;
    }
    memset(dbase->entries, 0, sizeof(*dbase->entries) * totalEntries);

    // Walk central directory entries.
    if (fseek(stream, static_cast<long>(centralDirOffset), SEEK_SET) != 0) {
        return false;
    }

    dbase->entriesLength = 0;

    for (unsigned short entryIndex = 0; entryIndex < totalEntries; entryIndex++) {
        unsigned int signature;
        unsigned short flags, method;
        int compressedSize, uncompressedSize, localHeaderOffset;
        unsigned short fileNameLength, extraFieldLength, fileCommentLength, diskNumberStart;
        if (!dbaseReadValue(stream, &signature)
            || signature != kCentralDirSignature
            // version made by, version needed to extract
            || fseek(stream, 4, SEEK_CUR) != 0
            || !dbaseReadValue(stream, &flags)
            || !dbaseReadValue(stream, &method)
            // mod time, mod date, crc32
            || fseek(stream, 8, SEEK_CUR) != 0
            || !dbaseReadValue(stream, &compressedSize)
            || !dbaseReadValue(stream, &uncompressedSize)
            || !dbaseReadValue(stream, &fileNameLength)
            || !dbaseReadValue(stream, &extraFieldLength)
            || !dbaseReadValue(stream, &fileCommentLength)
            || !dbaseReadValue(stream, &diskNumberStart)
            // internal attrs, external attrs
            || fseek(stream, 6, SEEK_CUR) != 0
            || !dbaseReadValue(stream, &localHeaderOffset)) {
            return false;
        }

        if (flags & 0x01) {
            errorFlags |= DBaseErrorFlags::Encrypted;
        }
        if (flags & 0x08) {
            errorFlags |= DBaseErrorFlags::Descriptors;
        }
        if (diskNumberStart != 0) {
            errorFlags |= DBaseErrorFlags::MultiDisk;
        }
        // Skip files larger than 2GB since our DBaseEntry uses signed int
        if (compressedSize < 0 || uncompressedSize < 0 || localHeaderOffset < 0) {
            continue;
        }

        // Read and normalize filename.
        auto fileName = static_cast<char*>(malloc(fileNameLength + 1));
        if (fileName == nullptr) {
            return false;
        }
        if (fread(fileName, fileNameLength, 1, stream) != 1
            // Skip extra field and file comment.
            || fseek(stream, extraFieldLength + fileCommentLength, SEEK_CUR) != 0) {
            free(fileName);
            return false;
        }

        fileName[fileNameLength] = '\0';
        for (unsigned short j = 0; j < fileNameLength; j++) {
            if (fileName[j] == '/') {
                fileName[j] = '\\';
            }
        }
        // Skip directory entries (trailing slash).
        if (fileNameLength > 0 && fileName[fileNameLength - 1] == '\\') {
            free(fileName);
            continue;
        }

        // Map compression method: 0=stored, 8=deflated.
        unsigned char compressed;
        if (method == 0) {
            compressed = 0;
        } else if (method == 8) {
            compressed = 1;
        } else {
            errorFlags |= DBaseErrorFlags::UnsupportedMethod;
            free(fileName);
            continue;
        }

        // Read local file header to get actual data offset.
        long savedPos = ftell(stream);
        unsigned short localFileNameLength;
        unsigned short localExtraFieldLength;
        if (fseek(stream, localHeaderOffset + 26, SEEK_SET) != 0
            || !dbaseReadValue(stream, &localFileNameLength)
            || !dbaseReadValue(stream, &localExtraFieldLength)
            || fseek(stream, savedPos, SEEK_SET) != 0) {
            free(fileName);
            return false;
        }

        // Compute absolute offset to file data (past local file header).
        int dataOffset = localHeaderOffset + 30 + localFileNameLength + localExtraFieldLength;
        if (dataOffset < 0) {
            free(fileName);
            continue;
        }

        DBaseEntry* entry = &dbase->entries[dbase->entriesLength];
        entry->path = fileName;
        entry->compressed = compressed;
        entry->uncompressedSize = uncompressedSize;
        entry->dataSize = compressedSize;
        entry->dataOffset = dataOffset;

        dbase->entriesLength++;
    }

    if (dbase->entriesLength > 1) {
        qsort(dbase->entries, dbase->entriesLength, sizeof(*dbase->entries), dbaseFindEntryByFilePathForSort);
    }

    return true;
}

// 0x4E5D9C dfile_fopen_helper
static DFile* dfileOpenInternal(DBase* dbase, const std::string& filePath, const std::string& mode, DFile* dfile)
{
    DBaseEntry* entry = (DBaseEntry*)bsearch(filePath.c_str(), dbase->entries, dbase->entriesLength, sizeof(*dbase->entries), dbaseFindEntryByFilePath);
    if (entry == nullptr) {
        goto err;
    }

    if (mode[0] != 'r') {
        goto err;
    }

    if (dfile == nullptr) {
        dfile = (DFile*)malloc(sizeof(*dfile));
        if (dfile == nullptr) {
            return nullptr;
        }

        memset(dfile, 0, sizeof(*dfile));
        dfile->dbase = dbase;
        dfile->next = dbase->dfileHead;
        dbase->dfileHead = dfile;
    } else {
        if (dbase != dfile->dbase) {
            goto err;
        }

        if (dfile->stream != nullptr) {
            fclose(dfile->stream);
            dfile->stream = nullptr;
        }

        dfile->compressedBytesRead = 0;
        dfile->position = 0;
        dfile->flags = 0;
    }

    dfile->entry = entry;

    // Open stream to .DAT file.
    dfile->stream = compat_fopen(dbase->path, "rb");
    if (dfile->stream == nullptr) {
        goto err;
    }

    // Relocate stream to the beginning of data for specified entry.
    if (fseek(dfile->stream, dbase->dataOffset + entry->dataOffset, SEEK_SET) != 0) {
        goto err;
    }

    if (entry->compressed == 1) {
        // Entry is compressed, setup decompression stream and decompression
        // buffer. This step is not needed when previous instance of dfile is
        // passed via parameter, which might already have stream and
        // buffer allocated.
        if (dfile->decompressionStream == nullptr) {
            dfile->decompressionStream = (z_streamp)malloc(sizeof(*dfile->decompressionStream));
            if (dfile->decompressionStream == nullptr) {
                goto err;
            }

            dfile->decompressionBuffer = (unsigned char*)malloc(DFILE_DECOMPRESSION_BUFFER_SIZE);
            if (dfile->decompressionBuffer == nullptr) {
                goto err;
            }
        }

        if (!dfileDecompressInit(dfile->decompressionStream, dbase->format, dfile->decompressionBuffer)) {
            goto err;
        }
    } else {
        // Entry is not compressed, there is no need to keep decompression
        // stream and decompression buffer (in case [dfile] was passed via
        // parameter).
        if (dfile->decompressionStream != nullptr) {
            free(dfile->decompressionStream);
            dfile->decompressionStream = nullptr;
        }

        if (dfile->decompressionBuffer != nullptr) {
            free(dfile->decompressionBuffer);
            dfile->decompressionBuffer = nullptr;
        }
    }

    if (mode[1] == 't') {
        dfile->flags |= DFILE_TEXT;
    }

    return dfile;

err:

    if (dfile != nullptr) {
        dfileClose(dfile);
    }

    return nullptr;
}

// 0x4E5F9C dfile_fgetc_helper
static int dfileReadCharInternal(DFile* stream)
{
    if (stream->entry->compressed == 1) {
        char ch;
        if (!dfileReadCompressed(stream, &ch, sizeof(ch))) {
            return -1;
        }

        if ((stream->flags & DFILE_TEXT) != 0) {
            // NOTE: I'm not sure if they are comparing as chars or ints. Since
            // character literals are ints, let's cast read characters to int as
            // well.
            if (ch == '\r') {
                char nextCh;
                if (dfileReadCompressed(stream, &nextCh, sizeof(nextCh))) {
                    if (nextCh == '\n') {
                        ch = nextCh;
                    } else {
                        // NOTE: Uninline.
                        dfileUngetCompressed(stream, nextCh & 0xFF);
                    }
                }
            }
        }

        return ch & 0xFF;
    }

    if (stream->position >= stream->entry->uncompressedSize) {
        return -1;
    }

    int ch = fgetc(stream->stream);
    if (ch != -1) {
        if ((stream->flags & DFILE_TEXT) != 0) {
            // This is a text stream, attempt to detect \r\n sequence.
            if (ch == '\r') {
                if (stream->position + 1 < stream->entry->uncompressedSize) {
                    int nextCh = fgetc(stream->stream);
                    if (nextCh == '\n') {
                        ch = nextCh;
                        stream->position++;
                    } else {
                        ungetc(nextCh, stream->stream);
                    }
                }
            }
        }

        stream->position++;
    }

    return ch;
}

// 0x4E6078 dfile_read_comp_bytes
static bool dfileReadCompressed(DFile* stream, void* ptr, size_t size)
{
    if ((stream->flags & DFILE_HAS_COMPRESSED_UNGETC) != 0) {
        unsigned char* byteBuffer = (unsigned char*)ptr;
        *byteBuffer++ = stream->compressedUngotten & 0xFF;
        ptr = byteBuffer;

        size--;

        stream->flags &= ~DFILE_HAS_COMPRESSED_UNGETC;
        stream->position++;

        if (size == 0) {
            return true;
        }
    }

    stream->decompressionStream->next_out = (Bytef*)ptr;
    stream->decompressionStream->avail_out = size;

    do {
        if (stream->decompressionStream->avail_out == 0) {
            // Everything was decompressed.
            break;
        }

        if (stream->decompressionStream->avail_in == 0) {
            // No more unprocessed data, request next chunk.
            size_t bytesToRead = std::min(DFILE_DECOMPRESSION_BUFFER_SIZE, stream->entry->dataSize - stream->compressedBytesRead);

            if (fread(stream->decompressionBuffer, bytesToRead, 1, stream->stream) != 1) {
                break;
            }

            stream->decompressionStream->avail_in = bytesToRead;
            stream->decompressionStream->next_in = stream->decompressionBuffer;

            stream->compressedBytesRead += bytesToRead;
        }
    } while (inflate(stream->decompressionStream, Z_NO_FLUSH) == Z_OK);

    if (stream->decompressionStream->avail_out != 0) {
        // There are some data still waiting, which means there was in error
        // during decompression loop above.
        return false;
    }

    stream->position += size;

    return true;
}

// NOTE: Inlined.
//
// 0x4E613C dfile_zungetc
static void dfileUngetCompressed(DFile* stream, int ch)
{
    stream->compressedUngotten = ch;
    stream->flags |= DFILE_HAS_COMPRESSED_UNGETC;
    stream->position--;
}

} // namespace fallout
