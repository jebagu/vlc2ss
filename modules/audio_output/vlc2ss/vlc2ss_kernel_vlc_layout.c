#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <string.h>
#include <vlc_aout.h>
#include <vlc_common.h>

#include "vlc2ss_kernel_vlc_layout.h"

static const struct {
    uint32_t bit;
    const char *role;
} wg4_roles[] = {
    { AOUT_CHAN_LEFT, "L" },
    { AOUT_CHAN_RIGHT, "R" },
    { AOUT_CHAN_MIDDLELEFT, "middle-left" },
    { AOUT_CHAN_MIDDLERIGHT, "middle-right" },
    { AOUT_CHAN_REARLEFT, "rear-left" },
    { AOUT_CHAN_REARRIGHT, "rear-right" },
    { AOUT_CHAN_REARCENTER, "rear-center" },
    { AOUT_CHAN_CENTER, "C" },
    { AOUT_CHAN_LFE, "LFE" },
};

static int roles_from_mask(uint32_t mask, const char *layout_name,
                           vlc2ss_kernel_vlc_layout_t *out,
                           char *err, size_t errlen)
{
    memset(out, 0, sizeof(*out));
    snprintf(out->layout_name, sizeof(out->layout_name), "%s", layout_name);
    for (size_t i = 0; i < ARRAY_SIZE(wg4_roles); ++i) {
        if ((mask & wg4_roles[i].bit) == 0)
            continue;
        if (out->count >= VLC2SS_KERNEL_MAX_INPUT_ROLES) {
            snprintf(err, errlen, "too many VLC input roles for %s", layout_name);
            return VLC_EGENERIC;
        }
        snprintf(out->roles[out->count], sizeof(out->roles[out->count]),
                 "%s", wg4_roles[i].role);
        ++out->count;
    }
    if (out->count == 0) {
        snprintf(err, errlen, "VLC layout %s has no mapped roles", layout_name);
        return VLC_EGENERIC;
    }
    return VLC_SUCCESS;
}

int vlc2ss_kernel_vlc_layout_from_format(const audio_sample_format_t *fmt,
                                     vlc2ss_kernel_vlc_layout_t *out,
                                     char *err, size_t errlen)
{
    if (fmt == NULL || out == NULL) {
        snprintf(err, errlen, "missing VLC audio format");
        return VLC_EGENERIC;
    }
    if (fmt->channel_type == AUDIO_CHANNEL_TYPE_AMBISONICS) {
        snprintf(err, errlen, "Ambisonics is not supported by static VLC2SS kernels");
        return VLC_EGENERIC;
    }

    const char *name = aout_FormatPrintChannels(fmt);
    if (name == NULL || !strcmp(name, "Unknown-chan-mask")) {
        snprintf(err, errlen, "Unknown-chan-mask requires an explicit input role map");
        return VLC_EGENERIC;
    }
    return roles_from_mask(fmt->i_physical_channels, name, out, err, errlen);
}

int vlc2ss_kernel_vlc_layout_from_name(const char *layout_name,
                                   vlc2ss_kernel_vlc_layout_t *out,
                                   char *err, size_t errlen)
{
    if (layout_name == NULL || out == NULL) {
        snprintf(err, errlen, "missing VLC layout name");
        return VLC_EGENERIC;
    }

    static const struct {
        const char *name;
        uint32_t mask;
    } layouts[] = {
        { "Mono", AOUT_CHAN_CENTER },
        { "Stereo", AOUT_CHANS_2_0 },
        { "3F", AOUT_CHANS_3_0 },
        { "2F1R", AOUT_CHANS_2_0 | AOUT_CHAN_REARCENTER },
        { "3F1R", AOUT_CHANS_3_0 | AOUT_CHAN_REARCENTER },
        { "2F2R", AOUT_CHANS_2_0 | AOUT_CHANS_REAR },
        { "2F2M", AOUT_CHANS_2_0 | AOUT_CHANS_MIDDLE },
        { "3F2R", AOUT_CHANS_5_0 },
        { "3F2M", AOUT_CHANS_5_0_MIDDLE },
        { "Stereo/LFE", AOUT_CHANS_2_0 | AOUT_CHAN_LFE },
        { "3F/LFE", AOUT_CHANS_3_1 },
        { "2F1R/LFE", AOUT_CHANS_2_0 | AOUT_CHAN_REARCENTER | AOUT_CHAN_LFE },
        { "3F1R/LFE", AOUT_CHANS_3_0 | AOUT_CHAN_REARCENTER | AOUT_CHAN_LFE },
        { "2F2R/LFE", AOUT_CHANS_4_1 },
        { "2F2M/LFE", AOUT_CHANS_4_0_MIDDLE | AOUT_CHAN_LFE },
        { "3F2R/LFE", AOUT_CHANS_5_1 },
        { "3F3R/LFE", AOUT_CHANS_5_1 | AOUT_CHAN_REARCENTER },
        { "3F2M/LFE", AOUT_CHANS_5_0_MIDDLE | AOUT_CHAN_LFE },
        { "2F2M2R", AOUT_CHANS_2_0 | AOUT_CHANS_MIDDLE | AOUT_CHANS_REAR },
        { "3F2M2R", AOUT_CHANS_7_0 },
        { "3F2M2R/LFE", AOUT_CHANS_7_1 },
        { "3F2M1R/LFE", AOUT_CHANS_3_0 | AOUT_CHANS_MIDDLE |
                            AOUT_CHAN_REARCENTER | AOUT_CHAN_LFE },
        { "3F2M3R/LFE", AOUT_CHANS_8_1 },
    };

    for (size_t i = 0; i < ARRAY_SIZE(layouts); ++i)
        if (!strcmp(layout_name, layouts[i].name))
            return roles_from_mask(layouts[i].mask, layouts[i].name, out,
                                   err, errlen);

    if (!strcmp(layout_name, "Unknown-chan-mask")) {
        snprintf(err, errlen, "Unknown-chan-mask requires an explicit input role map");
        return VLC_EGENERIC;
    }
    snprintf(err, errlen, "unsupported VLC layout name: %s", layout_name);
    return VLC_EGENERIC;
}
