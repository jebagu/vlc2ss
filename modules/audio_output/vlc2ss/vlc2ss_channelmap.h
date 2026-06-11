#ifndef VLC2SS_CHANNELMAP_H
#define VLC2SS_CHANNELMAP_H

#include <stdbool.h>
#include <vlc_common.h>
#include <vlc_aout.h>
#include "vlc2ss_renderer_loader.h"

typedef struct {
    unsigned channels;
    bool identity;
    unsigned src_for_renderer[VLC2SS_MAX_INPUT_CHANNELS];
} vlc2ss_channelmap_t;

int vlc2ss_channelmap_Init(vlc2ss_channelmap_t *map,
                           const audio_sample_format_t *fmt,
                           const vlc2ss_renderer_spec_t *spec);
void vlc2ss_channelmap_Apply(const vlc2ss_channelmap_t *map,
                             float *dst, const float *src, unsigned frames);
const char *vlc2ss_channelmap_select_renderer(const audio_sample_format_t *fmt,
                                              unsigned input_channels,
                                              char *buf, size_t buflen,
                                              char *why, size_t whylen);

#endif
