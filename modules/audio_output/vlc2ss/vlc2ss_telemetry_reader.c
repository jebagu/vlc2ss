#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "vlc2ss_telemetry_reader.h"

typedef struct {
    uint64_t magic;
    uint32_t schema_version;
    uint32_t struct_size;
    uint32_t status;
    uint32_t writer_pid;
    uint64_t heartbeat_unix_ms;
    uint64_t stream_generation;
    uint64_t rendered_frames;
    uint64_t timing_report_count;
    uint64_t underrun_count;
    uint64_t overrun_count;
    uint64_t file_ring_overrun_count;
    uint64_t level_stats_drop_count;
    uint32_t sample_rate;
    uint32_t input_channel_count;
    uint32_t output_channel_count;
    uint32_t reserved0;
    char provider_id[VLC2SS_TELEMETRY_PROVIDER_ID_MAX];
    char renderer_id[VLC2SS_TELEMETRY_RENDERER_ID_MAX];
    char backend_name[VLC2SS_TELEMETRY_BACKEND_NAME_MAX];
    char input_layout_name[VLC2SS_TELEMETRY_INPUT_LAYOUT_NAME_MAX];
    char error_message[VLC2SS_TELEMETRY_ERROR_MESSAGE_MAX];
    vlc2ss_telemetry_level_t input_levels[VLC2SS_MAX_INPUT_CHANNELS];
    vlc2ss_telemetry_level_t output_levels[VLC2SS_OUTPUT_CHANNELS];
} vlc2ss_legacy_telemetry_snapshot_t;

typedef struct {
    uint64_t sequence_start;
    vlc2ss_legacy_telemetry_snapshot_t snapshot;
    uint64_t sequence_end;
} vlc2ss_legacy_telemetry_shared_t;

typedef struct {
    char provider_id[VLC2SS_TELEMETRY_PROVIDER_ID_MAX];
    char shm_name[PATH_MAX + 16];
    long pid;
    bool has_pid;
} vlc2ss_provider_registry_entry_t;

_Static_assert(sizeof(vlc2ss_legacy_telemetry_snapshot_t) == 2976,
               "vlc2ss legacy telemetry snapshot size changed");
_Static_assert(sizeof(vlc2ss_legacy_telemetry_shared_t) == 2992,
               "vlc2ss legacy telemetry shared size changed");

static void set_error(vlc2ss_telemetry_read_result_t *result, const char *msg)
{
    if (result == NULL || msg == NULL)
        return;
    snprintf(result->error, sizeof(result->error), "%s", msg);
}

uint64_t vlc2ss_telemetry_now_unix_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}

int vlc2ss_telemetry_registry_dir(char *out, size_t out_size)
{
    const char *tmp = getenv("TMPDIR");
    if (tmp == NULL || tmp[0] == '\0')
        tmp = "/tmp";
    int n = snprintf(out, out_size, "%s/vlc2ss/vlc-providers", tmp);
    return n > 0 && (size_t)n < out_size ? 0 : -1;
}

const char *vlc2ss_telemetry_status_string(int status)
{
    switch (status) {
        case VLC2SS_TELEMETRY_STATUS_NO_PROVIDER:
            return "no_provider";
        case VLC2SS_TELEMETRY_STATUS_STALE:
            return "stale";
        case VLC2SS_TELEMETRY_STATUS_ACTIVE:
            return "active";
        case VLC2SS_TELEMETRY_STATUS_INVALID:
            return "invalid";
        default:
            return "invalid";
    }
}

static bool has_suffix(const char *value, const char *suffix)
{
    size_t value_len = value != NULL ? strlen(value) : 0;
    size_t suffix_len = suffix != NULL ? strlen(suffix) : 0;
    return value_len >= suffix_len &&
           strcmp(value + value_len - suffix_len, suffix) == 0;
}

static bool pid_is_live(long pid)
{
    if (pid <= 0)
        return false;
    if (kill((pid_t)pid, 0) == 0)
        return true;
    return errno == EPERM;
}

static int read_registry_file(const char *path,
                              vlc2ss_provider_registry_entry_t *entry)
{
    FILE *file = fopen(path, "r");
    if (file == NULL)
        return -1;

    char line[PATH_MAX + 64];
    memset(entry, 0, sizeof(*entry));
    while (fgets(line, sizeof(line), file) != NULL) {
        char *value = strchr(line, '=');
        if (value == NULL)
            continue;
        *value++ = '\0';
        value[strcspn(value, "\r\n")] = '\0';
        if (!strcmp(line, "provider_id")) {
            snprintf(entry->provider_id, sizeof(entry->provider_id), "%s",
                     value);
        } else if (!strcmp(line, "shm_name")) {
            snprintf(entry->shm_name, sizeof(entry->shm_name), "%s", value);
        } else if (!strcmp(line, "pid")) {
            char *end = NULL;
            errno = 0;
            long pid = strtol(value, &end, 10);
            if (errno == 0 && end != value && *end == '\0') {
                entry->pid = pid;
                entry->has_pid = true;
            }
        }
    }

    fclose(file);
    return entry->shm_name[0] != '\0' ? 0 : -1;
}

static int provider_to_shm_name(const char *provider, char *shm_name,
                                size_t shm_name_size)
{
    if (provider == NULL || provider[0] == '\0')
        return -1;
    if (provider[0] == '/') {
        snprintf(shm_name, shm_name_size, "%s", provider);
        return 0;
    }

    char dir[PATH_MAX];
    if (vlc2ss_telemetry_registry_dir(dir, sizeof(dir)) != 0)
        return -1;

    char path[PATH_MAX];
    int n = snprintf(path, sizeof(path), "%s/%s.provider", dir, provider);
    vlc2ss_provider_registry_entry_t entry;
    if (n > 0 && (size_t)n < sizeof(path) &&
        read_registry_file(path, &entry) == 0) {
        snprintf(shm_name, shm_name_size, "%s", entry.shm_name);
        return 0;
    }

    n = snprintf(path, sizeof(path), "%s/%s", dir, provider);
    if (n > 0 && (size_t)n < sizeof(path) &&
        read_registry_file(path, &entry) == 0) {
        snprintf(shm_name, shm_name_size, "%s", entry.shm_name);
        return 0;
    }

    return -1;
}

static void copy_string(char *dst, size_t dst_size, const char *src)
{
    if (dst == NULL || dst_size == 0)
        return;
    snprintf(dst, dst_size, "%s", src != NULL ? src : "");
}

static vlc2ss_telemetry_snapshot_t
snapshot_from_legacy(const vlc2ss_legacy_telemetry_snapshot_t *legacy)
{
    vlc2ss_telemetry_snapshot_t snapshot = { 0 };
    snapshot.magic = legacy->magic;
    snapshot.schema_version = VLC2SS_TELEMETRY_SCHEMA_VERSION;
    snapshot.struct_size = sizeof(snapshot);
    snapshot.status = legacy->status;
    snapshot.writer_pid = legacy->writer_pid;
    snapshot.heartbeat_unix_ms = legacy->heartbeat_unix_ms;
    snapshot.stream_generation = legacy->stream_generation;
    snapshot.rendered_frames = legacy->rendered_frames;
    snapshot.timing_report_count = legacy->timing_report_count;
    snapshot.underrun_count = legacy->underrun_count;
    snapshot.overrun_count = legacy->overrun_count;
    snapshot.file_ring_overrun_count = legacy->file_ring_overrun_count;
    snapshot.level_stats_drop_count = legacy->level_stats_drop_count;
    snapshot.sample_rate = legacy->sample_rate;
    snapshot.input_channel_count = legacy->input_channel_count;
    snapshot.output_channel_count = legacy->output_channel_count;
    copy_string(snapshot.provider_id, sizeof(snapshot.provider_id),
                legacy->provider_id);
    copy_string(snapshot.renderer_id, sizeof(snapshot.renderer_id),
                legacy->renderer_id);
    copy_string(snapshot.backend_name, sizeof(snapshot.backend_name),
                legacy->backend_name);
    copy_string(snapshot.input_layout_name, sizeof(snapshot.input_layout_name),
                legacy->input_layout_name);
    copy_string(snapshot.error_message, sizeof(snapshot.error_message),
                legacy->error_message);
    memcpy(snapshot.input_levels, legacy->input_levels,
           sizeof(legacy->input_levels));
    memcpy(snapshot.output_levels, legacy->output_levels,
           sizeof(legacy->output_levels));
    return snapshot;
}

static int read_shm_name(const char *shm_name, uint64_t stale_after_ms,
                         vlc2ss_telemetry_read_result_t *result)
{
    int fd;
    if (strncmp(shm_name, "file:", 5) == 0)
        fd = open(shm_name + 5, O_RDONLY);
    else
        fd = shm_open(shm_name, O_RDONLY, 0);
    if (fd < 0) {
        result->status = VLC2SS_TELEMETRY_STATUS_NO_PROVIDER;
        set_error(result, "provider shared mapping is not available");
        return -1;
    }

    struct stat st;
    if (fstat(fd, &st) != 0) {
        close(fd);
        result->status = VLC2SS_TELEMETRY_STATUS_INVALID;
        set_error(result, "provider shared memory size is unavailable");
        return -1;
    }

    if (st.st_size < (off_t)sizeof(vlc2ss_legacy_telemetry_shared_t)) {
        close(fd);
        result->status = VLC2SS_TELEMETRY_STATUS_INVALID;
        set_error(result, "provider shared memory size is invalid");
        return -1;
    }

    const size_t map_size =
        st.st_size >= (off_t)sizeof(vlc2ss_telemetry_shared_t)
            ? sizeof(vlc2ss_telemetry_shared_t)
            : sizeof(vlc2ss_legacy_telemetry_shared_t);
    void *mapped = mmap(NULL, map_size, PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (mapped == MAP_FAILED) {
        result->status = VLC2SS_TELEMETRY_STATUS_INVALID;
        set_error(result, "provider shared memory could not be mapped");
        return -1;
    }

    uint64_t start;
    uint64_t end;
    vlc2ss_telemetry_snapshot_t snapshot;
    const vlc2ss_legacy_telemetry_shared_t *legacy_view = mapped;
    const bool legacy =
        legacy_view->snapshot.struct_size ==
        sizeof(vlc2ss_legacy_telemetry_snapshot_t);
    if (legacy) {
        start = legacy_view->sequence_start;
        snapshot = snapshot_from_legacy(&legacy_view->snapshot);
        end = legacy_view->sequence_end;
    } else {
        const vlc2ss_telemetry_shared_t *shared = mapped;
        start = shared->sequence_start;
        snapshot = shared->snapshot;
        end = shared->sequence_end;
    }
    munmap(mapped, map_size);

    if (start == 0 || start != end || (start & 1U) != 0) {
        result->status = VLC2SS_TELEMETRY_STATUS_INVALID;
        set_error(result, "snapshot sequence is torn");
        return 0;
    }
    if (snapshot.magic != VLC2SS_TELEMETRY_MAGIC ||
        snapshot.schema_version != VLC2SS_TELEMETRY_SCHEMA_VERSION ||
        snapshot.struct_size != sizeof(vlc2ss_telemetry_snapshot_t)) {
        result->status = VLC2SS_TELEMETRY_STATUS_INVALID;
        set_error(result, "snapshot schema is invalid");
        return 0;
    }

    result->snapshot = snapshot;
    result->sequence = end;
    uint64_t now = vlc2ss_telemetry_now_unix_ms();
    if (snapshot.heartbeat_unix_ms == 0 ||
        (now > snapshot.heartbeat_unix_ms &&
         now - snapshot.heartbeat_unix_ms > stale_after_ms)) {
        result->status = VLC2SS_TELEMETRY_STATUS_STALE;
        set_error(result, "snapshot heartbeat is stale");
        return 0;
    }

    result->status = VLC2SS_TELEMETRY_STATUS_ACTIVE;
    result->error[0] = '\0';
    return 0;
}

static int scan_registry(uint64_t stale_after_ms,
                         vlc2ss_telemetry_read_result_t *result)
{
    char dir_path[PATH_MAX];
    if (vlc2ss_telemetry_registry_dir(dir_path, sizeof(dir_path)) != 0) {
        result->status = VLC2SS_TELEMETRY_STATUS_NO_PROVIDER;
        set_error(result, "provider registry path is too long");
        return -1;
    }

    DIR *dir = opendir(dir_path);
    if (dir == NULL) {
        result->status = VLC2SS_TELEMETRY_STATUS_NO_PROVIDER;
        set_error(result, "no provider registry found");
        return -1;
    }

    vlc2ss_telemetry_read_result_t best = { 0 };
    best.status = VLC2SS_TELEMETRY_STATUS_NO_PROVIDER;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (ent->d_name[0] == '.')
            continue;
        if (!has_suffix(ent->d_name, ".provider"))
            continue;
        char path[PATH_MAX];
        int n = snprintf(path, sizeof(path), "%s/%s", dir_path, ent->d_name);
        if (n <= 0 || (size_t)n >= sizeof(path))
            continue;
        vlc2ss_provider_registry_entry_t entry;
        if (read_registry_file(path, &entry) != 0) {
            unlink(path);
            continue;
        }
        if (entry.has_pid && !pid_is_live(entry.pid)) {
            unlink(path);
            continue;
        }
        vlc2ss_telemetry_read_result_t candidate = { 0 };
        read_shm_name(entry.shm_name, stale_after_ms, &candidate);
        if (candidate.status == VLC2SS_TELEMETRY_STATUS_NO_PROVIDER) {
            unlink(path);
            continue;
        }
        if (entry.provider_id[0] != '\0' &&
            candidate.snapshot.provider_id[0] != '\0' &&
            strcmp(entry.provider_id, candidate.snapshot.provider_id) != 0) {
            unlink(path);
            continue;
        }
        if (candidate.status == VLC2SS_TELEMETRY_STATUS_ACTIVE) {
            if (best.status != VLC2SS_TELEMETRY_STATUS_ACTIVE ||
                candidate.snapshot.heartbeat_unix_ms >
                    best.snapshot.heartbeat_unix_ms ||
                (candidate.snapshot.heartbeat_unix_ms ==
                     best.snapshot.heartbeat_unix_ms &&
                 strcmp(candidate.snapshot.provider_id,
                        best.snapshot.provider_id) > 0)) {
                best = candidate;
            }
            continue;
        }
        if (candidate.status == VLC2SS_TELEMETRY_STATUS_STALE) {
            unlink(path);
            continue;
        }
        if (best.status == VLC2SS_TELEMETRY_STATUS_NO_PROVIDER)
            best = candidate;
    }

    closedir(dir);
    *result = best;
    if (result->status == VLC2SS_TELEMETRY_STATUS_NO_PROVIDER)
        set_error(result, "no provider found");
    return result->status == VLC2SS_TELEMETRY_STATUS_NO_PROVIDER ? -1 : 0;
}

int vlc2ss_telemetry_read_once(const char *provider,
                               uint64_t stale_after_ms,
                               vlc2ss_telemetry_read_result_t *result)
{
    if (result == NULL)
        return -1;
    memset(result, 0, sizeof(*result));
    if (stale_after_ms == 0)
        stale_after_ms = 2000;

    if (provider == NULL || provider[0] == '\0')
        return scan_registry(stale_after_ms, result);

    char shm_name[PATH_MAX + 16];
    if (provider_to_shm_name(provider, shm_name, sizeof(shm_name)) != 0) {
        result->status = VLC2SS_TELEMETRY_STATUS_NO_PROVIDER;
        set_error(result, "requested provider was not found");
        return -1;
    }
    return read_shm_name(shm_name, stale_after_ms, result);
}
