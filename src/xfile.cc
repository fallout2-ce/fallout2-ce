#include "xfile.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <cstdint>

#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif

#include "debug.h"
#include "file_find.h"

namespace fallout {

inline int xfilePrintFormattedBridge(XFile* stream, const std::string& format, const char* fmt_cstr, ...)
{
    va_list args;
    va_start(args, fmt_cstr);
    int rc = xfilePrintFormattedArgs(stream, format, args);
    va_end(args);
    return rc;
}

enum class XFileEnumerationEntryType : std::uint8_t {
    File,
    Directory,
    DFile,
};

typedef struct XListEnumerationContext {
    char name[COMPAT_MAX_PATH];
    XFileEnumerationEntryType type;
    XList* xlist;
} XListEnumerationContext;

typedef bool(XListEnumerationHandler)(XListEnumerationContext* context);

static bool xlistEnumerate(const std::string& pattern, XListEnumerationHandler* handler, XList* xlist);
static int xbaseMakeDirectory(const std::string& path);
static void xbaseCloseAll();
static void xbaseExitHandler(void);
static bool xlistEnumerateHandler(XListEnumerationContext* context);
static bool xlistEnumerateDirectoriesHandler(XListEnumerationContext* context);
static bool xlistAppend(XList* xlist, const std::string& name);

// 0x6B24D0 paths
static XBase* gXbaseHead;

// 0x6B24D4 init
static bool gXbaseExitHandlerRegistered;

// 0x4DED6C xfclose
int xfileClose(XFile* stream)
{
    assert(stream); // "stream", "xfile.c", 112

    int rc;

    switch (stream->type) {
    case XFileType::DFile:
        rc = dfileClose(stream->dfile);
        break;
    case XFileType::GZFile:
        rc = gzclose(stream->gzfile);
        break;
    default:
        rc = fclose(stream->file);
        break;
    }

    memset(stream, 0, sizeof(*stream));

    free(stream);

    return rc;
}

// 0x4DEE2C xfopen
XFile* xfileOpen(const std::string& filePath, const std::string& mode)
{
    assert(!filePath.empty()); // "filename", "xfile.c", 162
    assert(!mode.empty()); // "mode", "xfile.c", 163

    XFile* stream = (XFile*)malloc(sizeof(*stream));
    if (stream == nullptr) {
        return nullptr;
    }

    memset(stream, 0, sizeof(*stream));

    // NOTE: Compiled code uses different lengths.
    char drive[COMPAT_MAX_DRIVE];
    char dir[COMPAT_MAX_DIR];
    compat_splitpath(filePath.c_str(), drive, dir, nullptr, nullptr);

    char path[COMPAT_MAX_PATH];
    if (drive[0] != '\0' || dir[0] == '\\' || dir[0] == '/' || dir[0] == '.') {
        // [filePath] is an absolute path. Attempt to open as plain stream.
        stream->file = compat_fopen(filePath.c_str(), mode.c_str());
        if (stream->file == nullptr) {
            free(stream);
            return nullptr;
        }

        stream->type = XFileType::File;
        snprintf(path, sizeof(path), "%s", filePath.c_str());
    } else {
        // [filePath] is a relative path. Loop thru open xbases and attempt to
        // open [filePath] from appropriate xbase.
        XBase* curr = gXbaseHead;
        while (curr != nullptr) {
            if (curr->isDbase) {
                // Attempt to open dfile stream from dbase.
                stream->dfile = dfileOpen(curr->dbase, filePath, mode);
                if (stream->dfile != nullptr) {
                    stream->type = XFileType::DFile;
                    snprintf(path, sizeof(path), "%s", filePath.c_str());
                    break;
                }
            } else {
                // Build path relative to directory-based xbase.
                snprintf(path, sizeof(path), "%s\\%s", curr->path, filePath.c_str());

                // Attempt to open plain stream.
                stream->file = compat_fopen(path, mode.c_str());
                if (stream->file != nullptr) {
                    stream->type = XFileType::File;
                    break;
                }
            }
            curr = curr->next;
        }

        if (stream->file == nullptr) {
            // File was not opened during the loop above. Attempt to open file
            // relative to the current working directory.
            stream->file = compat_fopen(filePath.c_str(), mode.c_str());
            if (stream->file == nullptr) {
                free(stream);
                return nullptr;
            }

            stream->type = XFileType::File;
            snprintf(path, sizeof(path), "%s", filePath.c_str());
        }
    }

    if (stream->type == XFileType::File) {
        // Opened file is a plain stream, which might be gzipped. In this case
        // first two bytes will contain magic numbers.
        int ch1 = fgetc(stream->file);
        int ch2 = fgetc(stream->file);
        if (ch1 == 0x1F && ch2 == 0x8B) {
            // File is gzipped. Close plain stream and reopen this file as
            // gzipped stream.
            fclose(stream->file);

            stream->type = XFileType::GZFile;
            stream->gzfile = compat_gzopen(path, mode.c_str());
        } else {
            // File is not gzipped.
            rewind(stream->file);
        }
    }

    return stream;
}

// 0x4DF11C xfprintf
template <typename... Args>
int xfilePrintFormatted(XFile* stream, const std::string& format, Args&&... args)
{
    assert(!format.empty());

    return xfilePrintFormattedBridge(stream, format, format.c_str(), std::forward<Args>(args)...);
}

// [vfprintf].
//
// 0x4DF1AC xvfprintf
int xfilePrintFormattedArgs(XFile* stream, const std::string& format, va_list args)
{
    assert(stream); // "stream", "xfile.c", 332
    assert(!format.empty()); // "format", "xfile.c", 333

    int rc;

    switch (stream->type) {
    case XFileType::DFile:
        rc = dfilePrintFormattedArgs(stream->dfile, format, args);
        break;
    case XFileType::GZFile:
        rc = gzvprintf(stream->gzfile, format.c_str(), args);
        break;
    default:
        rc = vfprintf(stream->file, format.c_str(), args);
        break;
    }

    return rc;
}

// 0x4DF22C xfgetc
int xfileReadChar(XFile* stream)
{
    assert(stream); // "stream", "xfile.c", 354

    int ch;

    switch (stream->type) {
    case XFileType::DFile:
        ch = dfileReadChar(stream->dfile);
        break;
    case XFileType::GZFile:
        ch = gzgetc(stream->gzfile);
        break;
    default:
        ch = fgetc(stream->file);
        break;
    }

    return ch;
}

// 0x4DF280 xfgets
char* xfileReadString(char* string, int size, XFile* stream)
{
    assert(string); // "s", "xfile.c", 375
    assert(size); // "n", "xfile.c", 376
    assert(stream); // "stream", "xfile.c", 377

    char* result;

    switch (stream->type) {
    case XFileType::DFile:
        result = dfileReadString(string, size, stream->dfile);
        break;
    case XFileType::GZFile:
        result = compat_gzgets(stream->gzfile, string, size);
        break;
    default:
        result = compat_fgets(string, size, stream->file);
        break;
    }

    return result;
}

// 0x4DF320 xfputc
int xfileWriteChar(int ch, XFile* stream)
{
    assert(stream); // "stream", "xfile.c", 399

    int rc;

    switch (stream->type) {
    case XFileType::DFile:
        rc = dfileWriteChar(ch, stream->dfile);
        break;
    case XFileType::GZFile:
        rc = gzputc(stream->gzfile, ch);
        break;
    default:
        rc = fputc(ch, stream->file);
        break;
    }

    return rc;
}

// 0x4DF380 xfputs
int xfileWriteString(const std::string& string, XFile* stream)
{
    assert(!string.empty()); // "s", "xfile.c", 421
    assert(stream); // "stream", "xfile.c", 422

    int rc;

    switch (stream->type) {
    case XFileType::DFile:
        rc = dfileWriteString(string, stream->dfile);
        break;
    case XFileType::GZFile:
        rc = gzputs(stream->gzfile, string.c_str());
        break;
    default:
        rc = fputs(string.c_str(), stream->file);
        break;
    }

    return rc;
}

// 0x4DF44C xfread
size_t xfileRead(void* ptr, size_t size, size_t count, XFile* stream)
{
    assert(ptr); // "ptr", "xfile.c", 421
    assert(stream); // "stream", "xfile.c", 422

    size_t elementsRead;

    switch (stream->type) {
    case XFileType::DFile:
        elementsRead = dfileRead(ptr, size, count, stream->dfile);
        break;
    case XFileType::GZFile:
        // FIXME: There is a bug in the return value. Both [dfileRead] and
        // [fread] returns number of elements read, but [gzwrite] have no such
        // concept, it works with bytes, and returns number of bytes read.
        // Depending on the [size] and [count] parameters this function can
        // return wrong result.  We attempt to fix this roughly here.
        // In practice unlikely to matter since GZFILE type isn't used.
        if (size == 0 || count == 0) {
            elementsRead = 0;
        } else {
            int bytesRead = gzread(stream->gzfile, ptr, size * count);
            elementsRead = bytesRead > 0 ? static_cast<size_t>(bytesRead) / size : 0;
        }
        break;
    default:
        elementsRead = fread(ptr, size, count, stream->file);
        break;
    }

    return elementsRead;
}

// 0x4DF4E8 xfwrite
size_t xfileWrite(const void* ptr, size_t size, size_t count, XFile* stream)
{
    assert(ptr); // "ptr", "xfile.c", 504
    assert(stream); // "stream", "xfile.c", 505

    size_t elementsWritten;

    switch (stream->type) {
    case XFileType::DFile:
        elementsWritten = dfileWrite(ptr, size, count, stream->dfile);
        break;
    case XFileType::GZFile:
        // FIXME: There is a bug in the return value. [fwrite] returns number
        // of elements written (while [dfileWrite] does not support writing at
        // all), but [gzwrite] have no such concept, it works with bytes, and
        // returns number of bytes written. Depending on the [size] and [count]
        // parameters this function can return wrong result.
        elementsWritten = gzwrite(stream->gzfile, ptr, size * count);
        break;
    default:
        elementsWritten = fwrite(ptr, size, count, stream->file);
        break;
    }

    return elementsWritten;
}

// 0x4DF5D8 xfseek
int xfileSeek(XFile* stream, long offset, int origin)
{
    assert(stream); // "stream", "xfile.c", 547

    int result;

    switch (stream->type) {
    case XFileType::DFile:
        result = dfileSeek(stream->dfile, offset, origin);
        break;
    case XFileType::GZFile:
        result = gzseek(stream->gzfile, offset, origin);
        break;
    default:
        result = fseek(stream->file, offset, origin);
        break;
    }

    return result;
}

// 0x4DF690 xftell
long xfileTell(XFile* stream)
{
    assert(stream); // "stream", "xfile.c", 588

    long pos;

    switch (stream->type) {
    case XFileType::DFile:
        pos = dfileTell(stream->dfile);
        break;
    case XFileType::GZFile:
        pos = gztell(stream->gzfile);
        break;
    default:
        pos = ftell(stream->file);
        break;
    }

    return pos;
}

// 0x4DF6E4 xrewind
void xfileRewind(XFile* stream)
{
    assert(stream); // "stream", "xfile.c", 608

    switch (stream->type) {
    case XFileType::DFile:
        dfileRewind(stream->dfile);
        break;
    case XFileType::GZFile:
        gzrewind(stream->gzfile);
        break;
    default:
        rewind(stream->file);
        break;
    }
}

// 0x4DF780 xfeof
int xfileEof(XFile* stream)
{
    assert(stream); // "stream", "xfile.c", 648

    int rc;

    switch (stream->type) {
    case XFileType::DFile:
        rc = dfileEof(stream->dfile);
        break;
    case XFileType::GZFile:
        rc = gzeof(stream->gzfile);
        break;
    default:
        rc = feof(stream->file);
        break;
    }

    return rc;
}

// 0x4DF828 xfilelength
long xfileGetSize(XFile* stream)
{
    assert(stream); // "stream", "xfile.c", 690

    long fileSize;

    switch (stream->type) {
    case XFileType::DFile:
        fileSize = dfileGetSize(stream->dfile);
        break;
    case XFileType::GZFile:
        fileSize = 0;
        break;
    default:
        fileSize = getFileSize(stream->file);
        break;
    }

    return fileSize;
}

// Closes all open xbases and opens a set of xbases specified by [paths].
//
// [paths] is a set of paths separated by semicolon. Can be NULL, in this case
// all open xbases are simply closed.
//
// 0x4DF878 xsetpath
bool xbaseReopenAll(char* paths)
{
    // NOTE: Uninline.
    xbaseCloseAll();

    if (paths != nullptr) {
        char* tok = strtok(paths, ";");
        while (tok != nullptr) {
            if (!xbaseOpen(tok)) {
                return false;
            }
            tok = strtok(nullptr, ";");
        }
    }

    return true;
}

// 0x4DF938 xaddpath
bool xbaseOpen(const std::string& path)
{
    assert(!path.empty()); // "path", "xfile.c", 747

    // Register atexit handler so that underlying dbase (if any) can be
    // gracefully closed.
    if (!gXbaseExitHandlerRegistered) {
        atexit(xbaseExitHandler);
        gXbaseExitHandlerRegistered = true;
    }

    XBase* curr = gXbaseHead;
    XBase* prev = nullptr;
    while (curr != nullptr) {
        if (compat_stricmp(path.c_str(), curr->path) == 0) {
            break;
        }

        prev = curr;
        curr = curr->next;
    }

    if (curr != nullptr) {
        if (prev != nullptr) {
            // Move found xbase to the top.
            prev->next = curr->next;
            curr->next = gXbaseHead;
            gXbaseHead = curr;
        }
        return true;
    }

    XBase* xbase = (XBase*)malloc(sizeof(*xbase));
    if (xbase == nullptr) {
        return false;
    }

    memset(xbase, 0, sizeof(*xbase));

    xbase->path = compat_strdup(path.c_str());
    if (xbase->path == nullptr) {
        free(xbase);
        return false;
    }

    DBaseErrorFlags dbaseErrorFlags = DBaseErrorFlags::None;
    DBase* dbase = dbaseOpen(path, &dbaseErrorFlags);
    if (dbase != nullptr) {
        xbase->isDbase = true;
        xbase->dbase = dbase;
        xbase->next = gXbaseHead;
        gXbaseHead = xbase;
        return true;
    }

    if (dbaseErrorFlags != DBaseErrorFlags::None) {
        if ((dbaseErrorFlags & DBaseErrorFlags::Empty) != DBaseErrorFlags::None) {
            debugPrint("[xfile] %s: empty archive\n", path.c_str());
        }
        if ((dbaseErrorFlags & DBaseErrorFlags::Zip64) != DBaseErrorFlags::None) {
            debugPrint("[xfile] %s: ZIP64 format (unsupported)\n", path.c_str());
        }
        if ((dbaseErrorFlags & DBaseErrorFlags::MultiDisk) != DBaseErrorFlags::None) {
            debugPrint("[xfile] %s: multi-disk ZIP (unsupported)\n", path.c_str());
        }
        if ((dbaseErrorFlags & DBaseErrorFlags::Encrypted) != DBaseErrorFlags::None) {
            debugPrint("[xfile] %s: encrypted entries (unsupported)\n", path.c_str());
        }
        if ((dbaseErrorFlags & DBaseErrorFlags::Descriptors) != DBaseErrorFlags::None) {
            debugPrint("[xfile] %s: data descriptors (unsupported)\n", path.c_str());
        }
        if ((dbaseErrorFlags & DBaseErrorFlags::UnsupportedMethod) != DBaseErrorFlags::None) {
            debugPrint("[xfile] %s: unsupported compression method(s)\n", path.c_str());
        }
    }

    if (compat_is_dir(path.c_str())) {
        xbase->next = gXbaseHead;
        gXbaseHead = xbase;
        return true;
    }

    // Cleanup on failure.
    free(xbase->path);
    free(xbase);
    return false; // return false to trigger messages on game load
}

bool xbaseIsValidDirectory(const std::string& path)
{
    if (path.empty()) {
        return false;
    }

    auto trimmedLength = [](const char* p) {
        size_t len = strlen(p);
        while (len > 0 && (p[len - 1] == '\\' || p[len - 1] == '/')) {
            len--;
        }
        return len;
    };

    size_t targetLen = trimmedLength(path.c_str());
    for (XBase* curr = gXbaseHead; curr != nullptr; curr = curr->next) {
        if (curr->isDbase || curr->path == nullptr) {
            continue;
        }
        size_t currLen = trimmedLength(curr->path);
        if (currLen == targetLen && compat_strnicmp(curr->path, path.c_str(), targetLen) == 0) {
            return true;
        }
    }
    return false;
}

// 0x4DFB3C xenumfiles
static bool xlistEnumerate(const std::string& pattern, XListEnumerationHandler* handler, XList* xlist)
{
    assert(!pattern.empty()); // "filespec", "xfile.c", 845
    assert(handler); // "enumfunc", "xfile.c", 846

    DirectoryFileFindData directoryFileFindData;
    XListEnumerationContext context;

    context.xlist = xlist;

    char nativePattern[COMPAT_MAX_PATH];
    strcpy(nativePattern, pattern.c_str());
    compat_windows_path_to_native(nativePattern);

    char drive[COMPAT_MAX_DRIVE];
    char dir[COMPAT_MAX_DIR];
    char fileName[COMPAT_MAX_FNAME];
    char extension[COMPAT_MAX_EXT];
    compat_splitpath(nativePattern, drive, dir, fileName, extension);
    if (drive[0] != '\0' || dir[0] == '\\' || dir[0] == '/' || dir[0] == '.') {
        if (fileFindFirst(nativePattern, &directoryFileFindData)) {
            do {
                bool isDirectory = fileFindIsDirectory(&directoryFileFindData);
                char* entryName = fileFindGetName(&directoryFileFindData);

                if (isDirectory) {
                    if (strcmp(entryName, "..") == 0 || strcmp(entryName, ".") == 0) {
                        continue;
                    }

                    context.type = XFileEnumerationEntryType::Directory;
                } else {
                    context.type = XFileEnumerationEntryType::File;
                }

                compat_makepath(context.name, drive, dir, entryName, nullptr);

                if (!handler(&context)) {
                    break;
                }
            } while (fileFindNext(&directoryFileFindData));
        }
        return findFindClose(&directoryFileFindData);
    }

    XBase* xbase = gXbaseHead;
    while (xbase != nullptr) {
        if (xbase->isDbase) {
            DFileFindData dbaseFindData;
            if (dbaseFindFirstEntry(xbase->dbase, &dbaseFindData, pattern)) {
                context.type = XFileEnumerationEntryType::DFile;

                do {
                    strcpy(context.name, dbaseFindData.fileName);
                    if (!handler(&context)) {
                        return dbaseFindClose(xbase->dbase, &dbaseFindData);
                    }
                } while (dbaseFindNextEntry(xbase->dbase, &dbaseFindData));

                dbaseFindClose(xbase->dbase, &dbaseFindData);
            }
        } else {
            char path[COMPAT_MAX_PATH];
            snprintf(path, sizeof(path), "%s\\%s", xbase->path, pattern.c_str());
            compat_windows_path_to_native(path);

            if (fileFindFirst(path, &directoryFileFindData)) {
                do {
                    bool isDirectory = fileFindIsDirectory(&directoryFileFindData);
                    char* entryName = fileFindGetName(&directoryFileFindData);

                    if (isDirectory) {
                        if (strcmp(entryName, "..") == 0 || strcmp(entryName, ".") == 0) {
                            continue;
                        }

                        context.type = XFileEnumerationEntryType::Directory;
                    } else {
                        context.type = XFileEnumerationEntryType::File;
                    }

                    compat_makepath(context.name, drive, dir, entryName, nullptr);

                    if (!handler(&context)) {
                        break;
                    }
                } while (fileFindNext(&directoryFileFindData));
            }
            findFindClose(&directoryFileFindData);
        }
        xbase = xbase->next;
    }

    compat_splitpath(nativePattern, drive, dir, fileName, extension);
    if (fileFindFirst(nativePattern, &directoryFileFindData)) {
        do {
            bool isDirectory = fileFindIsDirectory(&directoryFileFindData);
            char* entryName = fileFindGetName(&directoryFileFindData);

            if (isDirectory) {
                if (strcmp(entryName, "..") == 0 || strcmp(entryName, ".") == 0) {
                    continue;
                }

                context.type = XFileEnumerationEntryType::Directory;
            } else {
                context.type = XFileEnumerationEntryType::File;
            }

            compat_makepath(context.name, drive, dir, entryName, nullptr);

            if (!handler(&context)) {
                break;
            }
        } while (fileFindNext(&directoryFileFindData));
    }
    return findFindClose(&directoryFileFindData);
}

// 0x4DFF28 xbuild_filelist
bool xlistInit(const std::string& pattern, XList* xlist)
{
    xlistEnumerate(pattern, xlistEnumerateHandler, xlist);
    return xlist->fileNamesLength != -1;
}

bool xlistInitDirectories(const std::string& pattern, XList* xlist)
{
    xlistEnumerate(pattern, xlistEnumerateDirectoriesHandler, xlist);
    return xlist->fileNamesLength != -1;
}

// 0x4DFF48 xfree_filelist
void xlistFree(XList* xlist)
{
    assert(xlist); // "list", "xfile.c", 949

    for (int index = 0; index < xlist->fileNamesLength; index++) {
        if (xlist->fileNames[index] != nullptr) {
            free(xlist->fileNames[index]);
        }
    }

    free(xlist->fileNames);

    memset(xlist, 0, sizeof(*xlist));
}

// Recursively creates specified file path.
//
// 0x4DFFAC xmkdir
static int xbaseMakeDirectory(const std::string& filePath)
{
    char workingDirectory[COMPAT_MAX_PATH];
    if (getcwd(workingDirectory, COMPAT_MAX_PATH) == nullptr) {
        return -1;
    }

    char drive[COMPAT_MAX_DRIVE];
    char dir[COMPAT_MAX_DIR];
    compat_splitpath(filePath.c_str(), drive, dir, nullptr, nullptr);

    char path[COMPAT_MAX_PATH];
    if (drive[0] != '\0' || dir[0] == '\\' || dir[0] == '/' || dir[0] == '.') {
        // [filePath] is an absolute path.
        strcpy(path, filePath.c_str());
    } else {
        // Find first directory-based xbase.
        XBase* curr = gXbaseHead;
        while (curr != nullptr) {
            if (!curr->isDbase) {
                snprintf(path, sizeof(path), "%s\\%s", curr->path, filePath.c_str());
                break;
            }
            curr = curr->next;
        }

        if (curr == nullptr) {
            // Either there are no directory-based xbase, or there are no open
            // xbases at all - resolve path against current working directory.
            snprintf(path, sizeof(path), "%s\\%s", workingDirectory, filePath.c_str());
        }
    }

    char* pch = path;

    if (*pch == '\\' || *pch == '/') {
        pch++;
    }

    while (*pch != '\0') {
        if (*pch == '\\' || *pch == '/') {
            char temp = *pch;
            *pch = '\0';

            if (chdir(path) != 0) {
                if (compat_mkdir(path) != 0) {
                    chdir(workingDirectory);
                    return -1;
                }
            } else {
                chdir(workingDirectory);
            }

            *pch = temp;
        }
        pch++;
    }

    // Last path component.
    compat_mkdir(path);

    chdir(workingDirectory);

    return 0;
}

// Closes all xbases.
//
// NOTE: Inlined.
//
// 0x4E01F8 xclearpath
static void xbaseCloseAll()
{
    XBase* curr = gXbaseHead;
    gXbaseHead = nullptr;

    while (curr != nullptr) {
        XBase* next = curr->next;

        if (curr->isDbase) {
            dbaseClose(curr->dbase);
        }

        free(curr->path);
        free(curr);

        curr = next;
    }
}

// xbase atexit
static void xbaseExitHandler(void)
{
    // NOTE: Uninline.
    xbaseCloseAll();
}

// 0x4E0278 xlistenumfunc
static bool xlistEnumerateHandler(XListEnumerationContext* context)
{
    if (context->type == XFileEnumerationEntryType::Directory) {
        return true;
    }

    return xlistAppend(context->xlist, context->name);
}

static bool xlistEnumerateDirectoriesHandler(XListEnumerationContext* context)
{
    if (context->type != XFileEnumerationEntryType::Directory) {
        return true;
    }

    return xlistAppend(context->xlist, context->name);
}

static bool xlistAppend(XList* xlist, const std::string& name)
{
    char** fileNames = (char**)realloc(xlist->fileNames, sizeof(*fileNames) * (xlist->fileNamesLength + 1));
    if (fileNames == nullptr) {
        xlistFree(xlist);
        xlist->fileNamesLength = -1;
        return false;
    }

    xlist->fileNames = fileNames;

    fileNames[xlist->fileNamesLength] = compat_strdup(name.c_str());
    if (fileNames[xlist->fileNamesLength] == nullptr) {
        xlistFree(xlist);
        xlist->fileNamesLength = -1;
        return false;
    }

    xlist->fileNamesLength++;

    return true;
}

} // namespace fallout
