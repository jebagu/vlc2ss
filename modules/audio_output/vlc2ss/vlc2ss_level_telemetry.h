#ifndef VLC2SS_LEVEL_TELEMETRY_H
#define VLC2SS_LEVEL_TELEMETRY_H

#include <stdbool.h>
#include <stdint.h>

#include "vlc2ss_telemetry_schema.h"

typedef struct {
    uint32_t frames;
    uint32_t input_channels;
    uint32_t output_channels;
    uint32_t monitor_channels;
    vlc2ss_telemetry_level_t input[VLC2SS_MAX_INPUT_CHANNELS];
    vlc2ss_telemetry_level_t output[VLC2SS_OUTPUT_CHANNELS];
    vlc2ss_telemetry_level_t monitor[VLC2SS_MONITOR_CHANNELS];
    double input_sum_squares[VLC2SS_MAX_INPUT_CHANNELS];
    double output_sum_squares[VLC2SS_OUTPUT_CHANNELS];
    double monitor_sum_squares[VLC2SS_MONITOR_CHANNELS];
    bool rms_deferred;
} vlc2ss_level_stats_record_t;

void vlc2ss_level_stats_compute(vlc2ss_level_stats_record_t *record,
                                const float *input,
                                uint32_t input_channels,
                                const float *output,
                                uint32_t output_channels,
                                uint32_t frames);

void vlc2ss_level_stats_compute_with_monitor(
    vlc2ss_level_stats_record_t *record,
    const float *input,
    uint32_t input_channels,
    const float *output,
    uint32_t output_channels,
    const float *monitor,
    uint32_t monitor_channels,
    uint32_t frames);

void vlc2ss_level_stats_compute_deferred_with_monitor(
    vlc2ss_level_stats_record_t *record,
    const float *input,
    uint32_t input_channels,
    const float *output,
    uint32_t output_channels,
    const float *monitor,
    uint32_t monitor_channels,
    uint32_t frames);

void vlc2ss_level_stats_compute_deferred_repeated_output_with_monitor(
    vlc2ss_level_stats_record_t *record,
    const float *input,
    uint32_t input_channels,
    const float *output,
    uint32_t output_channels,
    const float *monitor,
    uint32_t monitor_channels,
    uint32_t frames);

void vlc2ss_level_stats_finalize(vlc2ss_telemetry_level_t *level,
                                 double sum_squares);

void vlc2ss_level_stats_merge(vlc2ss_telemetry_level_t *dst,
                              const vlc2ss_telemetry_level_t *src);

void vlc2ss_level_stats_merge_sum_squares(vlc2ss_telemetry_level_t *dst,
                                          const vlc2ss_telemetry_level_t *src,
                                          double src_sum_squares);

#endif
