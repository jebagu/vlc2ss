#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <math.h>
#include <string.h>

#include "vlc2ss_level_telemetry.h"

static double level_sum_squares(const vlc2ss_telemetry_level_t *level)
{
    return (double)level->rms_linear * (double)level->rms_linear *
           (double)level->finite_count;
}

void vlc2ss_level_stats_finalize(vlc2ss_telemetry_level_t *level,
                                 double sum_squares)
{
    if (level->finite_count != 0)
        level->rms_linear =
            (float)sqrt(sum_squares / (double)level->finite_count);
}

static void compute_interleaved_bank(vlc2ss_telemetry_level_t *levels,
                                     double *sum_squares,
                                     const float *samples,
                                     uint32_t channels,
                                     uint32_t frames,
                                     bool finalize_rms)
{
    for (uint32_t frame = 0; frame < frames; ++frame) {
        const float *in = samples + (size_t)frame * channels;
        for (uint32_t ch = 0; ch < channels; ++ch) {
            vlc2ss_telemetry_level_t *level = &levels[ch];
            float sample = in[ch];
            level->sample_count++;
            if (!isfinite(sample)) {
                level->nonfinite_count++;
                continue;
            }
            float abs_sample = fabsf(sample);
            if (abs_sample > level->sample_peak_linear)
                level->sample_peak_linear = abs_sample;
            if (abs_sample > 1.0f)
                level->clip_count++;
            sum_squares[ch] += (double)sample * (double)sample;
            level->finite_count++;
        }
    }

    if (finalize_rms) {
        for (uint32_t ch = 0; ch < channels; ++ch)
            vlc2ss_level_stats_finalize(&levels[ch], sum_squares[ch]);
    }
}

static void compute_repeated_interleaved_bank(
    vlc2ss_telemetry_level_t *levels,
    double *sum_squares,
    const float *samples,
    uint32_t channels,
    uint32_t frames,
    bool finalize_rms)
{
    if (channels == 0)
        return;

    vlc2ss_telemetry_level_t level = { 0 };
    double sum = 0.0;
    for (uint32_t frame = 0; frame < frames; ++frame) {
        float sample = samples[(size_t)frame * channels];
        level.sample_count++;
        if (!isfinite(sample)) {
            level.nonfinite_count++;
            continue;
        }
        float abs_sample = fabsf(sample);
        if (abs_sample > level.sample_peak_linear)
            level.sample_peak_linear = abs_sample;
        if (abs_sample > 1.0f)
            level.clip_count++;
        sum += (double)sample * (double)sample;
        level.finite_count++;
    }

    if (finalize_rms)
        vlc2ss_level_stats_finalize(&level, sum);

    for (uint32_t ch = 0; ch < channels; ++ch) {
        levels[ch] = level;
        sum_squares[ch] = sum;
    }
}

void vlc2ss_level_stats_compute(vlc2ss_level_stats_record_t *record,
                                const float *input,
                                uint32_t input_channels,
                                const float *output,
                                uint32_t output_channels,
                                uint32_t frames)
{
    vlc2ss_level_stats_compute_with_monitor(record, input, input_channels,
                                            output, output_channels, NULL, 0,
                                            frames);
}

static void compute_with_monitor(vlc2ss_level_stats_record_t *record,
                                 const float *input,
                                 uint32_t input_channels,
                                 const float *output,
                                 uint32_t output_channels,
                                 const float *monitor,
                                 uint32_t monitor_channels,
                                 uint32_t frames,
                                 bool finalize_rms)
{
    memset(record, 0, sizeof(*record));
    record->frames = frames;
    record->input_channels = input_channels;
    record->output_channels = output_channels;
    record->monitor_channels = monitor_channels;
    record->rms_deferred = !finalize_rms;

    if (input != NULL && input_channels <= VLC2SS_MAX_INPUT_CHANNELS)
        compute_interleaved_bank(record->input, record->input_sum_squares,
                                 input, input_channels, frames, finalize_rms);
    if (output != NULL && output_channels <= VLC2SS_OUTPUT_CHANNELS)
        compute_interleaved_bank(record->output, record->output_sum_squares,
                                 output, output_channels, frames,
                                 finalize_rms);
    if (monitor != NULL && monitor_channels <= VLC2SS_MONITOR_CHANNELS)
        compute_interleaved_bank(record->monitor, record->monitor_sum_squares,
                                 monitor, monitor_channels, frames,
                                 finalize_rms);
}

void vlc2ss_level_stats_compute_with_monitor(
    vlc2ss_level_stats_record_t *record,
    const float *input,
    uint32_t input_channels,
    const float *output,
    uint32_t output_channels,
    const float *monitor,
    uint32_t monitor_channels,
    uint32_t frames)
{
    compute_with_monitor(record, input, input_channels, output, output_channels,
                         monitor, monitor_channels, frames, true);
}

void vlc2ss_level_stats_compute_deferred_with_monitor(
    vlc2ss_level_stats_record_t *record,
    const float *input,
    uint32_t input_channels,
    const float *output,
    uint32_t output_channels,
    const float *monitor,
    uint32_t monitor_channels,
    uint32_t frames)
{
    compute_with_monitor(record, input, input_channels, output, output_channels,
                         monitor, monitor_channels, frames, false);
}

void vlc2ss_level_stats_compute_deferred_repeated_output_with_monitor(
    vlc2ss_level_stats_record_t *record,
    const float *input,
    uint32_t input_channels,
    const float *output,
    uint32_t output_channels,
    const float *monitor,
    uint32_t monitor_channels,
    uint32_t frames)
{
    memset(record, 0, sizeof(*record));
    record->frames = frames;
    record->input_channels = input_channels;
    record->output_channels = output_channels;
    record->monitor_channels = monitor_channels;
    record->rms_deferred = true;

    if (input != NULL && input_channels <= VLC2SS_MAX_INPUT_CHANNELS)
        compute_interleaved_bank(record->input, record->input_sum_squares,
                                 input, input_channels, frames, false);
    if (output != NULL && output_channels <= VLC2SS_OUTPUT_CHANNELS)
        compute_repeated_interleaved_bank(record->output,
                                          record->output_sum_squares,
                                          output, output_channels, frames,
                                          false);
    if (monitor != NULL && monitor_channels <= VLC2SS_MONITOR_CHANNELS)
        compute_interleaved_bank(record->monitor, record->monitor_sum_squares,
                                 monitor, monitor_channels, frames, false);
}

void vlc2ss_level_stats_merge(vlc2ss_telemetry_level_t *dst,
                              const vlc2ss_telemetry_level_t *src)
{
    if (src->sample_peak_linear > dst->sample_peak_linear)
        dst->sample_peak_linear = src->sample_peak_linear;

    double src_sum = level_sum_squares(src);

    vlc2ss_level_stats_merge_sum_squares(dst, src, src_sum);
}

void vlc2ss_level_stats_merge_sum_squares(vlc2ss_telemetry_level_t *dst,
                                          const vlc2ss_telemetry_level_t *src,
                                          double src_sum_squares)
{
    if (src->sample_peak_linear > dst->sample_peak_linear)
        dst->sample_peak_linear = src->sample_peak_linear;

    double dst_sum = level_sum_squares(dst);

    dst->sample_count += src->sample_count;
    dst->finite_count += src->finite_count;
    dst->clip_count += src->clip_count;
    dst->nonfinite_count += src->nonfinite_count;
    if (dst->finite_count != 0)
        dst->rms_linear = (float)sqrt((dst_sum + src_sum_squares) /
                                      (double)dst->finite_count);
}
