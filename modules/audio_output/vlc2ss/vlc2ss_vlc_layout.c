#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <string.h>

#include "vlc2ss_vlc_layout.h"
#include "vlc2ss_realtime.h"

typedef struct {
    uint32_t bit;
    const char *role;
    const char *label;
    unsigned output_index;
} vlc2ss_vlc_channel_role_t;

static const vlc2ss_vlc_channel_role_t k_vlc_role_order[] = {
    { AOUT_CHAN_LEFT, "frontLeft", "L", 0 },
    { AOUT_CHAN_RIGHT, "frontRight", "R", 1 },
    { AOUT_CHAN_MIDDLELEFT, "middleLeft", "ML", 2 },
    { AOUT_CHAN_MIDDLERIGHT, "middleRight", "MR", 3 },
    { AOUT_CHAN_REARLEFT, "rearLeft", "RL", 4 },
    { AOUT_CHAN_REARRIGHT, "rearRight", "RR", 5 },
    { AOUT_CHAN_REARCENTER, "rearCenter", "RC", 6 },
    { AOUT_CHAN_CENTER, "center", "C", 7 },
    { AOUT_CHAN_LFE, "lfe", "LFE", VLC2SS_SUB_OUTPUT_INDEX },
};

static const vlc2ss_vlc_layout_t k_vlc_layouts[] = {
    { "Mono", "vlc_mono", AOUT_CHAN_CENTER, 1 },
    { "Mono", "vlc_mono_left", AOUT_CHAN_LEFT, 1 },
    { "Mono", "vlc_mono_right", AOUT_CHAN_RIGHT, 1 },
    { "Stereo", "vlc_stereo", AOUT_CHANS_2_0, 2 },
    { "3F", "vlc_3f", AOUT_CHANS_3_0, 3 },
    { "2F1R", "vlc_2f1r", AOUT_CHANS_FRONT | AOUT_CHAN_REARCENTER, 3 },
    { "3F1R", "vlc_3f1r", AOUT_CHANS_3_0 | AOUT_CHAN_REARCENTER, 4 },
    { "2F2R", "vlc_2f2r", AOUT_CHANS_4_0, 4 },
    { "2F2M", "vlc_2f2m", AOUT_CHANS_4_0_MIDDLE, 4 },
    { "3F2R", "vlc_3f2r", AOUT_CHANS_5_0, 5 },
    { "3F2M", "vlc_3f2m", AOUT_CHANS_5_0_MIDDLE, 5 },
    { "Mono/LFE", "vlc_mono_lfe", AOUT_CHAN_CENTER | AOUT_CHAN_LFE, 2 },
    { "Stereo/LFE", "vlc_stereo_lfe", AOUT_CHANS_2_1, 3 },
    { "3F/LFE", "vlc_3f_lfe", AOUT_CHANS_3_1, 4 },
    { "2F1R/LFE", "vlc_2f1r_lfe",
      AOUT_CHANS_FRONT | AOUT_CHAN_REARCENTER | AOUT_CHAN_LFE, 4 },
    { "3F1R/LFE", "vlc_3f1r_lfe",
      AOUT_CHANS_3_0 | AOUT_CHAN_REARCENTER | AOUT_CHAN_LFE, 5 },
    { "2F2R/LFE", "vlc_2f2r_lfe", AOUT_CHANS_4_1, 5 },
    { "2F2M/LFE", "vlc_2f2m_lfe", AOUT_CHANS_4_0_MIDDLE | AOUT_CHAN_LFE, 5 },
    { "3F2R/LFE", "vlc_3f2r_lfe", AOUT_CHANS_5_1, 6 },
    { "3F3R/LFE", "vlc_3f3r_lfe",
      AOUT_CHANS_5_1 | AOUT_CHAN_REARCENTER, 7 },
    { "3F2M/LFE", "vlc_3f2m_lfe", AOUT_CHANS_5_0_MIDDLE | AOUT_CHAN_LFE, 6 },
    { "2F2M2R", "vlc_2f2m2r", AOUT_CHANS_6_0, 6 },
    { "3F2M2R", "vlc_3f2m2r", AOUT_CHANS_7_0, 7 },
    { "3F2M2R/LFE", "vlc_3f2m2r_lfe", AOUT_CHANS_7_1, 8 },
    { "3F2M1R/LFE", "vlc_3f2m1r_lfe", AOUT_CHANS_6_1_MIDDLE, 7 },
    { "3F2M3R/LFE", "vlc_3f2m3r_lfe", AOUT_CHANS_8_1, 9 },
};

size_t vlc2ss_vlc_layout_count(void)
{
    return ARRAY_SIZE(k_vlc_layouts);
}

const vlc2ss_vlc_layout_t *vlc2ss_vlc_layout_at(size_t index)
{
    return index < ARRAY_SIZE(k_vlc_layouts) ? &k_vlc_layouts[index] : NULL;
}

const vlc2ss_vlc_layout_t *vlc2ss_vlc_layout_find(uint32_t mask,
                                                  unsigned channel_count)
{
    for (size_t i = 0; i < ARRAY_SIZE(k_vlc_layouts); ++i)
        if (k_vlc_layouts[i].mask == mask &&
            k_vlc_layouts[i].channel_count == channel_count)
            return &k_vlc_layouts[i];
    return NULL;
}

const vlc2ss_vlc_layout_t *vlc2ss_vlc_layout_find_by_renderer_id(
    const char *renderer_id)
{
    if (renderer_id == NULL)
        return NULL;
    for (size_t i = 0; i < ARRAY_SIZE(k_vlc_layouts); ++i)
        if (!strcmp(k_vlc_layouts[i].renderer_id, renderer_id))
            return &k_vlc_layouts[i];
    return NULL;
}

unsigned vlc2ss_vlc_layout_mask_channel_count(uint32_t mask)
{
    unsigned count = 0;
    for (size_t i = 0; i < ARRAY_SIZE(k_vlc_role_order); ++i)
        if (mask & k_vlc_role_order[i].bit)
            ++count;
    return count;
}

unsigned vlc2ss_vlc_layout_order(uint32_t mask, uint32_t *order,
                                 size_t order_cap)
{
    unsigned count = 0;
    for (size_t i = 0; i < ARRAY_SIZE(k_vlc_role_order); ++i) {
        if ((mask & k_vlc_role_order[i].bit) == 0)
            continue;
        if (order != NULL && count < order_cap)
            order[count] = k_vlc_role_order[i].bit;
        ++count;
    }
    return count;
}

static const vlc2ss_vlc_channel_role_t *find_role(uint32_t channel_bit)
{
    for (size_t i = 0; i < ARRAY_SIZE(k_vlc_role_order); ++i)
        if (k_vlc_role_order[i].bit == channel_bit)
            return &k_vlc_role_order[i];
    return NULL;
}

const char *vlc2ss_vlc_layout_role(uint32_t channel_bit)
{
    const vlc2ss_vlc_channel_role_t *role = find_role(channel_bit);
    return role != NULL ? role->role : NULL;
}

const char *vlc2ss_vlc_layout_label(uint32_t channel_bit)
{
    const vlc2ss_vlc_channel_role_t *role = find_role(channel_bit);
    return role != NULL ? role->label : NULL;
}

unsigned vlc2ss_vlc_layout_output_index(uint32_t channel_bit)
{
    const vlc2ss_vlc_channel_role_t *role = find_role(channel_bit);
    return role != NULL ? role->output_index : 0;
}

bool vlc2ss_vlc_layout_is_lfe(uint32_t channel_bit)
{
    return channel_bit == AOUT_CHAN_LFE;
}

const char *vlc2ss_vlc_layout_select_renderer(
    const audio_sample_format_t *fmt, unsigned input_channels,
    char *buf, size_t buflen, char *why, size_t whylen)
{
    if (fmt == NULL || buf == NULL || buflen == 0)
        return NULL;

    if (fmt->channel_type == AUDIO_CHANNEL_TYPE_AMBISONICS) {
        snprintf(why, whylen,
                 "Ambisonics requires VLC spatialaudio conversion before VLC2SS bitmap renderer selection");
        return NULL;
    }
    if (fmt->channel_type != AUDIO_CHANNEL_TYPE_BITMAP) {
        snprintf(why, whylen,
                 "unsupported VLC channel type %d; bitmap PCM is required",
                 fmt->channel_type);
        return NULL;
    }

    const uint32_t mask = fmt->i_physical_channels;
    const unsigned mask_channels = vlc2ss_vlc_layout_mask_channel_count(mask);
    if (mask_channels != input_channels) {
        snprintf(why, whylen,
                 "VLC channel count mismatch: input_channels=%u mask=0x%x has %u mapped channel(s)",
                 input_channels, mask, mask_channels);
        return NULL;
    }

    const vlc2ss_vlc_layout_t *layout =
        vlc2ss_vlc_layout_find(mask, input_channels);
    if (layout == NULL) {
        snprintf(why, whylen,
                 "Unknown-chan-mask / unsupported VLC mask: %u channel(s), mask=0x%x",
                 input_channels, mask);
        return NULL;
    }

    snprintf(buf, buflen, "%s", layout->renderer_id);
    return buf;
}
