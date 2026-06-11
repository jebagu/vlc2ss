#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <math.h>
#include <string.h>

#include "vlc2ss_meter_source.h"

enum {
    VLC2SS_METER_MAX_CAS_ATTEMPTS = 2,
};

static uint32_t float_to_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static float bits_to_float(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static float sanitize_meter_value(float value)
{
    if (!isfinite(value) || value <= 0.0f)
        return 0.0f;
    return value;
}

static void atomic_store_float(atomic_uint *slot, float value)
{
    atomic_store_explicit(slot, float_to_bits(sanitize_meter_value(value)),
                          memory_order_relaxed);
}

static float atomic_load_float(const atomic_uint *slot)
{
    return bits_to_float(atomic_load_explicit(slot, memory_order_relaxed));
}

static float atomic_exchange_float(atomic_uint *slot, float value)
{
    return bits_to_float(atomic_exchange_explicit(
        slot, float_to_bits(sanitize_meter_value(value)), memory_order_relaxed));
}

static void atomic_publish_peak_max(atomic_uint *slot, float peak)
{
    peak = sanitize_meter_value(peak);
    if (peak <= 0.0f)
        return;

    unsigned int desired = float_to_bits(peak);
    unsigned int observed = atomic_load_explicit(slot, memory_order_relaxed);

    for (unsigned attempt = 0; attempt < VLC2SS_METER_MAX_CAS_ATTEMPTS;
         ++attempt) {
        float observed_peak = bits_to_float(observed);
        if (isfinite(observed_peak) && observed_peak >= peak)
            return;
        if (atomic_compare_exchange_strong_explicit(
                slot, &observed, desired, memory_order_relaxed,
                memory_order_relaxed))
            return;
    }

    float observed_peak = bits_to_float(observed);
    if (!isfinite(observed_peak) || observed_peak < peak)
        atomic_store_explicit(slot, desired, memory_order_relaxed);
}

static uint32_t role_capacity(vlc2ss_meter_role_t role)
{
    switch (role) {
    case VLC2SS_METER_ROLE_INPUT:
        return VLC2SS_MAX_INPUT_CHANNELS;
    case VLC2SS_METER_ROLE_OUTPUT:
        return VLC2SS_OUTPUT_CHANNELS;
    case VLC2SS_METER_ROLE_MONITOR:
        return VLC2SS_MONITOR_CHANNELS;
    default:
        return 0;
    }
}

static uint32_t role_configured_channels(const vlc2ss_meter_source_t *source,
                                         vlc2ss_meter_role_t role)
{
    switch (role) {
    case VLC2SS_METER_ROLE_INPUT:
        return source->input_channels;
    case VLC2SS_METER_ROLE_OUTPUT:
        return source->output_channels;
    case VLC2SS_METER_ROLE_MONITOR:
        return source->monitor_channels;
    default:
        return 0;
    }
}

static vlc2ss_meter_channel_t *role_channels(vlc2ss_meter_source_t *source,
                                             vlc2ss_meter_role_t role)
{
    switch (role) {
    case VLC2SS_METER_ROLE_INPUT:
        return source->input;
    case VLC2SS_METER_ROLE_OUTPUT:
        return source->output;
    case VLC2SS_METER_ROLE_MONITOR:
        return source->monitor;
    default:
        return NULL;
    }
}

static const vlc2ss_meter_channel_t *
role_channels_const(const vlc2ss_meter_source_t *source,
                    vlc2ss_meter_role_t role)
{
    switch (role) {
    case VLC2SS_METER_ROLE_INPUT:
        return source->input;
    case VLC2SS_METER_ROLE_OUTPUT:
        return source->output;
    case VLC2SS_METER_ROLE_MONITOR:
        return source->monitor;
    default:
        return NULL;
    }
}

static void reset_bank(vlc2ss_meter_channel_t *channels, uint32_t count)
{
    for (uint32_t ch = 0; ch < count; ++ch) {
        atomic_store_float(&channels[ch].peak_bits, 0.0f);
        atomic_store_float(&channels[ch].rms_bits, 0.0f);
        atomic_store_explicit(&channels[ch].sample_count, 0,
                              memory_order_relaxed);
        atomic_store_explicit(&channels[ch].finite_count, 0,
                              memory_order_relaxed);
        atomic_store_explicit(&channels[ch].clip_count, 0,
                              memory_order_relaxed);
        atomic_store_explicit(&channels[ch].nonfinite_count, 0,
                              memory_order_relaxed);
        atomic_store_explicit(&channels[ch].clip_latched, false,
                              memory_order_relaxed);
        channels[ch].rms_power = 0.0;
    }
}

int vlc2ss_meter_source_prepare(vlc2ss_meter_source_t *source,
                                const vlc2ss_meter_source_config_t *config)
{
    if (source == NULL || config == NULL || config->sample_rate == 0 ||
        config->input_channels > VLC2SS_MAX_INPUT_CHANNELS ||
        config->output_channels > VLC2SS_OUTPUT_CHANNELS ||
        config->monitor_channels > VLC2SS_MONITOR_CHANNELS)
        return VLC_EGENERIC;

    memset(source, 0, sizeof(*source));
    source->sample_rate = config->sample_rate;
    source->input_channels = config->input_channels;
    source->output_channels = config->output_channels;
    source->monitor_channels = config->monitor_channels;
    atomic_init(&source->generation, 0);

    double tau = config->rms_time_constant_seconds;
    if (!isfinite(tau) || tau <= 0.0)
        tau = 0.300;
    source->rms_alpha = exp(-1.0 / ((double)source->sample_rate * tau));

    vlc2ss_meter_source_reset(source);
    return VLC_SUCCESS;
}

void vlc2ss_meter_source_reset(vlc2ss_meter_source_t *source)
{
    if (source == NULL)
        return;
    reset_bank(source->input, VLC2SS_MAX_INPUT_CHANNELS);
    reset_bank(source->output, VLC2SS_OUTPUT_CHANNELS);
    reset_bank(source->monitor, VLC2SS_MONITOR_CHANNELS);
    atomic_fetch_add_explicit(&source->generation, 1, memory_order_release);
}

void vlc2ss_meter_source_push_buffer(vlc2ss_meter_source_t *source,
                                     vlc2ss_meter_role_t role,
                                     const float *interleaved,
                                     uint32_t first_channel,
                                     uint32_t channel_count,
                                     uint32_t frames)
{
    if (source == NULL || interleaved == NULL || frames == 0 ||
        channel_count == 0)
        return;

    uint32_t configured = role_configured_channels(source, role);
    uint32_t capacity = role_capacity(role);
    vlc2ss_meter_channel_t *channels = role_channels(source, role);
    if (channels == NULL || first_channel >= configured ||
        first_channel >= capacity)
        return;

    uint32_t source_stride = channel_count;
    uint32_t available = configured - first_channel;
    if (available > capacity - first_channel)
        available = capacity - first_channel;
    if (channel_count > available)
        channel_count = available;

    double one_minus_alpha = 1.0 - source->rms_alpha;

    for (uint32_t ch = 0; ch < channel_count; ++ch) {
        vlc2ss_meter_channel_t *channel = &channels[first_channel + ch];
        float peak = 0.0f;
        double power = channel->rms_power;
        uint64_t finite_count = 0;
        uint64_t clip_count = 0;
        uint64_t nonfinite_count = 0;

        for (uint32_t frame = 0; frame < frames; ++frame) {
            float sample = interleaved[(size_t)frame * source_stride + ch];
            if (!isfinite(sample)) {
                nonfinite_count++;
                continue;
            }

            finite_count++;
            float abs_sample = fabsf(sample);
            if (abs_sample > peak)
                peak = abs_sample;
            if (abs_sample >= 1.0f)
                clip_count++;
            power = source->rms_alpha * power +
                    one_minus_alpha * (double)sample * (double)sample;
        }

        channel->rms_power = power;
        atomic_fetch_add_explicit(&channel->sample_count, frames,
                                  memory_order_relaxed);
        atomic_fetch_add_explicit(&channel->finite_count, finite_count,
                                  memory_order_relaxed);
        atomic_fetch_add_explicit(&channel->clip_count, clip_count,
                                  memory_order_relaxed);
        atomic_fetch_add_explicit(&channel->nonfinite_count, nonfinite_count,
                                  memory_order_relaxed);
        atomic_publish_peak_max(&channel->peak_bits, peak);
        atomic_store_float(&channel->rms_bits, (float)sqrt(power));
        if (clip_count > 0)
            atomic_store_explicit(&channel->clip_latched, true,
                                  memory_order_relaxed);
    }
    atomic_fetch_add_explicit(&source->generation, 1, memory_order_release);
}

float vlc2ss_meter_source_pull_peak(vlc2ss_meter_source_t *source,
                                    vlc2ss_meter_role_t role,
                                    uint32_t channel)
{
    if (source == NULL || channel >= role_configured_channels(source, role))
        return 0.0f;
    vlc2ss_meter_channel_t *channels = role_channels(source, role);
    if (channels == NULL)
        return 0.0f;
    return atomic_exchange_float(&channels[channel].peak_bits, 0.0f);
}

float vlc2ss_meter_source_get_rms(vlc2ss_meter_source_t *source,
                                  vlc2ss_meter_role_t role,
                                  uint32_t channel)
{
    if (source == NULL || channel >= role_configured_channels(source, role))
        return 0.0f;
    const vlc2ss_meter_channel_t *channels = role_channels_const(source, role);
    if (channels == NULL)
        return 0.0f;
    return atomic_load_float(&channels[channel].rms_bits);
}

bool vlc2ss_meter_source_pull_clip_flag(vlc2ss_meter_source_t *source,
                                        vlc2ss_meter_role_t role,
                                        uint32_t channel)
{
    if (source == NULL || channel >= role_configured_channels(source, role))
        return false;
    vlc2ss_meter_channel_t *channels = role_channels(source, role);
    if (channels == NULL)
        return false;
    return atomic_exchange_explicit(&channels[channel].clip_latched, false,
                                    memory_order_relaxed);
}

bool vlc2ss_meter_source_pull_level(vlc2ss_meter_source_t *source,
                                    vlc2ss_meter_role_t role,
                                    uint32_t channel,
                                    vlc2ss_telemetry_level_t *level)
{
    if (source == NULL || level == NULL ||
        channel >= role_configured_channels(source, role))
        return false;
    vlc2ss_meter_channel_t *channels = role_channels(source, role);
    if (channels == NULL)
        return false;

    vlc2ss_meter_channel_t *meter = &channels[channel];
    level->sample_peak_linear = atomic_exchange_float(&meter->peak_bits, 0.0f);
    level->rms_linear = atomic_load_float(&meter->rms_bits);
    level->sample_count =
        atomic_load_explicit(&meter->sample_count, memory_order_acquire);
    level->finite_count =
        atomic_load_explicit(&meter->finite_count, memory_order_acquire);
    level->clip_count =
        atomic_load_explicit(&meter->clip_count, memory_order_acquire);
    level->nonfinite_count =
        atomic_load_explicit(&meter->nonfinite_count, memory_order_acquire);
    (void)atomic_exchange_explicit(&meter->clip_latched, false,
                                   memory_order_relaxed);
    return true;
}

uint64_t vlc2ss_meter_source_generation(const vlc2ss_meter_source_t *source)
{
    if (source == NULL)
        return 0;
    return atomic_load_explicit(&source->generation, memory_order_acquire);
}

bool vlc2ss_meter_source_is_lock_free(const vlc2ss_meter_source_t *source)
{
    vlc2ss_meter_source_t scratch;
    if (source == NULL) {
        vlc2ss_meter_source_config_t config = {
            .sample_rate = 48000,
            .input_channels = 1,
            .output_channels = 1,
            .monitor_channels = 1,
            .rms_time_constant_seconds = 0.300,
        };
        if (vlc2ss_meter_source_prepare(&scratch, &config) != VLC_SUCCESS)
            return false;
        source = &scratch;
    }

    return atomic_is_lock_free(&source->input[0].peak_bits) &&
           atomic_is_lock_free(&source->input[0].rms_bits) &&
           atomic_is_lock_free(&source->input[0].sample_count) &&
           atomic_is_lock_free(&source->input[0].finite_count) &&
           atomic_is_lock_free(&source->input[0].clip_count) &&
           atomic_is_lock_free(&source->input[0].nonfinite_count) &&
           atomic_is_lock_free(&source->input[0].clip_latched);
}
