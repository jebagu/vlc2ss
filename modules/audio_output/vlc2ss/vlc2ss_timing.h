#ifndef VLC2SS_TIMING_H
#define VLC2SS_TIMING_H

#include <stdbool.h>
#include <stdint.h>
#include <vlc_aout.h>
#include "vlc2ss_backend.h"

typedef struct {
    vlc_tick_t first_pts;
    vlc_tick_t first_play_date;
    vlc_tick_t last_timing_report_date;
    vlc_tick_t paused_date;
    vlc_tick_t backend_latency_ticks;
    uint64_t frames_accepted_since_flush;
    uint64_t timing_report_count;
    bool has_first_play;
    bool paused;
    bool drained;
} vlc2ss_timing_t;

void vlc2ss_timing_Init(vlc2ss_timing_t *timing);
void vlc2ss_timing_Reset(vlc2ss_timing_t *timing);
void vlc2ss_timing_SetLatency(vlc2ss_timing_t *timing, double seconds);
void vlc2ss_timing_OnPause(vlc2ss_timing_t *timing, bool paused, vlc_tick_t date);
void vlc2ss_timing_OnDrain(vlc2ss_timing_t *timing);
void vlc2ss_timing_AfterWrite(audio_output_t *aout, vlc2ss_timing_t *timing,
                              const block_t *block, vlc_tick_t chunk_date,
                              unsigned frames, unsigned sample_rate);
uint64_t vlc2ss_timing_ReportCount(const vlc2ss_timing_t *timing);

#endif
