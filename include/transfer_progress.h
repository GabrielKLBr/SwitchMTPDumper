#ifndef _TRANSFER_PROGRESS_H
#define _TRANSFER_PROGRESS_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    volatile bool     active;
    volatile uint64_t bytes_sent;
    volatile uint64_t total_bytes;
    volatile uint32_t title_index;
    char              title_name[256];
} TransferProgress;

extern TransferProgress g_transfer;

static inline void transferStart(uint32_t index, const char *name, uint64_t total) {
    g_transfer.title_index = index;
    g_transfer.total_bytes = total;
    g_transfer.bytes_sent  = 0;

    int i = 0;
    while (name[i] && i < 255) { g_transfer.title_name[i] = name[i]; i++; }
    g_transfer.title_name[i] = 0;

    g_transfer.active = true;
}

static inline void transferUpdate(uint64_t bytes) {
    g_transfer.bytes_sent = bytes;
}

static inline void transferEnd(void) {
    g_transfer.active = false;
}

#ifdef __cplusplus
}
#endif

#endif
