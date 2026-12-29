// The few C and Windows names the mods use, for a Skyline plugin (see ../adapter.cpp). wchar_t is 16 bits (-fshort-wchar),
// as on Windows and in the game's own text.
#pragma once
typedef __UINT8_TYPE__ uint8_t; typedef __UINT16_TYPE__ uint16_t; typedef __UINT32_TYPE__ uint32_t; typedef __UINT64_TYPE__ uint64_t;
typedef __INT8_TYPE__ int8_t; typedef __INT16_TYPE__ int16_t; typedef __INT32_TYPE__ int32_t; typedef __INT64_TYPE__ int64_t;
typedef __SIZE_TYPE__ size_t; typedef __UINTPTR_TYPE__ uintptr_t; typedef __INTPTR_TYPE__ intptr_t;
typedef __builtin_va_list va_list;
#define va_start __builtin_va_start
#define va_end __builtin_va_end
#define va_arg __builtin_va_arg
#define va_copy __builtin_va_copy
#ifndef NULL
#define NULL 0
#endif
extern "C" {
void *memcpy(void *, const void *, size_t); void *memmove(void *, const void *, size_t); void *memset(void *, int, size_t);
int memcmp(const void *, const void *, size_t);
size_t strlen(const char *); int strcmp(const char *, const char *); int strncmp(const char *, const char *, size_t);
char *strncat(char *, const char *, size_t); char *strcpy(char *, const char *); char *strncpy(char *, const char *, size_t); char *strcat(char *, const char *);
char *strstr(const char *, const char *); char *strchr(const char *, int); char *strrchr(const char *, int);
unsigned long long strtoull(const char *, char **, int); long strtol(const char *, char **, int); int atoi(const char *);
void *malloc(size_t); void *realloc(void *, size_t); void free(void *);
void qsort(void *, size_t, size_t, int (*)(const void *, const void *));
int sscanf(const char *, const char *, ...); double atof(const char *);
int snprintf(char *, size_t, const char *, ...); int vsnprintf(char *, size_t, const char *, va_list);
// the plugin's Rust side (../plugin.rs)
char *sk_read_file(const char *path, size_t *n);          // malloc'd; 0: not there
int sk_write_file(const char *path, const char *p, size_t n, int append);
int sk_rename(const char *from, const char *to); int sk_delete(const char *path); int sk_make_dir(const char *path); int sk_exists(const char *path);
uint64_t sk_nanos(void); void sk_yield(void);
uint64_t sk_symbol(const char *name);                    // something another plugin exports (0: not here)
uint64_t sk_game(uint64_t at);                            // a game address (0x71...) where the game really is
}
static inline char *getenv(const char *) { return 0; }
int _stricmp(const char *, const char *); int _strnicmp(const char *, const char *, size_t);
size_t wcslen(const wchar_t *); wchar_t *wcscpy(wchar_t *, const wchar_t *); wchar_t *wcscat(wchar_t *, const wchar_t *);
int wcscmp(const wchar_t *, const wchar_t *); int swprintf(wchar_t *, size_t, const wchar_t *, ...);   // (%d, %ls, %s, %%)
struct SkFile; typedef SkFile FILE;
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_END 2
FILE *_wfopen(const wchar_t *, const wchar_t *); int fclose_(FILE *); char *fgets_(char *, int, FILE *); int fputs_(const char *, FILE *);
int fprintf_(FILE *, const char *, ...); size_t fread_(void *, size_t, size_t, FILE *); size_t fwrite_(const void *, size_t, size_t, FILE *);
int ferror_(FILE *); int fflush_(FILE *); int fputc_(int, FILE *);
#define fclose fclose_
#define fgets fgets_
#define fputs fputs_
#define fprintf fprintf_
#define fread fread_
#define fwrite fwrite_
#define ferror ferror_
#define fflush fflush_
#define fputc fputc_
