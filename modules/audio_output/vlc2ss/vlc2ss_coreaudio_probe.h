#ifndef VLC2SS_COREAUDIO_PROBE_H
#define VLC2SS_COREAUDIO_PROBE_H

#include <stdbool.h>
#include <vlc_common.h>

typedef struct {
    const char *route_name;
    const char *device_uid;
    const char *device_name_snapshot;
    unsigned channel_start;
    unsigned channel_count;
    unsigned required_output_channels;
    unsigned sample_rate;
} vlc2ss_coreaudio_probe_request_t;

typedef struct {
    bool found;
    const char *uid;
    const char *name;
    unsigned output_channels;
    unsigned output_buffer_count;
    unsigned max_channels_per_buffer;
    double nominal_sample_rate;
} vlc2ss_coreaudio_device_facts_t;

typedef struct {
    bool ready;
    bool physical_proof;
    bool format_facts_ready;
    bool sample_rate_match;
    bool name_snapshot_match;
    unsigned output_channels;
    unsigned output_buffer_count;
    unsigned max_channels_per_buffer;
    unsigned channel_start;
    unsigned channel_count;
    double nominal_sample_rate;
    char state[32];
    char message[96];
    char device_uid[128];
    char device_name_snapshot[128];
    char device_name[128];
} vlc2ss_coreaudio_probe_result_t;

int vlc2ss_coreaudio_probe_validate_facts(
    const vlc2ss_coreaudio_probe_request_t *request,
    const vlc2ss_coreaudio_device_facts_t *facts,
    vlc2ss_coreaudio_probe_result_t *result);

int vlc2ss_coreaudio_probe_route(
    const vlc2ss_coreaudio_probe_request_t *request,
    vlc2ss_coreaudio_probe_result_t *result);

int vlc2ss_coreaudio_probe_production_route(
    const vlc2ss_coreaudio_probe_request_t *request,
    vlc2ss_coreaudio_probe_result_t *result);

#endif
