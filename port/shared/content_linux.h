#ifndef REWRAITHED_CONTENT_LINUX_H
#define REWRAITHED_CONTENT_LINUX_H

#include <stdint.h>
#include <stdio.h>

#define MAX_PATH 1024
#define INVALID_HANDLE_VALUE NULL
#define FILE_ATTRIBUTE_DIRECTORY 16
#define INVALID_FILE_ATTRIBUTES UINT32_MAX

typedef uint32_t DWORD;

typedef struct
{
    char cFileName[256];
    DWORD dwFileAttributes;
    DWORD nFileSizeHigh;
    DWORD nFileSizeLow;
} WIN32_FIND_DATAA;
typedef WIN32_FIND_DATAA WIN32_FILE_ATTRIBUTE_DATA;
typedef struct PortSearch *HANDLE;

DWORD port_module_path(char *path, size_t size);
DWORD port_attributes(const char *path);
int port_stat(const char *path, WIN32_FIND_DATAA *data);
void port_mkdir(const char *path);
int port_move(const char *from, const char *to);
int port_delete(const char *path);
HANDLE port_find_first(const char *pattern, WIN32_FIND_DATAA *data);
int port_find_next(HANDLE search, WIN32_FIND_DATAA *data);
void port_find_close(HANDLE search);
int port_unpack(const char *archive, const char *folder);
int port_host_path(const char *path, char *out);
FILE *port_content_open(const char *path, const char *mode);

#ifndef PORT_CONTENT_IMPLEMENTATION
/* Only shared Windows-origin readers use the legacy API spellings. */
typedef int64_t __int64;

#define _strlwr SDL_strlwr
#define GetModuleFileNameA(module, path, size) port_module_path(path, size)
#define GetFileAttributesExA(path, kind, data) port_stat(path, data)
#define CreateDirectoryA(path, security) port_mkdir(path)
#define MoveFileExA(from, to, flags) port_move(from, to)
#define DeleteFileA port_delete
#define FindFirstFileA port_find_first
#define FindNextFileA port_find_next
#define FindClose port_find_close
#define GetFileAttributesA port_attributes
#define fopen port_content_open
#endif

#endif
