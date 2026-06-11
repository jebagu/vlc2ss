#ifndef VLC2SS_BACKEND_COREAUDIO_H
#define VLC2SS_BACKEND_COREAUDIO_H

#include <stdbool.h>
#include <vlc_common.h>

#include "vlc2ss_backend.h"
#include "vlc2ss_coreaudio_probe.h"
#include "vlc2ss_coreaudio_writer.h"

typedef struct {
    bool open_allowed;
    bool fail_closed;
    bool physical_proof;
    bool writer_plan_ready;
    bool writer_adapter_ready;
    bool writer_runtime_ready;
    vlc2ss_coreaudio_writer_plan_t writer_plan;
    vlc2ss_coreaudio_writer_adapter_t writer_adapter;
    vlc2ss_coreaudio_writer_runtime_t writer_runtime;
    char state[32];
    char message[96];
} vlc2ss_coreaudio_backend_plan_t;

int vlc2ss_backend_coreaudio_plan_open(
    const vlc2ss_backend_config_t *config,
    const vlc2ss_coreaudio_probe_result_t *probe,
    vlc2ss_coreaudio_backend_plan_t *plan);

int vlc2ss_backend_coreaudio_open(const vlc2ss_backend_config_t *config,
                                  vlc2ss_backend_t *backend);

int vlc2ss_backend_coreaudio_create_dry_run(
    const vlc2ss_backend_config_t *config,
    const vlc2ss_coreaudio_probe_result_t *probe,
    vlc2ss_backend_t **out_backend);

#endif
