#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <errno.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <vlc_common.h>
#include <vlc_configuration.h>
#include <vlc/libvlc_version.h>

#include "vlc2ss_active_profile.h"
#include "vlc2ss_config.h"
#include "vlc2ss_monitor_downmix.h"
#include "vlc2ss_vlc_compat.h"

static char *join3(const char *a, const char *b, const char *c);

#if LIBVLC_VERSION_MAJOR < 4
static bool is_directory(const char *path)
{
    struct stat st;
    return path != NULL && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}
#endif

static char *default_renderer_root(void)
{
#if LIBVLC_VERSION_MAJOR < 4
    char *data_dir = config_GetDataDir();
    char *installed = data_dir != NULL
        ? join3(data_dir, "vlc2ss", "renderers") : NULL;
    free(data_dir);
    if (is_directory(installed))
        return installed;
    free(installed);
#endif

    return strdup("modules/audio_output/vlc2ss/renderers");
}

static char *join3(const char *a, const char *b, const char *c)
{
    int len = snprintf(NULL, 0, "%s/%s/%s", a, b, c);
    if (len < 0)
        return NULL;
    char *out = malloc((size_t)len + 1);
    if (out == NULL)
        return NULL;
    snprintf(out, (size_t)len + 1, "%s/%s/%s", a, b, c);
    return out;
}

static char *default_active_profile_path(void)
{
    const char *env = getenv("VLC2SS_ACTIVE_PROFILE_PATH");
    if (env != NULL && env[0] != '\0')
        return strdup(env);

    char *home = config_GetUserDir(VLC_HOME_DIR);
    if (home == NULL)
        return NULL;
    char *path = join3(home, "Library/Application Support/VLC2SS",
                       "active-profile.json");
    free(home);
    return path;
}

static int parse_latency(const char *text, bool *is_auto, double *seconds)
{
    if (text == NULL || !strcmp(text, "auto")) {
        *is_auto = true;
        *seconds = 0.0;
        return VLC_SUCCESS;
    }
    char *end = NULL;
    errno = 0;
    double ms = strtod(text, &end);
    if (errno || end == text || *end != '\0' || ms < 0.0)
        return VLC_EGENERIC;
    *is_auto = false;
    *seconds = ms / 1000.0;
    return VLC_SUCCESS;
}

static int replace_string(char **slot, const char *value, bool *changed)
{
    const char *next = value != NULL ? value : "";
    if (*slot != NULL && !strcmp(*slot, next))
        return VLC_SUCCESS;

    char *copy = strdup(next);
    if (copy == NULL)
        return VLC_ENOMEM;
    free(*slot);
    *slot = copy;
    if (changed != NULL)
        *changed = true;
    return VLC_SUCCESS;
}

static void assign_uint(unsigned *slot, unsigned value, bool *changed)
{
    if (*slot == value)
        return;
    *slot = value;
    if (changed != NULL)
        *changed = true;
}

static void assign_bool(bool *slot, bool value, bool *changed)
{
    if (*slot == value)
        return;
    *slot = value;
    if (changed != NULL)
        *changed = true;
}

static const char *profile_renderer_id(const vlc2ss_active_profile_t *profile)
{
    if (profile->renderer_mode != NULL &&
        !strcmp(profile->renderer_mode, "equal_mono_31"))
        return "equal_mono_31";
    if (profile->renderer_id != NULL && profile->renderer_id[0] != '\0')
        return profile->renderer_id;
    return "auto";
}

static int init_route_defaults(vlc2ss_config_t *cfg)
{
    cfg->production_output_channel_start = 0;
    cfg->production_output_channel_count = 31;
    cfg->monitor_enabled = true;
    cfg->monitor_output_channel_start = 0;
    cfg->monitor_output_channel_count = 2;
    return replace_string(&cfg->production_coreaudio_device_uid,
                          "not-set", NULL) == VLC_SUCCESS &&
           replace_string(&cfg->production_coreaudio_device_name_snapshot,
                          "not set", NULL) == VLC_SUCCESS &&
           replace_string(&cfg->monitor_coreaudio_device_uid,
                          "system-default", NULL) == VLC_SUCCESS &&
           replace_string(&cfg->monitor_coreaudio_device_name_snapshot,
                          "System Default", NULL) == VLC_SUCCESS &&
           replace_string(&cfg->monitor_downmix_policy,
                          VLC2SS_MONITOR_DOWNMIX_POLICY, NULL) == VLC_SUCCESS
                ? VLC_SUCCESS : VLC_ENOMEM;
}

int vlc2ss_config_reload_active_profile(vlc_object_t *obj,
                                         vlc2ss_config_t *cfg,
                                         bool *changed)
{
    if (cfg == NULL || cfg->active_profile_path == NULL ||
        cfg->active_profile_path[0] == '\0')
        return VLC_EGENERIC;
    if (changed != NULL)
        *changed = false;

    vlc2ss_active_profile_t profile;
    int ret = vlc2ss_active_profile_Load(cfg->active_profile_path, &profile);
    if (ret == VLC_ENOENT) {
        if (cfg->active_profile_path_explicit) {
            if (obj != NULL)
                VLC2SS_LOG_ERROR(obj,
                                 "VLC2SS: active profile not found: %s",
                                 cfg->active_profile_path);
            return ret;
        }
        return VLC_SUCCESS;
    }
    if (ret != VLC_SUCCESS) {
        if (obj != NULL)
            VLC2SS_LOG_ERROR(obj,
                             "VLC2SS: active profile parse failed: %s",
                             cfg->active_profile_path);
        return ret;
    }

    bool did_change = false;
    ret = replace_string(&cfg->renderer_id, profile_renderer_id(&profile),
                         &did_change);
    if (ret == VLC_SUCCESS)
        ret = replace_string(&cfg->production_coreaudio_device_uid,
                             profile.production_coreaudio_device_uid,
                             &did_change);
    if (ret == VLC_SUCCESS)
        ret = replace_string(&cfg->production_coreaudio_device_name_snapshot,
                             profile.production_coreaudio_device_name_snapshot,
                             &did_change);
    if (ret == VLC_SUCCESS)
        ret = replace_string(&cfg->monitor_coreaudio_device_uid,
                             profile.monitor_coreaudio_device_uid,
                             &did_change);
    if (ret == VLC_SUCCESS)
        ret = replace_string(&cfg->monitor_coreaudio_device_name_snapshot,
                             profile.monitor_coreaudio_device_name_snapshot,
                             &did_change);
    if (ret == VLC_SUCCESS)
        ret = replace_string(&cfg->monitor_downmix_policy,
                             profile.monitor_downmix_policy, &did_change);

    if (ret == VLC_SUCCESS) {
        assign_uint(&cfg->production_output_channel_start,
                    profile.production_output_channel_start, &did_change);
        assign_uint(&cfg->production_output_channel_count,
                    profile.production_output_channel_count, &did_change);
        assign_bool(&cfg->monitor_enabled, profile.monitor_enabled,
                    &did_change);
        assign_uint(&cfg->monitor_output_channel_start,
                    profile.monitor_output_channel_start, &did_change);
        assign_uint(&cfg->monitor_output_channel_count,
                    profile.monitor_output_channel_count, &did_change);
        if (!cfg->active_profile_loaded)
            did_change = true;
        cfg->active_profile_loaded = true;
        if (changed != NULL)
            *changed = did_change;
    }

    vlc2ss_active_profile_Clean(&profile);
    return ret;
}

int vlc2ss_config_read(vlc_object_t *obj, vlc2ss_config_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));

    if (init_route_defaults(cfg) != VLC_SUCCESS) {
        vlc2ss_config_Clean(cfg);
        return VLC_ENOMEM;
    }

    cfg->renderer_id = var_InheritString(obj, "vlc2ss-renderer");
    if (cfg->renderer_id == NULL)
        cfg->renderer_id = strdup("auto");

    cfg->renderer_root = var_InheritString(obj, "vlc2ss-renderer-root");
    if (cfg->renderer_root == NULL || cfg->renderer_root[0] == '\0') {
        free(cfg->renderer_root);
        cfg->renderer_root = default_renderer_root();
    }

    cfg->target_path = var_InheritString(obj, "vlc2ss-target");
    cfg->kernel_path = var_InheritString(obj, "vlc2ss-kernel");
    cfg->output_name = var_InheritString(obj, "vlc2ss-output");
    if (cfg->output_name == NULL)
        cfg->output_name = strdup("null");
    cfg->output_file = var_InheritString(obj, "vlc2ss-output-file");
    cfg->active_profile_path = var_InheritString(obj, "vlc2ss-active-profile");
    if (cfg->active_profile_path != NULL &&
        cfg->active_profile_path[0] != '\0') {
        cfg->active_profile_path_explicit = true;
    } else {
        free(cfg->active_profile_path);
        cfg->active_profile_path = default_active_profile_path();
        cfg->active_profile_path_explicit =
            getenv("VLC2SS_ACTIVE_PROFILE_PATH") != NULL &&
            getenv("VLC2SS_ACTIVE_PROFILE_PATH")[0] != '\0';
    }

    char *latency = var_InheritString(obj, "vlc2ss-latency-ms");
    if (parse_latency(latency, &cfg->latency_auto, &cfg->latency_seconds) != VLC_SUCCESS) {
        free(latency);
        vlc2ss_config_Clean(cfg);
        return VLC_EGENERIC;
    }
    free(latency);

    cfg->debug = var_InheritBool(obj, "vlc2ss-debug");
    cfg->coreaudio_output_enabled =
        var_InheritBool(obj, "vlc2ss-enable-coreaudio-output");
    cfg->monitor_physical_output_enabled =
        var_InheritBool(obj, "vlc2ss-enable-physical-monitor-output");
    cfg->dump_input_pcm = var_InheritBool(obj, "vlc2ss-dump-input-pcm");
    cfg->dump_rendered_pcm = var_InheritBool(obj, "vlc2ss-dump-rendered-pcm");
    cfg->max_block_frames = var_InheritInteger(obj, "vlc2ss-max-block-frames");
    if (cfg->max_block_frames == 0)
        cfg->max_block_frames = 8192;
    cfg->stereo_angle_degrees = var_InheritInteger(obj, "vlc2ss-stereo-angle-degrees");
    if (cfg->stereo_angle_degrees == 0)
        cfg->stereo_angle_degrees = 90;

    if (cfg->renderer_id == NULL || cfg->renderer_root == NULL ||
        cfg->output_name == NULL || cfg->active_profile_path == NULL) {
        vlc2ss_config_Clean(cfg);
        return VLC_ENOMEM;
    }

    bool profile_changed = false;
    int profile_ret = vlc2ss_config_reload_active_profile(obj, cfg,
                                                          &profile_changed);
    (void)profile_changed;
    if (profile_ret != VLC_SUCCESS && profile_ret != VLC_ENOENT) {
        vlc2ss_config_Clean(cfg);
        return VLC_EGENERIC;
    }
    if (profile_ret == VLC_ENOENT) {
        vlc2ss_config_Clean(cfg);
        return VLC_EGENERIC;
    }
    if (cfg->active_profile_loaded)
        VLC2SS_LOG_INFO(obj, "VLC2SS: active_profile=%s",
                        cfg->active_profile_path);

    return VLC_SUCCESS;
}

void vlc2ss_config_Clean(vlc2ss_config_t *cfg)
{
    free(cfg->renderer_id);
    free(cfg->renderer_root);
    free(cfg->target_path);
    free(cfg->kernel_path);
    free(cfg->output_name);
    free(cfg->output_file);
    free(cfg->active_profile_path);
    free(cfg->production_coreaudio_device_uid);
    free(cfg->production_coreaudio_device_name_snapshot);
    free(cfg->monitor_coreaudio_device_uid);
    free(cfg->monitor_coreaudio_device_name_snapshot);
    free(cfg->monitor_downmix_policy);
    memset(cfg, 0, sizeof(*cfg));
}
