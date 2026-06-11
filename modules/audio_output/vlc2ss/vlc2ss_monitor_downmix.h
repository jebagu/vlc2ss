#ifndef VLC2SS_MONITOR_DOWNMIX_H
#define VLC2SS_MONITOR_DOWNMIX_H

#include <stdint.h>

#define VLC2SS_MONITOR_DOWNMIX_POLICY "dolby-loro-minus3db-v1"

void vlc2ss_monitor_downmix_stereo_f32(float *out_stereo,
                                       const float *input,
                                       uint32_t input_channels,
                                       uint32_t physical_channels,
                                       uint32_t frames);

#endif
