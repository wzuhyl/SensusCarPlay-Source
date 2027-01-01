#pragma once
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
using DWORD=unsigned; using WORD=unsigned short; using BYTE=unsigned char; using BOOL=int; using LONG=int; using HANDLE=void*;
enum { FALSE=0,TRUE=1 };
#define INVALID_HANDLE_VALUE ((HANDLE)~(size_t)0)
#define HKEY_LOCAL_MACHINE ((HANDLE)2)
enum : unsigned { GENERIC_READ=0x80000000u,GENERIC_WRITE=0x40000000u,FILE_SHARE_READ=1,FILE_SHARE_WRITE=2,CREATE_ALWAYS=2,OPEN_EXISTING=3,FILE_BEGIN=0,FILE_ATTRIBUTE_NORMAL=0x80,FILE_ATTRIBUTE_DIRECTORY=16 };
enum : unsigned { CREATE_NEW=1,OPEN_ALWAYS=4,INVALID_FILE_ATTRIBUTES=~0u };
struct WIN32_FIND_DATAW { DWORD dwFileAttributes; wchar_t cFileName[260]; DWORD nFileSizeLow; struct { DWORD lo,hi; } ftLastWriteTime; };
DWORD GetFileAttributesW(const wchar_t*);
DWORD GetLastError(); void SetLastError(DWORD); DWORD GetTickCount(); void Sleep(DWORD); void GetLocalTime(void*);
HANDLE LoadLibraryW(const wchar_t*); void *GetProcAddressW(HANDLE,const wchar_t*); BOOL CloseHandle(HANDLE);
HANDLE CreateFileW(const wchar_t*,DWORD,DWORD,void*,DWORD,DWORD,HANDLE); BOOL ReadFile(HANDLE,void*,DWORD,DWORD*,void*); BOOL WriteFile(HANDLE,const void*,DWORD,DWORD*,void*);
BOOL FlushFileBuffers(HANDLE); DWORD SetFilePointer(HANDLE,LONG,LONG*,DWORD); DWORD GetFileSize(HANDLE,DWORD*); BOOL DeleteFileW(const wchar_t*); BOOL CreateDirectoryW(const wchar_t*,void*);
HANDLE FindFirstFileW(const wchar_t*,WIN32_FIND_DATAW*); BOOL FindNextFileW(HANDLE,WIN32_FIND_DATAW*); BOOL FindClose(HANDLE);
DWORD WaitForSingleObject(HANDLE,DWORD); HANDLE CreateThread(void*,DWORD,DWORD(*)(void*),void*,DWORD,DWORD*); BOOL TerminateProcess(HANDLE,DWORD); HANDLE CreateMutexW(void*,BOOL,const wchar_t*);
DWORD GetModuleFileNameW(HANDLE,wchar_t*,DWORD);
LONG RegOpenKeyExW(HANDLE,const wchar_t*,DWORD,DWORD,HANDLE*); LONG RegQueryValueExW(HANDLE,const wchar_t*,DWORD*,DWORD*,void*,DWORD*); LONG RegCloseKey(HANDLE);
int wsprintfW(wchar_t*,const wchar_t*,...); void ihu_log(const wchar_t*,...); void ihu_log_to_file(const wchar_t*); void ihu_log_end(); extern wchar_t *ihu_cmdline;
