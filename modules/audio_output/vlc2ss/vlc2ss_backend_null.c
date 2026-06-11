#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdint.h>
#include <vlc_common.h>

#include "vlc2ss_backend_internal.h"

typedef struct {
    double latency;
} vlc2ss_backend_null_t;

static int NullWrite(void *opaque, const float *samples, unsigned frames,
                     vlc_tick_t date)
{
    (void) opaque;
    (void) samples;
    (void) frames;
    (void) date;
    return VLC_SUCCESS;
}

static int NullFlush(void *opaque)
{
    (void) opaque;
    return VLC_SUCCESS;
}

static int NullPause(void *opaque, bool paused, vlc_tick_t date)
{
    (void) opaque;
    (void) paused;
    (void) date;
    return VLC_SUCCESS;
}

static int NullDrain(void *opaque)
{
    (void) opaque;
    return VLC_SUCCESS;
}

static int NullLatency(void *opaque, double *out_seconds)
{
    vlc2ss_backend_null_t *sys = opaque;
    *out_seconds = sys->latency;
    return VLC_SUCCESS;
}

static uint64_t NullOverruns(void *opaque)
{
    (void) opaque;
    return 0;
}

static void NullDestroy(void *opaque)
{
    free(opaque);
}

int vlc2ss_backend_null_open(const vlc2ss_backend_config_t *config,
                             vlc2ss_backend_t *backend)
{
    vlc2ss_backend_null_t *sys = malloc(sizeof(*sys));
    if (sys == NULL)
        return VLC_ENOMEM;
    sys->latency = config->configured_latency_seconds;
    backend->sys = sys;
    backend->ops.write = NullWrite;
    backend->ops.flush = NullFlush;
    backend->ops.pause = NullPause;
    backend->ops.drain = NullDrain;
    backend->ops.latency = NullLatency;
    backend->ops.overruns = NullOverruns;
    backend->ops.destroy = NullDestroy;
    return VLC_SUCCESS;
}
