#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <string.h>
#include <vlc_common.h>
#include <vlc_aout.h>

#include "vlc2ss_channelmap.h"
#include "vlc2ss_vlc_layout.h"

static uint32_t role_to_vlc_chan(const char *role, uint32_t mask)
{
    if (role == NULL)
        return 0;
    if (!strcmp(role, "frontLeft"))
        return AOUT_CHAN_LEFT;
    if (!strcmp(role, "frontRight"))
        return AOUT_CHAN_RIGHT;
    if (!strcmp(role, "center"))
        return AOUT_CHAN_CENTER;
    if (!strcmp(role, "lfe"))
        return AOUT_CHAN_LFE;
    if (!strcmp(role, "middleLeft"))
        return AOUT_CHAN_MIDDLELEFT;
    if (!strcmp(role, "middleRight"))
        return AOUT_CHAN_MIDDLERIGHT;
    if (!strcmp(role, "sideLeft")) {
        if ((mask & AOUT_CHAN_MIDDLELEFT) == 0 && (mask & AOUT_CHAN_REARLEFT))
            return AOUT_CHAN_REARLEFT;
        return AOUT_CHAN_MIDDLELEFT;
    }
    if (!strcmp(role, "sideRight")) {
        if ((mask & AOUT_CHAN_MIDDLERIGHT) == 0 && (mask & AOUT_CHAN_REARRIGHT))
            return AOUT_CHAN_REARRIGHT;
        return AOUT_CHAN_MIDDLERIGHT;
    }
    if (!strcmp(role, "rearLeft")) {
        if ((mask & AOUT_CHAN_REARLEFT) == 0 && (mask & AOUT_CHAN_MIDDLELEFT))
            return AOUT_CHAN_MIDDLELEFT;
        return AOUT_CHAN_REARLEFT;
    }
    if (!strcmp(role, "rearRight")) {
        if ((mask & AOUT_CHAN_REARRIGHT) == 0 && (mask & AOUT_CHAN_MIDDLERIGHT))
            return AOUT_CHAN_MIDDLERIGHT;
        return AOUT_CHAN_REARRIGHT;
    }
    if (!strcmp(role, "rearCenter"))
        return AOUT_CHAN_REARCENTER;
    return 0;
}

static bool order_contains(const uint32_t *order, unsigned count, uint32_t chan)
{
    for (unsigned i = 0; i < count; ++i)
        if (order[i] == chan)
            return true;
    return false;
}

int vlc2ss_channelmap_Init(vlc2ss_channelmap_t *map,
                           const audio_sample_format_t *fmt,
                           const vlc2ss_renderer_spec_t *spec)
{
    memset(map, 0, sizeof(*map));
    map->channels = spec->channel_count;
    map->identity = true;
    if (spec->channel_count > VLC2SS_MAX_INPUT_CHANNELS)
        return VLC_EGENERIC;

    uint32_t renderer_order[VLC2SS_MAX_INPUT_CHANNELS + 1] = { 0 };
    bool all_standard = true;
    for (unsigned i = 0; i < spec->channel_count; ++i) {
        renderer_order[i] = role_to_vlc_chan(spec->channels[i].role,
                                             fmt->i_physical_channels);
        if (renderer_order[i] == 0)
            all_standard = false;
    }

    if (!all_standard) {
        for (unsigned i = 0; i < spec->channel_count; ++i)
            map->src_for_renderer[i] = i;
        return VLC_SUCCESS;
    }

    if (vlc2ss_vlc_layout_mask_channel_count(fmt->i_physical_channels) !=
        spec->channel_count)
        return VLC_EGENERIC;
    for (size_t i = 0; pi_vlc_chan_order_wg4[i] != 0; ++i) {
        uint32_t chan = pi_vlc_chan_order_wg4[i];
        if ((fmt->i_physical_channels & chan) &&
            !order_contains(renderer_order, spec->channel_count, chan))
            return VLC_EGENERIC;
    }

    uint8_t table[VLC2SS_MAX_INPUT_CHANNELS] = { 0 };
    aout_CheckChannelReorder(NULL, renderer_order, fmt->i_physical_channels,
                             table);
    for (unsigned src = 0; src < spec->channel_count; ++src) {
        unsigned renderer_ch = table[src];
        if (renderer_ch >= spec->channel_count)
            return VLC_EGENERIC;
        map->src_for_renderer[renderer_ch] = src;
        if (renderer_ch != src)
            map->identity = false;
    }
    return VLC_SUCCESS;
}

void vlc2ss_channelmap_Apply(const vlc2ss_channelmap_t *map,
                             float *dst, const float *src, unsigned frames)
{
    if (map->identity) {
        if (dst != src)
            memcpy(dst, src, (size_t)frames * map->channels * sizeof(float));
        return;
    }
    for (unsigned frame = 0; frame < frames; ++frame) {
        for (unsigned ch = 0; ch < map->channels; ++ch)
            dst[(size_t)frame * map->channels + ch] =
                src[(size_t)frame * map->channels + map->src_for_renderer[ch]];
    }
}

const char *vlc2ss_channelmap_select_renderer(const audio_sample_format_t *fmt,
                                              unsigned input_channels,
                                              char *buf, size_t buflen,
                                              char *why, size_t whylen)
{
    return vlc2ss_vlc_layout_select_renderer(fmt, input_channels, buf,
                                             buflen, why, whylen);
}
