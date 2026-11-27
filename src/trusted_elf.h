#ifndef MOS_TRUSTED_ELF_H
#define MOS_TRUSTED_ELF_H
#include <stdbool.h>
#include <stdint.h>
#include "sdk_abi.h"
#define TRUSTED_LEGACY_MAX 2048u
#define TRUSTED_ELF_MAX 16380u
#define TRUSTED_CODE_MAP_SIZE 16384u
#define TRUSTED_CHUNK 180u
#define TRUSTED_ENTRY 128u
#define SDK2_CODE_BASE 0x040d0000u
#define SDK2_DATA_BASE 0x040d4000u
#define SDK2_DATA_SIZE 0x4000u
#define SDK2_ENTRY 256u
/* Call only after trusted_elf_valid. */
static inline bool sdk2_image(const uint8_t *e){return e[16]==2;}
bool trusted_sdk2_prepare(const uint8_t *image, unsigned length, uint8_t *data, unsigned capacity);
#define MCC_MARKER 0x3831434du
static inline bool mcc_image(const uint8_t *e){return e[120]=='M' && e[121]=='C' && e[122]=='1' && e[123]=='8';}
static inline bool sdk_image(const uint8_t *e){return e[120]=='M' && e[121]=='S' && e[122]=='1' && e[123]=='9';}
/* Trusted programs only: structure checks are not a machine-code sandbox. */
bool trusted_elf_valid(const uint8_t *image, unsigned length);
bool trusted_chunk_decode(const char *encoded, uint8_t *out, unsigned bytes);
uint32_t trusted_crc32(const uint8_t *data, unsigned length);
#endif
