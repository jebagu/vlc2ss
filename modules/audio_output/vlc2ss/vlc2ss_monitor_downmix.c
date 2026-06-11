#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stddef.h>
#include <vlc_common.h>
#include <vlc_aout.h>

#include "vlc2ss_monitor_downmix.h"
#include "vlc2ss_realtime.h"

#define VLC2SS_MINUS_3DB 0.7071067811865476f

static int channel_index(uint32_t physical_channels, uint32_t channel)
{
    unsigned index = 0;
    for (size_t i = 0; pi_vlc_chan_order_wg4[i] != 0; ++i) {
        uint32_t current = pi_vlc_chan_order_wg4[i];
        if ((physical_channels & current) == 0)
            continue;
        if (current == channel)
            return (int)index;
        ++index;
    }
    return -1;
}

static float channel_sample(const float *src, uint32_t input_channels, int index)
{
    if (index < 0 || (uint32_t)index >= input_channels)
        return 0.0f;
    return src[index];
}

static bool has_channel(uint32_t physical_channels, uint32_t channel)
{
    return (physical_channels & channel) != 0;
}

// RT-safe: yes
// Policy: dolby-loro-minus3db-v1, Lo/Ro speaker monitor, not Lt/Rt matrix.
// Allocates: no
// Blocks: no
// Called from audio thread: yes
// Max work: O(frames * input_channels), with fixed channel lookup outside loop.
// LFE is intentionally excluded by only summing left, right, center, and
// same-side surround channels.
void vlc2ss_monitor_downmix_stereo_f32(float *out_stereo,
                                       const float *input,
                                       uint32_t input_channels,
                                       uint32_t physical_channels,
                                       uint32_t frames)
{
    if (out_stereo == NULL || input == NULL || input_channels == 0)
        return;

    const bool layout_known = physical_channels != 0;
    const bool has_left = has_channel(physical_channels, AOUT_CHAN_LEFT);
    const bool has_right = has_channel(physical_channels, AOUT_CHAN_RIGHT);
    const bool has_center = has_channel(physical_channels, AOUT_CHAN_CENTER);
    const bool has_middle_left = has_channel(physical_channels,
                                             AOUT_CHAN_MIDDLELEFT);
    const bool has_middle_right = has_channel(physical_channels,
                                              AOUT_CHAN_MIDDLERIGHT);
    const bool has_rear_left = has_channel(physical_channels,
                                           AOUT_CHAN_REARLEFT);
    const bool has_rear_right = has_channel(physical_channels,
                                            AOUT_CHAN_REARRIGHT);

    const int left_index = channel_index(physical_channels, AOUT_CHAN_LEFT);
    const int right_index = channel_index(physical_channels, AOUT_CHAN_RIGHT);
    const int center_index = channel_index(physical_channels, AOUT_CHAN_CENTER);
    const int middle_left_index = channel_index(physical_channels,
                                                AOUT_CHAN_MIDDLELEFT);
    const int middle_right_index = channel_index(physical_channels,
                                                 AOUT_CHAN_MIDDLERIGHT);
    const int rear_left_index = channel_index(physical_channels,
                                              AOUT_CHAN_REARLEFT);
    const int rear_right_index = channel_index(physical_channels,
                                               AOUT_CHAN_REARRIGHT);

    for (uint32_t frame = 0; frame < frames; ++frame) {
        const float *src = input + (size_t)frame * input_channels;
        float *dst = out_stereo + (size_t)frame * VLC2SS_MONITOR_CHANNELS;
        if (input_channels == 1) {
            dst[0] = src[0];
            dst[1] = src[0];
        } else if (!layout_known) {
            dst[0] = src[0];
            dst[1] = src[1];
        } else {
            float lo = 0.0f;
            float ro = 0.0f;

            if (has_left)
                lo += channel_sample(src, input_channels, left_index);
            if (has_right)
                ro += channel_sample(src, input_channels, right_index);
            if (has_center) {
                const float center = channel_sample(src, input_channels,
                                                    center_index) *
                    VLC2SS_MINUS_3DB;
                lo += center;
                ro += center;
            }
            if (has_middle_left)
                lo += channel_sample(src, input_channels, middle_left_index) *
                    VLC2SS_MINUS_3DB;
            if (has_rear_left)
                lo += channel_sample(src, input_channels, rear_left_index) *
                    VLC2SS_MINUS_3DB;
            if (has_middle_right)
                ro += channel_sample(src, input_channels, middle_right_index) *
                    VLC2SS_MINUS_3DB;
            if (has_rear_right)
                ro += channel_sample(src, input_channels, rear_right_index) *
                    VLC2SS_MINUS_3DB;

            dst[0] = lo;
            dst[1] = ro;
        }
    }
}
