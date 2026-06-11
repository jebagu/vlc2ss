#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <string.h>
#include <stdint.h>
#include <vlc_common.h>

#include "vlc2ss_backend_internal.h"

int vlc2ss_backend_create(const vlc2ss_backend_config_t *config,
                          vlc2ss_backend_t **out_backend)
{
    if (config == NULL || out_backend == NULL || config->channels == 0)
        return VLC_EGENERIC;

    vlc2ss_backend_t *backend = calloc(1, sizeof(*backend));
    if (backend == NULL)
        return VLC_ENOMEM;

    const char *name = config->backend_name != NULL ? config->backend_name : "default";
    int ret;
    if (!strcmp(name, "null"))
        ret = vlc2ss_backend_null_open(config, backend);
    else if (!strcmp(name, "file"))
        ret = vlc2ss_backend_file_open(config, backend);
    else if (!strcmp(name, "default") || !strcmp(name, "coreaudio"))
        ret = vlc2ss_backend_coreaudio_open(config, backend);
    else
        ret = VLC_EGENERIC;

    if (ret != VLC_SUCCESS) {
        free(backend);
        return ret;
    }

    *out_backend = backend;
    return VLC_SUCCESS;
}

int vlc2ss_backend_write_f32_interleaved(vlc2ss_backend_t *backend,
                                         const float *output_30_1,
                                         unsigned frames,
                                         vlc_tick_t target_vlc_tick)
{
    if (backend == NULL || backend->ops.write == NULL)
        return VLC_EGENERIC;
    return backend->ops.write(backend->sys, output_30_1, frames,
                              target_vlc_tick);
}

int vlc2ss_backend_flush(vlc2ss_backend_t *backend)
{
    if (backend == NULL || backend->ops.flush == NULL)
        return VLC_SUCCESS;
    return backend->ops.flush(backend->sys);
}

int vlc2ss_backend_pause(vlc2ss_backend_t *backend, bool paused, vlc_tick_t date)
{
    if (backend == NULL || backend->ops.pause == NULL)
        return VLC_SUCCESS;
    return backend->ops.pause(backend->sys, paused, date);
}

int vlc2ss_backend_drain(vlc2ss_backend_t *backend)
{
    if (backend == NULL || backend->ops.drain == NULL)
        return VLC_SUCCESS;
    return backend->ops.drain(backend->sys);
}

int vlc2ss_backend_get_latency(vlc2ss_backend_t *backend, double *out_seconds)
{
    if (backend == NULL || backend->ops.latency == NULL || out_seconds == NULL)
        return VLC_EGENERIC;
    return backend->ops.latency(backend->sys, out_seconds);
}

uint64_t vlc2ss_backend_get_overrun_count(vlc2ss_backend_t *backend)
{
    if (backend == NULL || backend->ops.overruns == NULL)
        return 0;
    return backend->ops.overruns(backend->sys);
}

int vlc2ss_backend_get_diagnostics(vlc2ss_backend_t *backend,
                                   vlc2ss_backend_diagnostics_t *out)
{
    if (backend == NULL || out == NULL)
        return VLC_EGENERIC;

    memset(out, 0, sizeof(*out));
    if (backend->ops.diagnostics == NULL)
        return VLC_SUCCESS;

    return backend->ops.diagnostics(backend->sys, out);
}

void vlc2ss_backend_destroy(vlc2ss_backend_t *backend)
{
    if (backend == NULL)
        return;
    if (backend->ops.destroy != NULL)
        backend->ops.destroy(backend->sys);
    free(backend);
}
