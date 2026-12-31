// The few Win32 file calls port_import.c / port_packs.c make, over wasi-libc.
#ifndef MINI_WINDOWS_H
#define MINI_WINDOWS_H
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <wchar.h>
typedef struct { char cFileName[256]; } WIN32_FIND_DATAA;
typedef struct MiniFind *HANDLE;
#define INVALID_HANDLE_VALUE ((HANDLE)0)
#define MOVEFILE_REPLACE_EXISTING 1
#define _stricmp strcasecmp
#define _strdup strdup
#define _mkdir(d) mkdir(d, 0755)
HANDLE FindFirstFileA(const char *pattern, WIN32_FIND_DATAA *fd);
int FindNextFileA(HANDLE h, WIN32_FIND_DATAA *fd);
int FindClose(HANDLE h);
static inline int MoveFileExA(const char *a, const char *b, int f) { (void)f; return rename(a, b) == 0; }
// no file dialog in the game: the launcher imports the packs
typedef struct { int lStructSize; const wchar_t *lpstrFilter; wchar_t *lpstrFile; int nMaxFile, Flags; } OPENFILENAMEW;
#define OFN_FILEMUSTEXIST 0
#define OFN_PATHMUSTEXIST 0
#define OFN_NOCHANGEDIR 0
static inline int GetOpenFileNameW(OPENFILENAMEW *o) { (void)o; return 0; }
static inline FILE *_wfopen(const wchar_t *p, const wchar_t *m) { (void)p, (void)m; return NULL; }
#endif
