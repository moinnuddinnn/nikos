#ifndef MOS_RUNTIME_H
#define MOS_RUNTIME_H
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
/* Per-client arena. Bulk reset, no individual free. The caller owns the storage. */
typedef struct { unsigned char *base; size_t capacity, used; } mos_arena_t;
void mos_arena_init(mos_arena_t *, void *, size_t);
void *mos_arena_alloc(mos_arena_t *, size_t, size_t);
void mos_arena_reset(mos_arena_t *);
size_t mos_strlen(const char *);
int mos_strcmp(const char *, const char *);
size_t mos_strlcpy(char *, const char *, size_t);
/* Decimal parser, no sign/whitespace; output unchanged on error. */
bool mos_parse_u32(const char *, uint32_t *);
#endif
