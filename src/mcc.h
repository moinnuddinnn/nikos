#ifndef MOS_MCC_H
#define MOS_MCC_H
#include <stdint.h>
#include <stdbool.h>
#include "trusted_elf.h"
/* Compile a bounded integer-only C subset into a native AArch64 ELF. */
unsigned mcc_compile(const char *src, uint8_t out[TRUSTED_LEGACY_MAX], char *error, unsigned cap);
/* SDK headers select fixed-layout native library linkage. */
unsigned mcc_compile_auto(const char *src, uint8_t out[TRUSTED_ELF_MAX], char *error, unsigned cap);
#endif
