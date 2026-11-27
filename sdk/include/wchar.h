#ifndef MOS_WCHAR_H
#define MOS_WCHAR_H
#include <stddef.h>
#include <stdint.h>
#ifndef MOS_WINT_DEFINED
#define MOS_WINT_DEFINED
typedef uint32_t wint_t;
#endif
#define WEOF ((wint_t)-1)
#ifndef WCHAR_MIN
#ifdef __WCHAR_UNSIGNED__
#define WCHAR_MIN 0U
#else
#define WCHAR_MIN (-__WCHAR_MAX__ - 1)
#endif
#endif
#ifndef WCHAR_MAX
#define WCHAR_MAX __WCHAR_MAX__
#endif
typedef struct { uint32_t value, minimum; unsigned remaining; uint16_t surrogate; } mbstate_t;
size_t wcslen(const wchar_t *);
int wcscmp(const wchar_t *,const wchar_t *); int wcsncmp(const wchar_t *,const wchar_t *,size_t);
wchar_t *wcscpy(wchar_t *restrict,const wchar_t *restrict); wchar_t *wcsncpy(wchar_t *restrict,const wchar_t *restrict,size_t);
wchar_t *wcscat(wchar_t *restrict,const wchar_t *restrict); wchar_t *wcsncat(wchar_t *restrict,const wchar_t *restrict,size_t);
wchar_t *wcschr(const wchar_t *,wchar_t); wchar_t *wcsrchr(const wchar_t *,wchar_t); wchar_t *wcsstr(const wchar_t *,const wchar_t *);
wchar_t *wmemcpy(wchar_t *restrict,const wchar_t *restrict,size_t); wchar_t *wmemmove(wchar_t *,const wchar_t *,size_t); wchar_t *wmemset(wchar_t *,wchar_t,size_t); wchar_t *wmemchr(const wchar_t *,wchar_t,size_t); int wmemcmp(const wchar_t *,const wchar_t *,size_t);
int mbsinit(const mbstate_t *); size_t mbrlen(const char *restrict,size_t,mbstate_t *restrict);
size_t mbrtowc(wchar_t *restrict,const char *restrict,size_t,mbstate_t *restrict); size_t wcrtomb(char *restrict,wchar_t,mbstate_t *restrict);
size_t mbsrtowcs(wchar_t *restrict,const char **restrict,size_t,mbstate_t *restrict); size_t wcsrtombs(char *restrict,const wchar_t **restrict,size_t,mbstate_t *restrict);
size_t wcsspn(const wchar_t *,const wchar_t *); size_t wcscspn(const wchar_t *,const wchar_t *);
wchar_t *wcspbrk(const wchar_t *,const wchar_t *); wchar_t *wcstok(wchar_t *restrict,const wchar_t *restrict,wchar_t **restrict);
int wcscoll(const wchar_t *,const wchar_t *); size_t wcsxfrm(wchar_t *restrict,const wchar_t *restrict,size_t);
wint_t btowc(int); int wctob(wint_t);
#endif
