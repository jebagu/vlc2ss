#ifndef VLC2SS_METER_SOURCE_H
#define VLC2SS_METER_SOURCE_H

#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>
#include <vlc_common.h>

#include "vlc2ss_realtime.h"
#include "vlc2ss_telemetry_schema.h"

typedef enum {
    VLC2SS_METER_ROLE_INPUT = 0,
    VLC2SS_METER_ROLE_OUTPUT = 1,
    VLC2SS_METER_ROLE_MONITOR = 2,
} vlc2ss_meter_role_t;

typedef struct {
    uint32_t sample_rate;
    uint32_t input_channels;
    uint32_t output_channels;
    uint32_t monitor_channels;
    double rms_time_constant_seconds;
    double vu_time_constant_seconds;
} vlc2ss_meter_source_config_t;

typedef struct {
    atomic_uint peak_bits;
    atomic_uint rms_bits;
    atomic_uint_fast64_t sample_count;
    atomic_uint_fast64_t finite_count;
    atomic_uint_fast64_t clip_count;
    atomic_uint_fast64_t nonfinite_count;
    atomic_bool clip_latched;
    double rms_power;
} vlc2ss_meter_channel_t;

typedef struct {
    uint32_t sample_rate;
    uint32_t input_channels;
    uint32_t output_channels;
    uint32_t monitor_channels;
    double rms_alpha;
    atomic_uint_fast64_t generation;
    vlc2ss_meter_channel_t input[VLC2SS_MAX_INPUT_CHANNELS];
    vlc2ss_meter_channel_t output[VLC2SS_OUTPUT_CHANNELS];
    vlc2ss_meter_channel_t monitor[VLC2SS_MONITOR_CHANNELS];
} vlc2ss_meter_source_t;

int vlc2ss_meter_source_prepare(vlc2ss_meter_source_t *source,
                                const vlc2ss_meter_source_config_t *config);

void vlc2ss_meter_source_reset(vlc2ss_meter_source_t *source);

/*
 * Realtime audio-thread handoff. This function performs bounded per-buffer
 * math and lock-free atomic stores only; it must not allocate, block, or call
 * into the telemetry publisher/shared-memory path.
 */
void vlc2ss_meter_source_push_buffer(vlc2ss_meter_source_t *source,
                                     vlc2ss_meter_role_t role,
                                     const float *interleaved,
                                     uint32_t first_channel,
                                     uint32_t channel_count,
                                     uint32_t frames);

/*
 * Publisher/control-thread side. Pulling a level consumes the peak/clip latch
 * for that channel and leaves cumulative counters intact.
 */
float vlc2ss_meter_source_pull_peak(vlc2ss_meter_source_t *source,
                                    vlc2ss_meter_role_t role,
                                    uint32_t channel);

float vlc2ss_meter_source_get_rms(vlc2ss_meter_source_t *source,
                                  vlc2ss_meter_role_t role,
                                  uint32_t channel);

bool vlc2ss_meter_source_pull_clip_flag(vlc2ss_meter_source_t *source,
                                        vlc2ss_meter_role_t role,
                                        uint32_t channel);

bool vlc2ss_meter_source_pull_level(vlc2ss_meter_source_t *source,
                                    vlc2ss_meter_role_t role,
                                    uint32_t channel,
                                    vlc2ss_telemetry_level_t *level);

uint64_t vlc2ss_meter_source_generation(const vlc2ss_meter_source_t *source);

bool vlc2ss_meter_source_is_lock_free(const vlc2ss_meter_source_t *source);

#endif
