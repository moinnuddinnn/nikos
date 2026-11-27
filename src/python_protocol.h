#ifndef MOS_PYTHON_PROTOCOL_H
#define MOS_PYTHON_PROTOCOL_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#define PY_SOURCE_CAP 16384u
/* Bounded output; mailbox fits five pages and CRLF fits the UART ring. */
#define PY_OUTPUT_CAP 3072u
#define PY_PATH_CAP 96u
#define PY_OK 0u
#define PY_ERROR 1u
#define PY_BAD_REQUEST 2u
typedef struct {
    uint32_t request_seq, response_seq, source_length, status, truncated;
    uint32_t check_only;
    char path[PY_PATH_CAP];
    char source[PY_SOURCE_CAP];
    char output[PY_OUTPUT_CAP];
} python_mailbox_t;
_Static_assert(sizeof(python_mailbox_t) <= 0x5000, "Python mailbox too large");
/* Engine runs synchronously; write callback is valid until return only. */
int mos_python_execute(const char *source, size_t len, const char *path, bool check_only,
                        void (*write)(const char *, size_t));
#endif
