#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <errno.h>
#include <stdio.h>
#include <stdatomic.h>
#include <string.h>
#include <vlc_common.h>
#include <vlc_threads.h>

#include "vlc2ss_backend_internal.h"
#include "vlc2ss_realtime.h"

typedef struct {
    FILE *file;
    unsigned channels;
    size_t capacity_frames;
    float *ring;
    atomic_size_t read_frame;
    atomic_size_t write_frame;
    atomic_bool closing;
    atomic_bool write_error;
    atomic_uint_fast64_t overrun_count;
    vlc_thread_t thread;
    bool thread_started;
    double latency;
} vlc2ss_backend_file_t;

static void *FileWriterThread(void *opaque)
{
    vlc2ss_backend_file_t *sys = opaque;

    for (;;) {
        size_t read_frame = atomic_load_explicit(&sys->read_frame,
                                                 memory_order_relaxed);
        size_t write_frame = atomic_load_explicit(&sys->write_frame,
                                                  memory_order_acquire);
        if (read_frame == write_frame) {
            if (atomic_load_explicit(&sys->closing, memory_order_acquire))
                break;
            vlc_tick_sleep(VLC_HARD_MIN_SLEEP);
            continue;
        }

        size_t available = write_frame - read_frame;
        size_t offset = read_frame % sys->capacity_frames;
        size_t contiguous = sys->capacity_frames - offset;
        if (contiguous > available)
            contiguous = available;
        size_t samples = contiguous * sys->channels;
        if (fwrite(sys->ring + offset * sys->channels, sizeof(float),
                   samples, sys->file) != samples) {
            atomic_store_explicit(&sys->write_error, true, memory_order_release);
            atomic_store_explicit(&sys->read_frame, write_frame,
                                  memory_order_release);
            continue;
        }
        atomic_store_explicit(&sys->read_frame, read_frame + contiguous,
                              memory_order_release);
    }
    fflush(sys->file);
    return NULL;
}

static int FileWrite(void *opaque, const float *samples, unsigned frames,
                     vlc_tick_t date)
{
    (void) date;
    vlc2ss_backend_file_t *sys = opaque;
    if (frames == 0)
        return VLC_SUCCESS;
    if (atomic_load_explicit(&sys->write_error, memory_order_acquire))
        return VLC_EGENERIC;

    size_t read_frame = atomic_load_explicit(&sys->read_frame,
                                             memory_order_acquire);
    size_t write_frame = atomic_load_explicit(&sys->write_frame,
                                              memory_order_relaxed);
    size_t used = write_frame - read_frame;
    size_t free_frames = sys->capacity_frames - used;
    if ((size_t)frames > free_frames) {
        atomic_fetch_add_explicit(&sys->overrun_count, frames,
                                  memory_order_relaxed);
        return VLC_SUCCESS;
    }

    size_t remaining = frames;
    size_t src_offset = 0;
    while (remaining > 0) {
        size_t offset = write_frame % sys->capacity_frames;
        size_t contiguous = sys->capacity_frames - offset;
        if (contiguous > remaining)
            contiguous = remaining;
        memcpy(sys->ring + offset * sys->channels,
               samples + src_offset * sys->channels,
               contiguous * sys->channels * sizeof(float));
        write_frame += contiguous;
        src_offset += contiguous;
        remaining -= contiguous;
    }
    atomic_store_explicit(&sys->write_frame, write_frame, memory_order_release);
    return VLC_SUCCESS;
}

static int FileFlush(void *opaque)
{
    vlc2ss_backend_file_t *sys = opaque;
    while (atomic_load_explicit(&sys->read_frame, memory_order_acquire) !=
           atomic_load_explicit(&sys->write_frame, memory_order_acquire))
        vlc_tick_sleep(VLC_HARD_MIN_SLEEP);
    return fflush(sys->file) == 0 ? VLC_SUCCESS : VLC_EGENERIC;
}

static int FilePause(void *opaque, bool paused, vlc_tick_t date)
{
    (void) opaque;
    (void) paused;
    (void) date;
    return VLC_SUCCESS;
}

static int FileDrain(void *opaque)
{
    return FileFlush(opaque);
}

static int FileLatency(void *opaque, double *out_seconds)
{
    vlc2ss_backend_file_t *sys = opaque;
    *out_seconds = sys->latency;
    return VLC_SUCCESS;
}

static uint64_t FileOverruns(void *opaque)
{
    vlc2ss_backend_file_t *sys = opaque;
    return atomic_load_explicit(&sys->overrun_count, memory_order_acquire);
}

static void FileDestroy(void *opaque)
{
    vlc2ss_backend_file_t *sys = opaque;
    atomic_store_explicit(&sys->closing, true, memory_order_release);
    if (sys->thread_started)
        vlc_join(sys->thread, NULL);
    if (sys->file != NULL)
        fclose(sys->file);
    free(sys->ring);
    free(sys);
}

int vlc2ss_backend_file_open(const vlc2ss_backend_config_t *config,
                             vlc2ss_backend_t *backend)
{
    const char *path = config->file_path != NULL && config->file_path[0] != '\0'
        ? config->file_path : "vlc2ss-rendered-f32-31ch.raw";
    vlc2ss_backend_file_t *sys = calloc(1, sizeof(*sys));
    if (sys == NULL)
        return VLC_ENOMEM;
    sys->channels = config->channels;
    sys->capacity_frames = VLC2SS_FILE_RING_FRAMES_DEFAULT;
    sys->ring = vlc_alloc(sys->capacity_frames * sys->channels, sizeof(float));
    if (sys->ring == NULL) {
        free(sys);
        return VLC_ENOMEM;
    }
    sys->file = fopen(path, "wb");
    if (sys->file == NULL) {
        free(sys->ring);
        free(sys);
        return VLC_EGENERIC;
    }
    atomic_init(&sys->read_frame, 0);
    atomic_init(&sys->write_frame, 0);
    atomic_init(&sys->closing, false);
    atomic_init(&sys->write_error, false);
    atomic_init(&sys->overrun_count, 0);
    if (vlc_clone(&sys->thread, FileWriterThread, sys,
                  VLC_THREAD_PRIORITY_LOW) != 0) {
        fclose(sys->file);
        free(sys->ring);
        free(sys);
        return VLC_EGENERIC;
    }
    sys->thread_started = true;
    sys->latency = config->configured_latency_seconds;
    backend->sys = sys;
    backend->ops.write = FileWrite;
    backend->ops.flush = FileFlush;
    backend->ops.pause = FilePause;
    backend->ops.drain = FileDrain;
    backend->ops.latency = FileLatency;
    backend->ops.overruns = FileOverruns;
    backend->ops.destroy = FileDestroy;
    return VLC_SUCCESS;
}
