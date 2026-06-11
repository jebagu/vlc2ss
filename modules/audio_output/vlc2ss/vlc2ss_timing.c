#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <vlc_common.h>

#include "vlc2ss_timing.h"
#include "vlc2ss_vlc_compat.h"

void vlc2ss_timing_Init(vlc2ss_timing_t *timing)
{
    vlc2ss_timing_Reset(timing);
    timing->backend_latency_ticks = 0;
}

void vlc2ss_timing_Reset(vlc2ss_timing_t *timing)
{
    timing->first_pts = VLC_TICK_INVALID;
    timing->first_play_date = VLC_TICK_INVALID;
    timing->last_timing_report_date = VLC_TICK_INVALID;
    timing->paused_date = VLC_TICK_INVALID;
    timing->frames_accepted_since_flush = 0;
    timing->timing_report_count = 0;
    timing->has_first_play = false;
    timing->paused = false;
    timing->drained = false;
}

void vlc2ss_timing_SetLatency(vlc2ss_timing_t *timing, double seconds)
{
    timing->backend_latency_ticks = seconds > 0.0 ? vlc_tick_from_sec(seconds) : 0;
}

void vlc2ss_timing_OnPause(vlc2ss_timing_t *timing, bool paused, vlc_tick_t date)
{
    if (paused) {
        timing->paused = true;
        timing->paused_date = date;
        return;
    }
    if (timing->paused && timing->paused_date != VLC_TICK_INVALID &&
        timing->first_play_date != VLC_TICK_INVALID)
        timing->first_play_date += date - timing->paused_date;
    timing->paused = false;
    timing->paused_date = VLC_TICK_INVALID;
}

void vlc2ss_timing_OnDrain(vlc2ss_timing_t *timing)
{
    timing->drained = true;
}

void vlc2ss_timing_AfterWrite(audio_output_t *aout, vlc2ss_timing_t *timing,
                              const block_t *block, vlc_tick_t chunk_date,
                              unsigned frames, unsigned sample_rate)
{
    if (timing->paused || timing->drained)
        return;

    if (!timing->has_first_play) {
        timing->first_play_date = chunk_date;
        timing->first_pts = block != NULL ? block->i_pts : chunk_date;
        timing->has_first_play = true;
    }

    timing->frames_accepted_since_flush += frames;

    vlc_tick_t now = vlc_tick_now();
    if (timing->last_timing_report_date == VLC_TICK_INVALID) {
        timing->last_timing_report_date = now;
        timing->timing_report_count++;
        vlc_tick_t audio_pts = block != NULL ? block->i_pts : chunk_date;
        if (audio_pts == VLC_TICK_INVALID)
            audio_pts = chunk_date;
        (void)aout;
        (void)audio_pts;
        return;
    }

    if (now < timing->first_play_date)
        return;
    if (now - timing->last_timing_report_date < VLC_TICK_FROM_SEC(1))
        return;

    (void) sample_rate;
    timing->last_timing_report_date = now;
    timing->timing_report_count++;
    vlc_tick_t audio_pts = now - timing->first_play_date + timing->first_pts;
    (void)aout;
    (void)audio_pts;
}

uint64_t vlc2ss_timing_ReportCount(const vlc2ss_timing_t *timing)
{
    return timing != NULL ? timing->timing_report_count : 0;
}
