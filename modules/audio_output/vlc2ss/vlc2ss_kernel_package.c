#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <vlc_common.h>

#include "vlc2ss_kernel_hash.h"
#include "vlc2ss_kernel_package.h"

#define VLC2SS_KERNEL_MAX_PATH 512

typedef struct {
    char schema[128];
    char algorithm_name[64];
    char algorithm_version[64];
    char kernel_id[256];
    char deterministic_inputs_hash[VLC2SS_KERNEL_SHA256_HEX_SIZE + 8];
    char vlc_layout_name[64];
    char vlc_roles[VLC2SS_KERNEL_MAX_INPUT_ROLES][VLC2SS_KERNEL_ROLE_NAME_MAX];
    unsigned vlc_role_count;
    char runtime_mode[64];
    char sample_format[32];
    char matrix_file[VLC2SS_KERNEL_MAX_PATH];
    char matrix_hash[VLC2SS_KERNEL_SHA256_HEX_SIZE + 8];
    char matrix_layout[96];
    unsigned input_count;
    unsigned output_count;
    char patch_map[VLC2SS_KERNEL_MAX_PATH];
    char patch_hash[VLC2SS_KERNEL_SHA256_HEX_SIZE + 8];
    char project_xml[VLC2SS_KERNEL_MAX_PATH];
    char project_xml_hash[VLC2SS_KERNEL_SHA256_HEX_SIZE + 8];
    char speaker_setup_xml[VLC2SS_KERNEL_MAX_PATH];
    char speaker_setup_xml_hash[VLC2SS_KERNEL_SHA256_HEX_SIZE + 8];
    char source_positions_osc[VLC2SS_KERNEL_MAX_PATH];
    char source_positions_osc_hash[VLC2SS_KERNEL_SHA256_HEX_SIZE + 8];
    char canonical_source_positions[VLC2SS_KERNEL_MAX_PATH];
    char source_position_hash[VLC2SS_KERNEL_SHA256_HEX_SIZE + 8];
    char canonical_speaker_setup[VLC2SS_KERNEL_MAX_PATH];
    char speaker_setup_hash[VLC2SS_KERNEL_SHA256_HEX_SIZE + 8];
    char canonical_project_slots[VLC2SS_KERNEL_MAX_PATH];
    char project_slots_hash[VLC2SS_KERNEL_SHA256_HEX_SIZE + 8];
} vlc2ss_kernel_manifest_t;

struct vlc2ss_kernel_package {
    char *package_path;
    char *kernel_id;
    char *algorithm_name;
    char *algorithm_version;
    char *runtime_mode;
    char *matrix_hash;
    vlc2ss_kernel_vlc_layout_t vlc_layout;
    unsigned input_count;
    unsigned output_count;
    float *matrix;
};

static void seterr(char *err, size_t errlen, const char *fmt, ...)
{
    if (err == NULL || errlen == 0)
        return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

static bool is_file(const char *path)
{
    struct stat st;
    return path != NULL && stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static bool is_dir(const char *path)
{
    struct stat st;
    return path != NULL && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static char *join_path(const char *base, const char *rel)
{
    int len = snprintf(NULL, 0, "%s/%s", base, rel);
    if (len < 0)
        return NULL;
    char *out = malloc((size_t)len + 1);
    if (out == NULL)
        return NULL;
    snprintf(out, (size_t)len + 1, "%s/%s", base, rel);
    return out;
}

static int read_file(const char *path, uint8_t **out, size_t *out_len,
                     char *err, size_t errlen)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        seterr(err, errlen, "failed to open %s", path);
        return VLC_EGENERIC;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        seterr(err, errlen, "failed to seek %s", path);
        return VLC_EGENERIC;
    }
    long len = ftell(f);
    if (len < 0) {
        fclose(f);
        seterr(err, errlen, "failed to size %s", path);
        return VLC_EGENERIC;
    }
    rewind(f);
    uint8_t *buf = malloc((size_t)len + 1);
    if (buf == NULL) {
        fclose(f);
        seterr(err, errlen, "out of memory reading %s", path);
        return VLC_ENOMEM;
    }
    if (fread(buf, 1, (size_t)len, f) != (size_t)len) {
        free(buf);
        fclose(f);
        seterr(err, errlen, "failed to read %s", path);
        return VLC_EGENERIC;
    }
    fclose(f);
    buf[len] = '\0';
    *out = buf;
    *out_len = (size_t)len;
    return VLC_SUCCESS;
}

static char *trim(char *s)
{
    while (isspace((unsigned char)*s))
        ++s;
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1]))
        *--end = '\0';
    if ((*s == '"' || *s == '\'') && end > s + 1 && end[-1] == *s) {
        *--end = '\0';
        ++s;
    }
    return s;
}

static void copy_value(char *dst, size_t dstlen, const char *src)
{
    snprintf(dst, dstlen, "%s", src != NULL ? src : "");
}

static int parse_uint_field(const char *value, unsigned *out)
{
    char *end = NULL;
    errno = 0;
    unsigned long v = strtoul(value, &end, 10);
    if (errno || end == value || *trim(end) != '\0' || v > UINT_MAX)
        return VLC_EGENERIC;
    *out = (unsigned)v;
    return VLC_SUCCESS;
}

static void parse_inline_roles(vlc2ss_kernel_manifest_t *m, char *value)
{
    value = trim(value);
    if (*value != '[')
        return;
    ++value;
    while (*value != '\0' && *value != ']') {
        char *comma = strchr(value, ',');
        char *end = comma != NULL ? comma : strchr(value, ']');
        if (end == NULL)
            end = value + strlen(value);
        char saved = *end;
        *end = '\0';
        char *role = trim(value);
        if (m->vlc_role_count < VLC2SS_KERNEL_MAX_INPUT_ROLES && *role != '\0') {
            copy_value(m->vlc_roles[m->vlc_role_count],
                       sizeof(m->vlc_roles[m->vlc_role_count]), role);
            ++m->vlc_role_count;
        }
        *end = saved;
        if (comma == NULL)
            break;
        value = comma + 1;
    }
}

static int parse_manifest(const char *text, vlc2ss_kernel_manifest_t *m,
                          char *err, size_t errlen)
{
    memset(m, 0, sizeof(*m));
    char *copy = strdup(text);
    if (copy == NULL)
        return VLC_ENOMEM;

    char section[64] = "";
    bool in_vlc_roles = false;
    for (char *line = strtok(copy, "\n"); line != NULL; line = strtok(NULL, "\n")) {
        if (strchr(line, '\r') != NULL)
            *strchr(line, '\r') = '\0';
        unsigned indent = 0;
        while (line[indent] == ' ')
            ++indent;
        char *body = trim(line);
        if (*body == '\0' || *body == '#')
            continue;

        if (in_vlc_roles && indent >= 4 && body[0] == '-' && isspace((unsigned char)body[1])) {
            char *role = trim(body + 1);
            if (m->vlc_role_count >= VLC2SS_KERNEL_MAX_INPUT_ROLES) {
                free(copy);
                seterr(err, errlen, "too many vlc.input_roles entries");
                return VLC_EGENERIC;
            }
            copy_value(m->vlc_roles[m->vlc_role_count],
                       sizeof(m->vlc_roles[m->vlc_role_count]), role);
            ++m->vlc_role_count;
            continue;
        }
        in_vlc_roles = false;

        char *colon = strchr(body, ':');
        if (colon == NULL)
            continue;
        *colon = '\0';
        char *key = trim(body);
        char *value = trim(colon + 1);

        if (indent == 0 && *value == '\0') {
            copy_value(section, sizeof(section), key);
            continue;
        }

        if (indent == 0) {
            if (!strcmp(key, "schema"))
                copy_value(m->schema, sizeof(m->schema), value);
            continue;
        }

        if (!strcmp(section, "algorithm")) {
            if (!strcmp(key, "name"))
                copy_value(m->algorithm_name, sizeof(m->algorithm_name), value);
            else if (!strcmp(key, "version"))
                copy_value(m->algorithm_version, sizeof(m->algorithm_version), value);
        } else if (!strcmp(section, "kernel")) {
            if (!strcmp(key, "id"))
                copy_value(m->kernel_id, sizeof(m->kernel_id), value);
            else if (!strcmp(key, "deterministic_inputs_hash"))
                copy_value(m->deterministic_inputs_hash,
                           sizeof(m->deterministic_inputs_hash), value);
        } else if (!strcmp(section, "vlc")) {
            if (!strcmp(key, "input_layout_name"))
                copy_value(m->vlc_layout_name, sizeof(m->vlc_layout_name), value);
            else if (!strcmp(key, "input_roles")) {
                if (*value == '\0')
                    in_vlc_roles = true;
                else
                    parse_inline_roles(m, value);
            }
        } else if (!strcmp(section, "runtime")) {
            if (!strcmp(key, "mode"))
                copy_value(m->runtime_mode, sizeof(m->runtime_mode), value);
            else if (!strcmp(key, "sample_format"))
                copy_value(m->sample_format, sizeof(m->sample_format), value);
            else if (!strcmp(key, "matrix_file"))
                copy_value(m->matrix_file, sizeof(m->matrix_file), value);
            else if (!strcmp(key, "matrix_hash"))
                copy_value(m->matrix_hash, sizeof(m->matrix_hash), value);
            else if (!strcmp(key, "matrix_layout"))
                copy_value(m->matrix_layout, sizeof(m->matrix_layout), value);
            else if (!strcmp(key, "input_count") &&
                     parse_uint_field(value, &m->input_count) != VLC_SUCCESS) {
                free(copy);
                seterr(err, errlen, "invalid runtime.input_count");
                return VLC_EGENERIC;
            } else if (!strcmp(key, "output_count") &&
                       parse_uint_field(value, &m->output_count) != VLC_SUCCESS) {
                free(copy);
                seterr(err, errlen, "invalid runtime.output_count");
                return VLC_EGENERIC;
            }
        } else if (!strcmp(section, "patching")) {
            if (!strcmp(key, "output_patch_map"))
                copy_value(m->patch_map, sizeof(m->patch_map), value);
            else if (!strcmp(key, "output_patch_map_hash"))
                copy_value(m->patch_hash, sizeof(m->patch_hash), value);
        } else if (!strcmp(section, "source_docs")) {
            if (!strcmp(key, "project_xml"))
                copy_value(m->project_xml, sizeof(m->project_xml), value);
            else if (!strcmp(key, "project_xml_hash"))
                copy_value(m->project_xml_hash, sizeof(m->project_xml_hash), value);
            else if (!strcmp(key, "speaker_setup_xml"))
                copy_value(m->speaker_setup_xml, sizeof(m->speaker_setup_xml), value);
            else if (!strcmp(key, "speaker_setup_xml_hash"))
                copy_value(m->speaker_setup_xml_hash,
                           sizeof(m->speaker_setup_xml_hash), value);
            else if (!strcmp(key, "source_positions_osc"))
                copy_value(m->source_positions_osc,
                           sizeof(m->source_positions_osc), value);
            else if (!strcmp(key, "source_positions_osc_hash"))
                copy_value(m->source_positions_osc_hash,
                           sizeof(m->source_positions_osc_hash), value);
        } else if (!strcmp(section, "canonical")) {
            if (!strcmp(key, "source_positions"))
                copy_value(m->canonical_source_positions,
                           sizeof(m->canonical_source_positions), value);
            else if (!strcmp(key, "source_position_hash"))
                copy_value(m->source_position_hash,
                           sizeof(m->source_position_hash), value);
            else if (!strcmp(key, "speaker_setup"))
                copy_value(m->canonical_speaker_setup,
                           sizeof(m->canonical_speaker_setup), value);
            else if (!strcmp(key, "speaker_setup_hash"))
                copy_value(m->speaker_setup_hash,
                           sizeof(m->speaker_setup_hash), value);
            else if (!strcmp(key, "project_slots"))
                copy_value(m->canonical_project_slots,
                           sizeof(m->canonical_project_slots), value);
            else if (!strcmp(key, "project_slots_hash"))
                copy_value(m->project_slots_hash,
                           sizeof(m->project_slots_hash), value);
        }
    }

    free(copy);
    return VLC_SUCCESS;
}

static const char *hash_value(const char *expected)
{
    return !strncmp(expected, "sha256:", 7) ? expected + 7 : expected;
}

static int check_hash(const char *package_path, const char *relpath,
                      const char *expected, vlc2ss_kernel_hash_mode_t mode,
                      char *err, size_t errlen)
{
    if (relpath[0] == '\0' || expected[0] == '\0') {
        seterr(err, errlen, "manifest is missing path/hash pair");
        return VLC_EGENERIC;
    }
    char *path = join_path(package_path, relpath);
    if (path == NULL)
        return VLC_ENOMEM;
    if (!is_file(path)) {
        seterr(err, errlen, "missing package file: %s", relpath);
        free(path);
        return VLC_EGENERIC;
    }
    char actual[VLC2SS_KERNEL_SHA256_HEX_SIZE];
    int ret = vlc2ss_kernel_sha256_file(path, mode, actual, err, errlen);
    free(path);
    if (ret != VLC_SUCCESS)
        return ret;
    if (strcmp(actual, hash_value(expected))) {
        seterr(err, errlen, "hash mismatch for %s: expected sha256:%s detected sha256:%s",
               relpath, hash_value(expected), actual);
        return VLC_EGENERIC;
    }
    return VLC_SUCCESS;
}

static long json_find_long(const char *json, const char *key, bool *found)
{
    char needle[96];
    snprintf(needle, sizeof(needle), "\"%s\"", key);
    const char *p = strstr(json, needle);
    if (p == NULL) {
        *found = false;
        return 0;
    }
    p = strchr(p + strlen(needle), ':');
    if (p == NULL) {
        *found = false;
        return 0;
    }
    ++p;
    while (isspace((unsigned char)*p))
        ++p;
    errno = 0;
    char *end = NULL;
    long v = strtol(p, &end, 10);
    *found = !errno && end != p;
    return v;
}

static int validate_patch_map(const char *package_path, const vlc2ss_kernel_manifest_t *m,
                              char *err, size_t errlen)
{
    int ret = check_hash(package_path, m->patch_map, m->patch_hash,
                         VLC2SS_KERNEL_HASH_RAW, err, errlen);
    if (ret != VLC_SUCCESS)
        return ret;

    char *path = join_path(package_path, m->patch_map);
    if (path == NULL)
        return VLC_ENOMEM;
    uint8_t *bytes = NULL;
    size_t len = 0;
    ret = read_file(path, &bytes, &len, err, errlen);
    free(path);
    if (ret != VLC_SUCCESS)
        return ret;

    bool found = false;
    long output_count = json_find_long((const char *)bytes, "output_count", &found);
    if (!found || output_count < 1 || (unsigned)output_count != m->output_count) {
        free(bytes);
        seterr(err, errlen, "patch map output_count mismatch: expected %u detected %ld",
               m->output_count, found ? output_count : -1L);
        return VLC_EGENERIC;
    }

    bool *seen = calloc(m->output_count, sizeof(*seen));
    if (seen == NULL) {
        free(bytes);
        return VLC_ENOMEM;
    }
    unsigned seen_count = 0;
    const char *p = (const char *)bytes;
    while ((p = strstr(p, "\"kernel_output_index\"")) != NULL) {
        p = strchr(p, ':');
        if (p == NULL)
            break;
        ++p;
        while (isspace((unsigned char)*p))
            ++p;
        errno = 0;
        char *end = NULL;
        long idx = strtol(p, &end, 10);
        if (errno || end == p || idx < 0 || (unsigned)idx >= m->output_count ||
            seen[idx]) {
            free(seen);
            free(bytes);
            seterr(err, errlen, "invalid or duplicate patch output index %ld", idx);
            return VLC_EGENERIC;
        }
        seen[idx] = true;
        ++seen_count;
        p = end;
    }
    free(seen);
    free(bytes);

    if (seen_count != m->output_count) {
        seterr(err, errlen, "patch map has %u outputs, expected %u",
               seen_count, m->output_count);
        return VLC_EGENERIC;
    }
    return VLC_SUCCESS;
}

static int load_matrix(const char *package_path, const vlc2ss_kernel_manifest_t *m,
                       float **out_matrix, char *err, size_t errlen)
{
    int ret = check_hash(package_path, m->matrix_file, m->matrix_hash,
                         VLC2SS_KERNEL_HASH_RAW, err, errlen);
    if (ret != VLC_SUCCESS)
        return ret;

    char *matrix_json = join_path(package_path, "runtime/matrix.json");
    if (matrix_json == NULL)
        return VLC_ENOMEM;
    bool has_matrix_json = is_file(matrix_json);
    free(matrix_json);
    if (!has_matrix_json) {
        seterr(err, errlen, "missing package file: runtime/matrix.json");
        return VLC_EGENERIC;
    }

    char *path = join_path(package_path, m->matrix_file);
    if (path == NULL)
        return VLC_ENOMEM;
    uint8_t *bytes = NULL;
    size_t len = 0;
    ret = read_file(path, &bytes, &len, err, errlen);
    free(path);
    if (ret != VLC_SUCCESS)
        return ret;

    size_t elems = (size_t)m->input_count * m->output_count;
    if (m->input_count == 0 || m->output_count == 0 ||
        elems > SIZE_MAX / sizeof(float) || len != elems * 4U) {
        free(bytes);
        seterr(err, errlen, "matrix byte length mismatch: expected %zu detected %zu",
               elems * 4U, len);
        return VLC_EGENERIC;
    }

    float *matrix = malloc(elems * sizeof(*matrix));
    if (matrix == NULL) {
        free(bytes);
        return VLC_ENOMEM;
    }
    for (size_t i = 0; i < elems; ++i) {
        uint32_t bits = (uint32_t)bytes[i * 4 + 0] |
                        ((uint32_t)bytes[i * 4 + 1] << 8) |
                        ((uint32_t)bytes[i * 4 + 2] << 16) |
                        ((uint32_t)bytes[i * 4 + 3] << 24);
        memcpy(&matrix[i], &bits, sizeof(matrix[i]));
        if (!isfinite(matrix[i])) {
            free(matrix);
            free(bytes);
            seterr(err, errlen, "matrix contains NaN or infinite value at element %zu", i);
            return VLC_EGENERIC;
        }
    }
    free(bytes);
    *out_matrix = matrix;
    return VLC_SUCCESS;
}

static int validate_required_manifest(const vlc2ss_kernel_manifest_t *m,
                                      char *err, size_t errlen)
{
    if (strcmp(m->schema, "vlc2ss-kernel-manifest-v1")) {
        seterr(err, errlen, "unsupported manifest schema: %s", m->schema);
        return VLC_EGENERIC;
    }
    if (strcmp(m->runtime_mode, "static-matrix")) {
        seterr(err, errlen, "unsupported runtime.mode: %s", m->runtime_mode);
        return VLC_EGENERIC;
    }
    if (strcmp(m->sample_format, "float32")) {
        seterr(err, errlen, "unsupported runtime.sample_format: %s", m->sample_format);
        return VLC_EGENERIC;
    }
    if (strcmp(m->matrix_layout, "row-major-input-source-by-speaker-output")) {
        seterr(err, errlen, "unsupported runtime.matrix_layout: %s", m->matrix_layout);
        return VLC_EGENERIC;
    }
    if (m->kernel_id[0] == '\0' || m->algorithm_name[0] == '\0' ||
        m->algorithm_version[0] == '\0' || m->matrix_file[0] == '\0' ||
        m->matrix_hash[0] == '\0' || m->patch_map[0] == '\0' ||
        m->patch_hash[0] == '\0') {
        seterr(err, errlen, "manifest is missing required kernel, algorithm, runtime, or patch fields");
        return VLC_EGENERIC;
    }
    if (m->input_count == 0 || m->output_count == 0 ||
        m->input_count > VLC2SS_KERNEL_MAX_INPUT_ROLES ||
        m->vlc_role_count != m->input_count) {
        seterr(err, errlen, "manifest role/input mismatch: input_count=%u role_count=%u",
               m->input_count, m->vlc_role_count);
        return VLC_EGENERIC;
    }
    if (m->project_xml[0] == '\0' || m->speaker_setup_xml[0] == '\0' ||
        m->source_positions_osc[0] == '\0' ||
        m->canonical_source_positions[0] == '\0' ||
        m->canonical_speaker_setup[0] == '\0' ||
        m->canonical_project_slots[0] == '\0') {
        seterr(err, errlen, "manifest must include project XML, speaker XML, source OSC, and canonical documents");
        return VLC_EGENERIC;
    }
    return VLC_SUCCESS;
}

int vlc2ss_kernel_package_load(const char *package_path,
                           vlc2ss_kernel_package_t **out_pkg,
                           char *err, size_t errlen)
{
    if (package_path == NULL || out_pkg == NULL || !is_dir(package_path)) {
        seterr(err, errlen, "kernel package path is not a directory: %s",
               package_path != NULL ? package_path : "(null)");
        return VLC_EGENERIC;
    }
    char *manifest_path = join_path(package_path, "manifest.yaml");
    if (manifest_path == NULL)
        return VLC_ENOMEM;
    if (!is_file(manifest_path)) {
        seterr(err, errlen, "missing manifest.yaml in %s", package_path);
        free(manifest_path);
        return VLC_EGENERIC;
    }

    uint8_t *bytes = NULL;
    size_t len = 0;
    int ret = read_file(manifest_path, &bytes, &len, err, errlen);
    free(manifest_path);
    if (ret != VLC_SUCCESS)
        return ret;

    vlc2ss_kernel_manifest_t m;
    ret = parse_manifest((const char *)bytes, &m, err, errlen);
    free(bytes);
    if (ret != VLC_SUCCESS)
        return ret;
    ret = validate_required_manifest(&m, err, errlen);
    if (ret != VLC_SUCCESS)
        return ret;

    if (check_hash(package_path, m.project_xml, m.project_xml_hash,
                   VLC2SS_KERNEL_HASH_RAW, err, errlen) != VLC_SUCCESS ||
        check_hash(package_path, m.speaker_setup_xml, m.speaker_setup_xml_hash,
                   VLC2SS_KERNEL_HASH_RAW, err, errlen) != VLC_SUCCESS ||
        check_hash(package_path, m.source_positions_osc, m.source_positions_osc_hash,
                   VLC2SS_KERNEL_HASH_TEXT_LF, err, errlen) != VLC_SUCCESS ||
        check_hash(package_path, m.canonical_source_positions, m.source_position_hash,
                   VLC2SS_KERNEL_HASH_RAW, err, errlen) != VLC_SUCCESS ||
        check_hash(package_path, m.canonical_speaker_setup, m.speaker_setup_hash,
                   VLC2SS_KERNEL_HASH_RAW, err, errlen) != VLC_SUCCESS ||
        check_hash(package_path, m.canonical_project_slots, m.project_slots_hash,
                   VLC2SS_KERNEL_HASH_RAW, err, errlen) != VLC_SUCCESS)
        return VLC_EGENERIC;

    ret = validate_patch_map(package_path, &m, err, errlen);
    if (ret != VLC_SUCCESS)
        return ret;

    float *matrix = NULL;
    ret = load_matrix(package_path, &m, &matrix, err, errlen);
    if (ret != VLC_SUCCESS)
        return ret;

    vlc2ss_kernel_package_t *pkg = calloc(1, sizeof(*pkg));
    if (pkg == NULL) {
        free(matrix);
        return VLC_ENOMEM;
    }
    pkg->package_path = strdup(package_path);
    pkg->kernel_id = strdup(m.kernel_id);
    pkg->algorithm_name = strdup(m.algorithm_name);
    pkg->algorithm_version = strdup(m.algorithm_version);
    pkg->runtime_mode = strdup(m.runtime_mode);
    pkg->matrix_hash = strdup(m.matrix_hash);
    pkg->input_count = m.input_count;
    pkg->output_count = m.output_count;
    pkg->matrix = matrix;
    copy_value(pkg->vlc_layout.layout_name, sizeof(pkg->vlc_layout.layout_name),
               m.vlc_layout_name);
    pkg->vlc_layout.count = m.vlc_role_count;
    for (unsigned i = 0; i < m.vlc_role_count; ++i)
        copy_value(pkg->vlc_layout.roles[i], sizeof(pkg->vlc_layout.roles[i]),
                   m.vlc_roles[i]);

    if (pkg->package_path == NULL || pkg->kernel_id == NULL ||
        pkg->algorithm_name == NULL || pkg->algorithm_version == NULL ||
        pkg->runtime_mode == NULL || pkg->matrix_hash == NULL) {
        vlc2ss_kernel_package_destroy(pkg);
        return VLC_ENOMEM;
    }

    *out_pkg = pkg;
    return VLC_SUCCESS;
}

int vlc2ss_kernel_package_validate_vlc_format(const vlc2ss_kernel_package_t *pkg,
                                          const audio_sample_format_t *fmt,
                                          char *err, size_t errlen)
{
    if (pkg == NULL)
        return VLC_EGENERIC;
    vlc2ss_kernel_vlc_layout_t detected;
    int ret = vlc2ss_kernel_vlc_layout_from_format(fmt, &detected, err, errlen);
    if (ret != VLC_SUCCESS)
        return ret;

    if (strcmp(detected.layout_name, pkg->vlc_layout.layout_name) ||
        detected.count != pkg->vlc_layout.count) {
        seterr(err, errlen, "VLC layout mismatch: expected %s/%u roles detected %s/%u roles",
               pkg->vlc_layout.layout_name, pkg->vlc_layout.count,
               detected.layout_name, detected.count);
        return VLC_EGENERIC;
    }
    for (unsigned i = 0; i < detected.count; ++i) {
        if (strcmp(detected.roles[i], pkg->vlc_layout.roles[i])) {
            seterr(err, errlen, "VLC role mismatch at index %u: expected %s detected %s",
                   i, pkg->vlc_layout.roles[i], detected.roles[i]);
            return VLC_EGENERIC;
        }
    }
    return VLC_SUCCESS;
}

int vlc2ss_kernel_package_render_f32_interleaved(const vlc2ss_kernel_package_t *pkg,
                                             const float *input,
                                             unsigned frames,
                                             float *output)
{
    if (pkg == NULL || input == NULL || output == NULL)
        return VLC_EGENERIC;
    const unsigned inputs = pkg->input_count;
    const unsigned outputs = pkg->output_count;
    for (unsigned frame = 0; frame < frames; ++frame) {
        const float *in = input + (size_t)frame * inputs;
        float *out = output + (size_t)frame * outputs;
        memset(out, 0, (size_t)outputs * sizeof(*out));
        for (unsigned i = 0; i < inputs; ++i) {
            const float sample = in[i];
            const float *row = pkg->matrix + (size_t)i * outputs;
            for (unsigned o = 0; o < outputs; ++o)
                out[o] += sample * row[o];
        }
    }
    return VLC_SUCCESS;
}

const char *vlc2ss_kernel_package_id(const vlc2ss_kernel_package_t *pkg)
{
    return pkg != NULL ? pkg->kernel_id : "";
}

const char *vlc2ss_kernel_package_algorithm(const vlc2ss_kernel_package_t *pkg)
{
    return pkg != NULL ? pkg->algorithm_name : "";
}

const char *vlc2ss_kernel_package_algorithm_version(const vlc2ss_kernel_package_t *pkg)
{
    return pkg != NULL ? pkg->algorithm_version : "";
}

const char *vlc2ss_kernel_package_runtime_mode(const vlc2ss_kernel_package_t *pkg)
{
    return pkg != NULL ? pkg->runtime_mode : "";
}

const char *vlc2ss_kernel_package_matrix_hash(const vlc2ss_kernel_package_t *pkg)
{
    return pkg != NULL ? pkg->matrix_hash : "";
}

const vlc2ss_kernel_vlc_layout_t *vlc2ss_kernel_package_vlc_layout(const vlc2ss_kernel_package_t *pkg)
{
    return pkg != NULL ? &pkg->vlc_layout : NULL;
}

unsigned vlc2ss_kernel_package_input_count(const vlc2ss_kernel_package_t *pkg)
{
    return pkg != NULL ? pkg->input_count : 0;
}

unsigned vlc2ss_kernel_package_output_count(const vlc2ss_kernel_package_t *pkg)
{
    return pkg != NULL ? pkg->output_count : 0;
}

void vlc2ss_kernel_package_destroy(vlc2ss_kernel_package_t *pkg)
{
    if (pkg == NULL)
        return;
    free(pkg->package_path);
    free(pkg->kernel_id);
    free(pkg->algorithm_name);
    free(pkg->algorithm_version);
    free(pkg->runtime_mode);
    free(pkg->matrix_hash);
    free(pkg->matrix);
    free(pkg);
}
