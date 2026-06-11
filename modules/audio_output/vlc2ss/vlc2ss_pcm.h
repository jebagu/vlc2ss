#ifndef VLC2SS_PCM_H
#define VLC2SS_PCM_H

#include <stddef.h>
#include <vlc_common.h>

int vlc2ss_pcm_bytes_per_sample(vlc_fourcc_t fourcc, unsigned *bytes);
int vlc2ss_pcm_to_f32_interleaved(float *dst, const void *src,
                                  unsigned frames, unsigned channels,
                                  vlc_fourcc_t src_format);

#endif
