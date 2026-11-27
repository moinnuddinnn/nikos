#ifndef MOS_SDK_STDIO_H
#define MOS_SDK_STDIO_H
#include <stddef.h>
#include <stdarg.h>
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
typedef struct mos_file FILE;
extern FILE *const stdin, *const stdout, *const stderr;
typedef long fpos_t;
#define BUFSIZ 512
#define FOPEN_MAX 8
#define FILENAME_MAX 95
FILE *fopen(const char *restrict, const char *restrict);
int fclose(FILE *);
int remove(const char *);
int rename(const char *,const char *);
size_t fread(void *restrict,size_t,size_t,FILE *restrict);
size_t fwrite(const void *restrict,size_t,size_t,FILE *restrict);
int fseek(FILE *,long,int);
long ftell(FILE *);
void rewind(FILE *);
int fgetc(FILE *);
int ungetc(int,FILE *);
int getchar(void);
int fgetpos(FILE *restrict,fpos_t *restrict);
int fsetpos(FILE *,const fpos_t *);
int fputc(int,FILE *);
char *fgets(char *restrict,int,FILE *restrict);
int fputs(const char *restrict,FILE *restrict);
int feof(FILE *);
int ferror(FILE *);
void clearerr(FILE *);
int fflush(FILE *);
int fprintf(FILE *restrict,const char *restrict,...);
int vfprintf(FILE *restrict,const char *restrict,va_list);
#define getc fgetc
#define putc fputc
int putchar(int);
int puts(const char *);
int printf(const char *, ...);
int vprintf(const char *, va_list);
int sprintf(char *restrict,const char *restrict,...);
int vsprintf(char *restrict,const char *restrict,va_list);
int sscanf(const char *restrict,const char *restrict,...);
int vsscanf(const char *restrict,const char *restrict,va_list);
int fscanf(FILE *restrict,const char *restrict,...);
int vfscanf(FILE *restrict,const char *restrict,va_list);
int scanf(const char *restrict,...);
int vscanf(const char *restrict,va_list);
int snprintf(char *, size_t, const char *, ...);
int vsnprintf(char *, size_t, const char *, va_list);
#endif
