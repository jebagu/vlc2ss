#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <string.h>
#include <vlc_common.h>

#include "vlc2ss_spsc_ring.h"

int vlc2ss_spsc_ring_Init(vlc2ss_spsc_ring_t *ring, size_t capacity,
                          size_t elem_size)
{
    if (ring == NULL || capacity == 0 || elem_size == 0)
        return VLC_EGENERIC;
    memset(ring, 0, sizeof(*ring));
    ring->buffer = vlc_alloc(capacity, elem_size);
    if (ring->buffer == NULL)
        return VLC_ENOMEM;
    ring->capacity = capacity;
    ring->elem_size = elem_size;
    atomic_init(&ring->read_index, 0);
    atomic_init(&ring->write_index, 0);
    return VLC_SUCCESS;
}

void vlc2ss_spsc_ring_Clean(vlc2ss_spsc_ring_t *ring)
{
    if (ring == NULL)
        return;
    free(ring->buffer);
    memset(ring, 0, sizeof(*ring));
}

bool vlc2ss_spsc_ring_Push(vlc2ss_spsc_ring_t *ring, const void *elem)
{
    size_t write_index = atomic_load_explicit(&ring->write_index,
                                              memory_order_relaxed);
    size_t read_index = atomic_load_explicit(&ring->read_index,
                                             memory_order_acquire);
    if (write_index - read_index >= ring->capacity)
        return false;
    memcpy(ring->buffer + (write_index % ring->capacity) * ring->elem_size,
           elem, ring->elem_size);
    atomic_store_explicit(&ring->write_index, write_index + 1,
                          memory_order_release);
    return true;
}

bool vlc2ss_spsc_ring_Pop(vlc2ss_spsc_ring_t *ring, void *elem)
{
    size_t read_index = atomic_load_explicit(&ring->read_index,
                                             memory_order_relaxed);
    size_t write_index = atomic_load_explicit(&ring->write_index,
                                              memory_order_acquire);
    if (read_index == write_index)
        return false;
    memcpy(elem, ring->buffer + (read_index % ring->capacity) * ring->elem_size,
           ring->elem_size);
    atomic_store_explicit(&ring->read_index, read_index + 1,
                          memory_order_release);
    return true;
}

size_t vlc2ss_spsc_ring_Count(const vlc2ss_spsc_ring_t *ring)
{
    size_t read_index = atomic_load_explicit(&ring->read_index,
                                             memory_order_acquire);
    size_t write_index = atomic_load_explicit(&ring->write_index,
                                              memory_order_acquire);
    return write_index - read_index;
}

size_t vlc2ss_spsc_ring_Capacity(const vlc2ss_spsc_ring_t *ring)
{
    return ring != NULL ? ring->capacity : 0;
}
