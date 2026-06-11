/*****************************************************************************
 * vlc2ss.c : VLC2SS audio output plugin
 *****************************************************************************
 * Copyright (C) 2026 VLC authors and VideoLAN
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 *****************************************************************************/

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <string.h>
#include <vlc_common.h>
#include <vlc_plugin.h>
#include <vlc_aout.h>
#include <vlc_block.h>

#include "vlc2ss/vlc2ss_backend.h"
#include "vlc2ss/vlc2ss_kernel_package.h"
#include "vlc2ss/vlc2ss_channelmap.h"
#include "vlc2ss/vlc2ss_config.h"
#include "vlc2ss/vlc2ss_control_server.h"
#include "vlc2ss/vlc2ss_coreaudio_probe.h"
#include "vlc2ss/vlc2ss_log.h"
#include "vlc2ss/vlc2ss_level_telemetry.h"
#include "vlc2ss/vlc2ss_meter_source.h"
#include "vlc2ss/vlc2ss_monitor_backend.h"
#include "vlc2ss/vlc2ss_monitor_downmix.h"
#include "vlc2ss/vlc2ss_pcm.h"
#include "vlc2ss/vlc2ss_renderer.h"
#include "vlc2ss/vlc2ss_renderer_loader.h"
#include "vlc2ss/vlc2ss_route_test.h"
#include "vlc2ss/vlc2ss_telemetry_publisher.h"
#include "vlc2ss/vlc2ss_telemetry_schema.h"
#include "vlc2ss/vlc2ss_timing.h"
#include "vlc2ss/vlc2ss_vlc_compat.h"

static int Open(vlc_object_t *);
static void Close(vlc_object_t *);

#define RENDERER_TEXT N_("VLC2SS renderer")
#define RENDERER_LONGTEXT N_("Renderer ID to use, or auto for conservative layout-based selection.")
#define RENDERER_ROOT_TEXT N_("VLC2SS renderer pack root")
#define TARGET_TEXT N_("VLC2SS physical target topology")
#define KERNEL_TEXT N_("VLC2SS kernel package")
#define OUTPUT_TEXT N_("VLC2SS output backend")
#define OUTPUT_FILE_TEXT N_("VLC2SS file backend output path")
#define ACTIVE_PROFILE_TEXT N_("VLC2SS active profile path")
#define LATENCY_TEXT N_("VLC2SS latency in milliseconds")
#define ENABLE_COREAUDIO_OUTPUT_TEXT N_("Enable VLC2SS CoreAudio output")
#define ENABLE_PHYSICAL_MONITOR_TEXT N_("Enable VLC2SS physical monitor output")
#define DEBUG_TEXT N_("VLC2SS debug logging")
#define DUMP_INPUT_TEXT N_("Dump VLC2SS input PCM")
#define DUMP_RENDERED_TEXT N_("Dump VLC2SS rendered PCM")
#define MAX_BLOCK_TEXT N_("VLC2SS maximum block frames")
#define STEREO_ANGLE_TEXT N_("VLC2SS stereo angle")

vlc_module_begin()
    set_shortname(N_("VLC2SS"))
    set_description(N_("VLC2SS audio output"))
    set_capability("audio output", 0)
    set_subcategory(SUBCAT_AUDIO_AOUT)
    set_callbacks(Open, Close)
    add_shortcut("vlc2ss")

    VLC2SS_ADD_STRING("vlc2ss-renderer", "auto", RENDERER_TEXT,
                      RENDERER_LONGTEXT, false)
    VLC2SS_ADD_STRING("vlc2ss-renderer-root", "", RENDERER_ROOT_TEXT, NULL,
                      false)
    VLC2SS_ADD_STRING("vlc2ss-target", "", TARGET_TEXT, NULL, false)
    VLC2SS_ADD_STRING("vlc2ss-kernel", "", KERNEL_TEXT, NULL, false)
    VLC2SS_ADD_STRING("vlc2ss-output", "null", OUTPUT_TEXT, NULL, false)
    VLC2SS_ADD_STRING("vlc2ss-output-file", "vlc2ss-rendered-f32-31ch.raw",
                      OUTPUT_FILE_TEXT, NULL, false)
    VLC2SS_ADD_STRING("vlc2ss-active-profile", "", ACTIVE_PROFILE_TEXT, NULL,
                      false)
    VLC2SS_ADD_STRING("vlc2ss-latency-ms", "auto", LATENCY_TEXT, NULL, false)
    VLC2SS_ADD_BOOL("vlc2ss-enable-coreaudio-output", false,
                    ENABLE_COREAUDIO_OUTPUT_TEXT, NULL, false)
    VLC2SS_ADD_BOOL("vlc2ss-enable-physical-monitor-output", false,
                    ENABLE_PHYSICAL_MONITOR_TEXT, NULL, false)
    VLC2SS_ADD_BOOL("vlc2ss-debug", false, DEBUG_TEXT, NULL, false)
    VLC2SS_ADD_BOOL("vlc2ss-dump-input-pcm", false, DUMP_INPUT_TEXT, NULL,
                    false)
    VLC2SS_ADD_BOOL("vlc2ss-dump-rendered-pcm", false, DUMP_RENDERED_TEXT, NULL,
                    false)
    VLC2SS_ADD_INTEGER("vlc2ss-max-block-frames", 8192, MAX_BLOCK_TEXT, NULL,
                       false)
        change_integer_range(64, 65536)
    VLC2SS_ADD_INTEGER("vlc2ss-stereo-angle-degrees", 90, STEREO_ANGLE_TEXT,
                       NULL, false)
        change_integer_range(0, 180)
vlc_module_end()

typedef struct aout_sys_t aout_sys_t;

struct aout_sys_t {
    vlc2ss_config_t config;
    vlc2ss_renderer_t *renderer;
    vlc2ss_kernel_package_t *kernel;
    vlc2ss_backend_t *backend;
    vlc2ss_telemetry_publisher_t *telemetry;
    vlc2ss_control_server_t *control;

    audio_sample_format_t input_fmt;
    unsigned input_channels;
    unsigned sample_rate;
    unsigned bytes_per_sample;
    unsigned input_frame_bytes;
    unsigned output_channels;
    unsigned max_block_frames;

    float *input_f32;
    float *mapped_f32;
    float *output_f32_30_1;
    float *monitor_f32_stereo;

    vlc2ss_channelmap_t channelmap;
    vlc2ss_timing_t timing;
    vlc2ss_meter_source_t meter_source;
    vlc2ss_monitor_backend_t monitor_backend;

    vlc_mutex_t lock;
    bool started;
    bool paused;
    bool draining;
    bool debug;
    bool renderer_is_equal_mono_31;
};

static bool DebugEnabled(const aout_sys_t *sys)
{
    return sys != NULL && (sys->debug || sys->config.debug);
}

static void DebugLifecycleState(audio_output_t *aout, const aout_sys_t *sys,
                                const char *event)
{
    if (!DebugEnabled(sys))
        return;
    msg_Info(aout, "VLC2SS lifecycle: %s started=%d paused=%d draining=%d "
             "renderer=%d kernel=%d backend=%d telemetry=%d monitor_prepared=%d",
             event,
             sys->started ? 1 : 0,
             sys->paused ? 1 : 0,
             sys->draining ? 1 : 0,
             sys->renderer != NULL ? 1 : 0,
             sys->kernel != NULL ? 1 : 0,
             sys->backend != NULL ? 1 : 0,
             sys->telemetry != NULL ? 1 : 0,
             sys->monitor_backend.prepared ? 1 : 0);
}

static char *JoinPath(const char *a, const char *b)
{
    int len = snprintf(NULL, 0, "%s/%s", a, b);
    if (len < 0)
        return NULL;
    char *out = malloc((size_t)len + 1);
    if (out == NULL)
        return NULL;
    snprintf(out, (size_t)len + 1, "%s/%s", a, b);
    return out;
}

static void DestroyStream(audio_output_t *aout, aout_sys_t *sys)
{
    DebugLifecycleState(aout, sys, "DestroyStream enter");
    vlc2ss_control_server_stop(sys->control);
    sys->control = NULL;
    if (sys->backend != NULL) {
        vlc2ss_backend_flush(sys->backend);
        vlc2ss_backend_destroy(sys->backend);
        sys->backend = NULL;
    }
    vlc2ss_telemetry_publisher_stop(sys->telemetry);
    sys->telemetry = NULL;
    vlc2ss_monitor_backend_clean(&sys->monitor_backend);
    vlc2ss_renderer_destroy(sys->renderer);
    sys->renderer = NULL;
    vlc2ss_kernel_package_destroy(sys->kernel);
    sys->kernel = NULL;
    free(sys->input_f32);
    free(sys->mapped_f32);
    free(sys->output_f32_30_1);
    free(sys->monitor_f32_stereo);
    sys->input_f32 = NULL;
    sys->mapped_f32 = NULL;
    sys->output_f32_30_1 = NULL;
    sys->monitor_f32_stereo = NULL;
    sys->started = false;
    sys->paused = false;
    sys->draining = false;
    vlc2ss_meter_source_reset(&sys->meter_source);
    DebugLifecycleState(aout, sys, "DestroyStream exit");
}

static char *ResolveRenderer(audio_output_t *aout, audio_sample_format_t *fmt,
                             unsigned input_channels)
{
    aout_sys_t *sys = aout->sys;
    if (strcmp(sys->config.renderer_id, "auto") != 0)
        return strdup(sys->config.renderer_id);

    char renderer[64];
    char why[256];
    if (vlc2ss_channelmap_select_renderer(fmt, input_channels, renderer,
                                          sizeof(renderer), why,
                                          sizeof(why)) == NULL) {
        msg_Err(aout, "VLC2SS: %s", why);
        return NULL;
    }
    return strdup(renderer);
}

static const char *RendererModeFromConfig(const char *renderer_id)
{
    return renderer_id != NULL && !strcmp(renderer_id, "equal_mono_31")
        ? "equal_mono_31" : "auto";
}

static void SetMonitorPreviewState(vlc2ss_monitor_backend_t *monitor,
                                   bool monitor_enabled)
{
    if (monitor == NULL)
        return;

    memset(monitor, 0, sizeof(*monitor));
    atomic_init(&monitor->handoff_read_frame, 0);
    atomic_init(&monitor->handoff_write_frame, 0);
    atomic_init(&monitor->handoff_write_count, 0);
    atomic_init(&monitor->handoff_read_count, 0);
    atomic_init(&monitor->handoff_overrun_frames, 0);
    atomic_init(&monitor->handoff_underrun_frames, 0);
    atomic_init(&monitor->callback_count, 0);
    atomic_init(&monitor->accepted_frames, 0);
    atomic_init(&monitor->rejected_frames, 0);
    snprintf(monitor->route_state, sizeof(monitor->route_state), "%s",
             monitor_enabled ? "preview-only" : "disabled");
    snprintf(monitor->message, sizeof(monitor->message), "%s",
             monitor_enabled ? "monitor_physical_output_disabled"
                             : "monitor_disabled");
}

static void GetMonitorDiagnostics(aout_sys_t *sys,
                                  vlc2ss_monitor_backend_diagnostics_t *out)
{
    if (out == NULL)
        return;

    if (sys == NULL || sys->monitor_backend.physical_output_enabled) {
        vlc2ss_monitor_backend_get_diagnostics(
            sys != NULL ? &sys->monitor_backend : NULL, out);
        return;
    }

    memset(out, 0, sizeof(*out));
    out->available = true;
    out->physical_output_enabled = false;
    out->configured_channel_start = sys->config.monitor_output_channel_start;
    out->configured_channel_count = sys->config.monitor_output_channel_count;
    snprintf(out->route_state, sizeof(out->route_state), "%s",
             sys->monitor_backend.route_state[0] != '\0'
                 ? sys->monitor_backend.route_state
                 : (sys->config.monitor_enabled ? "preview-only" : "disabled"));
    snprintf(out->message, sizeof(out->message), "%s",
             sys->monitor_backend.message[0] != '\0'
                 ? sys->monitor_backend.message
                 : (sys->config.monitor_enabled
                        ? "monitor_physical_output_disabled"
                        : "monitor_disabled"));
}

static int ControlSetRendererMode(void *opaque, const char *mode,
                                  bool *restart_required)
{
    audio_output_t *aout = opaque;
    aout_sys_t *sys = aout->sys;
    if (mode == NULL ||
        (strcmp(mode, "auto") != 0 && strcmp(mode, "equal_mono_31") != 0))
        return VLC_EGENERIC;

    char *next = strdup(mode);
    if (next == NULL)
        return VLC_ENOMEM;

    vlc_mutex_lock(&sys->lock);
    bool changed = sys->config.renderer_id == NULL ||
                   strcmp(sys->config.renderer_id, next) != 0;
    free(sys->config.renderer_id);
    sys->config.renderer_id = next;
    if (restart_required != NULL)
        *restart_required = sys->started && changed;
    vlc_mutex_unlock(&sys->lock);
    return VLC_SUCCESS;
}

static void ControlRestartOutput(void *opaque)
{
    audio_output_t *aout = opaque;
    /* Deprecated VLC 4 development-harness compatibility only. */
#if LIBVLC_VERSION_MAJOR >= 4
    aout_RestartRequest(aout, true);
#else
    aout_RestartRequest(aout, AOUT_RESTART_OUTPUT);
#endif
}

static int ControlReloadActiveProfile(void *opaque,
                                      char *requested_renderer_mode,
                                      size_t requested_renderer_mode_size,
                                      bool *restart_required)
{
    audio_output_t *aout = opaque;
    aout_sys_t *sys = aout->sys;
    bool changed = false;

    vlc_mutex_lock(&sys->lock);
    int ret = vlc2ss_config_reload_active_profile(VLC_OBJECT(aout),
                                                  &sys->config, &changed);
    if (ret == VLC_SUCCESS && requested_renderer_mode != NULL &&
        requested_renderer_mode_size > 0) {
        snprintf(requested_renderer_mode, requested_renderer_mode_size, "%s",
                 RendererModeFromConfig(sys->config.renderer_id));
    }
    if (restart_required != NULL)
        *restart_required = ret == VLC_SUCCESS && sys->started && changed;
    vlc_mutex_unlock(&sys->lock);

    return ret;
}

static int ControlRouteTest(void *opaque, const char *target,
                            bool operator_approved,
                            vlc2ss_route_test_result_t *result)
{
    audio_output_t *aout = opaque;
    aout_sys_t *sys = aout->sys;

    vlc_mutex_lock(&sys->lock);
    vlc2ss_route_test_config_t cfg = {
        .backend_name = sys->config.output_name,
        .output_channels = sys->output_channels,
        .production_channel_start =
            sys->config.production_output_channel_start,
        .production_channel_count =
            sys->config.production_output_channel_count,
        .monitor_enabled = sys->config.monitor_enabled,
        .monitor_physical_output_enabled =
            sys->monitor_backend.physical_output_enabled,
        .monitor_stream_open = sys->monitor_backend.stream_open,
        .monitor_operator_approved = operator_approved,
        .monitor_channel_start = sys->config.monitor_output_channel_start,
        .monitor_channel_count = sys->config.monitor_output_channel_count,
    };
    int ret = vlc2ss_route_test_validate(&cfg, target, result);
    if (ret == VLC_SUCCESS && !strcmp(target, "monitor_lr") &&
        operator_approved && !strcmp(result->state, "ready_to_play")) {
        ret = vlc2ss_monitor_backend_play_route_test(&sys->monitor_backend,
                                                     sys->sample_rate,
                                                     result);
        if (sys->telemetry != NULL) {
            vlc2ss_monitor_backend_diagnostics_t monitor_diagnostics;
            vlc2ss_monitor_backend_get_diagnostics(&sys->monitor_backend,
                                                   &monitor_diagnostics);
            vlc2ss_telemetry_publisher_set_monitor_backend_diagnostics(
                sys->telemetry, &monitor_diagnostics);
        }
    }
    vlc_mutex_unlock(&sys->lock);

    return ret;
}

static int ControlProbeProductionRoute(
    void *opaque, vlc2ss_coreaudio_probe_result_t *result)
{
    audio_output_t *aout = opaque;
    aout_sys_t *sys = aout->sys;

    vlc_mutex_lock(&sys->lock);
    vlc2ss_coreaudio_probe_request_t request = {
        .route_name = "production",
        .device_uid = sys->config.production_coreaudio_device_uid,
        .device_name_snapshot =
            sys->config.production_coreaudio_device_name_snapshot,
        .channel_start = sys->config.production_output_channel_start,
        .channel_count = sys->config.production_output_channel_count,
        .required_output_channels = VLC2SS_OUTPUT_CHANNELS,
        .sample_rate = sys->sample_rate,
    };
    int ret = vlc2ss_coreaudio_probe_production_route(&request, result);
    vlc_mutex_unlock(&sys->lock);

    return ret;
}

static int ControlProbeMonitorRoute(
    void *opaque, vlc2ss_coreaudio_probe_result_t *result)
{
    audio_output_t *aout = opaque;
    aout_sys_t *sys = aout->sys;

    vlc_mutex_lock(&sys->lock);
    vlc2ss_coreaudio_probe_request_t request = {
        .route_name = "monitor",
        .device_uid = sys->config.monitor_coreaudio_device_uid,
        .device_name_snapshot =
            sys->config.monitor_coreaudio_device_name_snapshot,
        .channel_start = sys->config.monitor_output_channel_start,
        .channel_count = sys->config.monitor_output_channel_count,
        .required_output_channels = VLC2SS_MONITOR_CHANNELS,
        .sample_rate = sys->sample_rate,
    };
    int ret = vlc2ss_coreaudio_probe_route(&request, result);
    vlc_mutex_unlock(&sys->lock);

    return ret;
}

static int ControlBackendDiagnostics(
    void *opaque, vlc2ss_backend_diagnostics_t *diagnostics)
{
    audio_output_t *aout = opaque;
    aout_sys_t *sys = aout->sys;

    vlc_mutex_lock(&sys->lock);
    int ret = vlc2ss_backend_get_diagnostics(sys->backend, diagnostics);
    vlc_mutex_unlock(&sys->lock);

    return ret;
}

static int ValidateRendererSelection(audio_output_t *aout, const char *renderer_id,
                                     unsigned input_channels)
{
    aout_sys_t *sys = aout->sys;
    char *target = NULL;
    if (sys->config.target_path != NULL && sys->config.target_path[0] != '\0')
        target = strdup(sys->config.target_path);
    else
        target = JoinPath(sys->config.renderer_root, "sphere-fey-30.1.json");
    if (target == NULL)
        return VLC_ENOMEM;

    vlc2ss_renderer_load_config_t load_cfg = {
        .renderer_root = sys->config.renderer_root,
        .target_path = target,
        .renderer_id = (char *)renderer_id,
        .stereo_angle_degrees = sys->config.stereo_angle_degrees,
        .debug = sys->debug,
    };
    vlc2ss_target_topology_t *target_topology = NULL;
    int ret = vlc2ss_renderer_load_target(target, &target_topology);
    if (ret != VLC_SUCCESS) {
        msg_Err(aout, "VLC2SS: missing or invalid target topology: %s", target);
        free(target);
        return ret;
    }
    vlc2ss_target_topology_destroy(target_topology);

    vlc2ss_renderer_spec_t *spec = NULL;
    ret = vlc2ss_renderer_load_spec(&load_cfg, &spec);
    if (ret != VLC_SUCCESS) {
        msg_Err(aout, "VLC2SS: missing or invalid renderer JSON for %s under %s",
                renderer_id, sys->config.renderer_root);
        free(target);
        return ret;
    }
    if (spec->channel_count != input_channels) {
        msg_Err(aout, "VLC2SS: renderer %s expects %u input channels, but VLC decoded %u channels. Use a matching renderer or --vlc2ss-renderer=auto.",
                renderer_id, spec->channel_count, input_channels);
        vlc2ss_renderer_spec_destroy(spec);
        free(target);
        return VLC_EGENERIC;
    }

    ret = vlc2ss_channelmap_Init(&sys->channelmap, &sys->input_fmt, spec);
    if (ret != VLC_SUCCESS)
        msg_Err(aout, "VLC2SS: renderer %s channel roles do not match VLC decoded layout mask 0x%x",
                renderer_id, sys->input_fmt.i_physical_channels);
    vlc2ss_renderer_spec_destroy(spec);
    free(target);
    return ret;
}

static int Start(audio_output_t *aout, audio_sample_format_t *restrict fmt)
{
    aout_sys_t *sys = aout->sys;

    if (sys->config.debug)
        msg_Info(aout, "VLC2SS: Start entering format=0x%x rate=%u channels=%u mask=0x%x channel_type=%d",
                 fmt->i_format, fmt->i_rate, aout_FormatNbChannels(fmt),
                 fmt->i_physical_channels, fmt->channel_type);

    if (aout_FormatNbChannels(fmt) == 0) {
        msg_Err(aout, "VLC2SS: decoded stream has no VLC channel layout");
        return VLC_EGENERIC;
    }
    if (AOUT_FMT_SPDIF(fmt) || AOUT_FMT_HDMI(fmt) || !AOUT_FMT_LINEAR(fmt)) {
        msg_Err(aout, "VLC2SS: compressed pass-through is not supported; decoded PCM is required");
        return VLC_EGENERIC;
    }
    if (fmt->i_rate == 0) {
        msg_Err(aout, "VLC2SS: invalid sample rate 0");
        return VLC_EGENERIC;
    }

    char telemetry_input_layout[VLC2SS_TELEMETRY_INPUT_LAYOUT_NAME_MAX] = "";
    const bool input_was_ambisonics =
        fmt->channel_type == AUDIO_CHANNEL_TYPE_AMBISONICS;
    if (input_was_ambisonics) {
        msg_Info(aout, "VLC2SS: Ambisonics input detected; requesting VLC spatialaudio conversion to 7.1 bitmap");
        snprintf(telemetry_input_layout, sizeof(telemetry_input_layout),
                 "Ambisonics->3F2M2R/LFE");
        fmt->i_physical_channels = AOUT_CHANS_7_1;
        fmt->channel_type = AUDIO_CHANNEL_TYPE_BITMAP;
    } else if (fmt->channel_type != AUDIO_CHANNEL_TYPE_BITMAP) {
        msg_Err(aout, "VLC2SS: unsupported VLC channel type %d; decoded bitmap PCM is required",
                fmt->channel_type);
        return VLC_EGENERIC;
    } else {
        snprintf(telemetry_input_layout, sizeof(telemetry_input_layout), "%s",
                 aout_FormatPrintChannels(fmt));
    }

    fmt->i_format = VLC_CODEC_FL32;
    aout_FormatPrepare(fmt);
    if (sys->config.debug)
        msg_Info(aout, "VLC2SS: Start normalized format=%s rate=%u channels=%u layout=%s",
                 "f32l", fmt->i_rate, aout_FormatNbChannels(fmt),
                 aout_FormatPrintChannels(fmt));

    sys->input_fmt = *fmt;
    sys->input_channels = aout_FormatNbChannels(fmt);
    sys->sample_rate = fmt->i_rate;
    sys->max_block_frames = sys->config.max_block_frames;
    sys->debug = sys->config.debug;
    sys->renderer_is_equal_mono_31 = false;

    if (sys->input_channels > VLC2SS_MAX_INPUT_CHANNELS) {
        msg_Err(aout, "VLC2SS: decoded stream has %u channels, maximum supported is %u",
                sys->input_channels, VLC2SS_MAX_INPUT_CHANNELS);
        return VLC_EGENERIC;
    }

    if (vlc2ss_pcm_bytes_per_sample(fmt->i_format, &sys->bytes_per_sample)
        != VLC_SUCCESS) {
        msg_Err(aout, "VLC2SS: unsupported sample format");
        return VLC_EGENERIC;
    }
    sys->input_frame_bytes = sys->input_channels * sys->bytes_per_sample;

    const bool use_kernel = sys->config.kernel_path != NULL &&
                            sys->config.kernel_path[0] != '\0';
    char *renderer_id = NULL;
    int ret = VLC_SUCCESS;
    sys->output_channels = VLC2SS_OUTPUT_CHANNELS;

    if (use_kernel) {
        char kernel_err[512] = "";
        ret = vlc2ss_kernel_package_load(sys->config.kernel_path, &sys->kernel,
                                     kernel_err, sizeof(kernel_err));
        if (ret != VLC_SUCCESS) {
            msg_Err(aout, "VLC2SS: kernel package load failed: %s",
                    kernel_err);
            return ret;
        }
        ret = vlc2ss_kernel_package_validate_vlc_format(sys->kernel, fmt,
                                                    kernel_err,
                                                    sizeof(kernel_err));
        if (ret != VLC_SUCCESS) {
            msg_Err(aout, "VLC2SS: kernel/VLC layout validation failed: %s",
                    kernel_err);
            DestroyStream(aout, sys);
            return ret;
        }
        if (vlc2ss_kernel_package_input_count(sys->kernel) != sys->input_channels) {
            msg_Err(aout, "VLC2SS: kernel input_count=%u but VLC decoded %u channels",
                    vlc2ss_kernel_package_input_count(sys->kernel), sys->input_channels);
            DestroyStream(aout, sys);
            return VLC_EGENERIC;
        }
        sys->output_channels = vlc2ss_kernel_package_output_count(sys->kernel);
    } else {
        renderer_id = ResolveRenderer(aout, fmt, sys->input_channels);
        if (renderer_id == NULL)
            return VLC_EGENERIC;
        if (sys->config.debug)
            msg_Info(aout, "VLC2SS: Start selected renderer=%s", renderer_id);

        sys->renderer_is_equal_mono_31 = !strcmp(renderer_id, "equal_mono_31");
        if (!sys->renderer_is_equal_mono_31) {
            ret = ValidateRendererSelection(aout, renderer_id, sys->input_channels);
            if (ret != VLC_SUCCESS) {
                free(renderer_id);
                return ret;
            }
        }
    }

    if (!use_kernel) {
        vlc2ss_renderer_config_t renderer_cfg = {
            .renderer_id = renderer_id,
            .renderer_root = sys->config.renderer_root,
            .target_topology_path = sys->config.target_path,
            .input_channels = sys->input_channels,
            .output_channels = VLC2SS_OUTPUT_CHANNELS,
            .sample_rate = sys->sample_rate,
            .max_block_frames = sys->max_block_frames,
            .stereo_angle_degrees = sys->config.stereo_angle_degrees,
            .declared_latency_seconds = sys->config.latency_seconds,
            .debug = sys->debug,
        };
        ret = vlc2ss_renderer_create(&renderer_cfg, &sys->renderer);
        if (ret != VLC_SUCCESS) {
            msg_Err(aout, "VLC2SS: renderer runtime creation failed for %s", renderer_id);
            free(renderer_id);
            return ret;
        }
        if (sys->config.debug)
            msg_Info(aout, "VLC2SS: Start renderer runtime ready");
    }

    double configured_latency = sys->config.latency_auto ? 0.0 : sys->config.latency_seconds;
    vlc2ss_backend_config_t backend_cfg = {
        .log_obj = VLC_OBJECT(aout),
        .backend_name = sys->config.output_name,
        .file_path = sys->config.output_file,
        .sample_rate = sys->sample_rate,
        .channels = sys->output_channels,
        .max_block_frames = sys->max_block_frames,
        .configured_latency_seconds = configured_latency,
        .production_coreaudio_device_uid =
            sys->config.production_coreaudio_device_uid,
        .production_coreaudio_device_name_snapshot =
            sys->config.production_coreaudio_device_name_snapshot,
        .production_channel_start =
            sys->config.production_output_channel_start,
        .production_channel_count =
            sys->config.production_output_channel_count,
        .coreaudio_output_enabled = sys->config.coreaudio_output_enabled,
        .debug = sys->debug,
    };
    ret = vlc2ss_backend_create(&backend_cfg, &sys->backend);
    if (ret != VLC_SUCCESS) {
        msg_Err(aout, "VLC2SS: backend '%s' unavailable", sys->config.output_name);
        DestroyStream(aout, sys);
        free(renderer_id);
        return ret;
    }
    if (sys->config.debug)
        msg_Info(aout, "VLC2SS: Start backend ready output=%s channels=%u",
                 sys->config.output_name, sys->output_channels);

    if (sys->config.debug)
        msg_Info(aout, "VLC2SS: Start validating production range start=%u count=%u output_channels=%u",
                 sys->config.production_output_channel_start,
                 sys->config.production_output_channel_count,
                 sys->output_channels);
    if (sys->config.production_output_channel_count == 0 ||
        sys->config.production_output_channel_count > sys->output_channels ||
        sys->config.production_output_channel_start >
            sys->output_channels - sys->config.production_output_channel_count) {
        msg_Err(aout, "VLC2SS: active profile production channel range is invalid: start=%u count=%u output_channels=%u",
                sys->config.production_output_channel_start,
                sys->config.production_output_channel_count,
                sys->output_channels);
        DestroyStream(aout, sys);
        free(renderer_id);
        return VLC_EGENERIC;
    }

    vlc2ss_monitor_backend_config_t monitor_backend_cfg = {
        .log_obj = VLC_OBJECT(aout),
        .monitor_enabled = sys->config.monitor_enabled,
        .physical_output_enabled =
            sys->config.monitor_physical_output_enabled,
        .monitor_coreaudio_device_uid =
            sys->config.monitor_coreaudio_device_uid,
        .monitor_coreaudio_device_name_snapshot =
            sys->config.monitor_coreaudio_device_name_snapshot,
        .monitor_channel_start = sys->config.monitor_output_channel_start,
        .monitor_channel_count = sys->config.monitor_output_channel_count,
        .production_coreaudio_device_uid =
            sys->config.production_coreaudio_device_uid,
        .production_channel_start =
            sys->config.production_output_channel_start,
        .production_channel_count =
            sys->config.production_output_channel_count,
        .sample_rate = sys->sample_rate,
        .max_block_frames = sys->max_block_frames,
        .configured_latency_seconds = configured_latency,
    };
    if (sys->config.debug)
        msg_Info(aout, "VLC2SS: Start preparing monitor enabled=%d physical=%d start=%u count=%u",
                 sys->config.monitor_enabled ? 1 : 0,
                 sys->config.monitor_physical_output_enabled ? 1 : 0,
                 sys->config.monitor_output_channel_start,
                 sys->config.monitor_output_channel_count);
    if (!monitor_backend_cfg.monitor_enabled ||
        !monitor_backend_cfg.physical_output_enabled) {
        SetMonitorPreviewState(&sys->monitor_backend,
                               monitor_backend_cfg.monitor_enabled);
        if (sys->config.debug)
            msg_Info(aout, "VLC2SS: Start monitor backend bypassed state=%s physical=0",
                     sys->monitor_backend.route_state);
    } else {
        ret = vlc2ss_monitor_backend_prepare(&monitor_backend_cfg,
                                             &sys->monitor_backend);
        if (ret != VLC_SUCCESS) {
            msg_Err(aout, "VLC2SS: monitor backend preparation failed");
            DestroyStream(aout, sys);
            free(renderer_id);
            return ret;
        }
        ret = vlc2ss_monitor_backend_start(&sys->monitor_backend);
        if (ret != VLC_SUCCESS) {
            msg_Err(aout, "VLC2SS: monitor backend start failed");
            DestroyStream(aout, sys);
            free(renderer_id);
            return ret;
        }
        if (sys->config.debug)
            msg_Info(aout, "VLC2SS: Start monitor backend ready state=%s physical=%d",
                     sys->monitor_backend.route_state,
                     sys->monitor_backend.physical_output_enabled ? 1 : 0);
    }

    vlc2ss_meter_source_config_t meter_cfg = {
        .sample_rate = sys->sample_rate,
        .input_channels = sys->input_channels,
        .output_channels = sys->output_channels,
        .monitor_channels = VLC2SS_MONITOR_CHANNELS,
        .rms_time_constant_seconds = 0.300,
        .vu_time_constant_seconds = 0.300,
    };
    ret = vlc2ss_meter_source_prepare(&sys->meter_source, &meter_cfg);
    if (ret != VLC_SUCCESS) {
        msg_Err(aout, "VLC2SS: meter source preparation failed");
        DestroyStream(aout, sys);
        free(renderer_id);
        return ret;
    }

    if (sys->output_channels == VLC2SS_OUTPUT_CHANNELS) {
        const bool production_backend =
            !strcmp(sys->config.output_name, "default") ||
            !strcmp(sys->config.output_name, "coreaudio");
        const char *production_device_name = sys->config.output_name;
        if (sys->config.active_profile_loaded &&
            sys->config.production_coreaudio_device_name_snapshot != NULL &&
            sys->config.production_coreaudio_device_name_snapshot[0] != '\0') {
            production_device_name =
                sys->config.production_coreaudio_device_name_snapshot;
        } else if (!strcmp(sys->config.output_name, "null")) {
            production_device_name = "null backend";
        } else if (!strcmp(sys->config.output_name, "file")) {
            production_device_name = "file backend";
        }
        const char *monitor_route_state =
            sys->monitor_backend.route_state[0] != '\0'
                ? sys->monitor_backend.route_state
                : (sys->config.monitor_enabled ? "preview-only" : "disabled");
        const char *monitor_device_name =
            sys->config.monitor_coreaudio_device_name_snapshot != NULL
                ? sys->config.monitor_coreaudio_device_name_snapshot : "";
        const char *monitor_downmix_policy =
            sys->config.monitor_downmix_policy != NULL
                ? sys->config.monitor_downmix_policy : "not configured";
        vlc2ss_telemetry_publisher_config_t telemetry_cfg = {
            .log_obj = VLC_OBJECT(aout),
            .renderer_id = use_kernel ? "kernel" : renderer_id,
            .backend_name = sys->config.output_name,
            .input_layout_name = telemetry_input_layout,
            .production_route_state = production_backend ?
                "active" : "preview-only",
            .production_device_name = production_device_name,
            .monitor_route_state = monitor_route_state,
            .monitor_device_name = monitor_device_name,
            .monitor_downmix_policy = monitor_downmix_policy,
            .sample_rate = sys->sample_rate,
            .input_channels = sys->input_channels,
            .output_channels = sys->output_channels,
            .production_channel_start =
                sys->config.production_output_channel_start,
            .production_channel_count =
                sys->config.production_output_channel_count,
            .monitor_channel_start = sys->config.monitor_output_channel_start,
            .monitor_channel_count = sys->config.monitor_output_channel_count,
            .meter_source = &sys->meter_source,
        };
        ret = vlc2ss_telemetry_publisher_start(&telemetry_cfg,
                                               &sys->telemetry);
        if (ret != VLC_SUCCESS) {
            msg_Err(aout, "VLC2SS: telemetry publisher startup failed");
            DestroyStream(aout, sys);
            free(renderer_id);
            return ret;
        }
        if (sys->config.debug)
            msg_Info(aout, "VLC2SS: Start telemetry ready");
        vlc2ss_monitor_backend_diagnostics_t monitor_diagnostics;
        GetMonitorDiagnostics(sys, &monitor_diagnostics);
        vlc2ss_telemetry_publisher_set_monitor_backend_diagnostics(
            sys->telemetry, &monitor_diagnostics);
        if (sys->config.debug)
            msg_Info(aout, "VLC2SS: Start monitor diagnostics published state=%s",
                     monitor_diagnostics.route_state);
    }

    size_t input_count = (size_t)sys->max_block_frames * sys->input_channels;
    size_t output_count = (size_t)sys->max_block_frames * sys->output_channels;
    size_t monitor_count =
        (size_t)sys->max_block_frames * VLC2SS_MONITOR_CHANNELS;
    sys->input_f32 = vlc_alloc(input_count, sizeof(float));
    sys->mapped_f32 = vlc_alloc(input_count, sizeof(float));
    sys->output_f32_30_1 = vlc_alloc(output_count, sizeof(float));
    sys->monitor_f32_stereo = vlc_alloc(monitor_count, sizeof(float));
    if (sys->input_f32 == NULL || sys->mapped_f32 == NULL ||
        sys->output_f32_30_1 == NULL || sys->monitor_f32_stereo == NULL) {
        msg_Err(aout, "VLC2SS: scratch allocation failed");
        DestroyStream(aout, sys);
        free(renderer_id);
        return VLC_ENOMEM;
    }
    if (sys->config.debug)
        msg_Info(aout, "VLC2SS: Start scratch buffers ready input=%zu output=%zu monitor=%zu",
                 input_count, output_count, monitor_count);

    if (sys->config.dump_input_pcm || sys->config.dump_rendered_pcm)
        msg_Warn(aout, "VLC2SS: PCM dump options are disabled in the real-time-safe path");

    double latency = 0.0;
    if (vlc2ss_backend_get_latency(sys->backend, &latency) != VLC_SUCCESS) {
        msg_Err(aout, "VLC2SS: latency query failure");
        DestroyStream(aout, sys);
        free(renderer_id);
        return VLC_EGENERIC;
    }
    vlc2ss_timing_Init(&sys->timing);
    vlc2ss_timing_SetLatency(&sys->timing, latency);
    if (sys->config.debug)
        msg_Info(aout, "VLC2SS: Start latency ready %.2f ms",
                 latency * 1000.0);

    sys->started = true;
    sys->paused = false;
    sys->draining = false;

    char fourcc[5];
    msg_Info(aout, "VLC2SS audio output started");
    msg_Info(aout, "input_format=%s input_rate=%u input_channels=%u vlc_layout=%s",
             vlc2ss_fourcc_name(fmt->i_format, fourcc), fmt->i_rate,
             sys->input_channels, aout_FormatPrintChannels(fmt));
    if (use_kernel) {
        const vlc2ss_kernel_vlc_layout_t *layout =
            vlc2ss_kernel_package_vlc_layout(sys->kernel);
        msg_Info(aout, "kernel_id=%s algorithm=%s version=%s runtime=%s",
                 vlc2ss_kernel_package_id(sys->kernel),
                 vlc2ss_kernel_package_algorithm(sys->kernel),
                 vlc2ss_kernel_package_algorithm_version(sys->kernel),
                 vlc2ss_kernel_package_runtime_mode(sys->kernel));
        msg_Info(aout, "matrix=%ux%u matrix_hash=%s output_channels=%u",
                 vlc2ss_kernel_package_input_count(sys->kernel),
                 vlc2ss_kernel_package_output_count(sys->kernel),
                 vlc2ss_kernel_package_matrix_hash(sys->kernel),
                 sys->output_channels);
        msg_Info(aout, "manifest_vlc_layout=%s manifest_role_count=%u",
                 layout != NULL ? layout->layout_name : "",
                 layout != NULL ? layout->count : 0);
    } else {
        msg_Info(aout, "renderer=%s target=%s output_channels=%u",
                 renderer_id,
                 sys->config.target_path != NULL && sys->config.target_path[0] != '\0'
                    ? sys->config.target_path : "sphere-fey-30.1.json",
                 sys->output_channels);
    }
    msg_Info(aout, "backend=%s declared_latency_ms=%.2f",
             sys->config.output_name, latency * 1000.0);
    if (sys->config.active_profile_loaded)
        msg_Info(aout, "active_profile=%s production_device=%s production_channels=%u+%u monitor_downmix=%s monitor_device=%s monitor_physical_output=%d monitor_route_state=%s",
                 sys->config.active_profile_path,
                 sys->config.production_coreaudio_device_name_snapshot,
                 sys->config.production_output_channel_start,
                 sys->config.production_output_channel_count,
                 sys->config.monitor_downmix_policy != NULL
                    ? sys->config.monitor_downmix_policy : "",
                 sys->config.monitor_coreaudio_device_name_snapshot,
                 sys->config.monitor_physical_output_enabled ? 1 : 0,
                 sys->monitor_backend.route_state);
    if (sys->telemetry != NULL)
        msg_Info(aout, "telemetry_provider=%s",
                 vlc2ss_telemetry_publisher_provider_id(sys->telemetry));

    if (!use_kernel && sys->telemetry != NULL) {
        vlc2ss_control_server_config_t control_cfg = {
            .log_obj = VLC_OBJECT(aout),
            .provider_id =
                vlc2ss_telemetry_publisher_provider_id(sys->telemetry),
            .active_renderer_id = renderer_id,
            .requested_renderer_mode =
                RendererModeFromConfig(sys->config.renderer_id),
            .userdata = aout,
            .set_renderer_mode = ControlSetRendererMode,
            .reload_active_profile = ControlReloadActiveProfile,
            .route_test = ControlRouteTest,
            .probe_production_route = ControlProbeProductionRoute,
            .probe_monitor_route = ControlProbeMonitorRoute,
            .backend_diagnostics = ControlBackendDiagnostics,
            .restart_output = ControlRestartOutput,
        };
        ret = vlc2ss_control_server_start(&control_cfg, &sys->control);
        if (ret != VLC_SUCCESS)
            msg_Warn(aout, "VLC2SS: renderer mode control channel unavailable");
        else
            msg_Info(aout, "renderer_mode_control=enabled");
        if (sys->config.debug)
            msg_Info(aout, "VLC2SS: Start control channel attempted");
    }

    if (sys->config.debug)
        msg_Info(aout, "VLC2SS: Start returning success");
    free(renderer_id);
    return VLC_SUCCESS;
}

static void Stop(audio_output_t *aout)
{
    aout_sys_t *sys = aout->sys;
    DebugLifecycleState(aout, sys, "Stop enter");
    vlc_mutex_lock(&sys->lock);
    DestroyStream(aout, sys);
    vlc2ss_timing_Reset(&sys->timing);
    vlc_mutex_unlock(&sys->lock);
    DebugLifecycleState(aout, sys, "Stop exit");
}

/* Deprecated VLC 4 development-harness signature. Stable work targets VLC 3.0.x. */
#if LIBVLC_VERSION_MAJOR >= 4
static void Play(audio_output_t *aout, block_t *block,
                 vlc_tick_t requested_date)
#else
static void Play(audio_output_t *aout, block_t *block)
#endif
{
    aout_sys_t *sys = aout->sys;
    if (unlikely(block == NULL))
        return;
    if (unlikely(!sys->started ||
                 (sys->renderer == NULL && sys->kernel == NULL) ||
                 sys->backend == NULL)) {
        block_Release(block);
        return;
    }

/* Deprecated VLC 4 requested-date path; retained for legacy harness coverage. */
#if LIBVLC_VERSION_MAJOR >= 4
    vlc_tick_t date = requested_date != VLC_TICK_INVALID
        ? requested_date : block->i_pts;
#else
    vlc_tick_t date = block->i_pts;
#endif
    if (date == VLC_TICK_INVALID)
        date = vlc_tick_now();
    unsigned frames_total = block->i_nb_samples;
    if (frames_total == 0 && sys->input_frame_bytes != 0)
        frames_total = block->i_buffer / sys->input_frame_bytes;

    const uint8_t *src_bytes = block->p_buffer;
    unsigned offset = 0;
    while (offset < frames_total) {
        unsigned frames = __MIN(sys->max_block_frames, frames_total - offset);
        vlc_tick_t chunk_date = date + vlc_tick_from_samples(offset, sys->sample_rate);
        const void *src = src_bytes + (size_t)offset * sys->input_frame_bytes;

        if (vlc2ss_pcm_to_f32_interleaved(sys->input_f32, src, frames,
                                          sys->input_channels,
                                          sys->input_fmt.i_format) != VLC_SUCCESS) {
            break;
        }

        const float *monitor_f32 = NULL;
        uint32_t monitor_channels = 0;
        vlc2ss_meter_source_push_buffer(&sys->meter_source,
                                        VLC2SS_METER_ROLE_INPUT,
                                        sys->input_f32, 0,
                                        sys->input_channels, frames);
        if (sys->monitor_f32_stereo != NULL) {
            vlc2ss_monitor_downmix_stereo_f32(sys->monitor_f32_stereo,
                                             sys->input_f32,
                                             sys->input_channels,
                                             sys->input_fmt.i_physical_channels,
                                             frames);
            monitor_f32 = sys->monitor_f32_stereo;
            monitor_channels = VLC2SS_MONITOR_CHANNELS;
            vlc2ss_meter_source_push_buffer(&sys->meter_source,
                                            VLC2SS_METER_ROLE_MONITOR,
                                            monitor_f32, 0, monitor_channels,
                                            frames);
            if (sys->monitor_backend.prepared)
                (void)vlc2ss_monitor_backend_push_rt(
                    &sys->monitor_backend, monitor_f32, frames);
        }

        int render_ret;
        if (sys->kernel != NULL) {
            render_ret =
                vlc2ss_kernel_package_render_f32_interleaved(sys->kernel,
                                                         sys->input_f32,
                                                         frames,
                                                         sys->output_f32_30_1);
        } else if (sys->renderer_is_equal_mono_31) {
            render_ret =
                vlc2ss_renderer_process_f32_interleaved(sys->renderer,
                                                        sys->input_f32,
                                                        frames,
                                                        sys->output_f32_30_1);
        } else {
            vlc2ss_channelmap_Apply(&sys->channelmap, sys->mapped_f32,
                                    sys->input_f32, frames);
            render_ret =
                vlc2ss_renderer_process_f32_interleaved(sys->renderer,
                                                        sys->mapped_f32,
                                                        frames,
                                                        sys->output_f32_30_1);
        }
        if (render_ret != VLC_SUCCESS)
            break;

        vlc2ss_meter_source_push_buffer(&sys->meter_source,
                                        VLC2SS_METER_ROLE_OUTPUT,
                                        sys->output_f32_30_1, 0,
                                        sys->output_channels, frames);

        if (vlc2ss_backend_write_f32_interleaved(sys->backend,
                                                sys->output_f32_30_1,
                                                frames, chunk_date)
            != VLC_SUCCESS) {
            break;
        }
        vlc2ss_telemetry_publisher_note_rendered_frames_rt(sys->telemetry,
                                                           frames);
        vlc2ss_telemetry_publisher_set_file_ring_overrun_count(
            sys->telemetry, vlc2ss_backend_get_overrun_count(sys->backend));
        vlc2ss_backend_diagnostics_t backend_diagnostics;
        if (vlc2ss_backend_get_diagnostics(sys->backend,
                                           &backend_diagnostics) == VLC_SUCCESS)
            vlc2ss_telemetry_publisher_set_backend_diagnostics(
                sys->telemetry, &backend_diagnostics);
        else
            vlc2ss_telemetry_publisher_set_backend_diagnostics(sys->telemetry,
                                                               NULL);
        vlc2ss_monitor_backend_diagnostics_t monitor_diagnostics;
        GetMonitorDiagnostics(sys, &monitor_diagnostics);
        vlc2ss_telemetry_publisher_set_monitor_backend_diagnostics(
            sys->telemetry, &monitor_diagnostics);

        vlc2ss_timing_AfterWrite(aout, &sys->timing, block, chunk_date,
                                 frames, sys->sample_rate);
        vlc2ss_telemetry_publisher_set_timing_report_count(
            sys->telemetry, vlc2ss_timing_ReportCount(&sys->timing));
        offset += frames;
    }

    block_Release(block);
}

static void Pause(audio_output_t *aout, bool paused, vlc_tick_t date)
{
    aout_sys_t *sys = aout->sys;
    if (DebugEnabled(sys))
        msg_Info(aout, "VLC2SS lifecycle: Pause enter paused=%d date=%lld",
                 paused ? 1 : 0, (long long)date);
    vlc_mutex_lock(&sys->lock);
    sys->paused = paused;
    vlc2ss_backend_pause(sys->backend, paused, date);
    if (paused)
        vlc2ss_monitor_backend_discard_handoff(&sys->monitor_backend);
    vlc2ss_timing_OnPause(&sys->timing, paused, date);
    vlc_mutex_unlock(&sys->lock);
    DebugLifecycleState(aout, sys, "Pause exit");
}

static void FlushNow(audio_output_t *aout)
{
    aout_sys_t *sys = aout->sys;
    DebugLifecycleState(aout, sys, "FlushNow enter");
    vlc_mutex_lock(&sys->lock);
    vlc2ss_backend_flush(sys->backend);
    vlc2ss_monitor_backend_discard_handoff(&sys->monitor_backend);
    vlc2ss_renderer_reset(sys->renderer);
    vlc2ss_meter_source_reset(&sys->meter_source);
    vlc2ss_timing_Reset(&sys->timing);
    vlc2ss_telemetry_publisher_increment_stream_generation(sys->telemetry);
    sys->draining = false;
    vlc_mutex_unlock(&sys->lock);
    DebugLifecycleState(aout, sys, "FlushNow exit");
}

static void DrainNow(audio_output_t *aout)
{
    aout_sys_t *sys = aout->sys;
    DebugLifecycleState(aout, sys, "DrainNow enter");
    vlc_mutex_lock(&sys->lock);
    sys->draining = true;
    vlc2ss_backend_drain(sys->backend);
    DebugLifecycleState(aout, sys, "DrainNow after backend drain");
    vlc2ss_monitor_backend_discard_handoff(&sys->monitor_backend);
    DebugLifecycleState(aout, sys, "DrainNow after monitor discard");
    vlc2ss_timing_OnDrain(&sys->timing);
    DebugLifecycleState(aout, sys, "DrainNow after timing drain");
    vlc_mutex_unlock(&sys->lock);
    DebugLifecycleState(aout, sys, "DrainNow exit");
}

/* Deprecated VLC 4 split flush/drain callbacks; stable VLC 3.0.x uses Flush(wait). */
#if LIBVLC_VERSION_MAJOR >= 4
static void Flush(audio_output_t *aout)
{
    DebugLifecycleState(aout, aout->sys, "VLC4 Flush callback");
    FlushNow(aout);
}

static void Drain(audio_output_t *aout)
{
    DebugLifecycleState(aout, aout->sys, "VLC4 Drain callback");
    DrainNow(aout);
    aout_DrainedReport(aout);
}
#else
static void Flush(audio_output_t *aout, bool wait)
{
    aout_sys_t *sys = aout->sys;
    if (DebugEnabled(sys))
        msg_Info(aout, "VLC2SS lifecycle: VLC3 Flush callback wait=%d",
                 wait ? 1 : 0);
    if (wait)
        DrainNow(aout);
    else
        FlushNow(aout);
}
#endif

static int VolumeSet(audio_output_t *aout, float vol)
{
    return aout_GainRequest(aout, vol);
}

static int MuteSet(audio_output_t *aout, bool mute)
{
    return aout_GainRequest(aout, mute ? 0.f : 1.f);
}

static int Open(vlc_object_t *obj)
{
    audio_output_t *aout = (audio_output_t *)obj;
    aout_sys_t *sys = calloc(1, sizeof(*sys));
    if (sys == NULL)
        return VLC_ENOMEM;
    if (vlc2ss_config_read(obj, &sys->config) != VLC_SUCCESS) {
        free(sys);
        return VLC_EGENERIC;
    }
    vlc2ss_timing_Init(&sys->timing);
    vlc_mutex_init(&sys->lock);
    aout->sys = sys;
    aout->start = Start;
    aout->stop = Stop;
    aout->play = Play;
    aout->pause = Pause;
    aout->flush = Flush;
    /* Deprecated VLC 4 development-harness drain callback. */
#if LIBVLC_VERSION_MAJOR >= 4
    aout->drain = Drain;
#endif
    aout->volume_set = VolumeSet;
    aout->mute_set = MuteSet;
    return VLC_SUCCESS;
}

static void Close(vlc_object_t *obj)
{
    audio_output_t *aout = (audio_output_t *)obj;
    aout_sys_t *sys = aout->sys;
    if (sys == NULL)
        return;
    DebugLifecycleState(aout, sys, "Close enter");
    DestroyStream(aout, sys);
    vlc2ss_config_Clean(&sys->config);
    free(sys);
}
