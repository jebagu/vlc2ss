#ifndef VLC2SS_RENDERER_LOADER_H
#define VLC2SS_RENDERER_LOADER_H

#include <stdbool.h>
#include <stddef.h>

#include "vlc2ss_realtime.h"

typedef struct {
    unsigned output_index;
    float gain;
} vlc2ss_kernel_gain_t;

typedef struct {
    unsigned index;
    char *label;
    char *role;
    bool lfe;
} vlc2ss_renderer_channel_t;

typedef struct {
    unsigned channel_index;
    float gain;
} vlc2ss_bass_input_t;

typedef struct {
    unsigned channel_index;
    bool lfe;
    vlc2ss_kernel_gain_t *gains;
    size_t gain_count;
} vlc2ss_kernel_column_t;

typedef struct vlc2ss_target_topology {
    char *id;
    unsigned full_range_outputs;
    unsigned lfe_output_index;
} vlc2ss_target_topology_t;

typedef struct vlc2ss_renderer_spec {
    char *layout;
    char *display_name;
    char *family;
    bool parametric;
    unsigned channel_count;
    unsigned output_count;
    unsigned lfe_output_index;
    vlc2ss_renderer_channel_t *channels;
    vlc2ss_kernel_column_t *columns;
    double lowpass_hz;
    double slope_db_per_oct;
    double lfe_gain_db;
    vlc2ss_bass_input_t *full_range_bass;
    size_t full_range_bass_count;
    vlc2ss_bass_input_t *lfe_bass;
    size_t lfe_bass_count;
} vlc2ss_renderer_spec_t;

typedef struct {
    char *renderer_root;
    char *target_path;
    char *renderer_id;
    unsigned stereo_angle_degrees;
    bool debug;
} vlc2ss_renderer_load_config_t;

int vlc2ss_renderer_load_target(const char *path,
                                vlc2ss_target_topology_t **out);

int vlc2ss_renderer_load_spec(const vlc2ss_renderer_load_config_t *cfg,
                              vlc2ss_renderer_spec_t **out);

void vlc2ss_renderer_spec_destroy(vlc2ss_renderer_spec_t *spec);
void vlc2ss_target_topology_destroy(vlc2ss_target_topology_t *topology);

#endif
