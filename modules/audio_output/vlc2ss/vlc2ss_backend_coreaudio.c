#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vlc_common.h>

#include "vlc2ss_backend_internal.h"
#include "vlc2ss_coreaudio_probe.h"

typedef struct {
    vlc2ss_coreaudio_writer_runtime_t runtime;
    double latency_seconds;
    bool physical_start_enabled;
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
} vlc2ss_backend_coreaudio_dry_run_t;

typedef struct {
    double latency_seconds;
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
} vlc2ss_backend_coreaudio_guarded_t;

static int CoreAudioOpenFromProbe(const vlc2ss_backend_config_t *config,
                                  const vlc2ss_coreaudio_probe_result_t *probe,
                                  bool physical_start_enabled,
                                  vlc2ss_backend_t *backend);
static int CoreAudioGuardedOpen(
    const vlc2ss_backend_config_t *config,
    const vlc2ss_coreaudio_probe_result_t *probe,
    const char *state,
    const char *message,
    vlc2ss_backend_t *backend);

static void copy_text(char *out, size_t out_size, const char *text)
{
    if (out_size == 0)
        return;
    snprintf(out, out_size, "%s", text != NULL ? text : "");
}

static const char *safe_text(const char *text)
{
    return text != NULL && text[0] != '\0' ? text : "unavailable";
}

static unsigned atomic_load_unsigned(const unsigned *value)
{
    return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}

static uint64_t atomic_load_u64(const uint64_t *value)
{
    return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}

static void log_probe_result(const vlc2ss_backend_config_t *config,
                             const vlc2ss_coreaudio_probe_request_t *request,
                             const vlc2ss_coreaudio_probe_result_t *result)
{
    if (config->log_obj == NULL)
        return;

    VLC2SS_LOG_ERROR(config->log_obj,
                     "VLC2SS: CoreAudio backend fail-closed: coreaudio_backend=fail_closed physical_proof=0 probe_state=%s probe_message=%s selected_uid='%s' name_snapshot='%s' actual_name='%s' output_channels=%u output_buffers=%u max_channels_per_buffer=%u nominal_sample_rate=%.2f sample_rate_match=%d format_facts_ready=%d name_snapshot_match=%d profile_start=%u profile_count=%u required_output_channels=%u",
                     safe_text(result->state), safe_text(result->message),
                     safe_text(result->device_uid),
                     safe_text(result->device_name_snapshot),
                     safe_text(result->device_name),
                     result->output_channels, result->output_buffer_count,
                     result->max_channels_per_buffer, result->nominal_sample_rate,
                     result->sample_rate_match ? 1 : 0,
                     result->format_facts_ready ? 1 : 0,
                     result->name_snapshot_match ? 1 : 0,
                     request->channel_start, request->channel_count,
                     request->required_output_channels);
}

int vlc2ss_backend_coreaudio_plan_open(
    const vlc2ss_backend_config_t *config,
    const vlc2ss_coreaudio_probe_result_t *probe,
    vlc2ss_coreaudio_backend_plan_t *plan)
{
    if (config == NULL || probe == NULL || plan == NULL)
        return VLC_EGENERIC;

    memset(plan, 0, sizeof(*plan));
    plan->open_allowed = false;
    plan->fail_closed = true;
    plan->physical_proof = false;

    if (!probe->ready) {
        copy_text(plan->state, sizeof(plan->state), probe->state);
        copy_text(plan->message, sizeof(plan->message), probe->message);
        return VLC_SUCCESS;
    }

    copy_text(plan->state, sizeof(plan->state), "not_ready");
    if (!config->coreaudio_output_enabled) {
        copy_text(plan->message, sizeof(plan->message),
                  "coreaudio_output_disabled");
        return VLC_SUCCESS;
    }

    int ret = vlc2ss_coreaudio_writer_plan(config, probe,
                                           &plan->writer_plan);
    if (ret != VLC_SUCCESS)
        return ret;
    plan->writer_plan_ready = plan->writer_plan.ready;
    if (!plan->writer_plan.ready) {
        copy_text(plan->message, sizeof(plan->message),
                  plan->writer_plan.message);
        return VLC_SUCCESS;
    }

    ret = vlc2ss_coreaudio_writer_prepare_adapter(&plan->writer_plan,
                                                  &plan->writer_adapter);
    if (ret != VLC_SUCCESS)
        return ret;
    plan->writer_adapter_ready = plan->writer_adapter.ready;
    if (!plan->writer_adapter.ready) {
        copy_text(plan->message, sizeof(plan->message),
                  plan->writer_adapter.message);
        return VLC_SUCCESS;
    }

    ret = vlc2ss_coreaudio_writer_prepare_runtime(&plan->writer_adapter,
                                                  &plan->writer_runtime);
    if (ret != VLC_SUCCESS)
        return ret;
    plan->writer_runtime_ready = plan->writer_runtime.ready;
    if (!plan->writer_runtime.ready) {
        copy_text(plan->message, sizeof(plan->message),
                  plan->writer_runtime.message);
        return VLC_SUCCESS;
    }

    plan->open_allowed = true;
    plan->fail_closed = false;
    copy_text(plan->state, sizeof(plan->state), "ready");
    copy_text(plan->message, sizeof(plan->message),
              "coreaudio_stream_start_ready");
    return VLC_SUCCESS;
}

int vlc2ss_backend_coreaudio_open(const vlc2ss_backend_config_t *config,
                                  vlc2ss_backend_t *backend)
{
    (void) backend;

    if (config == NULL)
        return VLC_EGENERIC;

    if (!config->coreaudio_output_enabled)
        return CoreAudioGuardedOpen(config, NULL, "guarded",
                                    "coreaudio_output_disabled", backend);

    vlc2ss_coreaudio_probe_request_t request = {
        .route_name = "production",
        .device_uid = config->production_coreaudio_device_uid,
        .device_name_snapshot =
            config->production_coreaudio_device_name_snapshot,
        .channel_start = config->production_channel_start,
        .channel_count = config->production_channel_count,
        .required_output_channels = config->channels,
        .sample_rate = config->sample_rate,
    };
    vlc2ss_coreaudio_probe_result_t result;
    int ret = vlc2ss_coreaudio_probe_production_route(&request, &result);
    if (ret != VLC_SUCCESS) {
        if (config->log_obj != NULL)
            VLC2SS_LOG_ERROR(config->log_obj,
                             "VLC2SS: CoreAudio backend fail-closed: coreaudio_backend=fail_closed physical_proof=0 probe_failed=1");
        return CoreAudioGuardedOpen(config, NULL, "guarded",
                                    "coreaudio_probe_failed", backend);
    }

    vlc2ss_coreaudio_backend_plan_t plan;
    ret = vlc2ss_backend_coreaudio_plan_open(config, &result, &plan);
    if (ret != VLC_SUCCESS)
        return CoreAudioGuardedOpen(config, &result, "guarded",
                                    "coreaudio_plan_failed", backend);

    if (!result.ready) {
        log_probe_result(config, &request, &result);
        return CoreAudioGuardedOpen(config, &result, "guarded",
                                    result.message, backend);
    }

    if (!plan.open_allowed) {
        if (config->log_obj != NULL) {
            VLC2SS_LOG_ERROR(config->log_obj,
                             "VLC2SS: CoreAudio backend fail-closed: coreaudio_backend=fail_closed physical_proof=0 probe_state=%s probe_message=%s backend_state=%s backend_message=%s output_enabled=%d writer_plan_ready=%d writer_adapter_ready=%d writer_runtime_ready=%d writer_runtime_state=%s writer_runtime_message=%s writer_stream_open=%d writer_bytes_per_frame=%u writer_max_block_frames=%u writer_max_block_bytes=%u writer_format_id=0x%08x writer_format_flags=0x%08x writer_implemented=1 selected_uid='%s' name_snapshot='%s' actual_name='%s' output_channels=%u output_buffers=%u max_channels_per_buffer=%u nominal_sample_rate=%.2f sample_rate_match=%d format_facts_ready=%d name_snapshot_match=%d",
                             safe_text(result.state), safe_text(result.message),
                             safe_text(plan.state), safe_text(plan.message),
                             config->coreaudio_output_enabled ? 1 : 0,
                             plan.writer_plan_ready ? 1 : 0,
                             plan.writer_adapter_ready ? 1 : 0,
                             plan.writer_runtime_ready ? 1 : 0,
                             safe_text(plan.writer_runtime.state),
                             safe_text(plan.writer_runtime.message),
                             plan.writer_runtime.stream_open ? 1 : 0,
                             plan.writer_plan.bytes_per_frame,
                             plan.writer_plan.max_block_frames,
                             plan.writer_adapter.max_block_bytes,
                             (unsigned)plan.writer_adapter.format_id,
                             (unsigned)plan.writer_adapter.format_flags,
                             safe_text(result.device_uid),
                             safe_text(result.device_name_snapshot),
                             safe_text(result.device_name),
                             result.output_channels,
                             result.output_buffer_count,
                             result.max_channels_per_buffer,
                             result.nominal_sample_rate,
                             result.sample_rate_match ? 1 : 0,
                             result.format_facts_ready ? 1 : 0,
                             result.name_snapshot_match ? 1 : 0);
        }
        return CoreAudioGuardedOpen(config, &result, "guarded",
                                    plan.message, backend);
    }

    int open_ret = CoreAudioOpenFromProbe(config, &result, true, backend);
    if (open_ret == VLC_SUCCESS)
        return VLC_SUCCESS;

    if (config->log_obj != NULL) {
        VLC2SS_LOG_ERROR(config->log_obj,
                         "VLC2SS: CoreAudio backend fail-closed: coreaudio_backend=fail_closed physical_proof=0 probe_state=%s probe_message=%s backend_state=%s backend_message=%s output_enabled=%d writer_plan_ready=%d writer_adapter_ready=%d writer_runtime_ready=%d writer_runtime_state=%s writer_runtime_message=%s writer_stream_open=%d writer_bytes_per_frame=%u writer_max_block_frames=%u writer_max_block_bytes=%u writer_format_id=0x%08x writer_format_flags=0x%08x writer_implemented=1 selected_uid='%s' name_snapshot='%s' actual_name='%s' output_channels=%u output_buffers=%u max_channels_per_buffer=%u nominal_sample_rate=%.2f sample_rate_match=%d format_facts_ready=%d name_snapshot_match=%d",
                         safe_text(result.state), safe_text(result.message),
                         safe_text(plan.state), safe_text(plan.message),
                         config->coreaudio_output_enabled ? 1 : 0,
                         plan.writer_plan_ready ? 1 : 0,
                         plan.writer_adapter_ready ? 1 : 0,
                         plan.writer_runtime_ready ? 1 : 0,
                         safe_text(plan.writer_runtime.state),
                         safe_text(plan.writer_runtime.message),
                         plan.writer_runtime.stream_open ? 1 : 0,
                         plan.writer_plan.bytes_per_frame,
                         plan.writer_plan.max_block_frames,
                         plan.writer_adapter.max_block_bytes,
                         (unsigned)plan.writer_adapter.format_id,
                         (unsigned)plan.writer_adapter.format_flags,
                         safe_text(result.device_uid),
                         safe_text(result.device_name_snapshot),
                         safe_text(result.device_name),
                         result.output_channels,
                         result.output_buffer_count,
                         result.max_channels_per_buffer,
                         result.nominal_sample_rate,
                         result.sample_rate_match ? 1 : 0,
                         result.format_facts_ready ? 1 : 0,
                         result.name_snapshot_match ? 1 : 0);
    }

    return CoreAudioGuardedOpen(config, &result, "guarded",
                                "coreaudio_stream_start_failed", backend);
}

static int CoreAudioDryRunWrite(void *opaque, const float *samples,
                                unsigned frames, vlc_tick_t date)
{
    (void) date;
    vlc2ss_backend_coreaudio_dry_run_t *sys = opaque;
    return vlc2ss_coreaudio_writer_write_handoff(&sys->runtime, samples,
                                                 frames);
}

static int CoreAudioGuardedWrite(void *opaque, const float *samples,
                                 unsigned frames, vlc_tick_t date)
{
    (void) opaque;
    (void) samples;
    (void) frames;
    (void) date;
    return VLC_SUCCESS;
}

static int CoreAudioGuardedFlush(void *opaque)
{
    (void) opaque;
    return VLC_SUCCESS;
}

static int CoreAudioGuardedPause(void *opaque, bool paused, vlc_tick_t date)
{
    (void) opaque;
    (void) paused;
    (void) date;
    return VLC_SUCCESS;
}

static int CoreAudioGuardedDrain(void *opaque)
{
    (void) opaque;
    return VLC_SUCCESS;
}

static int CoreAudioGuardedLatency(void *opaque, double *out_seconds)
{
    vlc2ss_backend_coreaudio_guarded_t *sys = opaque;
    *out_seconds = sys->latency_seconds;
    return VLC_SUCCESS;
}

static uint64_t CoreAudioGuardedOverruns(void *opaque)
{
    (void) opaque;
    return 0;
}

static int CoreAudioGuardedDiagnostics(void *opaque,
                                       vlc2ss_backend_diagnostics_t *out)
{
    vlc2ss_backend_coreaudio_guarded_t *sys = opaque;
    memset(out, 0, sizeof(*out));
    out->available = true;
    out->dry_run = true;
    out->physical_proof = false;
    out->stream_open = false;
    out->handoff_ready = false;
    out->callback_ready = false;
    out->device_output_channels = sys->device_output_channels;
    out->device_output_buffer_count = sys->device_output_buffer_count;
    out->device_max_channels_per_buffer = sys->device_max_channels_per_buffer;
    out->configured_channel_start = sys->configured_channel_start;
    out->configured_channel_count = sys->configured_channel_count;
    out->device_nominal_sample_rate = sys->device_nominal_sample_rate;
    out->device_sample_rate_match = sys->device_sample_rate_match;
    out->device_format_facts_ready = sys->device_format_facts_ready;
    copy_text(out->selected_device_uid, sizeof(out->selected_device_uid),
              sys->selected_device_uid);
    copy_text(out->name_snapshot, sizeof(out->name_snapshot),
              sys->name_snapshot);
    copy_text(out->actual_device_name, sizeof(out->actual_device_name),
              sys->actual_device_name);
    copy_text(out->state, sizeof(out->state), sys->state);
    copy_text(out->message, sizeof(out->message), sys->message);
    return VLC_SUCCESS;
}

static void CoreAudioGuardedDestroy(void *opaque)
{
    free(opaque);
}

static int CoreAudioGuardedOpen(
    const vlc2ss_backend_config_t *config,
    const vlc2ss_coreaudio_probe_result_t *probe,
    const char *state,
    const char *message,
    vlc2ss_backend_t *backend)
{
    if (config == NULL || backend == NULL)
        return VLC_EGENERIC;
    vlc2ss_backend_coreaudio_guarded_t *sys = calloc(1, sizeof(*sys));
    if (sys == NULL)
        return VLC_ENOMEM;

    sys->latency_seconds = config->configured_latency_seconds;
    sys->configured_channel_start = config->production_channel_start;
    sys->configured_channel_count = config->production_channel_count;
    copy_text(sys->selected_device_uid, sizeof(sys->selected_device_uid),
              config->production_coreaudio_device_uid);
    copy_text(sys->name_snapshot, sizeof(sys->name_snapshot),
              config->production_coreaudio_device_name_snapshot);
    copy_text(sys->state, sizeof(sys->state), state);
    copy_text(sys->message, sizeof(sys->message), message);
    if (probe != NULL) {
        sys->device_output_channels = probe->output_channels;
        sys->device_output_buffer_count = probe->output_buffer_count;
        sys->device_max_channels_per_buffer = probe->max_channels_per_buffer;
        sys->device_nominal_sample_rate = probe->nominal_sample_rate;
        sys->device_sample_rate_match = probe->sample_rate_match;
        sys->device_format_facts_ready = probe->format_facts_ready;
        copy_text(sys->selected_device_uid, sizeof(sys->selected_device_uid),
                  probe->device_uid);
        copy_text(sys->name_snapshot, sizeof(sys->name_snapshot),
                  probe->device_name_snapshot);
        copy_text(sys->actual_device_name, sizeof(sys->actual_device_name),
                  probe->device_name);
    }

    backend->sys = sys;
    backend->ops.write = CoreAudioGuardedWrite;
    backend->ops.flush = CoreAudioGuardedFlush;
    backend->ops.pause = CoreAudioGuardedPause;
    backend->ops.drain = CoreAudioGuardedDrain;
    backend->ops.latency = CoreAudioGuardedLatency;
    backend->ops.overruns = CoreAudioGuardedOverruns;
    backend->ops.diagnostics = CoreAudioGuardedDiagnostics;
    backend->ops.destroy = CoreAudioGuardedDestroy;
    return VLC_SUCCESS;
}

static int CoreAudioDryRunDrainRuntime(
    vlc2ss_backend_coreaudio_dry_run_t *sys)
{
    while (sys->runtime.handoff_available_frames > 0) {
        unsigned frames = sys->runtime.handoff_available_frames;
        if (frames > sys->runtime.max_block_frames)
            frames = sys->runtime.max_block_frames;

        vlc2ss_coreaudio_writer_callback_result_t callback;
        int ret = vlc2ss_coreaudio_writer_dry_run_handoff_callback(
            &sys->runtime, frames, &callback);
        if (ret != VLC_SUCCESS || !callback.accepted)
            return VLC_EGENERIC;
    }
    return VLC_SUCCESS;
}

static int CoreAudioDryRunFlush(void *opaque)
{
    vlc2ss_backend_coreaudio_dry_run_t *sys = opaque;
    if (sys->physical_start_enabled) {
        vlc2ss_coreaudio_writer_discard_handoff(&sys->runtime);
        return VLC_SUCCESS;
    }
    return CoreAudioDryRunDrainRuntime(sys);
}

static int CoreAudioDryRunPause(void *opaque, bool paused, vlc_tick_t date)
{
    (void) opaque;
    (void) paused;
    (void) date;
    return VLC_SUCCESS;
}

static int CoreAudioDryRunDrain(void *opaque)
{
    vlc2ss_backend_coreaudio_dry_run_t *sys = opaque;
    if (sys->physical_start_enabled) {
        vlc2ss_coreaudio_writer_discard_handoff(&sys->runtime);
        return VLC_SUCCESS;
    }
    return CoreAudioDryRunDrainRuntime(sys);
}

static int CoreAudioDryRunLatency(void *opaque, double *out_seconds)
{
    vlc2ss_backend_coreaudio_dry_run_t *sys = opaque;
    *out_seconds = sys->latency_seconds;
    return VLC_SUCCESS;
}

static uint64_t CoreAudioDryRunOverruns(void *opaque)
{
    vlc2ss_backend_coreaudio_dry_run_t *sys = opaque;
    return sys->runtime.handoff_overrun_frames;
}

static int CoreAudioDryRunDiagnostics(void *opaque,
                                      vlc2ss_backend_diagnostics_t *out)
{
    vlc2ss_backend_coreaudio_dry_run_t *sys = opaque;
    const vlc2ss_coreaudio_writer_runtime_t *runtime = &sys->runtime;

    memset(out, 0, sizeof(*out));
    out->available = true;
    out->dry_run = runtime->dry_run_only;
    out->physical_proof = runtime->physical_proof;
    out->stream_open = runtime->stream_open;
    out->handoff_ready = runtime->handoff_ready;
    out->callback_ready = runtime->callback_ready;
    out->handoff_capacity_frames =
        atomic_load_unsigned(&runtime->handoff_capacity_frames);
    out->handoff_available_frames =
        atomic_load_unsigned(&runtime->handoff_available_frames);
    out->handoff_write_count =
        atomic_load_u64(&runtime->handoff_write_count);
    out->handoff_read_count =
        atomic_load_u64(&runtime->handoff_read_count);
    out->handoff_overrun_frames =
        atomic_load_u64(&runtime->handoff_overrun_frames);
    out->handoff_underrun_frames =
        atomic_load_u64(&runtime->handoff_underrun_frames);
    out->callback_count = atomic_load_u64(&runtime->callback_count);
    out->accepted_frames = atomic_load_u64(&runtime->accepted_frames);
    out->rejected_frames = atomic_load_u64(&runtime->rejected_frames);
    out->device_output_channels = sys->device_output_channels;
    out->device_output_buffer_count = sys->device_output_buffer_count;
    out->device_max_channels_per_buffer =
        sys->device_max_channels_per_buffer;
    out->configured_channel_start = sys->configured_channel_start;
    out->configured_channel_count = sys->configured_channel_count;
    out->device_nominal_sample_rate = sys->device_nominal_sample_rate;
    out->device_sample_rate_match = sys->device_sample_rate_match;
    out->device_format_facts_ready = sys->device_format_facts_ready;
    copy_text(out->selected_device_uid, sizeof(out->selected_device_uid),
              sys->selected_device_uid);
    copy_text(out->name_snapshot, sizeof(out->name_snapshot),
              sys->name_snapshot);
    copy_text(out->actual_device_name, sizeof(out->actual_device_name),
              sys->actual_device_name);
    copy_text(out->state, sizeof(out->state), runtime->state);
    copy_text(out->message, sizeof(out->message), runtime->message);
    return VLC_SUCCESS;
}

static void CoreAudioDryRunDestroy(void *opaque)
{
    vlc2ss_backend_coreaudio_dry_run_t *sys = opaque;
    vlc2ss_coreaudio_writer_clean_runtime(&sys->runtime);
    free(sys);
}

static int CoreAudioOpenFromProbe(
    const vlc2ss_backend_config_t *config,
    const vlc2ss_coreaudio_probe_result_t *probe,
    bool physical_start_enabled,
    vlc2ss_backend_t *backend)
{
    if (config == NULL || probe == NULL || backend == NULL)
        return VLC_EGENERIC;

    vlc2ss_coreaudio_backend_plan_t plan;
    int ret = vlc2ss_backend_coreaudio_plan_open(config, probe, &plan);
    if (ret != VLC_SUCCESS || !probe->ready || !plan.writer_plan_ready ||
        !plan.writer_adapter_ready || !plan.writer_runtime_ready)
        return VLC_EGENERIC;

    vlc2ss_backend_coreaudio_dry_run_t *sys = calloc(1, sizeof(*sys));
    if (sys == NULL)
        return VLC_ENOMEM;

    sys->runtime = plan.writer_runtime;
    ret = vlc2ss_coreaudio_writer_prepare_handoff(&sys->runtime, 0);
    if (ret != VLC_SUCCESS || !sys->runtime.handoff_ready) {
        vlc2ss_coreaudio_writer_clean_runtime(&sys->runtime);
        free(sys);
        return ret == VLC_SUCCESS ? VLC_EGENERIC : ret;
    }

    ret = vlc2ss_coreaudio_writer_guarded_start(&sys->runtime,
                                                physical_start_enabled);
    if (ret != VLC_SUCCESS ||
        (physical_start_enabled && !sys->runtime.stream_open)) {
        vlc2ss_coreaudio_writer_clean_runtime(&sys->runtime);
        free(sys);
        return ret == VLC_SUCCESS ? VLC_EGENERIC : ret;
    }

    sys->latency_seconds = config->configured_latency_seconds;
    sys->physical_start_enabled = physical_start_enabled;
    sys->device_output_channels = probe->output_channels;
    sys->device_output_buffer_count = probe->output_buffer_count;
    sys->device_max_channels_per_buffer = probe->max_channels_per_buffer;
    sys->configured_channel_start = config->production_channel_start;
    sys->configured_channel_count = config->production_channel_count;
    sys->device_nominal_sample_rate = probe->nominal_sample_rate;
    sys->device_sample_rate_match = probe->sample_rate_match;
    sys->device_format_facts_ready = probe->format_facts_ready;
    copy_text(sys->selected_device_uid, sizeof(sys->selected_device_uid),
              config->production_coreaudio_device_uid);
    copy_text(sys->name_snapshot, sizeof(sys->name_snapshot),
              config->production_coreaudio_device_name_snapshot);
    copy_text(sys->actual_device_name, sizeof(sys->actual_device_name),
              probe->device_name);
    backend->sys = sys;
    backend->ops.write = CoreAudioDryRunWrite;
    backend->ops.flush = CoreAudioDryRunFlush;
    backend->ops.pause = CoreAudioDryRunPause;
    backend->ops.drain = CoreAudioDryRunDrain;
    backend->ops.latency = CoreAudioDryRunLatency;
    backend->ops.overruns = CoreAudioDryRunOverruns;
    backend->ops.diagnostics = CoreAudioDryRunDiagnostics;
    backend->ops.destroy = CoreAudioDryRunDestroy;
    return VLC_SUCCESS;
}

int vlc2ss_backend_coreaudio_create_dry_run(
    const vlc2ss_backend_config_t *config,
    const vlc2ss_coreaudio_probe_result_t *probe,
    vlc2ss_backend_t **out_backend)
{
    if (out_backend == NULL)
        return VLC_EGENERIC;
    *out_backend = NULL;

    vlc2ss_backend_t *backend = calloc(1, sizeof(*backend));
    if (backend == NULL)
        return VLC_ENOMEM;

    int ret = CoreAudioOpenFromProbe(config, probe, false, backend);
    if (ret != VLC_SUCCESS) {
        free(backend);
        return ret;
    }

    *out_backend = backend;
    return VLC_SUCCESS;
}
