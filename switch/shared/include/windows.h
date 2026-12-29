#pragma once
#include "sk_base.h"
typedef uint32_t DWORD; typedef int BOOL; typedef void *HMODULE; typedef const wchar_t *LPCWSTR; typedef int LONG;
#define TRUE 1
#define FALSE 0
#define MAX_PATH 260
#define CP_UTF8 65001
#define MOVEFILE_REPLACE_EXISTING 1
struct SRWLOCK { int v; };
#define SRWLOCK_INIT {0}
void AcquireSRWLockShared(SRWLOCK *); void ReleaseSRWLockShared(SRWLOCK *); void AcquireSRWLockExclusive(SRWLOCK *); void ReleaseSRWLockExclusive(SRWLOCK *);
union LARGE_INTEGER { long long QuadPart; };
int QueryPerformanceCounter(LARGE_INTEGER *); uint32_t GetTickCount(); uint64_t GetTickCount64();
static inline LONG InterlockedExchange(volatile LONG *p, LONG v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedIncrement(volatile LONG *p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
int MultiByteToWideChar(unsigned, DWORD, const char *, int, wchar_t *, int);
int WideCharToMultiByte(unsigned, DWORD, const wchar_t *, int, char *, int, const char *, int *);
int MoveFileExW(const wchar_t *, const wchar_t *, DWORD); int DeleteFileW(const wchar_t *);
typedef uint64_t ULONGLONG;
int CreateDirectoryW(const wchar_t *, void *); HMODULE GetModuleHandleW(const wchar_t *); void *GetProcAddress(HMODULE, const char *);
struct MEMORY_BASIC_INFORMATION { void *BaseAddress; size_t RegionSize; DWORD State, Protect; };
#define MEM_COMMIT 0x1000
#define PAGE_NOACCESS 1
#define PAGE_GUARD 0x100
size_t VirtualQuery(const void *, MEMORY_BASIC_INFORMATION *, size_t);
#define MemoryBarrier() __atomic_thread_fence(__ATOMIC_SEQ_CST)
#define LOCALE_NAME_INVARIANT L""
#define LINGUISTIC_IGNORECASE 0x10
#define LINGUISTIC_IGNOREDIACRITIC 0x20
#define CSTR_EQUAL 2
int CompareStringEx(const wchar_t *, DWORD, const wchar_t *, int, const wchar_t *, int, void *, void *, intptr_t);   // (equal or not, without case and accents)
