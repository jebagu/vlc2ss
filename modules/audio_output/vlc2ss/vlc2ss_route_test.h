#ifndef VLC2SS_ROUTE_TEST_H
#define VLC2SS_ROUTE_TEST_H

#include <stdbool.h>
#include <stdint.h>
#include <vlc_common.h>

typedef struct {
    const char *backend_name;
    unsigned output_channels;
    unsigned production_channel_start;
    unsigned production_channel_count;
    bool monitor_enabled;
    bool monitor_physical_output_enabled;
    bool monitor_stream_open;
    bool monitor_operator_approved;
    unsigned monitor_channel_start;
    unsigned monitor_channel_count;
} vlc2ss_route_test_config_t;

typedef struct {
    char target[64];
    char route[16];
    char expected_route[64];
    char state[32];
    char result[32];
    char message[96];
    uint64_t start_time_unix_ms;
    uint64_t stop_time_unix_ms;
    unsigned channel_index;
    unsigned channel_start;
    unsigned channel_count;
    bool low_level;
    bool operator_gate_required;
    bool operator_approved;
    bool physical_proof;
} vlc2ss_route_test_result_t;

int vlc2ss_route_test_validate(const vlc2ss_route_test_config_t *cfg,
                               const char *target,
                               vlc2ss_route_test_result_t *result);

#endif
