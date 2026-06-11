#ifndef VLC2SS_RENDERER_H
#define VLC2SS_RENDERER_H

#include <stdbool.h>

typedef struct vlc2ss_renderer vlc2ss_renderer_t;

typedef struct {
    const char *renderer_id;
    const char *renderer_root;
    const char *target_topology_path;
    unsigned input_channels;
    unsigned output_channels;
    unsigned sample_rate;
    unsigned max_block_frames;
    unsigned stereo_angle_degrees;
    double declared_latency_seconds;
    bool debug;
} vlc2ss_renderer_config_t;

int vlc2ss_renderer_create(const vlc2ss_renderer_config_t *config,
                           vlc2ss_renderer_t **out_renderer);

int vlc2ss_renderer_process_f32_interleaved(vlc2ss_renderer_t *renderer,
                                            const float *input,
                                            unsigned frames,
                                            float *output_30_1);

void vlc2ss_renderer_reset(vlc2ss_renderer_t *renderer);
void vlc2ss_renderer_destroy(vlc2ss_renderer_t *renderer);

const char *vlc2ss_renderer_id(const vlc2ss_renderer_t *renderer);
unsigned vlc2ss_renderer_input_channels(const vlc2ss_renderer_t *renderer);

#endif
