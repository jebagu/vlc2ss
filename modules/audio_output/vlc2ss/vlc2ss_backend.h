#ifndef VLC2SS_BACKEND_H
#define VLC2SS_BACKEND_H

#include <stdbool.h>
#include <stdint.h>
#include <vlc_common.h>
#include "vlc2ss_vlc_compat.h"

typedef struct vlc2ss_backend vlc2ss_backend_t;

typedef struct {
    vlc_object_t *log_obj;
    const char *backend_name;
    const char *file_path;
    unsigned sample_rate;
    unsigned channels;
    unsigned max_block_frames;
    double configured_latency_seconds;
    const char *production_coreaudio_device_uid;
    const char *production_coreaudio_device_name_snapshot;
    unsigned production_channel_start;
    unsigned production_channel_count;
    bool coreaudio_output_enabled;
    bool debug;
} vlc2ss_backend_config_t;

typedef struct {
    bool available;
    bool dry_run;
    bool physical_proof;
    bool stream_open;
    bool handoff_ready;
    bool callback_ready;
    unsigned handoff_capacity_frames;
    unsigned handoff_available_frames;
    uint64_t handoff_write_count;
    uint64_t handoff_read_count;
    uint64_t handoff_overrun_frames;
    uint64_t handoff_underrun_frames;
    uint64_t callback_count;
    uint64_t accepted_frames;
    uint64_t rejected_frames;
    unsigned device_output_channels;
    unsigned device_output_buffer_count;
    unsigned device_max_channels_per_buffer;
    unsigned configured_channel_start;
    unsigned configured_channel_count;
    double device_nominal_sample_rate;
    bool device_sample_rate_match;
    bool device_format_facts_ready;
    char selected_device_uid[128];
    char name_snapshot[128];
    char actual_device_name[128];
    char state[32];
    char message[96];
} vlc2ss_backend_diagnostics_t;

int vlc2ss_backend_create(const vlc2ss_backend_config_t *config,
                          vlc2ss_backend_t **out_backend);

int vlc2ss_backend_write_f32_interleaved(vlc2ss_backend_t *backend,
                                         const float *output_30_1,
                                         unsigned frames,
                                         vlc_tick_t target_vlc_tick);

int vlc2ss_backend_flush(vlc2ss_backend_t *backend);
int vlc2ss_backend_pause(vlc2ss_backend_t *backend, bool paused, vlc_tick_t date);
int vlc2ss_backend_drain(vlc2ss_backend_t *backend);
int vlc2ss_backend_get_latency(vlc2ss_backend_t *backend,
                               double *out_seconds);
uint64_t vlc2ss_backend_get_overrun_count(vlc2ss_backend_t *backend);
int vlc2ss_backend_get_diagnostics(vlc2ss_backend_t *backend,
                                   vlc2ss_backend_diagnostics_t *out);
void vlc2ss_backend_destroy(vlc2ss_backend_t *backend);

#endif
