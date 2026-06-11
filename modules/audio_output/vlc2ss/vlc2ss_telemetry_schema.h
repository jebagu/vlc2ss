#ifndef VLC2SS_TELEMETRY_SCHEMA_H
#define VLC2SS_TELEMETRY_SCHEMA_H

#include <stdint.h>

#include "vlc2ss_realtime.h"

#define VLC2SS_TELEMETRY_MAGIC 0x564c43325353544dULL

enum {
    VLC2SS_TELEMETRY_STATUS_NO_PROVIDER = 0,
    VLC2SS_TELEMETRY_STATUS_STALE = 1,
    VLC2SS_TELEMETRY_STATUS_ACTIVE = 2,
    VLC2SS_TELEMETRY_STATUS_INVALID = 3,
};

typedef struct {
    float sample_peak_linear;
    float rms_linear;
    uint64_t sample_count;
    uint64_t finite_count;
    uint64_t clip_count;
    uint64_t nonfinite_count;
} vlc2ss_telemetry_level_t;

typedef struct {
    uint64_t magic;
    uint32_t schema_version;
    uint32_t struct_size;
    uint32_t status;
    uint32_t writer_pid;
    uint64_t heartbeat_unix_ms;
    uint64_t stream_generation;
    uint64_t rendered_frames;
    uint64_t timing_report_count;
    uint64_t underrun_count;
    uint64_t overrun_count;
    uint64_t file_ring_overrun_count;
    uint64_t level_stats_drop_count;
    uint64_t backend_handoff_write_count;
    uint64_t backend_handoff_read_count;
    uint64_t backend_handoff_overrun_frames;
    uint64_t backend_handoff_underrun_frames;
    uint64_t backend_callback_count;
    uint64_t backend_accepted_frames;
    uint64_t backend_rejected_frames;
    uint64_t monitor_backend_handoff_write_count;
    uint64_t monitor_backend_handoff_read_count;
    uint64_t monitor_backend_handoff_overrun_frames;
    uint64_t monitor_backend_handoff_underrun_frames;
    uint64_t monitor_backend_callback_count;
    uint64_t monitor_backend_accepted_frames;
    uint64_t monitor_backend_rejected_frames;
    uint32_t backend_diagnostics_available;
    uint32_t backend_dry_run;
    uint32_t backend_physical_proof;
    uint32_t backend_stream_open;
    uint32_t backend_handoff_ready;
    uint32_t backend_callback_ready;
    uint32_t backend_handoff_capacity_frames;
    uint32_t backend_handoff_available_frames;
    uint32_t backend_device_output_channels;
    uint32_t backend_device_output_buffer_count;
    uint32_t backend_device_max_channels_per_buffer;
    uint32_t backend_configured_channel_start;
    uint32_t backend_configured_channel_count;
    uint32_t backend_device_sample_rate_match;
    uint32_t backend_device_format_facts_ready;
    double backend_device_nominal_sample_rate;
    uint32_t monitor_backend_diagnostics_available;
    uint32_t monitor_backend_physical_output_enabled;
    uint32_t monitor_backend_prepared;
    uint32_t monitor_backend_stream_open;
    uint32_t monitor_backend_physical_proof;
    uint32_t monitor_backend_handoff_ready;
    uint32_t monitor_backend_callback_ready;
    uint32_t monitor_backend_handoff_capacity_frames;
    uint32_t monitor_backend_handoff_available_frames;
    uint32_t monitor_backend_device_output_channels;
    uint32_t monitor_backend_device_output_buffer_count;
    uint32_t monitor_backend_device_max_channels_per_buffer;
    uint32_t monitor_backend_configured_channel_start;
    uint32_t monitor_backend_configured_channel_count;
    uint32_t monitor_backend_device_sample_rate_match;
    uint32_t monitor_backend_device_format_facts_ready;
    double monitor_backend_device_nominal_sample_rate;
    uint32_t sample_rate;
    uint32_t input_channel_count;
    uint32_t output_channel_count;
    uint32_t production_channel_start;
    uint32_t production_channel_count;
    uint32_t monitor_channel_start;
    uint32_t monitor_channel_count;
    char provider_id[VLC2SS_TELEMETRY_PROVIDER_ID_MAX];
    char renderer_id[VLC2SS_TELEMETRY_RENDERER_ID_MAX];
    char backend_name[VLC2SS_TELEMETRY_BACKEND_NAME_MAX];
    char backend_selected_device_uid[VLC2SS_TELEMETRY_DEVICE_UID_MAX];
    char backend_name_snapshot[VLC2SS_TELEMETRY_DEVICE_NAME_MAX];
    char backend_actual_device_name[VLC2SS_TELEMETRY_DEVICE_NAME_MAX];
    char monitor_backend_selected_device_uid[VLC2SS_TELEMETRY_DEVICE_UID_MAX];
    char monitor_backend_name_snapshot[VLC2SS_TELEMETRY_DEVICE_NAME_MAX];
    char monitor_backend_actual_device_name[VLC2SS_TELEMETRY_DEVICE_NAME_MAX];
    char monitor_backend_state[VLC2SS_TELEMETRY_ROUTE_STATE_MAX];
    char monitor_backend_message[VLC2SS_TELEMETRY_ERROR_MESSAGE_MAX];
    char input_layout_name[VLC2SS_TELEMETRY_INPUT_LAYOUT_NAME_MAX];
    char error_message[VLC2SS_TELEMETRY_ERROR_MESSAGE_MAX];
    char production_route_state[VLC2SS_TELEMETRY_ROUTE_STATE_MAX];
    char production_device_name[VLC2SS_TELEMETRY_DEVICE_NAME_MAX];
    char monitor_route_state[VLC2SS_TELEMETRY_ROUTE_STATE_MAX];
    char monitor_device_name[VLC2SS_TELEMETRY_DEVICE_NAME_MAX];
    char monitor_downmix_policy[VLC2SS_TELEMETRY_MONITOR_POLICY_MAX];
    vlc2ss_telemetry_level_t input_levels[VLC2SS_MAX_INPUT_CHANNELS];
    vlc2ss_telemetry_level_t output_levels[VLC2SS_OUTPUT_CHANNELS];
    vlc2ss_telemetry_level_t monitor_levels[VLC2SS_MONITOR_CHANNELS];
} vlc2ss_telemetry_snapshot_t;

typedef struct {
    uint64_t sequence_start;
    vlc2ss_telemetry_snapshot_t snapshot;
    uint64_t sequence_end;
} vlc2ss_telemetry_shared_t;

_Static_assert(sizeof(vlc2ss_telemetry_level_t) == 40,
               "vlc2ss telemetry level size changed");
_Static_assert(sizeof(vlc2ss_telemetry_snapshot_t) == 4640,
               "vlc2ss telemetry snapshot size changed");
_Static_assert(sizeof(vlc2ss_telemetry_shared_t) == 4656,
               "vlc2ss telemetry shared size changed");

#endif
