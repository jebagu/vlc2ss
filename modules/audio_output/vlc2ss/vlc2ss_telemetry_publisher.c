#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vlc_common.h>
#include <vlc_threads.h>

#include "vlc2ss_telemetry_publisher.h"
#include "vlc2ss_telemetry_reader.h"
#include "vlc2ss_spsc_ring.h"

struct vlc2ss_telemetry_publisher {
    vlc2ss_spsc_ring_t stats_queue;
    vlc2ss_telemetry_shared_t *shared;
    vlc_thread_t thread;
    atomic_bool stop_requested;
    atomic_uint_fast64_t rendered_frames;
    atomic_uint_fast64_t timing_report_count;
    atomic_uint_fast64_t file_ring_overrun_count;
    atomic_uint_fast64_t level_stats_drop_count;
    atomic_uint_fast64_t stream_generation;
    atomic_bool levels_reset_requested;
    atomic_uint backend_diagnostics_available;
    atomic_uint backend_dry_run;
    atomic_uint backend_physical_proof;
    atomic_uint backend_stream_open;
    atomic_uint backend_handoff_ready;
    atomic_uint backend_callback_ready;
    atomic_uint backend_handoff_capacity_frames;
    atomic_uint backend_handoff_available_frames;
    atomic_uint backend_device_output_channels;
    atomic_uint backend_device_output_buffer_count;
    atomic_uint backend_device_max_channels_per_buffer;
    atomic_uint backend_configured_channel_start;
    atomic_uint backend_configured_channel_count;
    atomic_uint backend_device_sample_rate_match;
    atomic_uint backend_device_format_facts_ready;
    atomic_uint_fast64_t backend_device_nominal_sample_rate_bits;
    atomic_uint_fast64_t backend_handoff_write_count;
    atomic_uint_fast64_t backend_handoff_read_count;
    atomic_uint_fast64_t backend_handoff_overrun_frames;
    atomic_uint_fast64_t backend_handoff_underrun_frames;
    atomic_uint_fast64_t backend_callback_count;
    atomic_uint_fast64_t backend_accepted_frames;
    atomic_uint_fast64_t backend_rejected_frames;
    atomic_uint monitor_backend_diagnostics_available;
    atomic_uint monitor_backend_physical_output_enabled;
    atomic_uint monitor_backend_prepared;
    atomic_uint monitor_backend_stream_open;
    atomic_uint monitor_backend_physical_proof;
    atomic_uint monitor_backend_handoff_ready;
    atomic_uint monitor_backend_callback_ready;
    atomic_uint monitor_backend_handoff_capacity_frames;
    atomic_uint monitor_backend_handoff_available_frames;
    atomic_uint monitor_backend_device_output_channels;
    atomic_uint monitor_backend_device_output_buffer_count;
    atomic_uint monitor_backend_device_max_channels_per_buffer;
    atomic_uint monitor_backend_configured_channel_start;
    atomic_uint monitor_backend_configured_channel_count;
    atomic_uint monitor_backend_device_sample_rate_match;
    atomic_uint monitor_backend_device_format_facts_ready;
    atomic_uint_fast64_t monitor_backend_device_nominal_sample_rate_bits;
    atomic_uint_fast64_t monitor_backend_handoff_write_count;
    atomic_uint_fast64_t monitor_backend_handoff_read_count;
    atomic_uint_fast64_t monitor_backend_handoff_overrun_frames;
    atomic_uint_fast64_t monitor_backend_handoff_underrun_frames;
    atomic_uint_fast64_t monitor_backend_callback_count;
    atomic_uint_fast64_t monitor_backend_accepted_frames;
    atomic_uint_fast64_t monitor_backend_rejected_frames;
    uint64_t sequence;
    vlc2ss_meter_source_t *meter_source;
    uint64_t meter_source_generation;
    char provider_id[VLC2SS_TELEMETRY_PROVIDER_ID_MAX];
    atomic_uchar backend_selected_device_uid[VLC2SS_TELEMETRY_DEVICE_UID_MAX];
    atomic_uchar backend_name_snapshot[VLC2SS_TELEMETRY_DEVICE_NAME_MAX];
    atomic_uchar backend_actual_device_name[VLC2SS_TELEMETRY_DEVICE_NAME_MAX];
    atomic_uchar monitor_backend_selected_device_uid[
        VLC2SS_TELEMETRY_DEVICE_UID_MAX];
    atomic_uchar monitor_backend_name_snapshot[
        VLC2SS_TELEMETRY_DEVICE_NAME_MAX];
    atomic_uchar monitor_backend_actual_device_name[
        VLC2SS_TELEMETRY_DEVICE_NAME_MAX];
    atomic_uchar monitor_backend_state[VLC2SS_TELEMETRY_ROUTE_STATE_MAX];
    atomic_uchar monitor_backend_message[VLC2SS_TELEMETRY_ERROR_MESSAGE_MAX];
    char shm_name[PATH_MAX + 16];
    char map_path[PATH_MAX];
    char registry_path[PATH_MAX];
    bool thread_started;
    bool file_backed;
};

static atomic_uint publisher_counter;

static uint64_t double_to_bits(double value)
{
    uint64_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static double bits_to_double(uint64_t bits)
{
    double value = 0.0;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static void atomic_string_init(atomic_uchar *dst, size_t dst_size)
{
    for (size_t i = 0; i < dst_size; ++i)
        atomic_init(&dst[i], 0);
}

static void atomic_string_store(atomic_uchar *dst, size_t dst_size,
                                const char *src)
{
    if (dst == NULL || dst_size == 0)
        return;
    if (src == NULL)
        src = "";
    size_t i = 0;
    for (; i + 1 < dst_size && src[i] != '\0'; ++i)
        atomic_store_explicit(&dst[i], (unsigned char)src[i],
                              memory_order_release);
    atomic_store_explicit(&dst[i], 0, memory_order_release);
    for (++i; i < dst_size; ++i)
        atomic_store_explicit(&dst[i], 0, memory_order_release);
}

static void atomic_string_load(char *dst, size_t dst_size,
                               const atomic_uchar *src, size_t src_size)
{
    if (dst == NULL || dst_size == 0)
        return;
    size_t limit = src_size < dst_size ? src_size : dst_size;
    size_t i = 0;
    for (; i + 1 < limit; ++i) {
        unsigned char ch = atomic_load_explicit(&src[i], memory_order_acquire);
        dst[i] = (char)ch;
        if (ch == 0)
            return;
    }
    dst[i] = '\0';
}

static void startup_error(const vlc2ss_telemetry_publisher_config_t *config,
                          const char *message)
{
    if (config != NULL && config->log_obj != NULL)
        VLC2SS_LOG_ERROR(config->log_obj,
                         "VLC2SS: telemetry startup: %s", message);
}

static void startup_errno(const vlc2ss_telemetry_publisher_config_t *config,
                          const char *message)
{
    if (config != NULL && config->log_obj != NULL)
        VLC2SS_LOG_ERROR(config->log_obj,
                         "VLC2SS: telemetry startup: %s: %s",
                         message, strerror(errno));
}

static int make_registry_dirs(void)
{
    char providers[PATH_MAX];
    if (vlc2ss_telemetry_registry_dir(providers, sizeof(providers)) != 0)
        return VLC_EGENERIC;

    const char *tmp = getenv("TMPDIR");
    if (tmp == NULL || tmp[0] == '\0')
        tmp = "/tmp";

    char base[PATH_MAX];
    int n = snprintf(base, sizeof(base), "%s/vlc2ss", tmp);
    if (n <= 0 || (size_t)n >= sizeof(base))
        return VLC_EGENERIC;

    if (mkdir(base, 0700) != 0 && errno != EEXIST)
        return VLC_EGENERIC;
    if (mkdir(providers, 0700) != 0 && errno != EEXIST)
        return VLC_EGENERIC;
    return VLC_SUCCESS;
}

static int write_registry_file(vlc2ss_telemetry_publisher_t *publisher)
{
    char dir[PATH_MAX];
    if (vlc2ss_telemetry_registry_dir(dir, sizeof(dir)) != 0)
        return VLC_EGENERIC;
    int n = snprintf(publisher->registry_path, sizeof(publisher->registry_path),
                     "%s/%s.provider", dir, publisher->provider_id);
    if (n <= 0 || (size_t)n >= sizeof(publisher->registry_path))
        return VLC_EGENERIC;

    char tmp_path[PATH_MAX];
    n = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%ld",
                 publisher->registry_path, (long)getpid());
    if (n <= 0 || (size_t)n >= sizeof(tmp_path))
        return VLC_EGENERIC;

    FILE *file = fopen(tmp_path, "w");
    if (file == NULL)
        return VLC_EGENERIC;
    fprintf(file, "provider_id=%s\n", publisher->provider_id);
    fprintf(file, "shm_name=%s\n", publisher->shm_name);
    fprintf(file, "pid=%ld\n", (long)getpid());
    int ret = fclose(file) == 0 ? VLC_SUCCESS : VLC_EGENERIC;
    if (ret == VLC_SUCCESS && rename(tmp_path, publisher->registry_path) != 0)
        ret = VLC_EGENERIC;
    if (ret != VLC_SUCCESS)
        unlink(tmp_path);
    return ret;
}

static void unlink_mapping(vlc2ss_telemetry_publisher_t *publisher)
{
    if (publisher->file_backed) {
        if (publisher->map_path[0] != '\0')
            unlink(publisher->map_path);
    } else if (publisher->shm_name[0] != '\0') {
        shm_unlink(publisher->shm_name);
    }
}

static void publish_snapshot(vlc2ss_telemetry_publisher_t *publisher,
                             vlc2ss_telemetry_snapshot_t *snapshot)
{
    snapshot->heartbeat_unix_ms = vlc2ss_telemetry_now_unix_ms();
    snapshot->rendered_frames =
        atomic_load_explicit(&publisher->rendered_frames, memory_order_acquire);
    snapshot->timing_report_count =
        atomic_load_explicit(&publisher->timing_report_count, memory_order_acquire);
    snapshot->file_ring_overrun_count =
        atomic_load_explicit(&publisher->file_ring_overrun_count,
                             memory_order_acquire);
    snapshot->level_stats_drop_count =
        atomic_load_explicit(&publisher->level_stats_drop_count,
                             memory_order_acquire);
    snapshot->stream_generation =
        atomic_load_explicit(&publisher->stream_generation, memory_order_acquire);
    snapshot->backend_diagnostics_available =
        atomic_load_explicit(&publisher->backend_diagnostics_available,
                             memory_order_acquire);
    snapshot->backend_dry_run =
        atomic_load_explicit(&publisher->backend_dry_run, memory_order_acquire);
    snapshot->backend_physical_proof =
        atomic_load_explicit(&publisher->backend_physical_proof,
                             memory_order_acquire);
    snapshot->backend_stream_open =
        atomic_load_explicit(&publisher->backend_stream_open,
                             memory_order_acquire);
    snapshot->backend_handoff_ready =
        atomic_load_explicit(&publisher->backend_handoff_ready,
                             memory_order_acquire);
    snapshot->backend_callback_ready =
        atomic_load_explicit(&publisher->backend_callback_ready,
                             memory_order_acquire);
    snapshot->backend_handoff_capacity_frames =
        atomic_load_explicit(&publisher->backend_handoff_capacity_frames,
                             memory_order_acquire);
    snapshot->backend_handoff_available_frames =
        atomic_load_explicit(&publisher->backend_handoff_available_frames,
                             memory_order_acquire);
    snapshot->backend_device_output_channels =
        atomic_load_explicit(&publisher->backend_device_output_channels,
                             memory_order_acquire);
    snapshot->backend_device_output_buffer_count =
        atomic_load_explicit(&publisher->backend_device_output_buffer_count,
                             memory_order_acquire);
    snapshot->backend_device_max_channels_per_buffer =
        atomic_load_explicit(&publisher->backend_device_max_channels_per_buffer,
                             memory_order_acquire);
    snapshot->backend_configured_channel_start =
        atomic_load_explicit(&publisher->backend_configured_channel_start,
                             memory_order_acquire);
    snapshot->backend_configured_channel_count =
        atomic_load_explicit(&publisher->backend_configured_channel_count,
                             memory_order_acquire);
    snapshot->backend_device_sample_rate_match =
        atomic_load_explicit(&publisher->backend_device_sample_rate_match,
                             memory_order_acquire);
    snapshot->backend_device_format_facts_ready =
        atomic_load_explicit(&publisher->backend_device_format_facts_ready,
                             memory_order_acquire);
    snapshot->backend_device_nominal_sample_rate =
        bits_to_double(atomic_load_explicit(
            &publisher->backend_device_nominal_sample_rate_bits,
            memory_order_acquire));
    snapshot->backend_handoff_write_count =
        atomic_load_explicit(&publisher->backend_handoff_write_count,
                             memory_order_acquire);
    snapshot->backend_handoff_read_count =
        atomic_load_explicit(&publisher->backend_handoff_read_count,
                             memory_order_acquire);
    snapshot->backend_handoff_overrun_frames =
        atomic_load_explicit(&publisher->backend_handoff_overrun_frames,
                             memory_order_acquire);
    snapshot->backend_handoff_underrun_frames =
        atomic_load_explicit(&publisher->backend_handoff_underrun_frames,
                             memory_order_acquire);
    snapshot->backend_callback_count =
        atomic_load_explicit(&publisher->backend_callback_count,
                             memory_order_acquire);
    snapshot->backend_accepted_frames =
        atomic_load_explicit(&publisher->backend_accepted_frames,
                             memory_order_acquire);
    snapshot->backend_rejected_frames =
        atomic_load_explicit(&publisher->backend_rejected_frames,
                             memory_order_acquire);
    snapshot->monitor_backend_diagnostics_available =
        atomic_load_explicit(&publisher->monitor_backend_diagnostics_available,
                             memory_order_acquire);
    snapshot->monitor_backend_physical_output_enabled =
        atomic_load_explicit(
            &publisher->monitor_backend_physical_output_enabled,
            memory_order_acquire);
    snapshot->monitor_backend_prepared =
        atomic_load_explicit(&publisher->monitor_backend_prepared,
                             memory_order_acquire);
    snapshot->monitor_backend_stream_open =
        atomic_load_explicit(&publisher->monitor_backend_stream_open,
                             memory_order_acquire);
    snapshot->monitor_backend_physical_proof =
        atomic_load_explicit(&publisher->monitor_backend_physical_proof,
                             memory_order_acquire);
    snapshot->monitor_backend_handoff_ready =
        atomic_load_explicit(&publisher->monitor_backend_handoff_ready,
                             memory_order_acquire);
    snapshot->monitor_backend_callback_ready =
        atomic_load_explicit(&publisher->monitor_backend_callback_ready,
                             memory_order_acquire);
    snapshot->monitor_backend_handoff_capacity_frames =
        atomic_load_explicit(
            &publisher->monitor_backend_handoff_capacity_frames,
            memory_order_acquire);
    snapshot->monitor_backend_handoff_available_frames =
        atomic_load_explicit(
            &publisher->monitor_backend_handoff_available_frames,
            memory_order_acquire);
    snapshot->monitor_backend_device_output_channels =
        atomic_load_explicit(
            &publisher->monitor_backend_device_output_channels,
            memory_order_acquire);
    snapshot->monitor_backend_device_output_buffer_count =
        atomic_load_explicit(
            &publisher->monitor_backend_device_output_buffer_count,
            memory_order_acquire);
    snapshot->monitor_backend_device_max_channels_per_buffer =
        atomic_load_explicit(
            &publisher->monitor_backend_device_max_channels_per_buffer,
            memory_order_acquire);
    snapshot->monitor_backend_configured_channel_start =
        atomic_load_explicit(
            &publisher->monitor_backend_configured_channel_start,
            memory_order_acquire);
    snapshot->monitor_backend_configured_channel_count =
        atomic_load_explicit(
            &publisher->monitor_backend_configured_channel_count,
            memory_order_acquire);
    snapshot->monitor_backend_device_sample_rate_match =
        atomic_load_explicit(
            &publisher->monitor_backend_device_sample_rate_match,
            memory_order_acquire);
    snapshot->monitor_backend_device_format_facts_ready =
        atomic_load_explicit(
            &publisher->monitor_backend_device_format_facts_ready,
            memory_order_acquire);
    snapshot->monitor_backend_device_nominal_sample_rate =
        bits_to_double(atomic_load_explicit(
            &publisher->monitor_backend_device_nominal_sample_rate_bits,
            memory_order_acquire));
    snapshot->monitor_backend_handoff_write_count =
        atomic_load_explicit(&publisher->monitor_backend_handoff_write_count,
                             memory_order_acquire);
    snapshot->monitor_backend_handoff_read_count =
        atomic_load_explicit(&publisher->monitor_backend_handoff_read_count,
                             memory_order_acquire);
    snapshot->monitor_backend_handoff_overrun_frames =
        atomic_load_explicit(
            &publisher->monitor_backend_handoff_overrun_frames,
            memory_order_acquire);
    snapshot->monitor_backend_handoff_underrun_frames =
        atomic_load_explicit(
            &publisher->monitor_backend_handoff_underrun_frames,
            memory_order_acquire);
    snapshot->monitor_backend_callback_count =
        atomic_load_explicit(&publisher->monitor_backend_callback_count,
                             memory_order_acquire);
    snapshot->monitor_backend_accepted_frames =
        atomic_load_explicit(&publisher->monitor_backend_accepted_frames,
                             memory_order_acquire);
    snapshot->monitor_backend_rejected_frames =
        atomic_load_explicit(&publisher->monitor_backend_rejected_frames,
                             memory_order_acquire);
    atomic_string_load(snapshot->backend_selected_device_uid,
                       sizeof(snapshot->backend_selected_device_uid),
                       publisher->backend_selected_device_uid,
                       sizeof(publisher->backend_selected_device_uid));
    atomic_string_load(snapshot->backend_name_snapshot,
                       sizeof(snapshot->backend_name_snapshot),
                       publisher->backend_name_snapshot,
                       sizeof(publisher->backend_name_snapshot));
    atomic_string_load(snapshot->backend_actual_device_name,
                       sizeof(snapshot->backend_actual_device_name),
                       publisher->backend_actual_device_name,
                       sizeof(publisher->backend_actual_device_name));
    atomic_string_load(snapshot->monitor_backend_selected_device_uid,
                       sizeof(snapshot->monitor_backend_selected_device_uid),
                       publisher->monitor_backend_selected_device_uid,
                       sizeof(publisher->monitor_backend_selected_device_uid));
    atomic_string_load(snapshot->monitor_backend_name_snapshot,
                       sizeof(snapshot->monitor_backend_name_snapshot),
                       publisher->monitor_backend_name_snapshot,
                       sizeof(publisher->monitor_backend_name_snapshot));
    atomic_string_load(snapshot->monitor_backend_actual_device_name,
                       sizeof(snapshot->monitor_backend_actual_device_name),
                       publisher->monitor_backend_actual_device_name,
                       sizeof(publisher->monitor_backend_actual_device_name));
    atomic_string_load(snapshot->monitor_backend_state,
                       sizeof(snapshot->monitor_backend_state),
                       publisher->monitor_backend_state,
                       sizeof(publisher->monitor_backend_state));
    atomic_string_load(snapshot->monitor_backend_message,
                       sizeof(snapshot->monitor_backend_message),
                       publisher->monitor_backend_message,
                       sizeof(publisher->monitor_backend_message));

    uint64_t seq = publisher->sequence + 2;
    if ((seq & 1U) != 0)
        seq++;
    publisher->shared->sequence_start = seq | 1U;
    atomic_thread_fence(memory_order_release);
    publisher->shared->snapshot = *snapshot;
    atomic_thread_fence(memory_order_release);
    publisher->shared->sequence_end = seq;
    atomic_thread_fence(memory_order_release);
    publisher->shared->sequence_start = seq;
    publisher->sequence = seq;
}

static vlc_tick_t telemetry_poll_interval(void)
{
    return VLC_TICK_FROM_MS(20);
}

static void merge_record(vlc2ss_telemetry_snapshot_t *snapshot,
                         const vlc2ss_level_stats_record_t *record)
{
    for (uint32_t ch = 0; ch < record->input_channels &&
                          ch < VLC2SS_MAX_INPUT_CHANNELS; ++ch) {
        if (record->rms_deferred)
            vlc2ss_level_stats_merge_sum_squares(
                &snapshot->input_levels[ch], &record->input[ch],
                record->input_sum_squares[ch]);
        else
            vlc2ss_level_stats_merge(&snapshot->input_levels[ch],
                                     &record->input[ch]);
    }
    for (uint32_t ch = 0; ch < record->output_channels &&
                          ch < VLC2SS_OUTPUT_CHANNELS; ++ch) {
        if (record->rms_deferred)
            vlc2ss_level_stats_merge_sum_squares(
                &snapshot->output_levels[ch], &record->output[ch],
                record->output_sum_squares[ch]);
        else
            vlc2ss_level_stats_merge(&snapshot->output_levels[ch],
                                     &record->output[ch]);
    }
    for (uint32_t ch = 0; ch < record->monitor_channels &&
                          ch < VLC2SS_MONITOR_CHANNELS; ++ch) {
        if (record->rms_deferred)
            vlc2ss_level_stats_merge_sum_squares(
                &snapshot->monitor_levels[ch], &record->monitor[ch],
                record->monitor_sum_squares[ch]);
        else
            vlc2ss_level_stats_merge(&snapshot->monitor_levels[ch],
                                     &record->monitor[ch]);
    }
}

static void clear_meter_levels(vlc2ss_telemetry_snapshot_t *snapshot)
{
    memset(snapshot->input_levels, 0, sizeof(snapshot->input_levels));
    memset(snapshot->output_levels, 0, sizeof(snapshot->output_levels));
    memset(snapshot->monitor_levels, 0, sizeof(snapshot->monitor_levels));
}

static void merge_meter_bank(vlc2ss_telemetry_level_t *levels,
                             vlc2ss_meter_source_t *source,
                             vlc2ss_meter_role_t role,
                             uint32_t channels)
{
    for (uint32_t ch = 0; ch < channels; ++ch) {
        vlc2ss_telemetry_level_t *level = &levels[ch];
        vlc2ss_telemetry_level_t pulled = { 0 };
        if (!vlc2ss_meter_source_pull_level(source, role, ch, &pulled))
            continue;
        if (pulled.sample_peak_linear > level->sample_peak_linear)
            level->sample_peak_linear = pulled.sample_peak_linear;
        level->rms_linear = pulled.rms_linear;
        level->sample_count = pulled.sample_count;
        level->finite_count = pulled.finite_count;
        level->clip_count = pulled.clip_count;
        level->nonfinite_count = pulled.nonfinite_count;
    }
}

static bool merge_meter_source(vlc2ss_telemetry_snapshot_t *snapshot,
                               vlc2ss_meter_source_t *source,
                               uint64_t *last_generation)
{
    if (source == NULL)
        return false;

    uint64_t generation = vlc2ss_meter_source_generation(source);
    if (last_generation != NULL && generation == *last_generation)
        return false;
    if (last_generation != NULL)
        *last_generation = generation;

    uint32_t input_channels = snapshot->input_channel_count;
    if (input_channels > VLC2SS_MAX_INPUT_CHANNELS)
        input_channels = VLC2SS_MAX_INPUT_CHANNELS;
    uint32_t output_channels = snapshot->output_channel_count;
    if (output_channels > VLC2SS_OUTPUT_CHANNELS)
        output_channels = VLC2SS_OUTPUT_CHANNELS;
    uint32_t monitor_channels = snapshot->monitor_channel_count;
    if (monitor_channels > VLC2SS_MONITOR_CHANNELS)
        monitor_channels = VLC2SS_MONITOR_CHANNELS;

    merge_meter_bank(snapshot->input_levels, source, VLC2SS_METER_ROLE_INPUT,
                     input_channels);
    merge_meter_bank(snapshot->output_levels, source, VLC2SS_METER_ROLE_OUTPUT,
                     output_channels);
    merge_meter_bank(snapshot->monitor_levels, source, VLC2SS_METER_ROLE_MONITOR,
                     monitor_channels);
    return true;
}

static void *PublisherThread(void *opaque)
{
    vlc2ss_telemetry_publisher_t *publisher = opaque;
    vlc2ss_telemetry_snapshot_t snapshot = publisher->shared->snapshot;

    while (!atomic_load_explicit(&publisher->stop_requested,
                                 memory_order_acquire)) {
        vlc2ss_level_stats_record_t record;
        bool got_stats = false;
        vlc2ss_telemetry_snapshot_t next = snapshot;
        if (atomic_exchange_explicit(&publisher->levels_reset_requested,
                                     false, memory_order_acquire))
            clear_meter_levels(&next);
        while (vlc2ss_spsc_ring_Pop(&publisher->stats_queue, &record)) {
            if (!got_stats) {
                clear_meter_levels(&next);
            }
            merge_record(&next, &record);
            got_stats = true;
        }
        bool got_meter =
            merge_meter_source(&next, publisher->meter_source,
                               &publisher->meter_source_generation);
        if (got_stats || got_meter)
            snapshot = next;
        publish_snapshot(publisher, &snapshot);
        vlc_tick_sleep(telemetry_poll_interval());
    }

    snapshot.status = VLC2SS_TELEMETRY_STATUS_STALE;
    publish_snapshot(publisher, &snapshot);
    return NULL;
}

int vlc2ss_telemetry_publisher_start(
    const vlc2ss_telemetry_publisher_config_t *config,
    vlc2ss_telemetry_publisher_t **out_publisher)
{
    if (config == NULL || out_publisher == NULL ||
        config->input_channels == 0 ||
        config->input_channels > VLC2SS_MAX_INPUT_CHANNELS ||
        config->output_channels != VLC2SS_OUTPUT_CHANNELS) {
        startup_error(config, "invalid publisher configuration");
        return VLC_EGENERIC;
    }

    if (make_registry_dirs() != VLC_SUCCESS) {
        startup_errno(config, "registry directory creation failed");
        return VLC_EGENERIC;
    }

    vlc2ss_telemetry_publisher_t *publisher = calloc(1, sizeof(*publisher));
    if (publisher == NULL) {
        startup_error(config, "publisher allocation failed");
        return VLC_ENOMEM;
    }

    unsigned count = atomic_fetch_add_explicit(&publisher_counter, 1,
                                               memory_order_relaxed);
    snprintf(publisher->provider_id, sizeof(publisher->provider_id),
             "vlc2ss-%ld-%u", (long)getpid(), count);
    snprintf(publisher->shm_name, sizeof(publisher->shm_name),
             "/vlc2ss_%ld_%u", (long)getpid(), count);

    int ret = vlc2ss_spsc_ring_Init(&publisher->stats_queue,
                                    VLC2SS_LEVEL_QUEUE_CAPACITY,
                                    sizeof(vlc2ss_level_stats_record_t));
    if (ret != VLC_SUCCESS) {
        startup_error(config, "stats queue allocation failed");
        goto fail;
    }

    int fd = shm_open(publisher->shm_name, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0) {
        int shm_errno = errno;
        char dir[PATH_MAX];
        if (vlc2ss_telemetry_registry_dir(dir, sizeof(dir)) != 0) {
            errno = shm_errno;
            startup_errno(config, "shared memory creation failed");
            ret = VLC_EGENERIC;
            goto fail;
        }
        int n = snprintf(publisher->map_path, sizeof(publisher->map_path),
                         "%s/%s.telemetry", dir, publisher->provider_id);
        if (n <= 0 || (size_t)n >= sizeof(publisher->map_path)) {
            startup_error(config, "file-backed shared mapping path is too long");
            ret = VLC_EGENERIC;
            goto fail;
        }
        fd = open(publisher->map_path, O_CREAT | O_EXCL | O_RDWR, 0600);
        if (fd < 0) {
            errno = shm_errno;
            startup_errno(config, "shared memory creation failed");
            ret = VLC_EGENERIC;
            goto fail;
        }
        n = snprintf(publisher->shm_name, sizeof(publisher->shm_name),
                     "file:%s", publisher->map_path);
        if (n <= 0 || (size_t)n >= sizeof(publisher->shm_name)) {
            close(fd);
            unlink(publisher->map_path);
            startup_error(config, "file-backed shared mapping name is too long");
            ret = VLC_EGENERIC;
            goto fail;
        }
        publisher->file_backed = true;
    }
    if (ftruncate(fd, sizeof(vlc2ss_telemetry_shared_t)) != 0) {
        startup_errno(config, "shared memory sizing failed");
        close(fd);
        ret = VLC_EGENERIC;
        goto fail_unlink_shm;
    }
    publisher->shared = mmap(NULL, sizeof(*publisher->shared),
                             PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (publisher->shared == MAP_FAILED) {
        startup_errno(config, "shared memory mapping failed");
        publisher->shared = NULL;
        ret = VLC_EGENERIC;
        goto fail_unlink_shm;
    }

    atomic_init(&publisher->stop_requested, false);
    atomic_init(&publisher->rendered_frames, 0);
    atomic_init(&publisher->timing_report_count, 0);
    atomic_init(&publisher->file_ring_overrun_count, 0);
    atomic_init(&publisher->level_stats_drop_count, 0);
    atomic_init(&publisher->stream_generation, 1);
    atomic_init(&publisher->levels_reset_requested, false);
    atomic_init(&publisher->backend_diagnostics_available, 0);
    atomic_init(&publisher->backend_dry_run, 0);
    atomic_init(&publisher->backend_physical_proof, 0);
    atomic_init(&publisher->backend_stream_open, 0);
    atomic_init(&publisher->backend_handoff_ready, 0);
    atomic_init(&publisher->backend_callback_ready, 0);
    atomic_init(&publisher->backend_handoff_capacity_frames, 0);
    atomic_init(&publisher->backend_handoff_available_frames, 0);
    atomic_init(&publisher->backend_device_output_channels, 0);
    atomic_init(&publisher->backend_device_output_buffer_count, 0);
    atomic_init(&publisher->backend_device_max_channels_per_buffer, 0);
    atomic_init(&publisher->backend_configured_channel_start, 0);
    atomic_init(&publisher->backend_configured_channel_count, 0);
    atomic_init(&publisher->backend_device_sample_rate_match, 0);
    atomic_init(&publisher->backend_device_format_facts_ready, 0);
    atomic_init(&publisher->backend_device_nominal_sample_rate_bits,
                double_to_bits(0.0));
    atomic_init(&publisher->backend_handoff_write_count, 0);
    atomic_init(&publisher->backend_handoff_read_count, 0);
    atomic_init(&publisher->backend_handoff_overrun_frames, 0);
    atomic_init(&publisher->backend_handoff_underrun_frames, 0);
    atomic_init(&publisher->backend_callback_count, 0);
    atomic_init(&publisher->backend_accepted_frames, 0);
    atomic_init(&publisher->backend_rejected_frames, 0);
    atomic_init(&publisher->monitor_backend_diagnostics_available, 0);
    atomic_init(&publisher->monitor_backend_physical_output_enabled, 0);
    atomic_init(&publisher->monitor_backend_prepared, 0);
    atomic_init(&publisher->monitor_backend_stream_open, 0);
    atomic_init(&publisher->monitor_backend_physical_proof, 0);
    atomic_init(&publisher->monitor_backend_handoff_ready, 0);
    atomic_init(&publisher->monitor_backend_callback_ready, 0);
    atomic_init(&publisher->monitor_backend_handoff_capacity_frames, 0);
    atomic_init(&publisher->monitor_backend_handoff_available_frames, 0);
    atomic_init(&publisher->monitor_backend_device_output_channels, 0);
    atomic_init(&publisher->monitor_backend_device_output_buffer_count, 0);
    atomic_init(&publisher->monitor_backend_device_max_channels_per_buffer, 0);
    atomic_init(&publisher->monitor_backend_configured_channel_start, 0);
    atomic_init(&publisher->monitor_backend_configured_channel_count, 0);
    atomic_init(&publisher->monitor_backend_device_sample_rate_match, 0);
    atomic_init(&publisher->monitor_backend_device_format_facts_ready, 0);
    atomic_init(&publisher->monitor_backend_device_nominal_sample_rate_bits,
                double_to_bits(0.0));
    atomic_init(&publisher->monitor_backend_handoff_write_count, 0);
    atomic_init(&publisher->monitor_backend_handoff_read_count, 0);
    atomic_init(&publisher->monitor_backend_handoff_overrun_frames, 0);
    atomic_init(&publisher->monitor_backend_handoff_underrun_frames, 0);
    atomic_init(&publisher->monitor_backend_callback_count, 0);
    atomic_init(&publisher->monitor_backend_accepted_frames, 0);
    atomic_init(&publisher->monitor_backend_rejected_frames, 0);
    atomic_string_init(publisher->backend_selected_device_uid,
                       sizeof(publisher->backend_selected_device_uid));
    atomic_string_init(publisher->backend_name_snapshot,
                       sizeof(publisher->backend_name_snapshot));
    atomic_string_init(publisher->backend_actual_device_name,
                       sizeof(publisher->backend_actual_device_name));
    atomic_string_init(publisher->monitor_backend_selected_device_uid,
                       sizeof(publisher->monitor_backend_selected_device_uid));
    atomic_string_init(publisher->monitor_backend_name_snapshot,
                       sizeof(publisher->monitor_backend_name_snapshot));
    atomic_string_init(publisher->monitor_backend_actual_device_name,
                       sizeof(publisher->monitor_backend_actual_device_name));
    atomic_string_init(publisher->monitor_backend_state,
                       sizeof(publisher->monitor_backend_state));
    atomic_string_init(publisher->monitor_backend_message,
                       sizeof(publisher->monitor_backend_message));
    publisher->meter_source = config->meter_source;

    memset(publisher->shared, 0, sizeof(*publisher->shared));
    vlc2ss_telemetry_snapshot_t snapshot = {
        .magic = VLC2SS_TELEMETRY_MAGIC,
        .schema_version = VLC2SS_TELEMETRY_SCHEMA_VERSION,
        .struct_size = sizeof(vlc2ss_telemetry_snapshot_t),
        .status = VLC2SS_TELEMETRY_STATUS_ACTIVE,
        .writer_pid = (uint32_t)getpid(),
        .sample_rate = config->sample_rate,
        .input_channel_count = config->input_channels,
        .output_channel_count = config->output_channels,
    };
    snprintf(snapshot.provider_id, sizeof(snapshot.provider_id), "%s",
             publisher->provider_id);
    snprintf(snapshot.renderer_id, sizeof(snapshot.renderer_id), "%s",
             config->renderer_id != NULL ? config->renderer_id : "");
    snprintf(snapshot.backend_name, sizeof(snapshot.backend_name), "%s",
             config->backend_name != NULL ? config->backend_name : "");
    snprintf(snapshot.input_layout_name, sizeof(snapshot.input_layout_name), "%s",
             config->input_layout_name != NULL ? config->input_layout_name : "");
    snprintf(snapshot.production_route_state,
             sizeof(snapshot.production_route_state), "%s",
             config->production_route_state != NULL ?
             config->production_route_state : "");
    snprintf(snapshot.production_device_name,
             sizeof(snapshot.production_device_name), "%s",
             config->production_device_name != NULL ?
             config->production_device_name : "");
    snprintf(snapshot.monitor_route_state, sizeof(snapshot.monitor_route_state),
             "%s", config->monitor_route_state != NULL ?
             config->monitor_route_state : "");
    snprintf(snapshot.monitor_device_name, sizeof(snapshot.monitor_device_name),
             "%s", config->monitor_device_name != NULL ?
             config->monitor_device_name : "");
    snprintf(snapshot.monitor_downmix_policy,
             sizeof(snapshot.monitor_downmix_policy), "%s",
             config->monitor_downmix_policy != NULL ?
             config->monitor_downmix_policy : "");
    snapshot.production_channel_start = config->production_channel_start;
    snapshot.production_channel_count = config->production_channel_count;
    snapshot.monitor_channel_start = config->monitor_channel_start;
    snapshot.monitor_channel_count = config->monitor_channel_count;
    publish_snapshot(publisher, &snapshot);

    ret = write_registry_file(publisher);
    if (ret != VLC_SUCCESS) {
        startup_errno(config, "provider registry write failed");
        goto fail_unmap;
    }

    if (vlc_clone(&publisher->thread, PublisherThread, publisher,
                  VLC_THREAD_PRIORITY_LOW) != 0) {
        startup_errno(config, "publisher thread creation failed");
        ret = VLC_EGENERIC;
        goto fail_registry;
    }
    publisher->thread_started = true;

    *out_publisher = publisher;
    return VLC_SUCCESS;

fail_registry:
    unlink(publisher->registry_path);
fail_unmap:
    if (publisher->shared != NULL)
        munmap(publisher->shared, sizeof(*publisher->shared));
fail_unlink_shm:
    unlink_mapping(publisher);
fail:
    vlc2ss_spsc_ring_Clean(&publisher->stats_queue);
    free(publisher);
    return ret;
}

void vlc2ss_telemetry_publisher_stop(vlc2ss_telemetry_publisher_t *publisher)
{
    if (publisher == NULL)
        return;
    atomic_store_explicit(&publisher->stop_requested, true, memory_order_release);
    if (publisher->thread_started)
        vlc_join(publisher->thread, NULL);
    if (publisher->registry_path[0] != '\0')
        unlink(publisher->registry_path);
    if (publisher->shared != NULL)
        munmap(publisher->shared, sizeof(*publisher->shared));
    unlink_mapping(publisher);
    vlc2ss_spsc_ring_Clean(&publisher->stats_queue);
    free(publisher);
}

void vlc2ss_telemetry_publisher_push_stats_rt(
    vlc2ss_telemetry_publisher_t *publisher,
    const vlc2ss_level_stats_record_t *record)
{
    if (publisher == NULL || record == NULL)
        return;
    if (!vlc2ss_spsc_ring_Push(&publisher->stats_queue, record))
        atomic_fetch_add_explicit(&publisher->level_stats_drop_count, 1,
                                  memory_order_relaxed);
}

void vlc2ss_telemetry_publisher_note_rendered_frames_rt(
    vlc2ss_telemetry_publisher_t *publisher, uint64_t frames)
{
    if (publisher == NULL)
        return;
    atomic_fetch_add_explicit(&publisher->rendered_frames, frames,
                              memory_order_relaxed);
}

void vlc2ss_telemetry_publisher_set_timing_report_count(
    vlc2ss_telemetry_publisher_t *publisher, uint64_t count)
{
    if (publisher == NULL)
        return;
    atomic_store_explicit(&publisher->timing_report_count, count,
                          memory_order_release);
}

void vlc2ss_telemetry_publisher_set_file_ring_overrun_count(
    vlc2ss_telemetry_publisher_t *publisher, uint64_t count)
{
    if (publisher == NULL)
        return;
    atomic_store_explicit(&publisher->file_ring_overrun_count, count,
                          memory_order_release);
}

void vlc2ss_telemetry_publisher_set_backend_diagnostics(
    vlc2ss_telemetry_publisher_t *publisher,
    const vlc2ss_backend_diagnostics_t *diagnostics)
{
    if (publisher == NULL)
        return;

    if (diagnostics == NULL) {
        atomic_store_explicit(&publisher->backend_diagnostics_available, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_dry_run, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_physical_proof, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_stream_open, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_handoff_ready, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_callback_ready, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_handoff_capacity_frames, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_handoff_available_frames, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_device_output_channels, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_device_output_buffer_count, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_device_max_channels_per_buffer,
                              0, memory_order_release);
        atomic_store_explicit(&publisher->backend_configured_channel_start, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_configured_channel_count, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_device_sample_rate_match, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_device_format_facts_ready, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_device_nominal_sample_rate_bits,
                              double_to_bits(0.0), memory_order_release);
        atomic_store_explicit(&publisher->backend_handoff_write_count, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_handoff_read_count, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_handoff_overrun_frames, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_handoff_underrun_frames, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_callback_count, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_accepted_frames, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->backend_rejected_frames, 0,
                              memory_order_release);
        atomic_string_store(publisher->backend_selected_device_uid,
                            sizeof(publisher->backend_selected_device_uid), "");
        atomic_string_store(publisher->backend_name_snapshot,
                            sizeof(publisher->backend_name_snapshot), "");
        atomic_string_store(publisher->backend_actual_device_name,
                            sizeof(publisher->backend_actual_device_name), "");
        return;
    }

    atomic_store_explicit(&publisher->backend_diagnostics_available,
                          diagnostics->available ? 1U : 0U,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_dry_run,
                          diagnostics->dry_run ? 1U : 0U,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_physical_proof,
                          diagnostics->physical_proof ? 1U : 0U,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_stream_open,
                          diagnostics->stream_open ? 1U : 0U,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_handoff_ready,
                          diagnostics->handoff_ready ? 1U : 0U,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_callback_ready,
                          diagnostics->callback_ready ? 1U : 0U,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_handoff_capacity_frames,
                          diagnostics->handoff_capacity_frames,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_handoff_available_frames,
                          diagnostics->handoff_available_frames,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_device_output_channels,
                          diagnostics->device_output_channels,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_device_output_buffer_count,
                          diagnostics->device_output_buffer_count,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_device_max_channels_per_buffer,
                          diagnostics->device_max_channels_per_buffer,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_configured_channel_start,
                          diagnostics->configured_channel_start,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_configured_channel_count,
                          diagnostics->configured_channel_count,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_device_sample_rate_match,
                          diagnostics->device_sample_rate_match ? 1U : 0U,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_device_format_facts_ready,
                          diagnostics->device_format_facts_ready ? 1U : 0U,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_device_nominal_sample_rate_bits,
                          double_to_bits(diagnostics->device_nominal_sample_rate),
                          memory_order_release);
    atomic_string_store(publisher->backend_selected_device_uid,
                        sizeof(publisher->backend_selected_device_uid),
                        diagnostics->selected_device_uid);
    atomic_string_store(publisher->backend_name_snapshot,
                        sizeof(publisher->backend_name_snapshot),
                        diagnostics->name_snapshot);
    atomic_string_store(publisher->backend_actual_device_name,
                        sizeof(publisher->backend_actual_device_name),
                        diagnostics->actual_device_name);
    atomic_store_explicit(&publisher->backend_handoff_write_count,
                          diagnostics->handoff_write_count,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_handoff_read_count,
                          diagnostics->handoff_read_count,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_handoff_overrun_frames,
                          diagnostics->handoff_overrun_frames,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_handoff_underrun_frames,
                          diagnostics->handoff_underrun_frames,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_callback_count,
                          diagnostics->callback_count,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_accepted_frames,
                          diagnostics->accepted_frames,
                          memory_order_release);
    atomic_store_explicit(&publisher->backend_rejected_frames,
                          diagnostics->rejected_frames,
                          memory_order_release);
}

void vlc2ss_telemetry_publisher_set_monitor_backend_diagnostics(
    vlc2ss_telemetry_publisher_t *publisher,
    const vlc2ss_monitor_backend_diagnostics_t *diagnostics)
{
    if (publisher == NULL)
        return;

    if (diagnostics == NULL) {
        atomic_store_explicit(
            &publisher->monitor_backend_diagnostics_available, 0,
            memory_order_release);
        atomic_store_explicit(
            &publisher->monitor_backend_physical_output_enabled, 0,
            memory_order_release);
        atomic_store_explicit(&publisher->monitor_backend_prepared, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->monitor_backend_stream_open, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->monitor_backend_physical_proof, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->monitor_backend_handoff_ready, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->monitor_backend_callback_ready, 0,
                              memory_order_release);
        atomic_store_explicit(
            &publisher->monitor_backend_handoff_capacity_frames, 0,
            memory_order_release);
        atomic_store_explicit(
            &publisher->monitor_backend_handoff_available_frames, 0,
            memory_order_release);
        atomic_store_explicit(
            &publisher->monitor_backend_device_output_channels, 0,
            memory_order_release);
        atomic_store_explicit(
            &publisher->monitor_backend_device_output_buffer_count, 0,
            memory_order_release);
        atomic_store_explicit(
            &publisher->monitor_backend_device_max_channels_per_buffer, 0,
            memory_order_release);
        atomic_store_explicit(
            &publisher->monitor_backend_configured_channel_start, 0,
            memory_order_release);
        atomic_store_explicit(
            &publisher->monitor_backend_configured_channel_count, 0,
            memory_order_release);
        atomic_store_explicit(
            &publisher->monitor_backend_device_sample_rate_match, 0,
            memory_order_release);
        atomic_store_explicit(
            &publisher->monitor_backend_device_format_facts_ready, 0,
            memory_order_release);
        atomic_store_explicit(
            &publisher->monitor_backend_device_nominal_sample_rate_bits,
            double_to_bits(0.0), memory_order_release);
        atomic_store_explicit(&publisher->monitor_backend_handoff_write_count,
                              0, memory_order_release);
        atomic_store_explicit(&publisher->monitor_backend_handoff_read_count,
                              0, memory_order_release);
        atomic_store_explicit(
            &publisher->monitor_backend_handoff_overrun_frames, 0,
            memory_order_release);
        atomic_store_explicit(
            &publisher->monitor_backend_handoff_underrun_frames, 0,
            memory_order_release);
        atomic_store_explicit(&publisher->monitor_backend_callback_count, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->monitor_backend_accepted_frames, 0,
                              memory_order_release);
        atomic_store_explicit(&publisher->monitor_backend_rejected_frames, 0,
                              memory_order_release);
        atomic_string_store(publisher->monitor_backend_selected_device_uid,
                            sizeof(publisher->monitor_backend_selected_device_uid),
                            "");
        atomic_string_store(publisher->monitor_backend_name_snapshot,
                            sizeof(publisher->monitor_backend_name_snapshot),
                            "");
        atomic_string_store(publisher->monitor_backend_actual_device_name,
                            sizeof(publisher->monitor_backend_actual_device_name),
                            "");
        atomic_string_store(publisher->monitor_backend_state,
                            sizeof(publisher->monitor_backend_state), "");
        atomic_string_store(publisher->monitor_backend_message,
                            sizeof(publisher->monitor_backend_message), "");
        return;
    }

    atomic_store_explicit(
        &publisher->monitor_backend_diagnostics_available,
        diagnostics->available ? 1U : 0U, memory_order_release);
    atomic_store_explicit(
        &publisher->monitor_backend_physical_output_enabled,
        diagnostics->physical_output_enabled ? 1U : 0U, memory_order_release);
    atomic_store_explicit(&publisher->monitor_backend_prepared,
                          diagnostics->prepared ? 1U : 0U,
                          memory_order_release);
    atomic_store_explicit(&publisher->monitor_backend_stream_open,
                          diagnostics->stream_open ? 1U : 0U,
                          memory_order_release);
    atomic_store_explicit(&publisher->monitor_backend_physical_proof,
                          diagnostics->physical_proof ? 1U : 0U,
                          memory_order_release);
    atomic_store_explicit(&publisher->monitor_backend_handoff_ready,
                          diagnostics->handoff_ready ? 1U : 0U,
                          memory_order_release);
    atomic_store_explicit(&publisher->monitor_backend_callback_ready,
                          diagnostics->callback_ready ? 1U : 0U,
                          memory_order_release);
    atomic_store_explicit(
        &publisher->monitor_backend_handoff_capacity_frames,
        diagnostics->handoff_capacity_frames, memory_order_release);
    atomic_store_explicit(
        &publisher->monitor_backend_handoff_available_frames,
        diagnostics->handoff_available_frames, memory_order_release);
    atomic_store_explicit(&publisher->monitor_backend_device_output_channels,
                          diagnostics->device_output_channels,
                          memory_order_release);
    atomic_store_explicit(
        &publisher->monitor_backend_device_output_buffer_count,
        diagnostics->device_output_buffer_count, memory_order_release);
    atomic_store_explicit(
        &publisher->monitor_backend_device_max_channels_per_buffer,
        diagnostics->device_max_channels_per_buffer, memory_order_release);
    atomic_store_explicit(
        &publisher->monitor_backend_configured_channel_start,
        diagnostics->configured_channel_start, memory_order_release);
    atomic_store_explicit(
        &publisher->monitor_backend_configured_channel_count,
        diagnostics->configured_channel_count, memory_order_release);
    atomic_store_explicit(
        &publisher->monitor_backend_device_sample_rate_match,
        diagnostics->device_sample_rate_match ? 1U : 0U,
        memory_order_release);
    atomic_store_explicit(
        &publisher->monitor_backend_device_format_facts_ready,
        diagnostics->device_format_facts_ready ? 1U : 0U,
        memory_order_release);
    atomic_store_explicit(
        &publisher->monitor_backend_device_nominal_sample_rate_bits,
        double_to_bits(diagnostics->device_nominal_sample_rate),
        memory_order_release);
    atomic_store_explicit(&publisher->monitor_backend_handoff_write_count,
                          diagnostics->handoff_write_count,
                          memory_order_release);
    atomic_store_explicit(&publisher->monitor_backend_handoff_read_count,
                          diagnostics->handoff_read_count,
                          memory_order_release);
    atomic_store_explicit(
        &publisher->monitor_backend_handoff_overrun_frames,
        diagnostics->handoff_overrun_frames, memory_order_release);
    atomic_store_explicit(
        &publisher->monitor_backend_handoff_underrun_frames,
        diagnostics->handoff_underrun_frames, memory_order_release);
    atomic_store_explicit(&publisher->monitor_backend_callback_count,
                          diagnostics->callback_count, memory_order_release);
    atomic_store_explicit(&publisher->monitor_backend_accepted_frames,
                          diagnostics->accepted_frames, memory_order_release);
    atomic_store_explicit(&publisher->monitor_backend_rejected_frames,
                          diagnostics->rejected_frames, memory_order_release);
    atomic_string_store(publisher->monitor_backend_selected_device_uid,
                        sizeof(publisher->monitor_backend_selected_device_uid),
                        diagnostics->selected_device_uid);
    atomic_string_store(publisher->monitor_backend_name_snapshot,
                        sizeof(publisher->monitor_backend_name_snapshot),
                        diagnostics->name_snapshot);
    atomic_string_store(publisher->monitor_backend_actual_device_name,
                        sizeof(publisher->monitor_backend_actual_device_name),
                        diagnostics->actual_device_name);
    atomic_string_store(publisher->monitor_backend_state,
                        sizeof(publisher->monitor_backend_state),
                        diagnostics->route_state);
    atomic_string_store(publisher->monitor_backend_message,
                        sizeof(publisher->monitor_backend_message),
                        diagnostics->message);
}

void vlc2ss_telemetry_publisher_increment_stream_generation(
    vlc2ss_telemetry_publisher_t *publisher)
{
    if (publisher == NULL)
        return;
    atomic_fetch_add_explicit(&publisher->stream_generation, 1,
                              memory_order_release);
    atomic_store_explicit(&publisher->levels_reset_requested, true,
                          memory_order_release);
}

const char *vlc2ss_telemetry_publisher_provider_id(
    const vlc2ss_telemetry_publisher_t *publisher)
{
    return publisher != NULL ? publisher->provider_id : "";
}
