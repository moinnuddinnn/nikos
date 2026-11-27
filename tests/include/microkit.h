#ifndef MICROKIT_TEST_STUB_H
#define MICROKIT_TEST_STUB_H
#include <stdint.h>
typedef int microkit_channel;
typedef int microkit_child;
typedef uint64_t microkit_msginfo;
typedef int seL4_Bool;
#define seL4_False 0
static inline uint64_t microkit_msginfo_get_label(microkit_msginfo m){return m;}
static inline void microkit_pd_stop(microkit_child child){(void)child;}
static inline microkit_msginfo microkit_msginfo_new(uint64_t label, uint16_t count){(void)count;return label;}
uint64_t microkit_msginfo_get_count(microkit_msginfo m);
uint64_t microkit_mr_get(uint8_t mr);
void microkit_mr_set(uint8_t mr,uint64_t value);
microkit_msginfo microkit_ppcall(microkit_channel ch,microkit_msginfo msg);
void microkit_notify(microkit_channel ch);
void microkit_dbg_puts(const char *message);
void microkit_irq_ack(microkit_channel ch);
#endif
