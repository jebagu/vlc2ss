#ifndef VLC2SS_TELEMETRY_BRIDGE_H
#define VLC2SS_TELEMETRY_BRIDGE_H

#include <stddef.h>
#include <stdint.h>

#define VLC2SS_BRIDGE_MAX_INPUT_CHANNELS 32
#define VLC2SS_BRIDGE_OUTPUT_CHANNELS 31
#define VLC2SS_BRIDGE_SUB_OUTPUT_INDEX 30
#define VLC2SS_BRIDGE_MONITOR_CHANNELS 2
#define VLC2SS_BRIDGE_RENDERER_ID_MAX 64
#define VLC2SS_BRIDGE_BACKEND_NAME_MAX 32
#define VLC2SS_BRIDGE_INPUT_LAYOUT_NAME_MAX 64
#define VLC2SS_BRIDGE_PROVIDER_ID_MAX 64
#define VLC2SS_BRIDGE_ERROR_MESSAGE_MAX 128
#define VLC2SS_BRIDGE_ROUTE_STATE_MAX 32
#define VLC2SS_BRIDGE_DEVICE_UID_MAX 128
#define VLC2SS_BRIDGE_DEVICE_NAME_MAX 128
#define VLC2SS_BRIDGE_MONITOR_POLICY_MAX 64

enum {
    VLC2SS_BRIDGE_STATUS_NO_PROVIDER = 0,
    VLC2SS_BRIDGE_STATUS_STALE = 1,
    VLC2SS_BRIDGE_STATUS_ACTIVE = 2,
    VLC2SS_BRIDGE_STATUS_INVALID = 3,
};

typedef struct {
    float sample_peak_linear;
    float rms_linear;
    uint64_t sample_count;
    uint64_t finite_count;
    uint64_t clip_count;
    uint64_t nonfinite_count;
} vlc2ss_bridge_level_t;

typedef struct {
    int status;
    uint64_t sequence;
    uint64_t last_read_unix_ms;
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
    uint32_t writer_pid;
    uint32_t schema_version;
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
    char provider_id[VLC2SS_BRIDGE_PROVIDER_ID_MAX];
    char renderer_id[VLC2SS_BRIDGE_RENDERER_ID_MAX];
    char backend_name[VLC2SS_BRIDGE_BACKEND_NAME_MAX];
    char backend_selected_device_uid[VLC2SS_BRIDGE_DEVICE_UID_MAX];
    char backend_name_snapshot[VLC2SS_BRIDGE_DEVICE_NAME_MAX];
    char backend_actual_device_name[VLC2SS_BRIDGE_DEVICE_NAME_MAX];
    char monitor_backend_selected_device_uid[VLC2SS_BRIDGE_DEVICE_UID_MAX];
    char monitor_backend_name_snapshot[VLC2SS_BRIDGE_DEVICE_NAME_MAX];
    char monitor_backend_actual_device_name[VLC2SS_BRIDGE_DEVICE_NAME_MAX];
    char monitor_backend_state[VLC2SS_BRIDGE_ROUTE_STATE_MAX];
    char monitor_backend_message[VLC2SS_BRIDGE_ERROR_MESSAGE_MAX];
    char input_layout_name[VLC2SS_BRIDGE_INPUT_LAYOUT_NAME_MAX];
    char error_message[VLC2SS_BRIDGE_ERROR_MESSAGE_MAX];
    char read_error[VLC2SS_BRIDGE_ERROR_MESSAGE_MAX];
    char production_route_state[VLC2SS_BRIDGE_ROUTE_STATE_MAX];
    char production_device_name[VLC2SS_BRIDGE_DEVICE_NAME_MAX];
    char monitor_route_state[VLC2SS_BRIDGE_ROUTE_STATE_MAX];
    char monitor_device_name[VLC2SS_BRIDGE_DEVICE_NAME_MAX];
    char monitor_downmix_policy[VLC2SS_BRIDGE_MONITOR_POLICY_MAX];
    vlc2ss_bridge_level_t input_levels[VLC2SS_BRIDGE_MAX_INPUT_CHANNELS];
    vlc2ss_bridge_level_t output_levels[VLC2SS_BRIDGE_OUTPUT_CHANNELS];
    vlc2ss_bridge_level_t monitor_levels[VLC2SS_BRIDGE_MONITOR_CHANNELS];
} vlc2ss_bridge_read_result_t;

int vlc2ss_bridge_read_once(const char *provider,
                            uint64_t stale_after_ms,
                            vlc2ss_bridge_read_result_t *result);
int vlc2ss_bridge_read_provider_direct(const char *provider_id,
                                       uint64_t stale_after_ms,
                                       vlc2ss_bridge_read_result_t *result);
int vlc2ss_bridge_registry_dir(char *out, size_t out_size);
const char *vlc2ss_bridge_status_string(int status);
uint64_t vlc2ss_bridge_now_unix_ms(void);
size_t vlc2ss_bridge_c_level_size(void);
size_t vlc2ss_bridge_c_snapshot_size(void);
size_t vlc2ss_bridge_c_shared_size(void);

#endif
