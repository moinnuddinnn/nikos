/* Freestanding compiler runtime. Weak definitions allow SDK overrides.
 * Volatile byte accesses prevent optimization back into these same routines.
 * Each protection domain links its own copy; no IPC or libc dependency. */
#include <stddef.h>
#include <stdint.h>

__attribute__((weak))
void *memset(void *dest, int value, size_t n)
{
    volatile unsigned char *d = dest;
    for (size_t i = 0; i < n; ++i) d[i] = (unsigned char)value;
    return dest;
}

__attribute__((weak))
void *memcpy(void *restrict dest, const void *restrict src, size_t n)
{
    volatile unsigned char *d = dest;
    const volatile unsigned char *s = src;
    for (size_t i = 0; i < n; ++i) d[i] = s[i];
    return dest;
}

__attribute__((weak))
void *memmove(void *dest, const void *src, size_t n)
{
    volatile unsigned char *d = dest;
    const volatile unsigned char *s = src;
    if ((uintptr_t)d > (uintptr_t)s) {
        while (n != 0) { --n; d[n] = s[n]; }
    } else {
        for (size_t i = 0; i < n; ++i) d[i] = s[i];
    }
    return dest;
}

__attribute__((weak))
int memcmp(const void *a, const void *b, size_t n)
{
    const volatile unsigned char *x = a, *y = b;
    for (size_t i = 0; i < n; ++i) {
        unsigned char u = x[i], v = y[i];
        if (u != v) return (int)u - (int)v;
    }
    return 0;
}
