#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <math.h>
#include <vlc_common.h>

#ifndef M_PI
# define M_PI 3.14159265358979323846
#endif

#include "vlc2ss_bass.h"

int vlc2ss_bass_lowpass_Init(vlc2ss_bass_lowpass_t *lp, double freq_hz,
                             double slope_db_per_oct, unsigned sample_rate)
{
    if (lp == NULL || freq_hz <= 0.0 || sample_rate == 0)
        return VLC_EGENERIC;
    if (fabs(slope_db_per_oct - 12.0) > 0.01)
        return VLC_EGENERIC;

    const double dt = 1.0 / (double)sample_rate;
    const double rc = 1.0 / (2.0 * M_PI * freq_hz);
    lp->a = dt / (rc + dt);
    lp->z1 = 0.0f;
    lp->z2 = 0.0f;
    return VLC_SUCCESS;
}

float vlc2ss_bass_lowpass_Process(vlc2ss_bass_lowpass_t *lp, float x)
{
    lp->z1 += (float)(lp->a * (double)(x - lp->z1));
    lp->z2 += (float)(lp->a * (double)(lp->z1 - lp->z2));
    return lp->z2;
}

void vlc2ss_bass_lowpass_Reset(vlc2ss_bass_lowpass_t *lp)
{
    if (lp == NULL)
        return;
    lp->z1 = 0.0f;
    lp->z2 = 0.0f;
}
