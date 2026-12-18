#ifndef XFILE_H
#define XFILE_H

#include <stdio.h>

#include <zlib.h>

#include "dfile.h"

#include <string>

namespace fallout {

enum class XFileType : int {
    File,
    DFile,
    GZFile,
};

// A universal database of files.
typedef struct XBase {
    // The path to directory or .DAT file that this xbase represents.
    char* path;

    // The [DBase] instance that this xbase represents.
    DBase* dbase;

    // A flag used to denote that this xbase represents .DAT file (true), or
    // a directory (false).
    //
    // NOTE: Original type is 1 byte, likely unsigned char.
    bool isDbase;

    // Next [XBase] in linked list.
    struct XBase* next;
} XBase;

typedef struct XFile {
    XFileType type;
    union {
        FILE* file;
        DFile* dfile;
        gzFile gzfile;
    };
} XFile;

typedef struct XList {
    int fileNamesLength;
    char** fileNames;
} XList;

int xfileClose(XFile* stream);
XFile* xfileOpen(const std::string& filename, const std::string& mode);
int xfilePrintFormatted(XFile* xfile, const std::string& format, ...);
int xfilePrintFormattedArgs(XFile* stream, const std::string& format, va_list args);
int xfileReadChar(XFile* stream);
char* xfileReadString(char* string, int size, XFile* stream);
int xfileWriteChar(int ch, XFile* stream);
int xfileWriteString(const std::string& s, XFile* stream);
size_t xfileRead(void* ptr, size_t size, size_t count, XFile* stream);
size_t xfileWrite(const void* buf, size_t size, size_t count, XFile* stream);
int xfileSeek(XFile* stream, long offset, int origin);
long xfileTell(XFile* stream);
void xfileRewind(XFile* stream);
int xfileEof(XFile* stream);
long xfileGetSize(XFile* stream);
bool xbaseReopenAll(char* paths);
bool xbaseOpen(const std::string& path);

// Returns true if path is currently mounted as a directory-based VFS xbase
// (comparison ignores case and a trailing path separator).
bool xbaseIsValidDirectory(const std::string& path);
bool xlistInit(const std::string& pattern, XList* xlist);

// Like xlistInit, but collects only directories. Only directory-based xbases
// can produce these, since .dat files don't store directory entries.
bool xlistInitDirectories(const std::string& pattern, XList* xlist);
void xlistFree(XList* xlist);

} // namespace fallout

#endif /* XFILE_H */
