#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <vlc_common.h>

#include "vlc2ss_renderer_loader.h"
#include "vlc2ss_vlc_layout.h"

typedef struct {
    const char *p;
    size_t len;
} vlc2ss_json_span_t;

static char *vlc2ss_strndup_local(const char *p, size_t len)
{
    char *s = malloc(len + 1);
    if (s == NULL)
        return NULL;
    memcpy(s, p, len);
    s[len] = '\0';
    return s;
}

static int vlc2ss_read_file(const char *path, char **out)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL)
        return VLC_EGENERIC;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return VLC_EGENERIC;
    }
    long len = ftell(f);
    if (len < 0) {
        fclose(f);
        return VLC_EGENERIC;
    }
    rewind(f);
    char *buf = malloc((size_t)len + 1);
    if (buf == NULL) {
        fclose(f);
        return VLC_ENOMEM;
    }
    if (fread(buf, 1, (size_t)len, f) != (size_t)len) {
        free(buf);
        fclose(f);
        return VLC_EGENERIC;
    }
    buf[len] = '\0';
    fclose(f);
    *out = buf;
    return VLC_SUCCESS;
}

static bool vlc2ss_is_dir(const char *path)
{
    struct stat st;
    return path != NULL && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool vlc2ss_is_file(const char *path)
{
    struct stat st;
    return path != NULL && stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static void vlc2ss_skip_ws(const char **p, const char *end)
{
    while (*p < end && isspace((unsigned char)**p))
        ++*p;
}

static const char *vlc2ss_string_end(const char *p, const char *end)
{
    if (p >= end || *p != '"')
        return NULL;
    ++p;
    while (p < end) {
        if (*p == '\\') {
            p += 2;
            continue;
        }
        if (*p == '"')
            return p;
        ++p;
    }
    return NULL;
}

static int vlc2ss_json_value_span(const char *p, const char *end,
                              vlc2ss_json_span_t *out)
{
    vlc2ss_skip_ws(&p, end);
    if (p >= end)
        return VLC_EGENERIC;
    const char *start = p;
    if (*p == '"') {
        const char *q = vlc2ss_string_end(p, end);
        if (q == NULL)
            return VLC_EGENERIC;
        out->p = start;
        out->len = (size_t)(q + 1 - start);
        return VLC_SUCCESS;
    }
    if (*p == '{' || *p == '[') {
        char open = *p;
        char close = open == '{' ? '}' : ']';
        int depth = 0;
        bool in_string = false;
        bool esc = false;
        for (; p < end; ++p) {
            if (in_string) {
                if (esc)
                    esc = false;
                else if (*p == '\\')
                    esc = true;
                else if (*p == '"')
                    in_string = false;
                continue;
            }
            if (*p == '"') {
                in_string = true;
                continue;
            }
            if (*p == open)
                ++depth;
            else if (*p == close) {
                --depth;
                if (depth == 0) {
                    out->p = start;
                    out->len = (size_t)(p + 1 - start);
                    return VLC_SUCCESS;
                }
            }
        }
        return VLC_EGENERIC;
    }

    while (p < end && *p != ',' && *p != '}' && *p != ']')
        ++p;
    out->p = start;
    out->len = (size_t)(p - start);
    return VLC_SUCCESS;
}

static bool vlc2ss_key_matches(const char *p, size_t len, const char *key)
{
    return strlen(key) == len && memcmp(p, key, len) == 0;
}

static int vlc2ss_json_find_key(vlc2ss_json_span_t obj, const char *key,
                            vlc2ss_json_span_t *value)
{
    const char *p = obj.p;
    const char *end = obj.p + obj.len;
    int depth = 0;
    bool in_string = false;
    bool esc = false;

    for (; p < end; ++p) {
        if (in_string) {
            if (esc)
                esc = false;
            else if (*p == '\\')
                esc = true;
            else if (*p == '"')
                in_string = false;
            continue;
        }
        if (*p == '"') {
            const char *q = vlc2ss_string_end(p, end);
            if (q == NULL)
                return VLC_EGENERIC;
            if (depth == 1 && vlc2ss_key_matches(p + 1, (size_t)(q - p - 1), key)) {
                const char *v = q + 1;
                vlc2ss_skip_ws(&v, end);
                if (v < end && *v == ':') {
                    ++v;
                    return vlc2ss_json_value_span(v, end, value);
                }
            }
            p = q;
            continue;
        }
        if (*p == '{' || *p == '[')
            ++depth;
        else if (*p == '}' || *p == ']')
            --depth;
    }
    return VLC_EGENERIC;
}

static char *vlc2ss_json_strdup(vlc2ss_json_span_t value)
{
    const char *p = value.p;
    const char *end = value.p + value.len;
    vlc2ss_skip_ws(&p, end);
    if (p >= end || *p != '"')
        return NULL;
    const char *q = vlc2ss_string_end(p, end);
    if (q == NULL)
        return NULL;
    char *out = malloc((size_t)(q - p));
    if (out == NULL)
        return NULL;
    char *w = out;
    for (++p; p < q; ++p) {
        if (*p == '\\' && p + 1 < q) {
            ++p;
            switch (*p) {
                case '"': *w++ = '"'; break;
                case '\\': *w++ = '\\'; break;
                case '/': *w++ = '/'; break;
                case 'b': *w++ = '\b'; break;
                case 'f': *w++ = '\f'; break;
                case 'n': *w++ = '\n'; break;
                case 'r': *w++ = '\r'; break;
                case 't': *w++ = '\t'; break;
                case 'u':
                    *w++ = '?';
                    p += p + 4 < q ? 4 : 0;
                    break;
                default: *w++ = *p; break;
            }
        } else {
            *w++ = *p;
        }
    }
    *w = '\0';
    return out;
}

static int vlc2ss_json_get_string(vlc2ss_json_span_t obj, const char *key, char **out)
{
    vlc2ss_json_span_t v;
    if (vlc2ss_json_find_key(obj, key, &v) != VLC_SUCCESS)
        return VLC_EGENERIC;
    *out = vlc2ss_json_strdup(v);
    return *out != NULL ? VLC_SUCCESS : VLC_ENOMEM;
}

static int vlc2ss_json_get_double(vlc2ss_json_span_t obj, const char *key, double *out)
{
    vlc2ss_json_span_t v;
    if (vlc2ss_json_find_key(obj, key, &v) != VLC_SUCCESS)
        return VLC_EGENERIC;
    char *tmp = vlc2ss_strndup_local(v.p, v.len);
    if (tmp == NULL)
        return VLC_ENOMEM;
    char *end = NULL;
    errno = 0;
    double d = strtod(tmp, &end);
    int ret = (!errno && end != tmp) ? VLC_SUCCESS : VLC_EGENERIC;
    free(tmp);
    if (ret == VLC_SUCCESS)
        *out = d;
    return ret;
}

static int vlc2ss_json_get_uint(vlc2ss_json_span_t obj, const char *key, unsigned *out)
{
    double d;
    int ret = vlc2ss_json_get_double(obj, key, &d);
    if (ret != VLC_SUCCESS || d < 0.0)
        return VLC_EGENERIC;
    *out = (unsigned)d;
    return VLC_SUCCESS;
}

static int vlc2ss_json_get_bool_default(vlc2ss_json_span_t obj, const char *key,
                                    bool fallback, bool *out)
{
    vlc2ss_json_span_t v;
    if (vlc2ss_json_find_key(obj, key, &v) != VLC_SUCCESS) {
        *out = fallback;
        return VLC_SUCCESS;
    }
    const char *p = v.p;
    const char *end = v.p + v.len;
    vlc2ss_skip_ws(&p, end);
    if ((size_t)(end - p) >= 4 && !strncmp(p, "true", 4)) {
        *out = true;
        return VLC_SUCCESS;
    }
    if ((size_t)(end - p) >= 5 && !strncmp(p, "false", 5)) {
        *out = false;
        return VLC_SUCCESS;
    }
    return VLC_EGENERIC;
}

typedef int (*vlc2ss_json_object_cb)(vlc2ss_json_span_t obj, void *opaque);

static int vlc2ss_json_each_object(vlc2ss_json_span_t array, vlc2ss_json_object_cb cb,
                               void *opaque)
{
    const char *p = array.p;
    const char *end = array.p + array.len;
    vlc2ss_skip_ws(&p, end);
    if (p >= end || *p != '[')
        return VLC_EGENERIC;
    ++p;
    while (p < end) {
        vlc2ss_skip_ws(&p, end);
        if (p >= end || *p == ']')
            return VLC_SUCCESS;
        vlc2ss_json_span_t obj;
        if (vlc2ss_json_value_span(p, end, &obj) != VLC_SUCCESS)
            return VLC_EGENERIC;
        int ret = cb(obj, opaque);
        if (ret != VLC_SUCCESS)
            return ret;
        p = obj.p + obj.len;
        vlc2ss_skip_ws(&p, end);
        if (p < end && *p == ',')
            ++p;
    }
    return VLC_EGENERIC;
}

typedef struct {
    vlc2ss_renderer_spec_t *spec;
    unsigned seen;
} vlc2ss_channels_parse_t;

static int parse_channel_cb(vlc2ss_json_span_t obj, void *opaque)
{
    vlc2ss_channels_parse_t *ctx = opaque;
    unsigned idx;
    if (vlc2ss_json_get_uint(obj, "index", &idx) != VLC_SUCCESS ||
        idx >= ctx->spec->channel_count)
        return VLC_EGENERIC;
    vlc2ss_renderer_channel_t *ch = &ctx->spec->channels[idx];
    ch->index = idx;
    if (vlc2ss_json_get_string(obj, "label", &ch->label) != VLC_SUCCESS ||
        vlc2ss_json_get_string(obj, "role", &ch->role) != VLC_SUCCESS ||
        vlc2ss_json_get_bool_default(obj, "lfe", false, &ch->lfe) != VLC_SUCCESS)
        return VLC_EGENERIC;
    ++ctx->seen;
    return VLC_SUCCESS;
}

static int parse_gains(vlc2ss_json_span_t array, vlc2ss_kernel_column_t *col)
{
    const char *p = array.p;
    const char *end = array.p + array.len;
    vlc2ss_skip_ws(&p, end);
    if (p >= end || *p != '[')
        return VLC_EGENERIC;
    ++p;
    while (p < end) {
        vlc2ss_skip_ws(&p, end);
        if (p < end && *p == ']')
            return VLC_SUCCESS;
        vlc2ss_json_span_t pair;
        if (vlc2ss_json_value_span(p, end, &pair) != VLC_SUCCESS)
            return VLC_EGENERIC;
        const char *q = pair.p;
        const char *pair_end = pair.p + pair.len;
        vlc2ss_skip_ws(&q, pair_end);
        if (q >= pair_end || *q != '[')
            return VLC_EGENERIC;
        ++q;
        errno = 0;
        long target = strtol(q, (char **)&q, 10);
        if (errno || target < 1 || target > 30)
            return VLC_EGENERIC;
        vlc2ss_skip_ws(&q, pair_end);
        if (q >= pair_end || *q != ',')
            return VLC_EGENERIC;
        ++q;
        errno = 0;
        double gain = strtod(q, (char **)&q);
        if (errno)
            return VLC_EGENERIC;
        vlc2ss_kernel_gain_t *new_gains =
            realloc(col->gains, (col->gain_count + 1) * sizeof(*col->gains));
        if (new_gains == NULL)
            return VLC_ENOMEM;
        col->gains = new_gains;
        col->gains[col->gain_count].output_index = (unsigned)target - 1;
        col->gains[col->gain_count].gain = (float)gain;
        ++col->gain_count;

        p = pair.p + pair.len;
        vlc2ss_skip_ws(&p, end);
        if (p < end && *p == ',')
            ++p;
    }
    return VLC_EGENERIC;
}

typedef struct {
    vlc2ss_renderer_spec_t *spec;
    unsigned seen;
} vlc2ss_columns_parse_t;

static int parse_column_cb(vlc2ss_json_span_t obj, void *opaque)
{
    vlc2ss_columns_parse_t *ctx = opaque;
    unsigned idx;
    if (vlc2ss_json_get_uint(obj, "channelIndex", &idx) != VLC_SUCCESS ||
        idx >= ctx->spec->channel_count)
        return VLC_EGENERIC;
    vlc2ss_kernel_column_t *col = &ctx->spec->columns[idx];
    col->channel_index = idx;
    if (vlc2ss_json_get_bool_default(obj, "lfe", false, &col->lfe) != VLC_SUCCESS)
        return VLC_EGENERIC;
    if (!col->lfe) {
        vlc2ss_json_span_t gains;
        if (vlc2ss_json_find_key(obj, "gains", &gains) != VLC_SUCCESS ||
            parse_gains(gains, col) != VLC_SUCCESS)
            return VLC_EGENERIC;
    }
    ++ctx->seen;
    return VLC_SUCCESS;
}

typedef struct {
    vlc2ss_bass_input_t **array;
    size_t *count;
} vlc2ss_bass_parse_t;

static int parse_bass_input_cb(vlc2ss_json_span_t obj, void *opaque)
{
    vlc2ss_bass_parse_t *ctx = opaque;
    unsigned idx;
    if (vlc2ss_json_get_uint(obj, "channelIndex", &idx) != VLC_SUCCESS)
        return VLC_EGENERIC;
    double gain = 1.0;
    if (vlc2ss_json_get_double(obj, "gainLinear", &gain) != VLC_SUCCESS &&
        vlc2ss_json_get_double(obj, "gain", &gain) != VLC_SUCCESS) {
        double gain_db = 0.0;
        if (vlc2ss_json_get_double(obj, "gainDb", &gain_db) == VLC_SUCCESS)
            gain = pow(10.0, gain_db / 20.0);
    }
    vlc2ss_bass_input_t *new_array =
        realloc(*ctx->array, (*ctx->count + 1) * sizeof(**ctx->array));
    if (new_array == NULL)
        return VLC_ENOMEM;
    *ctx->array = new_array;
    (*ctx->array)[*ctx->count].channel_index = idx;
    (*ctx->array)[*ctx->count].gain = (float)gain;
    ++*ctx->count;
    return VLC_SUCCESS;
}

static int parse_bass(vlc2ss_json_span_t root, vlc2ss_renderer_spec_t *spec)
{
    vlc2ss_json_span_t bm, lowpass, subfeed, arr;
    if (vlc2ss_json_find_key(root, "bassManagement", &bm) != VLC_SUCCESS)
        return VLC_EGENERIC;
    if (vlc2ss_json_get_double(bm, "lfeGainDb", &spec->lfe_gain_db) != VLC_SUCCESS)
        spec->lfe_gain_db = 0.0;
    if (vlc2ss_json_find_key(bm, "subFeedLowPass", &lowpass) != VLC_SUCCESS ||
        vlc2ss_json_get_double(lowpass, "freqHz", &spec->lowpass_hz) != VLC_SUCCESS ||
        vlc2ss_json_get_double(lowpass, "slopeDbPerOct", &spec->slope_db_per_oct) != VLC_SUCCESS)
        return VLC_EGENERIC;
    if (vlc2ss_json_find_key(bm, "subFeed", &subfeed) != VLC_SUCCESS)
        return VLC_EGENERIC;

    if (vlc2ss_json_find_key(subfeed, "fullRangeBassDownmix", &arr) == VLC_SUCCESS) {
        vlc2ss_bass_parse_t ctx = { &spec->full_range_bass, &spec->full_range_bass_count };
        int ret = vlc2ss_json_each_object(arr, parse_bass_input_cb, &ctx);
        if (ret != VLC_SUCCESS)
            return ret;
    }
    if (vlc2ss_json_find_key(subfeed, "lfe", &arr) == VLC_SUCCESS) {
        vlc2ss_bass_parse_t ctx = { &spec->lfe_bass, &spec->lfe_bass_count };
        int ret = vlc2ss_json_each_object(arr, parse_bass_input_cb, &ctx);
        if (ret != VLC_SUCCESS)
            return ret;
    }
    return VLC_SUCCESS;
}

static char *vlc2ss_join3(const char *a, const char *b, const char *c)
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

int vlc2ss_renderer_load_target(const char *path,
                                vlc2ss_target_topology_t **out)
{
    if (path == NULL || out == NULL || !vlc2ss_is_file(path))
        return VLC_EGENERIC;
    char *json = NULL;
    int ret = vlc2ss_read_file(path, &json);
    if (ret != VLC_SUCCESS)
        return ret;

    vlc2ss_json_span_t root = { json, strlen(json) };
    vlc2ss_target_topology_t *topology = calloc(1, sizeof(*topology));
    if (topology == NULL) {
        free(json);
        return VLC_ENOMEM;
    }
    ret = vlc2ss_json_get_string(root, "id", &topology->id);
    if (ret == VLC_SUCCESS)
        ret = vlc2ss_json_get_uint(root, "fullRangeOutputs",
                               &topology->full_range_outputs);
    if (ret == VLC_SUCCESS)
        ret = vlc2ss_json_get_uint(root, "lfeOutputIndex",
                               &topology->lfe_output_index);
    free(json);

    if (ret != VLC_SUCCESS ||
        topology->full_range_outputs != VLC2SS_DOME_OUTPUTS ||
        topology->lfe_output_index != VLC2SS_SUB_OUTPUT_INDEX) {
        vlc2ss_target_topology_destroy(topology);
        return VLC_EGENERIC;
    }

    *out = topology;
    return VLC_SUCCESS;
}

static int vlc2ss_renderer_load_vlc_builtin_spec(
    const vlc2ss_vlc_layout_t *layout, vlc2ss_renderer_spec_t **out)
{
    uint32_t order[VLC2SS_MAX_INPUT_CHANNELS] = { 0 };
    const unsigned order_count =
        vlc2ss_vlc_layout_order(layout->mask, order, ARRAY_SIZE(order));
    if (order_count != layout->channel_count)
        return VLC_EGENERIC;

    vlc2ss_renderer_spec_t *spec = calloc(1, sizeof(*spec));
    if (spec == NULL)
        return VLC_ENOMEM;

    int ret = VLC_ENOMEM;
    spec->layout = strdup(layout->renderer_id);
    spec->display_name = strdup(layout->layout_name);
    spec->family = strdup("vlc");
    if (spec->layout == NULL || spec->display_name == NULL ||
        spec->family == NULL)
        goto error;

    spec->parametric = false;
    spec->channel_count = layout->channel_count;
    spec->output_count = VLC2SS_OUTPUT_CHANNELS;
    spec->lfe_output_index = VLC2SS_SUB_OUTPUT_INDEX;
    spec->lowpass_hz = 400.0;
    spec->slope_db_per_oct = 12.0;
    spec->lfe_gain_db = 0.0;
    spec->channels = calloc(spec->channel_count, sizeof(*spec->channels));
    spec->columns = calloc(spec->channel_count, sizeof(*spec->columns));
    if (spec->channels == NULL || spec->columns == NULL)
        goto error;

    size_t lfe_count = 0;
    for (unsigned i = 0; i < spec->channel_count; ++i)
        if (vlc2ss_vlc_layout_is_lfe(order[i]))
            ++lfe_count;
    if (lfe_count != 0) {
        spec->lfe_bass = calloc(lfe_count, sizeof(*spec->lfe_bass));
        if (spec->lfe_bass == NULL)
            goto error;
    }

    size_t lfe_seen = 0;
    for (unsigned i = 0; i < spec->channel_count; ++i) {
        const uint32_t bit = order[i];
        const char *label = vlc2ss_vlc_layout_label(bit);
        const char *role = vlc2ss_vlc_layout_role(bit);
        if (label == NULL || role == NULL) {
            ret = VLC_EGENERIC;
            goto error;
        }

        spec->channels[i].index = i;
        spec->channels[i].label = strdup(label);
        spec->channels[i].role = strdup(role);
        spec->channels[i].lfe = vlc2ss_vlc_layout_is_lfe(bit);
        if (spec->channels[i].label == NULL || spec->channels[i].role == NULL)
            goto error;

        spec->columns[i].channel_index = i;
        spec->columns[i].lfe = spec->channels[i].lfe;
        if (spec->columns[i].lfe) {
            spec->lfe_bass[lfe_seen].channel_index = i;
            spec->lfe_bass[lfe_seen].gain = 1.0f;
            ++lfe_seen;
            continue;
        }

        spec->columns[i].gain_count = 1;
        spec->columns[i].gains = calloc(1, sizeof(*spec->columns[i].gains));
        if (spec->columns[i].gains == NULL)
            goto error;
        spec->columns[i].gains[0].output_index =
            vlc2ss_vlc_layout_output_index(bit);
        spec->columns[i].gains[0].gain = 1.0f;
    }
    spec->lfe_bass_count = lfe_seen;

    *out = spec;
    return VLC_SUCCESS;

error:
    vlc2ss_renderer_spec_destroy(spec);
    return ret;
}

int vlc2ss_renderer_load_spec(const vlc2ss_renderer_load_config_t *cfg,
                              vlc2ss_renderer_spec_t **out)
{
    if (cfg == NULL || out == NULL || cfg->renderer_root == NULL ||
        cfg->renderer_id == NULL || !vlc2ss_is_dir(cfg->renderer_root))
        return VLC_EGENERIC;

    const vlc2ss_vlc_layout_t *vlc_layout =
        vlc2ss_vlc_layout_find_by_renderer_id(cfg->renderer_id);
    if (vlc_layout != NULL)
        return vlc2ss_renderer_load_vlc_builtin_spec(vlc_layout, out);

    if (!strcmp(cfg->renderer_id, "stereo_2_0") &&
        cfg->stereo_angle_degrees != 90)
        return VLC_EGENERIC;

    int name_len = snprintf(NULL, 0, "%s.renderer.json", cfg->renderer_id);
    if (name_len < 0)
        return VLC_EGENERIC;
    char *filename = malloc((size_t)name_len + 1);
    if (filename == NULL)
        return VLC_ENOMEM;
    snprintf(filename, (size_t)name_len + 1, "%s.renderer.json", cfg->renderer_id);
    char *path = vlc2ss_join3(cfg->renderer_root, cfg->renderer_id, filename);
    free(filename);
    if (path == NULL)
        return VLC_ENOMEM;
    if (!vlc2ss_is_file(path)) {
        free(path);
        return VLC_EGENERIC;
    }

    char *json = NULL;
    int ret = vlc2ss_read_file(path, &json);
    free(path);
    if (ret != VLC_SUCCESS)
        return ret;

    vlc2ss_json_span_t root = { json, strlen(json) };
    vlc2ss_renderer_spec_t *spec = calloc(1, sizeof(*spec));
    if (spec == NULL) {
        free(json);
        return VLC_ENOMEM;
    }

    ret = vlc2ss_json_get_string(root, "layout", &spec->layout);
    if (ret == VLC_SUCCESS)
        ret = vlc2ss_json_get_string(root, "displayName", &spec->display_name);
    if (ret == VLC_SUCCESS)
        ret = vlc2ss_json_get_string(root, "family", &spec->family);
    spec->parametric = false;
    vlc2ss_json_span_t parametric_meta;
    if (vlc2ss_json_find_key(root, "parametric", &parametric_meta) == VLC_SUCCESS)
        spec->parametric = true;
    if (ret == VLC_SUCCESS)
        ret = vlc2ss_json_get_uint(root, "channelCount", &spec->channel_count);
    if (ret != VLC_SUCCESS || strcmp(spec->layout, cfg->renderer_id) ||
        spec->channel_count == 0 ||
        spec->channel_count > VLC2SS_MAX_INPUT_CHANNELS)
        goto error;

    spec->channels = calloc(spec->channel_count, sizeof(*spec->channels));
    spec->columns = calloc(spec->channel_count, sizeof(*spec->columns));
    if (spec->channels == NULL || spec->columns == NULL) {
        ret = VLC_ENOMEM;
        goto error;
    }

    vlc2ss_json_span_t channels;
    if (vlc2ss_json_find_key(root, "channels", &channels) != VLC_SUCCESS) {
        ret = VLC_EGENERIC;
        goto error;
    }
    vlc2ss_channels_parse_t channel_ctx = { spec, 0 };
    ret = vlc2ss_json_each_object(channels, parse_channel_cb, &channel_ctx);
    if (ret != VLC_SUCCESS || channel_ctx.seen != spec->channel_count) {
        ret = VLC_EGENERIC;
        goto error;
    }

    vlc2ss_json_span_t kernel;
    char *kernel_type = NULL;
    if (vlc2ss_json_find_key(root, "kernel", &kernel) != VLC_SUCCESS ||
        vlc2ss_json_get_uint(kernel, "outputCount", &spec->output_count) != VLC_SUCCESS ||
        vlc2ss_json_get_uint(kernel, "lfeOutputIndex", &spec->lfe_output_index) != VLC_SUCCESS ||
        vlc2ss_json_get_string(kernel, "type", &kernel_type) != VLC_SUCCESS) {
        free(kernel_type);
        ret = VLC_EGENERIC;
        goto error;
    }
    if (spec->output_count != VLC2SS_OUTPUT_CHANNELS ||
        spec->lfe_output_index != VLC2SS_SUB_OUTPUT_INDEX ||
        strcmp(kernel_type, "inputMajorSparse")) {
        free(kernel_type);
        ret = VLC_EGENERIC;
        goto error;
    }
    free(kernel_type);

    vlc2ss_json_span_t columns;
    if (vlc2ss_json_find_key(kernel, "columns", &columns) != VLC_SUCCESS) {
        ret = VLC_EGENERIC;
        goto error;
    }
    vlc2ss_columns_parse_t column_ctx = { spec, 0 };
    ret = vlc2ss_json_each_object(columns, parse_column_cb, &column_ctx);
    if (ret != VLC_SUCCESS || column_ctx.seen != spec->channel_count) {
        ret = VLC_EGENERIC;
        goto error;
    }

    ret = parse_bass(root, spec);
    if (ret != VLC_SUCCESS)
        goto error;
    for (size_t i = 0; i < spec->full_range_bass_count; ++i)
        if (spec->full_range_bass[i].channel_index >= spec->channel_count) {
            ret = VLC_EGENERIC;
            goto error;
        }
    for (size_t i = 0; i < spec->lfe_bass_count; ++i)
        if (spec->lfe_bass[i].channel_index >= spec->channel_count) {
            ret = VLC_EGENERIC;
            goto error;
        }

    free(json);
    *out = spec;
    return VLC_SUCCESS;

error:
    free(json);
    vlc2ss_renderer_spec_destroy(spec);
    return ret != VLC_SUCCESS ? ret : VLC_EGENERIC;
}

void vlc2ss_renderer_spec_destroy(vlc2ss_renderer_spec_t *spec)
{
    if (spec == NULL)
        return;
    free(spec->layout);
    free(spec->display_name);
    free(spec->family);
    if (spec->channels != NULL) {
        for (unsigned i = 0; i < spec->channel_count; ++i) {
            free(spec->channels[i].label);
            free(spec->channels[i].role);
        }
        free(spec->channels);
    }
    if (spec->columns != NULL) {
        for (unsigned i = 0; i < spec->channel_count; ++i)
            free(spec->columns[i].gains);
        free(spec->columns);
    }
    free(spec->full_range_bass);
    free(spec->lfe_bass);
    free(spec);
}

void vlc2ss_target_topology_destroy(vlc2ss_target_topology_t *topology)
{
    if (topology == NULL)
        return;
    free(topology->id);
    free(topology);
}
