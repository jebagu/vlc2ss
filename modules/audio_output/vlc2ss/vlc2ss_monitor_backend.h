#ifndef VLC2SS_MONITOR_BACKEND_H
#define VLC2SS_MONITOR_BACKEND_H

#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stddef.h>

#include <vlc_common.h>

#include "vlc2ss_coreaudio_probe.h"
#include "vlc2ss_route_test.h"

#ifdef __APPLE__
# include <CoreAudio/CoreAudio.h>
#endif

typedef struct {
    vlc_object_t *log_obj;
    bool monitor_enabled;
    bool physical_output_enabled;
    const char *monitor_coreaudio_device_uid;
    const char *monitor_coreaudio_device_name_snapshot;
    unsigned monitor_channel_start;
    unsigned monitor_channel_count;
    const char *production_coreaudio_device_uid;
    unsigned production_channel_start;
    unsigned production_channel_count;
    unsigned sample_rate;
    unsigned max_block_frames;
    double configured_latency_seconds;
} vlc2ss_monitor_backend_config_t;

typedef struct {
    bool prepared;
    bool physical_output_enabled;
    bool stream_open;
    bool physical_proof;
    bool handoff_ready;
    bool callback_ready;
    bool start_requested;
    unsigned monitor_channel_start;
    unsigned monitor_channel_count;
    unsigned sample_rate;
    unsigned max_block_frames;
    unsigned output_buffer_count;
    unsigned max_channels_per_buffer;
    double nominal_sample_rate;
    unsigned handoff_capacity_frames;
    unsigned handoff_available_frames;
    atomic_size_t handoff_read_frame;
    atomic_size_t handoff_write_frame;
    atomic_uint_fast64_t handoff_write_count;
    atomic_uint_fast64_t handoff_read_count;
    atomic_uint_fast64_t handoff_overrun_frames;
    atomic_uint_fast64_t handoff_underrun_frames;
    atomic_uint_fast64_t callback_count;
    atomic_uint_fast64_t accepted_frames;
    atomic_uint_fast64_t rejected_frames;
    float *handoff_buffer;
    float *callback_scratch;
    vlc2ss_coreaudio_probe_result_t probe;
    char device_uid[128];
    char device_name[128];
    char actual_device_name[128];
    char route_state[32];
    char message[96];
#ifdef __APPLE__
    AudioDeviceID device_id;
    AudioDeviceIOProcID io_proc_id;
#endif
} vlc2ss_monitor_backend_t;

typedef struct {
    bool available;
    bool physical_output_enabled;
    bool prepared;
    bool stream_open;
    bool physical_proof;
    bool handoff_ready;
    bool callback_ready;
    unsigned handoff_capacity_frames;
    unsigned handoff_available_frames;
    unsigned device_output_channels;
    unsigned device_output_buffer_count;
    unsigned device_max_channels_per_buffer;
    unsigned configured_channel_start;
    unsigned configured_channel_count;
    bool device_sample_rate_match;
    bool device_format_facts_ready;
    double device_nominal_sample_rate;
    uint64_t handoff_write_count;
    uint64_t handoff_read_count;
    uint64_t handoff_overrun_frames;
    uint64_t handoff_underrun_frames;
    uint64_t callback_count;
    uint64_t accepted_frames;
    uint64_t rejected_frames;
    char selected_device_uid[128];
    char name_snapshot[128];
    char actual_device_name[128];
    char route_state[32];
    char message[96];
} vlc2ss_monitor_backend_diagnostics_t;

int vlc2ss_monitor_backend_prepare(
    const vlc2ss_monitor_backend_config_t *config,
    vlc2ss_monitor_backend_t *backend);

int vlc2ss_monitor_backend_prepare_from_probe(
    const vlc2ss_monitor_backend_config_t *config,
    const vlc2ss_coreaudio_probe_result_t *probe,
    vlc2ss_monitor_backend_t *backend);

void vlc2ss_monitor_backend_clean(vlc2ss_monitor_backend_t *backend);

int vlc2ss_monitor_backend_push_rt(vlc2ss_monitor_backend_t *backend,
                                   const float *samples,
                                   unsigned frames);

int vlc2ss_monitor_backend_read_interleaved_rt(
    vlc2ss_monitor_backend_t *backend,
    float *samples,
    unsigned frames);

int vlc2ss_monitor_backend_start(vlc2ss_monitor_backend_t *backend);

int vlc2ss_monitor_backend_play_route_test(
    vlc2ss_monitor_backend_t *backend,
    unsigned sample_rate,
    vlc2ss_route_test_result_t *result);

void vlc2ss_monitor_backend_discard_handoff(
    vlc2ss_monitor_backend_t *backend);

void vlc2ss_monitor_backend_get_diagnostics(
    const vlc2ss_monitor_backend_t *backend,
    vlc2ss_monitor_backend_diagnostics_t *diagnostics);

#endif
