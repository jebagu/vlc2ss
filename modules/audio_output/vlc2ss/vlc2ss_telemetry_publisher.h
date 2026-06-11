#ifndef VLC2SS_TELEMETRY_PUBLISHER_H
#define VLC2SS_TELEMETRY_PUBLISHER_H

#include <stdint.h>
#include <vlc_common.h>

#include "vlc2ss_backend.h"
#include "vlc2ss_level_telemetry.h"
#include "vlc2ss_meter_source.h"
#include "vlc2ss_monitor_backend.h"

typedef struct vlc2ss_telemetry_publisher vlc2ss_telemetry_publisher_t;

typedef struct {
    vlc_object_t *log_obj;
    const char *renderer_id;
    const char *backend_name;
    const char *input_layout_name;
    const char *production_route_state;
    const char *production_device_name;
    const char *monitor_route_state;
    const char *monitor_device_name;
    const char *monitor_downmix_policy;
    unsigned sample_rate;
    unsigned input_channels;
    unsigned output_channels;
    unsigned production_channel_start;
    unsigned production_channel_count;
    unsigned monitor_channel_start;
    unsigned monitor_channel_count;
    vlc2ss_meter_source_t *meter_source;
} vlc2ss_telemetry_publisher_config_t;

int vlc2ss_telemetry_publisher_start(
    const vlc2ss_telemetry_publisher_config_t *config,
    vlc2ss_telemetry_publisher_t **out_publisher);

void vlc2ss_telemetry_publisher_stop(vlc2ss_telemetry_publisher_t *publisher);

void vlc2ss_telemetry_publisher_push_stats_rt(
    vlc2ss_telemetry_publisher_t *publisher,
    const vlc2ss_level_stats_record_t *record);

void vlc2ss_telemetry_publisher_note_rendered_frames_rt(
    vlc2ss_telemetry_publisher_t *publisher, uint64_t frames);

void vlc2ss_telemetry_publisher_set_timing_report_count(
    vlc2ss_telemetry_publisher_t *publisher, uint64_t count);

void vlc2ss_telemetry_publisher_set_file_ring_overrun_count(
    vlc2ss_telemetry_publisher_t *publisher, uint64_t count);

void vlc2ss_telemetry_publisher_set_backend_diagnostics(
    vlc2ss_telemetry_publisher_t *publisher,
    const vlc2ss_backend_diagnostics_t *diagnostics);

void vlc2ss_telemetry_publisher_set_monitor_backend_diagnostics(
    vlc2ss_telemetry_publisher_t *publisher,
    const vlc2ss_monitor_backend_diagnostics_t *diagnostics);

void vlc2ss_telemetry_publisher_increment_stream_generation(
    vlc2ss_telemetry_publisher_t *publisher);

const char *vlc2ss_telemetry_publisher_provider_id(
    const vlc2ss_telemetry_publisher_t *publisher);

#endif
