#ifndef VLC2SS_CONFIG_H
#define VLC2SS_CONFIG_H

#include <stdbool.h>
#include <vlc_common.h>

typedef struct {
    char *renderer_id;
    char *renderer_root;
    char *target_path;
    char *kernel_path;
    char *output_name;
    char *output_file;
    char *active_profile_path;
    bool active_profile_path_explicit;
    bool active_profile_loaded;
    char *production_coreaudio_device_uid;
    char *production_coreaudio_device_name_snapshot;
    unsigned production_output_channel_start;
    unsigned production_output_channel_count;
    bool coreaudio_output_enabled;
    bool monitor_enabled;
    bool monitor_physical_output_enabled;
    char *monitor_coreaudio_device_uid;
    char *monitor_coreaudio_device_name_snapshot;
    unsigned monitor_output_channel_start;
    unsigned monitor_output_channel_count;
    char *monitor_downmix_policy;
    bool latency_auto;
    double latency_seconds;
    bool debug;
    bool dump_input_pcm;
    bool dump_rendered_pcm;
    unsigned max_block_frames;
    unsigned stereo_angle_degrees;
} vlc2ss_config_t;

int vlc2ss_config_read(vlc_object_t *obj, vlc2ss_config_t *cfg);
int vlc2ss_config_reload_active_profile(vlc_object_t *obj,
                                         vlc2ss_config_t *cfg,
                                         bool *changed);
void vlc2ss_config_Clean(vlc2ss_config_t *cfg);

#endif
