#ifndef VLC2SS_BASS_H
#define VLC2SS_BASS_H

#include <stdbool.h>

typedef struct {
    double a;
    float z1;
    float z2;
} vlc2ss_bass_lowpass_t;

int vlc2ss_bass_lowpass_Init(vlc2ss_bass_lowpass_t *lp, double freq_hz,
                             double slope_db_per_oct, unsigned sample_rate);
float vlc2ss_bass_lowpass_Process(vlc2ss_bass_lowpass_t *lp, float x);
void vlc2ss_bass_lowpass_Reset(vlc2ss_bass_lowpass_t *lp);

#endif
