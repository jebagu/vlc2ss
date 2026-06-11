#include "VLC2SSTelemetryBridge.h"

#include <string.h>

#include "../../../../../modules/audio_output/vlc2ss/vlc2ss_telemetry_reader.c"

_Static_assert(VLC2SS_BRIDGE_MAX_INPUT_CHANNELS == VLC2SS_MAX_INPUT_CHANNELS,
               "VLC2SS bridge max input channel count is out of sync");
_Static_assert(VLC2SS_BRIDGE_OUTPUT_CHANNELS == VLC2SS_OUTPUT_CHANNELS,
               "VLC2SS bridge output channel count is out of sync");
_Static_assert(VLC2SS_BRIDGE_SUB_OUTPUT_INDEX == VLC2SS_SUB_OUTPUT_INDEX,
               "VLC2SS bridge sub output index is out of sync");
_Static_assert(VLC2SS_BRIDGE_MONITOR_CHANNELS == VLC2SS_MONITOR_CHANNELS,
               "VLC2SS bridge monitor channel count is out of sync");
_Static_assert(VLC2SS_BRIDGE_RENDERER_ID_MAX == VLC2SS_TELEMETRY_RENDERER_ID_MAX,
               "VLC2SS bridge renderer ID length is out of sync");
_Static_assert(VLC2SS_BRIDGE_BACKEND_NAME_MAX == VLC2SS_TELEMETRY_BACKEND_NAME_MAX,
               "VLC2SS bridge backend name length is out of sync");
_Static_assert(VLC2SS_BRIDGE_INPUT_LAYOUT_NAME_MAX == VLC2SS_TELEMETRY_INPUT_LAYOUT_NAME_MAX,
               "VLC2SS bridge input layout name length is out of sync");
_Static_assert(VLC2SS_BRIDGE_PROVIDER_ID_MAX == VLC2SS_TELEMETRY_PROVIDER_ID_MAX,
               "VLC2SS bridge provider ID length is out of sync");
_Static_assert(VLC2SS_BRIDGE_ERROR_MESSAGE_MAX == VLC2SS_TELEMETRY_ERROR_MESSAGE_MAX,
               "VLC2SS bridge error message length is out of sync");
_Static_assert(VLC2SS_BRIDGE_ROUTE_STATE_MAX == VLC2SS_TELEMETRY_ROUTE_STATE_MAX,
               "VLC2SS bridge route state length is out of sync");
_Static_assert(VLC2SS_BRIDGE_DEVICE_UID_MAX == VLC2SS_TELEMETRY_DEVICE_UID_MAX,
               "VLC2SS bridge device UID length is out of sync");
_Static_assert(VLC2SS_BRIDGE_DEVICE_NAME_MAX == VLC2SS_TELEMETRY_DEVICE_NAME_MAX,
               "VLC2SS bridge device name length is out of sync");
_Static_assert(VLC2SS_BRIDGE_MONITOR_POLICY_MAX == VLC2SS_TELEMETRY_MONITOR_POLICY_MAX,
               "VLC2SS bridge monitor policy length is out of sync");

static void bridge_copy_string(char *dst, size_t dst_size, const char *src)
{
    if (dst == NULL || dst_size == 0)
        return;
    if (src == NULL)
        src = "";
    snprintf(dst, dst_size, "%s", src);
}

static void bridge_copy_level(vlc2ss_bridge_level_t *dst,
                              const vlc2ss_telemetry_level_t *src)
{
    dst->sample_peak_linear = src->sample_peak_linear;
    dst->rms_linear = src->rms_linear;
    dst->sample_count = src->sample_count;
    dst->finite_count = src->finite_count;
    dst->clip_count = src->clip_count;
    dst->nonfinite_count = src->nonfinite_count;
}

static int bridge_copy_read_result(const vlc2ss_telemetry_read_result_t *raw,
                                   int ret,
                                   vlc2ss_bridge_read_result_t *result)
{
    if (raw == NULL || result == NULL)
        return -1;

    const vlc2ss_telemetry_snapshot_t *snapshot = &raw->snapshot;

    result->status = raw->status;
    result->sequence = raw->sequence;
    result->heartbeat_unix_ms = snapshot->heartbeat_unix_ms;
    result->stream_generation = snapshot->stream_generation;
    result->rendered_frames = snapshot->rendered_frames;
    result->timing_report_count = snapshot->timing_report_count;
    result->underrun_count = snapshot->underrun_count;
    result->overrun_count = snapshot->overrun_count;
    result->file_ring_overrun_count = snapshot->file_ring_overrun_count;
    result->level_stats_drop_count = snapshot->level_stats_drop_count;
    result->backend_handoff_write_count =
        snapshot->backend_handoff_write_count;
    result->backend_handoff_read_count =
        snapshot->backend_handoff_read_count;
    result->backend_handoff_overrun_frames =
        snapshot->backend_handoff_overrun_frames;
    result->backend_handoff_underrun_frames =
        snapshot->backend_handoff_underrun_frames;
    result->backend_callback_count = snapshot->backend_callback_count;
    result->backend_accepted_frames = snapshot->backend_accepted_frames;
    result->backend_rejected_frames = snapshot->backend_rejected_frames;
    result->monitor_backend_handoff_write_count =
        snapshot->monitor_backend_handoff_write_count;
    result->monitor_backend_handoff_read_count =
        snapshot->monitor_backend_handoff_read_count;
    result->monitor_backend_handoff_overrun_frames =
        snapshot->monitor_backend_handoff_overrun_frames;
    result->monitor_backend_handoff_underrun_frames =
        snapshot->monitor_backend_handoff_underrun_frames;
    result->monitor_backend_callback_count =
        snapshot->monitor_backend_callback_count;
    result->monitor_backend_accepted_frames =
        snapshot->monitor_backend_accepted_frames;
    result->monitor_backend_rejected_frames =
        snapshot->monitor_backend_rejected_frames;
    result->writer_pid = snapshot->writer_pid;
    result->schema_version = snapshot->schema_version;
    result->backend_diagnostics_available =
        snapshot->backend_diagnostics_available;
    result->backend_dry_run = snapshot->backend_dry_run;
    result->backend_physical_proof = snapshot->backend_physical_proof;
    result->backend_stream_open = snapshot->backend_stream_open;
    result->backend_handoff_ready = snapshot->backend_handoff_ready;
    result->backend_callback_ready = snapshot->backend_callback_ready;
    result->backend_handoff_capacity_frames =
        snapshot->backend_handoff_capacity_frames;
    result->backend_handoff_available_frames =
        snapshot->backend_handoff_available_frames;
    result->backend_device_output_channels =
        snapshot->backend_device_output_channels;
    result->backend_device_output_buffer_count =
        snapshot->backend_device_output_buffer_count;
    result->backend_device_max_channels_per_buffer =
        snapshot->backend_device_max_channels_per_buffer;
    result->backend_configured_channel_start =
        snapshot->backend_configured_channel_start;
    result->backend_configured_channel_count =
        snapshot->backend_configured_channel_count;
    result->backend_device_sample_rate_match =
        snapshot->backend_device_sample_rate_match;
    result->backend_device_format_facts_ready =
        snapshot->backend_device_format_facts_ready;
    result->backend_device_nominal_sample_rate =
        snapshot->backend_device_nominal_sample_rate;
    result->monitor_backend_diagnostics_available =
        snapshot->monitor_backend_diagnostics_available;
    result->monitor_backend_physical_output_enabled =
        snapshot->monitor_backend_physical_output_enabled;
    result->monitor_backend_prepared = snapshot->monitor_backend_prepared;
    result->monitor_backend_stream_open =
        snapshot->monitor_backend_stream_open;
    result->monitor_backend_physical_proof =
        snapshot->monitor_backend_physical_proof;
    result->monitor_backend_handoff_ready =
        snapshot->monitor_backend_handoff_ready;
    result->monitor_backend_callback_ready =
        snapshot->monitor_backend_callback_ready;
    result->monitor_backend_handoff_capacity_frames =
        snapshot->monitor_backend_handoff_capacity_frames;
    result->monitor_backend_handoff_available_frames =
        snapshot->monitor_backend_handoff_available_frames;
    result->monitor_backend_device_output_channels =
        snapshot->monitor_backend_device_output_channels;
    result->monitor_backend_device_output_buffer_count =
        snapshot->monitor_backend_device_output_buffer_count;
    result->monitor_backend_device_max_channels_per_buffer =
        snapshot->monitor_backend_device_max_channels_per_buffer;
    result->monitor_backend_configured_channel_start =
        snapshot->monitor_backend_configured_channel_start;
    result->monitor_backend_configured_channel_count =
        snapshot->monitor_backend_configured_channel_count;
    result->monitor_backend_device_sample_rate_match =
        snapshot->monitor_backend_device_sample_rate_match;
    result->monitor_backend_device_format_facts_ready =
        snapshot->monitor_backend_device_format_facts_ready;
    result->monitor_backend_device_nominal_sample_rate =
        snapshot->monitor_backend_device_nominal_sample_rate;
    result->sample_rate = snapshot->sample_rate;
    result->input_channel_count = snapshot->input_channel_count;
    result->output_channel_count = snapshot->output_channel_count;
    result->production_channel_start = snapshot->production_channel_start;
    result->production_channel_count = snapshot->production_channel_count;
    result->monitor_channel_start = snapshot->monitor_channel_start;
    result->monitor_channel_count = snapshot->monitor_channel_count;

    bridge_copy_string(result->provider_id, sizeof(result->provider_id),
                       snapshot->provider_id);
    bridge_copy_string(result->renderer_id, sizeof(result->renderer_id),
                       snapshot->renderer_id);
    bridge_copy_string(result->backend_name, sizeof(result->backend_name),
                       snapshot->backend_name);
    bridge_copy_string(result->backend_selected_device_uid,
                       sizeof(result->backend_selected_device_uid),
                       snapshot->backend_selected_device_uid);
    bridge_copy_string(result->backend_name_snapshot,
                       sizeof(result->backend_name_snapshot),
                       snapshot->backend_name_snapshot);
    bridge_copy_string(result->backend_actual_device_name,
                       sizeof(result->backend_actual_device_name),
                       snapshot->backend_actual_device_name);
    bridge_copy_string(result->monitor_backend_selected_device_uid,
                       sizeof(result->monitor_backend_selected_device_uid),
                       snapshot->monitor_backend_selected_device_uid);
    bridge_copy_string(result->monitor_backend_name_snapshot,
                       sizeof(result->monitor_backend_name_snapshot),
                       snapshot->monitor_backend_name_snapshot);
    bridge_copy_string(result->monitor_backend_actual_device_name,
                       sizeof(result->monitor_backend_actual_device_name),
                       snapshot->monitor_backend_actual_device_name);
    bridge_copy_string(result->monitor_backend_state,
                       sizeof(result->monitor_backend_state),
                       snapshot->monitor_backend_state);
    bridge_copy_string(result->monitor_backend_message,
                       sizeof(result->monitor_backend_message),
                       snapshot->monitor_backend_message);
    bridge_copy_string(result->input_layout_name, sizeof(result->input_layout_name),
                       snapshot->input_layout_name);
    bridge_copy_string(result->error_message, sizeof(result->error_message),
                       snapshot->error_message);
    bridge_copy_string(result->read_error, sizeof(result->read_error),
                       raw->error);
    bridge_copy_string(result->production_route_state,
                       sizeof(result->production_route_state),
                       snapshot->production_route_state);
    bridge_copy_string(result->production_device_name,
                       sizeof(result->production_device_name),
                       snapshot->production_device_name);
    bridge_copy_string(result->monitor_route_state,
                       sizeof(result->monitor_route_state),
                       snapshot->monitor_route_state);
    bridge_copy_string(result->monitor_device_name,
                       sizeof(result->monitor_device_name),
                       snapshot->monitor_device_name);
    bridge_copy_string(result->monitor_downmix_policy,
                       sizeof(result->monitor_downmix_policy),
                       snapshot->monitor_downmix_policy);

    for (size_t i = 0; i < VLC2SS_BRIDGE_MAX_INPUT_CHANNELS; ++i)
        bridge_copy_level(&result->input_levels[i], &snapshot->input_levels[i]);
    for (size_t i = 0; i < VLC2SS_BRIDGE_OUTPUT_CHANNELS; ++i)
        bridge_copy_level(&result->output_levels[i], &snapshot->output_levels[i]);
    for (size_t i = 0; i < VLC2SS_BRIDGE_MONITOR_CHANNELS; ++i)
        bridge_copy_level(&result->monitor_levels[i],
                          &snapshot->monitor_levels[i]);

    return ret;
}

static int bridge_shm_name_for_provider_id(const char *provider_id,
                                           char *out,
                                           size_t out_size)
{
    if (provider_id == NULL || provider_id[0] == '\0' || out == NULL ||
        out_size == 0)
        return -1;

    const char prefix[] = "vlc2ss-";
    if (strncmp(provider_id, prefix, sizeof(prefix) - 1) != 0)
        return -1;

    int n = snprintf(out, out_size, "/%s", provider_id);
    if (n <= 0 || (size_t)n >= out_size)
        return -1;

    for (char *ch = out; *ch != '\0'; ++ch) {
        if (*ch == '-')
            *ch = '_';
    }
    return 0;
}

int vlc2ss_bridge_read_once(const char *provider,
                            uint64_t stale_after_ms,
                            vlc2ss_bridge_read_result_t *result)
{
    if (result == NULL)
        return -1;

    memset(result, 0, sizeof(*result));
    result->last_read_unix_ms = vlc2ss_telemetry_now_unix_ms();

    vlc2ss_telemetry_read_result_t raw;
    int ret = vlc2ss_telemetry_read_once(provider, stale_after_ms, &raw);
    return bridge_copy_read_result(&raw, ret, result);
}

int vlc2ss_bridge_read_provider_direct(const char *provider_id,
                                       uint64_t stale_after_ms,
                                       vlc2ss_bridge_read_result_t *result)
{
    if (result == NULL)
        return -1;

    memset(result, 0, sizeof(*result));
    result->last_read_unix_ms = vlc2ss_telemetry_now_unix_ms();
    if (stale_after_ms == 0)
        stale_after_ms = 2000;

    char shm_name[PATH_MAX + 16];
    if (bridge_shm_name_for_provider_id(provider_id, shm_name,
                                        sizeof(shm_name)) != 0) {
        result->status = VLC2SS_TELEMETRY_STATUS_NO_PROVIDER;
        bridge_copy_string(result->read_error, sizeof(result->read_error),
                           "provider id has no direct shared-memory name");
        return -1;
    }

    vlc2ss_telemetry_read_result_t raw = { 0 };
    int ret = read_shm_name(shm_name, stale_after_ms, &raw);
    return bridge_copy_read_result(&raw, ret, result);
}

int vlc2ss_bridge_registry_dir(char *out, size_t out_size)
{
    return vlc2ss_telemetry_registry_dir(out, out_size);
}

const char *vlc2ss_bridge_status_string(int status)
{
    return vlc2ss_telemetry_status_string(status);
}

uint64_t vlc2ss_bridge_now_unix_ms(void)
{
    return vlc2ss_telemetry_now_unix_ms();
}

size_t vlc2ss_bridge_c_level_size(void)
{
    return sizeof(vlc2ss_telemetry_level_t);
}

size_t vlc2ss_bridge_c_snapshot_size(void)
{
    return sizeof(vlc2ss_telemetry_snapshot_t);
}

size_t vlc2ss_bridge_c_shared_size(void)
{
    return sizeof(vlc2ss_telemetry_shared_t);
}
