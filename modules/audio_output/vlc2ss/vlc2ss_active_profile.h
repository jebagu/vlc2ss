#ifndef VLC2SS_ACTIVE_PROFILE_H
#define VLC2SS_ACTIVE_PROFILE_H

#include <stdbool.h>
#include <vlc_common.h>

typedef struct {
    int schema_version;
    char *renderer_id;
    char *renderer_mode;
    char *production_coreaudio_device_uid;
    char *production_coreaudio_device_name_snapshot;
    unsigned production_output_channel_start;
    unsigned production_output_channel_count;
    bool monitor_enabled;
    char *monitor_coreaudio_device_uid;
    char *monitor_coreaudio_device_name_snapshot;
    unsigned monitor_output_channel_start;
    unsigned monitor_output_channel_count;
    char *monitor_downmix_policy;
    char *sample_rate_policy;
    char *buffer_policy;
    char *fallback_policy;
    bool telemetry_enabled;
} vlc2ss_active_profile_t;

int vlc2ss_active_profile_InitDefaults(vlc2ss_active_profile_t *profile);
int vlc2ss_active_profile_ValidateRouteContract(
    const vlc2ss_active_profile_t *profile, char *error, size_t error_size);
int vlc2ss_active_profile_Load(const char *path,
                               vlc2ss_active_profile_t *profile);
void vlc2ss_active_profile_Clean(vlc2ss_active_profile_t *profile);

#endif
