#ifndef MOS_MLD_H
#define MOS_MLD_H
#include <stdint.h>
#include <stdbool.h>
#include "trusted_elf.h"
#define MLD_MAX_OBJECTS 4u
#define MLD_MAX_INPUT 16383u
#define MLD_CODE_CAP 4096u
#define MLD_DATA_CAP 1024u
typedef struct { const uint8_t *bytes; unsigned size; } mld_object_t;
/* Nonreentrant static linker. Output capacity TRUSTED_ELF_MAX. Trusted objects only. */
unsigned mld_link(const mld_object_t *objects,unsigned count,uint8_t *out,char *error,unsigned cap);
#endif
