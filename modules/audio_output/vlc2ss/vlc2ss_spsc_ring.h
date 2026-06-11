#ifndef VLC2SS_SPSC_RING_H
#define VLC2SS_SPSC_RING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdatomic.h>

typedef struct {
    unsigned char *buffer;
    size_t capacity;
    size_t elem_size;
    atomic_size_t read_index;
    atomic_size_t write_index;
} vlc2ss_spsc_ring_t;

int vlc2ss_spsc_ring_Init(vlc2ss_spsc_ring_t *ring, size_t capacity,
                          size_t elem_size);
void vlc2ss_spsc_ring_Clean(vlc2ss_spsc_ring_t *ring);
bool vlc2ss_spsc_ring_Push(vlc2ss_spsc_ring_t *ring, const void *elem);
bool vlc2ss_spsc_ring_Pop(vlc2ss_spsc_ring_t *ring, void *elem);
size_t vlc2ss_spsc_ring_Count(const vlc2ss_spsc_ring_t *ring);
size_t vlc2ss_spsc_ring_Capacity(const vlc2ss_spsc_ring_t *ring);

#endif
