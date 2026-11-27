#ifndef MOS_SDK_STDLIB_H
#define MOS_SDK_STDLIB_H
#include <stddef.h>
size_t mos_mb_cur_max(void);
#define MB_CUR_MAX (mos_mb_cur_max())
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
void *malloc(size_t);
void *calloc(size_t, size_t);
void *realloc(void *, size_t);
void free(void *);
int abs(int);
long labs(long);
long strtol(const char *restrict, char **restrict, int);
unsigned long strtoul(const char *restrict, char **restrict, int);
int atoi(const char *);
long atol(const char *); long long atoll(const char *);
long long strtoll(const char *restrict,char **restrict,int);
unsigned long long strtoull(const char *restrict,char **restrict,int);
long long llabs(long long);
typedef struct {int quot,rem;} div_t;
typedef struct {long quot,rem;} ldiv_t;
typedef struct {long long quot,rem;} lldiv_t;
div_t div(int,int); ldiv_t ldiv(long,long); lldiv_t lldiv(long long,long long);
void qsort(void *, size_t, size_t, int (*)(const void *, const void *));
void *bsearch(const void *, const void *, size_t, size_t, int (*)(const void *, const void *));
#define RAND_MAX 2147483647
int rand(void);
void srand(unsigned);
int atexit(void (*)(void));
int at_quick_exit(void (*)(void));
_Noreturn void exit(int);
_Noreturn void _Exit(int);
_Noreturn void quick_exit(int);
_Noreturn void abort(void);
char *getenv(const char *);
int system(const char *);
int mblen(const char *,size_t); int mbtowc(wchar_t *restrict,const char *restrict,size_t); int wctomb(char *,wchar_t);
size_t mbstowcs(wchar_t *restrict,const char *restrict,size_t); size_t wcstombs(char *restrict,const wchar_t *restrict,size_t);
#endif
