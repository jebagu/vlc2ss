#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vlc2ss_active_profile.h"
#include "vlc2ss_vlc_compat.h"
#include "vlc2ss_monitor_downmix.h"

static int replace_string(char **slot, const char *value)
{
    char *copy = strdup(value != NULL ? value : "");
    if (copy == NULL)
        return VLC_ENOMEM;
    free(*slot);
    *slot = copy;
    return VLC_SUCCESS;
}

static void set_error(char *error, size_t error_size, const char *message)
{
    if (error_size == 0)
        return;
    snprintf(error, error_size, "%s", message != NULL ? message : "");
}

static bool same_device_uid(const char *a, const char *b)
{
    return a != NULL && b != NULL && a[0] != '\0' && b[0] != '\0' &&
           !strcmp(a, b);
}

static bool range_end(unsigned start, unsigned count, unsigned *end)
{
    if (count == 0 || end == NULL || start > UINT_MAX - count)
        return false;
    *end = start + count;
    return true;
}

static bool ranges_overlap(unsigned a_start, unsigned a_count,
                           unsigned b_start, unsigned b_count)
{
    unsigned a_end = 0;
    unsigned b_end = 0;
    if (!range_end(a_start, a_count, &a_end) ||
        !range_end(b_start, b_count, &b_end))
        return false;
    return a_start < b_end && b_start < a_end;
}

int vlc2ss_active_profile_InitDefaults(vlc2ss_active_profile_t *profile)
{
    if (profile == NULL)
        return VLC_EGENERIC;

    memset(profile, 0, sizeof(*profile));
    profile->schema_version = 1;
    profile->production_output_channel_start = 0;
    profile->production_output_channel_count = 31;
    profile->monitor_enabled = true;
    profile->monitor_output_channel_start = 0;
    profile->monitor_output_channel_count = 2;
    profile->telemetry_enabled = true;

    if (replace_string(&profile->renderer_id, "auto") != VLC_SUCCESS ||
        replace_string(&profile->renderer_mode, "auto") != VLC_SUCCESS ||
        replace_string(&profile->production_coreaudio_device_uid,
                       "not-set") != VLC_SUCCESS ||
        replace_string(&profile->production_coreaudio_device_name_snapshot,
                       "not set") != VLC_SUCCESS ||
        replace_string(&profile->monitor_coreaudio_device_uid,
                       "system-default") != VLC_SUCCESS ||
        replace_string(&profile->monitor_coreaudio_device_name_snapshot,
                       "System Default") != VLC_SUCCESS ||
        replace_string(&profile->monitor_downmix_policy,
                       VLC2SS_MONITOR_DOWNMIX_POLICY) != VLC_SUCCESS ||
        replace_string(&profile->sample_rate_policy, "follow-vlc") != VLC_SUCCESS ||
        replace_string(&profile->buffer_policy, "vlc-default") != VLC_SUCCESS ||
        replace_string(&profile->fallback_policy, "fail-closed") != VLC_SUCCESS) {
        vlc2ss_active_profile_Clean(profile);
        return VLC_ENOMEM;
    }

    return VLC_SUCCESS;
}

int vlc2ss_active_profile_ValidateRouteContract(
    const vlc2ss_active_profile_t *profile, char *error, size_t error_size)
{
    if (profile == NULL) {
        set_error(error, error_size, "missing_profile");
        return VLC_EGENERIC;
    }
    if (profile->production_output_channel_count == 0 ||
        profile->production_output_channel_start >
            UINT_MAX - profile->production_output_channel_count) {
        set_error(error, error_size, "invalid_production_range");
        return VLC_EGENERIC;
    }
    if (profile->monitor_output_channel_count == 0 ||
        profile->monitor_output_channel_start >
            UINT_MAX - profile->monitor_output_channel_count) {
        set_error(error, error_size, "invalid_monitor_range");
        return VLC_EGENERIC;
    }
    if (profile->production_coreaudio_device_uid != NULL &&
        strcmp(profile->production_coreaudio_device_uid, "not-set") &&
        same_device_uid(profile->production_coreaudio_device_uid,
                        profile->monitor_coreaudio_device_uid) &&
        ranges_overlap(profile->production_output_channel_start,
                       profile->production_output_channel_count,
                       profile->monitor_output_channel_start,
                       profile->monitor_output_channel_count)) {
        set_error(error, error_size, "production_monitor_channel_overlap");
        return VLC_EGENERIC;
    }
    set_error(error, error_size, "");
    return VLC_SUCCESS;
}

static int normalize_runtime_defaults(vlc2ss_active_profile_t *profile)
{
    profile->monitor_enabled = true;
    if (profile->monitor_coreaudio_device_uid == NULL ||
        profile->monitor_coreaudio_device_uid[0] == '\0' ||
        !strcmp(profile->monitor_coreaudio_device_uid, "not-set")) {
        if (replace_string(&profile->monitor_coreaudio_device_uid,
                           "system-default") != VLC_SUCCESS ||
            replace_string(&profile->monitor_coreaudio_device_name_snapshot,
                           "System Default") != VLC_SUCCESS)
            return VLC_ENOMEM;
    }
    if (profile->monitor_downmix_policy == NULL ||
        strcmp(profile->monitor_downmix_policy,
               VLC2SS_MONITOR_DOWNMIX_POLICY)) {
        if (replace_string(&profile->monitor_downmix_policy,
                           VLC2SS_MONITOR_DOWNMIX_POLICY) != VLC_SUCCESS)
            return VLC_ENOMEM;
    }
    if (profile->production_coreaudio_device_uid == NULL ||
        profile->production_coreaudio_device_uid[0] == '\0' ||
        !strcmp(profile->production_coreaudio_device_uid, "system-default")) {
        if (replace_string(&profile->production_coreaudio_device_uid,
                           "not-set") != VLC_SUCCESS ||
            replace_string(&profile->production_coreaudio_device_name_snapshot,
                           "not set") != VLC_SUCCESS)
            return VLC_ENOMEM;
    }
    return VLC_SUCCESS;
}

void vlc2ss_active_profile_Clean(vlc2ss_active_profile_t *profile)
{
    if (profile == NULL)
        return;
    free(profile->renderer_id);
    free(profile->renderer_mode);
    free(profile->production_coreaudio_device_uid);
    free(profile->production_coreaudio_device_name_snapshot);
    free(profile->monitor_coreaudio_device_uid);
    free(profile->monitor_coreaudio_device_name_snapshot);
    free(profile->monitor_downmix_policy);
    free(profile->sample_rate_policy);
    free(profile->buffer_policy);
    free(profile->fallback_policy);
    memset(profile, 0, sizeof(*profile));
}

static int read_file(const char *path, char **out)
{
    if (path == NULL || path[0] == '\0' || out == NULL)
        return VLC_EGENERIC;
    *out = NULL;

    FILE *file = fopen(path, "rb");
    if (file == NULL)
        return errno == ENOENT ? VLC_ENOENT : VLC_EGENERIC;

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return VLC_EGENERIC;
    }
    long size = ftell(file);
    if (size < 0 || size > 1024 * 1024) {
        fclose(file);
        return VLC_EGENERIC;
    }
    if (fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return VLC_EGENERIC;
    }

    char *bytes = malloc((size_t)size + 1);
    if (bytes == NULL) {
        fclose(file);
        return VLC_ENOMEM;
    }
    size_t got = fread(bytes, 1, (size_t)size, file);
    int close_ret = fclose(file);
    if (got != (size_t)size || close_ret != 0) {
        free(bytes);
        return VLC_EGENERIC;
    }
    bytes[size] = '\0';
    *out = bytes;
    return VLC_SUCCESS;
}

static const char *skip_ws(const char *p)
{
    while (*p != '\0' && isspace((unsigned char)*p))
        ++p;
    return p;
}

static int find_value(const char *json, const char *key, const char **out)
{
    char needle[128];
    int n = snprintf(needle, sizeof(needle), "\"%s\"", key);
    if (n <= 0 || (size_t)n >= sizeof(needle))
        return VLC_EGENERIC;

    const char *p = strstr(json, needle);
    if (p == NULL)
        return VLC_ENOENT;
    p += strlen(needle);
    p = skip_ws(p);
    if (*p != ':')
        return VLC_EGENERIC;
    *out = skip_ws(p + 1);
    return VLC_SUCCESS;
}

static int parse_json_string(const char *p, char **out)
{
    if (p == NULL || *p != '"' || out == NULL)
        return VLC_EGENERIC;
    ++p;

    size_t cap = strlen(p) + 1;
    char *copy = malloc(cap);
    if (copy == NULL)
        return VLC_ENOMEM;

    size_t j = 0;
    while (*p != '\0' && *p != '"') {
        unsigned char ch = (unsigned char)*p++;
        if (ch == '\\') {
            ch = (unsigned char)*p++;
            switch (ch) {
                case '"': copy[j++] = '"'; break;
                case '\\': copy[j++] = '\\'; break;
                case '/': copy[j++] = '/'; break;
                case 'b': copy[j++] = '\b'; break;
                case 'f': copy[j++] = '\f'; break;
                case 'n': copy[j++] = '\n'; break;
                case 'r': copy[j++] = '\r'; break;
                case 't': copy[j++] = '\t'; break;
                case 'u':
                    for (int i = 0; i < 4 && isxdigit((unsigned char)*p); ++i)
                        ++p;
                    copy[j++] = '?';
                    break;
                default:
                    free(copy);
                    return VLC_EGENERIC;
            }
        } else {
            copy[j++] = (char)ch;
        }
    }
    if (*p != '"') {
        free(copy);
        return VLC_EGENERIC;
    }
    copy[j] = '\0';
    *out = copy;
    return VLC_SUCCESS;
}

static int get_string_optional(const char *json, const char *key, char **slot)
{
    const char *value = NULL;
    int ret = find_value(json, key, &value);
    if (ret == VLC_ENOENT)
        return VLC_SUCCESS;
    if (ret != VLC_SUCCESS)
        return ret;

    char *parsed = NULL;
    ret = parse_json_string(value, &parsed);
    if (ret != VLC_SUCCESS)
        return ret;
    free(*slot);
    *slot = parsed;
    return VLC_SUCCESS;
}

static int get_uint_optional(const char *json, const char *key, unsigned *slot)
{
    const char *value = NULL;
    int ret = find_value(json, key, &value);
    if (ret == VLC_ENOENT)
        return VLC_SUCCESS;
    if (ret != VLC_SUCCESS)
        return ret;

    char *end = NULL;
    errno = 0;
    unsigned long parsed = strtoul(value, &end, 10);
    if (errno != 0 || end == value || parsed > UINT_MAX)
        return VLC_EGENERIC;
    *slot = (unsigned)parsed;
    return VLC_SUCCESS;
}

static int get_bool_optional(const char *json, const char *key, bool *slot)
{
    const char *value = NULL;
    int ret = find_value(json, key, &value);
    if (ret == VLC_ENOENT)
        return VLC_SUCCESS;
    if (ret != VLC_SUCCESS)
        return ret;

    if (!strncmp(value, "true", 4)) {
        *slot = true;
        return VLC_SUCCESS;
    }
    if (!strncmp(value, "false", 5)) {
        *slot = false;
        return VLC_SUCCESS;
    }
    return VLC_EGENERIC;
}

int vlc2ss_active_profile_Load(const char *path,
                               vlc2ss_active_profile_t *profile)
{
    if (profile == NULL)
        return VLC_EGENERIC;

    char *json = NULL;
    int ret = read_file(path, &json);
    if (ret != VLC_SUCCESS)
        return ret;

    ret = vlc2ss_active_profile_InitDefaults(profile);
    if (ret != VLC_SUCCESS) {
        free(json);
        return ret;
    }

    unsigned schema = 1;
    ret = get_uint_optional(json, "schema_version", &schema);
    if (ret == VLC_SUCCESS)
        profile->schema_version = (int)schema;
    if (ret != VLC_SUCCESS || profile->schema_version != 1)
        goto fail;

    ret = get_string_optional(json, "renderer_id", &profile->renderer_id);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_string_optional(json, "renderer_mode", &profile->renderer_mode);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_string_optional(json, "production_coreaudio_device_uid",
                              &profile->production_coreaudio_device_uid);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_string_optional(json,
                              "production_coreaudio_device_name_snapshot",
                              &profile->production_coreaudio_device_name_snapshot);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_uint_optional(json, "production_output_channel_start",
                            &profile->production_output_channel_start);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_uint_optional(json, "production_output_channel_count",
                            &profile->production_output_channel_count);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_bool_optional(json, "monitor_enabled",
                            &profile->monitor_enabled);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_string_optional(json, "monitor_coreaudio_device_uid",
                              &profile->monitor_coreaudio_device_uid);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_string_optional(json, "monitor_coreaudio_device_name_snapshot",
                              &profile->monitor_coreaudio_device_name_snapshot);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_uint_optional(json, "monitor_output_channel_start",
                            &profile->monitor_output_channel_start);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_uint_optional(json, "monitor_output_channel_count",
                            &profile->monitor_output_channel_count);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_string_optional(json, "monitor_downmix_policy",
                              &profile->monitor_downmix_policy);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_string_optional(json, "sample_rate_policy",
                              &profile->sample_rate_policy);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_string_optional(json, "buffer_policy", &profile->buffer_policy);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_string_optional(json, "fallback_policy",
                              &profile->fallback_policy);
    if (ret != VLC_SUCCESS)
        goto fail;
    ret = get_bool_optional(json, "telemetry_enabled",
                            &profile->telemetry_enabled);
    if (ret != VLC_SUCCESS)
        goto fail;

    ret = normalize_runtime_defaults(profile);
    if (ret != VLC_SUCCESS)
        goto fail;

    ret = vlc2ss_active_profile_ValidateRouteContract(profile, NULL, 0);
    if (ret != VLC_SUCCESS)
        goto fail;

    free(json);
    return VLC_SUCCESS;

fail:
    free(json);
    vlc2ss_active_profile_Clean(profile);
    return ret != VLC_SUCCESS ? ret : VLC_EGENERIC;
}
