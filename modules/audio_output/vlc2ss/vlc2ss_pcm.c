#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdint.h>
#include <vlc_common.h>
#include <vlc_fourcc.h>

#include "vlc2ss_pcm.h"

int vlc2ss_pcm_bytes_per_sample(vlc_fourcc_t fourcc, unsigned *bytes)
{
    if (bytes == NULL)
        return VLC_EGENERIC;
    switch (fourcc) {
        case VLC_CODEC_FL32:
        case VLC_CODEC_S32N:
            *bytes = 4;
            return VLC_SUCCESS;
        case VLC_CODEC_S16N:
            *bytes = 2;
            return VLC_SUCCESS;
        default:
            return VLC_EGENERIC;
    }
}

int vlc2ss_pcm_to_f32_interleaved(float *dst, const void *src,
                                  unsigned frames, unsigned channels,
                                  vlc_fourcc_t src_format)
{
    const size_t count = (size_t)frames * channels;
    switch (src_format) {
        case VLC_CODEC_FL32:
            if (dst != src)
                memcpy(dst, src, count * sizeof(float));
            return VLC_SUCCESS;
        case VLC_CODEC_S16N: {
            const int16_t *in = src;
            for (size_t i = 0; i < count; ++i)
                dst[i] = (float)in[i] / 32768.0f;
            return VLC_SUCCESS;
        }
        case VLC_CODEC_S32N: {
            const int32_t *in = src;
            for (size_t i = 0; i < count; ++i)
                dst[i] = (float)((double)in[i] / 2147483648.0);
            return VLC_SUCCESS;
        }
        default:
            return VLC_EGENERIC;
    }
}
