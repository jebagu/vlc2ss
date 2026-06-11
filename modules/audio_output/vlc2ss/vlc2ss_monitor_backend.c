#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "vlc2ss_monitor_backend.h"
#include "vlc2ss_telemetry_schema.h"
#include "vlc2ss_vlc_compat.h"

#ifdef __APPLE__
# include <CoreFoundation/CoreFoundation.h>
#endif

static void vlc2ss_monitor_backend_stop_stream(
    vlc2ss_monitor_backend_t *backend);

static void copy_text(char *out, size_t out_size, const char *text)
{
    if (out_size == 0)
        return;
    snprintf(out, out_size, "%s", text != NULL ? text : "");
}

static size_t atomic_load_size(const atomic_size_t *value)
{
    return atomic_load_explicit(value, memory_order_acquire);
}

static void atomic_store_size(atomic_size_t *value, size_t new_value)
{
    atomic_store_explicit(value, new_value, memory_order_release);
}

static void atomic_add_u64(atomic_uint_fast64_t *value, uint64_t delta)
{
    atomic_fetch_add_explicit(value, delta, memory_order_relaxed);
}

static uint64_t atomic_load_u64(const atomic_uint_fast64_t *value)
{
    return atomic_load_explicit(value, memory_order_acquire);
}

static uint64_t now_unix_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}

static bool same_nonempty_text(const char *a, const char *b)
{
    return a != NULL && b != NULL && a[0] != '\0' && b[0] != '\0' &&
           strcmp(a, b) == 0;
}

static bool ranges_overlap(unsigned a_start, unsigned a_count,
                           unsigned b_start, unsigned b_count)
{
    if (a_count == 0 || b_count == 0)
        return false;
    uint64_t a_end = (uint64_t)a_start + a_count;
    uint64_t b_end = (uint64_t)b_start + b_count;
    return (uint64_t)a_start < b_end && (uint64_t)b_start < a_end;
}

static void set_state(vlc2ss_monitor_backend_t *backend,
                      const char *state, const char *message)
{
    copy_text(backend->route_state, sizeof(backend->route_state), state);
    copy_text(backend->message, sizeof(backend->message), message);
}

static void update_available(vlc2ss_monitor_backend_t *backend)
{
    size_t write_frame = atomic_load_size(&backend->handoff_write_frame);
    size_t read_frame = atomic_load_size(&backend->handoff_read_frame);
    size_t available = write_frame - read_frame;
    if (available > backend->handoff_capacity_frames)
        available = backend->handoff_capacity_frames;
    backend->handoff_available_frames = (unsigned)available;
}

static unsigned prepared_capacity_frames(
    const vlc2ss_monitor_backend_config_t *config)
{
    uint64_t base = config->max_block_frames;
    uint64_t capacity = base * 4;
    if (config->sample_rate > 0 && config->configured_latency_seconds > 0.0) {
        double latency_frames_d =
            (double)config->sample_rate * config->configured_latency_seconds;
        if (latency_frames_d > 0.0 && latency_frames_d < (double)UINT32_MAX) {
            uint64_t latency_frames = (uint64_t)latency_frames_d;
            uint64_t wanted = latency_frames + base;
            if (wanted > capacity)
                capacity = wanted;
        }
    }
    if (capacity < base * 2)
        capacity = base * 2;
    if (capacity > UINT32_MAX)
        capacity = UINT32_MAX;
    return (unsigned)capacity;
}

static void init_counters(vlc2ss_monitor_backend_t *backend)
{
    atomic_init(&backend->handoff_read_frame, 0);
    atomic_init(&backend->handoff_write_frame, 0);
    atomic_init(&backend->handoff_write_count, 0);
    atomic_init(&backend->handoff_read_count, 0);
    atomic_init(&backend->handoff_overrun_frames, 0);
    atomic_init(&backend->handoff_underrun_frames, 0);
    atomic_init(&backend->callback_count, 0);
    atomic_init(&backend->accepted_frames, 0);
    atomic_init(&backend->rejected_frames, 0);
}

void vlc2ss_monitor_backend_clean(vlc2ss_monitor_backend_t *backend)
{
    if (backend == NULL)
        return;
    vlc2ss_monitor_backend_stop_stream(backend);
    free(backend->handoff_buffer);
    free(backend->callback_scratch);
    memset(backend, 0, sizeof(*backend));
}

int vlc2ss_monitor_backend_prepare_from_probe(
    const vlc2ss_monitor_backend_config_t *config,
    const vlc2ss_coreaudio_probe_result_t *probe,
    vlc2ss_monitor_backend_t *backend)
{
    if (config == NULL || backend == NULL)
        return VLC_EGENERIC;

    vlc2ss_monitor_backend_clean(backend);
    init_counters(backend);

    if (!config->monitor_enabled) {
        set_state(backend, "disabled", "monitor_disabled");
        return VLC_SUCCESS;
    }

    if (!config->physical_output_enabled) {
        set_state(backend, "preview-only",
                  "monitor_physical_output_disabled");
        return VLC_SUCCESS;
    }

    backend->physical_output_enabled = true;
    if (config->sample_rate == 0 || config->max_block_frames == 0) {
        set_state(backend, "failed", "invalid_monitor_backend_config");
        return VLC_SUCCESS;
    }

    if (config->monitor_channel_count < VLC2SS_MONITOR_CHANNELS) {
        set_state(backend, "failed", "invalid_monitor_range");
        return VLC_SUCCESS;
    }

    if (same_nonempty_text(config->production_coreaudio_device_uid,
                           config->monitor_coreaudio_device_uid) &&
        ranges_overlap(config->production_channel_start,
                       config->production_channel_count,
                       config->monitor_channel_start,
                       config->monitor_channel_count)) {
        set_state(backend, "failed", "monitor_production_range_overlap");
        return VLC_SUCCESS;
    }

    if (probe == NULL || !probe->ready) {
        if (probe != NULL)
            backend->probe = *probe;
        set_state(backend, "failed",
                  probe != NULL && probe->message[0] != '\0'
                      ? probe->message : "monitor_probe_not_ready");
        return VLC_SUCCESS;
    }

    backend->probe = *probe;
    if (probe->channel_start != config->monitor_channel_start ||
        probe->channel_count != config->monitor_channel_count ||
        !probe->sample_rate_match || !probe->format_facts_ready) {
        set_state(backend, "failed", "monitor_probe_contract_mismatch");
        return VLC_SUCCESS;
    }

    unsigned capacity = prepared_capacity_frames(config);
    if (capacity == 0 || capacity > UINT32_MAX / VLC2SS_MONITOR_CHANNELS) {
        set_state(backend, "failed", "monitor_handoff_capacity_invalid");
        return VLC_SUCCESS;
    }

    size_t samples = (size_t)capacity * VLC2SS_MONITOR_CHANNELS;
    backend->handoff_buffer = calloc(samples, sizeof(*backend->handoff_buffer));
    if (backend->handoff_buffer == NULL)
        return VLC_ENOMEM;
    backend->callback_scratch =
        calloc((size_t)config->max_block_frames * VLC2SS_MONITOR_CHANNELS,
               sizeof(*backend->callback_scratch));
    if (backend->callback_scratch == NULL) {
        free(backend->handoff_buffer);
        backend->handoff_buffer = NULL;
        return VLC_ENOMEM;
    }
    for (size_t i = 0; i < samples; ++i)
        backend->handoff_buffer[i] = 0.0f;
    for (size_t i = 0;
         i < (size_t)config->max_block_frames * VLC2SS_MONITOR_CHANNELS;
         ++i)
        backend->callback_scratch[i] = 0.0f;

    backend->prepared = true;
    backend->callback_ready = true;
    backend->handoff_capacity_frames = capacity;
    backend->handoff_ready = true;
    backend->handoff_available_frames = 0;
    backend->monitor_channel_start = config->monitor_channel_start;
    backend->monitor_channel_count = config->monitor_channel_count;
    backend->sample_rate = config->sample_rate;
    backend->max_block_frames = config->max_block_frames;
    backend->output_buffer_count = probe->output_buffer_count;
    backend->max_channels_per_buffer = probe->max_channels_per_buffer;
    backend->nominal_sample_rate = probe->nominal_sample_rate;
    copy_text(backend->device_uid, sizeof(backend->device_uid),
              probe->device_uid);
    copy_text(backend->device_name, sizeof(backend->device_name),
              probe->device_name);
    copy_text(backend->actual_device_name, sizeof(backend->actual_device_name),
              "");
    init_counters(backend);
    backend->stream_open = false;
    backend->physical_proof = false;
#ifdef __APPLE__
    backend->device_id = kAudioObjectUnknown;
    backend->io_proc_id = NULL;
#endif
    set_state(backend, "starting", "monitor_backend_prepared");
    return VLC_SUCCESS;
}

int vlc2ss_monitor_backend_prepare(
    const vlc2ss_monitor_backend_config_t *config,
    vlc2ss_monitor_backend_t *backend)
{
    if (config == NULL || backend == NULL)
        return VLC_EGENERIC;

    if (!config->monitor_enabled || !config->physical_output_enabled)
        return vlc2ss_monitor_backend_prepare_from_probe(config, NULL,
                                                         backend);

    vlc2ss_coreaudio_probe_request_t request = {
        .route_name = "monitor",
        .device_uid = config->monitor_coreaudio_device_uid,
        .device_name_snapshot =
            config->monitor_coreaudio_device_name_snapshot,
        .channel_start = config->monitor_channel_start,
        .channel_count = config->monitor_channel_count,
        .required_output_channels = VLC2SS_MONITOR_CHANNELS,
        .sample_rate = config->sample_rate,
    };
    vlc2ss_coreaudio_probe_result_t result;
    int ret = vlc2ss_coreaudio_probe_route(&request, &result);
    if (ret != VLC_SUCCESS) {
        vlc2ss_monitor_backend_clean(backend);
        backend->physical_output_enabled = true;
        set_state(backend, "failed", "monitor_probe_failed");
        return VLC_SUCCESS;
    }

    return vlc2ss_monitor_backend_prepare_from_probe(config, &result,
                                                     backend);
}

int vlc2ss_monitor_backend_push_rt(vlc2ss_monitor_backend_t *backend,
                                   const float *samples,
                                   unsigned frames)
{
    if (backend == NULL || samples == NULL || frames == 0)
        return VLC_SUCCESS;

    if (!backend->prepared || !backend->handoff_ready ||
        backend->handoff_buffer == NULL ||
        backend->handoff_capacity_frames == 0) {
        atomic_add_u64(&backend->handoff_overrun_frames, frames);
        atomic_add_u64(&backend->rejected_frames, frames);
        return VLC_EGENERIC;
    }

    size_t write_frame = atomic_load_size(&backend->handoff_write_frame);
    size_t read_frame = atomic_load_size(&backend->handoff_read_frame);
    size_t used = write_frame - read_frame;
    size_t free_frames = backend->handoff_capacity_frames - used;
    if (free_frames < frames) {
        atomic_add_u64(&backend->handoff_overrun_frames, frames);
        atomic_add_u64(&backend->rejected_frames, frames);
        update_available(backend);
        return VLC_EGENERIC;
    }

    unsigned remaining = frames;
    const float *src = samples;
    while (remaining > 0) {
        size_t offset = write_frame % backend->handoff_capacity_frames;
        size_t contiguous = backend->handoff_capacity_frames - offset;
        if (contiguous > remaining)
            contiguous = remaining;
        memcpy(backend->handoff_buffer + offset * VLC2SS_MONITOR_CHANNELS,
               src, contiguous * VLC2SS_MONITOR_CHANNELS * sizeof(float));
        write_frame += contiguous;
        src += contiguous * VLC2SS_MONITOR_CHANNELS;
        remaining -= (unsigned)contiguous;
    }

    atomic_store_size(&backend->handoff_write_frame, write_frame);
    atomic_add_u64(&backend->handoff_write_count, 1);
    update_available(backend);
    return VLC_SUCCESS;
}

int vlc2ss_monitor_backend_read_interleaved_rt(
    vlc2ss_monitor_backend_t *backend,
    float *samples,
    unsigned frames)
{
    if (backend == NULL || samples == NULL || frames == 0)
        return VLC_SUCCESS;

    atomic_add_u64(&backend->callback_count, 1);
    if (!backend->prepared || !backend->handoff_ready ||
        backend->handoff_buffer == NULL ||
        backend->handoff_capacity_frames == 0) {
        memset(samples, 0, (size_t)frames * VLC2SS_MONITOR_CHANNELS *
               sizeof(float));
        atomic_add_u64(&backend->rejected_frames, frames);
        return VLC_EGENERIC;
    }

    size_t read_frame = atomic_load_size(&backend->handoff_read_frame);
    size_t write_frame = atomic_load_size(&backend->handoff_write_frame);
    size_t available = write_frame - read_frame;
    unsigned accepted = frames;
    if (available < accepted)
        accepted = (unsigned)available;

    unsigned remaining = accepted;
    float *dst = samples;
    while (remaining > 0) {
        size_t offset = read_frame % backend->handoff_capacity_frames;
        size_t contiguous = backend->handoff_capacity_frames - offset;
        if (contiguous > remaining)
            contiguous = remaining;
        memcpy(dst,
               backend->handoff_buffer + offset * VLC2SS_MONITOR_CHANNELS,
               contiguous * VLC2SS_MONITOR_CHANNELS * sizeof(float));
        read_frame += contiguous;
        dst += contiguous * VLC2SS_MONITOR_CHANNELS;
        remaining -= (unsigned)contiguous;
    }

    unsigned missing = frames - accepted;
    if (missing > 0) {
        memset(dst, 0, (size_t)missing * VLC2SS_MONITOR_CHANNELS *
               sizeof(float));
        atomic_add_u64(&backend->handoff_underrun_frames, missing);
        atomic_add_u64(&backend->rejected_frames, missing);
    }

    atomic_store_size(&backend->handoff_read_frame, read_frame);
    atomic_add_u64(&backend->handoff_read_count, 1);
    atomic_add_u64(&backend->accepted_frames, accepted);
    update_available(backend);
    return missing == 0 ? VLC_SUCCESS : VLC_EGENERIC;
}

void vlc2ss_monitor_backend_discard_handoff(
    vlc2ss_monitor_backend_t *backend)
{
    if (backend == NULL)
        return;
    if (!backend->prepared || !backend->handoff_ready ||
        backend->handoff_capacity_frames == 0 ||
        backend->handoff_buffer == NULL) {
        backend->handoff_available_frames = 0;
        return;
    }

    size_t write_frame = atomic_load_size(&backend->handoff_write_frame);
    atomic_store_size(&backend->handoff_read_frame, write_frame);
    update_available(backend);
}

#ifdef __APPLE__
static int get_property_data(AudioObjectID object_id,
                             const AudioObjectPropertyAddress *address,
                             void **out_data, UInt32 *out_size)
{
    UInt32 size = 0;
    OSStatus status = AudioObjectGetPropertyDataSize(object_id, address, 0,
                                                     NULL, &size);
    if (status != noErr || size == 0)
        return VLC_EGENERIC;

    void *data = malloc(size);
    if (data == NULL)
        return VLC_ENOMEM;

    status = AudioObjectGetPropertyData(object_id, address, 0, NULL, &size,
                                        data);
    if (status != noErr) {
        free(data);
        return VLC_EGENERIC;
    }

    *out_data = data;
    *out_size = size;
    return VLC_SUCCESS;
}

static int get_audio_object_string(AudioObjectID object_id,
                                   AudioObjectPropertySelector selector,
                                   char *out, size_t out_size)
{
    AudioObjectPropertyAddress address = {
        .mSelector = selector,
        .mScope = kAudioObjectPropertyScopeGlobal,
        .mElement = kAudioObjectPropertyElementMain,
    };
    CFStringRef value = NULL;
    UInt32 size = sizeof(value);
    OSStatus status = AudioObjectGetPropertyData(object_id, &address, 0, NULL,
                                                 &size, &value);
    if (status != noErr || value == NULL)
        return VLC_EGENERIC;

    bool ok = CFStringGetCString(value, out, out_size,
                                 kCFStringEncodingUTF8);
    CFRelease(value);
    return ok ? VLC_SUCCESS : VLC_EGENERIC;
}

static int find_device_by_uid(const char *uid, AudioDeviceID *out_device,
                              bool *out_ambiguous)
{
    if (uid == NULL || uid[0] == '\0' || out_device == NULL)
        return VLC_EGENERIC;
    if (out_ambiguous != NULL)
        *out_ambiguous = false;

    AudioObjectPropertyAddress address = {
        .mSelector = kAudioHardwarePropertyDevices,
        .mScope = kAudioObjectPropertyScopeGlobal,
        .mElement = kAudioObjectPropertyElementMain,
    };
    void *data = NULL;
    UInt32 size = 0;
    int ret = get_property_data(kAudioObjectSystemObject, &address, &data,
                                &size);
    if (ret != VLC_SUCCESS)
        return ret;

    AudioDeviceID *devices = data;
    unsigned count = size / sizeof(*devices);
    unsigned matches = 0;
    ret = VLC_EGENERIC;
    for (unsigned i = 0; i < count; ++i) {
        char device_uid[128] = "";
        if (get_audio_object_string(devices[i], kAudioDevicePropertyDeviceUID,
                                    device_uid, sizeof(device_uid))
                == VLC_SUCCESS &&
            !strcmp(device_uid, uid)) {
            if (matches == 0)
                *out_device = devices[i];
            matches++;
        }
    }

    if (matches == 1)
        ret = VLC_SUCCESS;
    else if (matches > 1 && out_ambiguous != NULL)
        *out_ambiguous = true;

    free(data);
    return ret;
}

static double get_nominal_sample_rate(AudioDeviceID device)
{
    AudioObjectPropertyAddress address = {
        .mSelector = kAudioDevicePropertyNominalSampleRate,
        .mScope = kAudioObjectPropertyScopeGlobal,
        .mElement = kAudioObjectPropertyElementMain,
    };
    Float64 rate = 0.0;
    UInt32 size = sizeof(rate);
    OSStatus status = AudioObjectGetPropertyData(device, &address, 0, NULL,
                                                 &size, &rate);
    return status == noErr ? rate : 0.0;
}

static void get_output_stream_configuration(AudioDeviceID device,
                                            unsigned *out_channels,
                                            unsigned *out_buffer_count,
                                            unsigned *out_max_channels)
{
    *out_channels = 0;
    *out_buffer_count = 0;
    *out_max_channels = 0;

    AudioObjectPropertyAddress address = {
        .mSelector = kAudioDevicePropertyStreamConfiguration,
        .mScope = kAudioDevicePropertyScopeOutput,
        .mElement = kAudioObjectPropertyElementMain,
    };
    void *data = NULL;
    UInt32 size = 0;
    if (get_property_data(device, &address, &data, &size) != VLC_SUCCESS)
        return;

    const AudioBufferList *buffers = data;
    unsigned channels = 0;
    unsigned max_channels = 0;
    for (UInt32 i = 0; i < buffers->mNumberBuffers; ++i) {
        unsigned buffer_channels = buffers->mBuffers[i].mNumberChannels;
        channels += buffer_channels;
        if (buffer_channels > max_channels)
            max_channels = buffer_channels;
    }
    *out_channels = channels;
    *out_buffer_count = buffers->mNumberBuffers;
    *out_max_channels = max_channels;
    free(data);
}

static unsigned coreaudio_output_frame_count(const AudioBufferList *buffers)
{
    if (buffers == NULL || buffers->mNumberBuffers == 0)
        return 0;

    unsigned frames = UINT32_MAX;
    for (UInt32 i = 0; i < buffers->mNumberBuffers; ++i) {
        const AudioBuffer *buffer = &buffers->mBuffers[i];
        if (buffer->mData == NULL || buffer->mNumberChannels == 0)
            continue;
        unsigned buffer_frames =
            buffer->mDataByteSize /
            ((unsigned)sizeof(float) * buffer->mNumberChannels);
        if (buffer_frames < frames)
            frames = buffer_frames;
    }

    return frames == UINT32_MAX ? 0 : frames;
}

static void zero_coreaudio_output_buffers(AudioBufferList *buffers)
{
    if (buffers == NULL)
        return;

    for (UInt32 i = 0; i < buffers->mNumberBuffers; ++i) {
        if (buffers->mBuffers[i].mData != NULL)
            memset(buffers->mBuffers[i].mData, 0,
                   buffers->mBuffers[i].mDataByteSize);
    }
}

static void copy_monitor_scratch_to_coreaudio_buffers(
    const vlc2ss_monitor_backend_t *backend,
    AudioBufferList *buffers,
    unsigned frames)
{
    unsigned channel_base = 0;
    for (UInt32 buffer_index = 0; buffer_index < buffers->mNumberBuffers;
         ++buffer_index) {
        AudioBuffer *buffer = &buffers->mBuffers[buffer_index];
        unsigned buffer_channels = buffer->mNumberChannels;
        float *dst = buffer->mData;
        if (dst == NULL || buffer_channels == 0) {
            channel_base += buffer_channels;
            continue;
        }

        for (unsigned local_channel = 0; local_channel < buffer_channels;
             ++local_channel) {
            unsigned output_channel = channel_base + local_channel;
            if (output_channel < backend->monitor_channel_start ||
                output_channel >= backend->monitor_channel_start +
                                  backend->monitor_channel_count)
                continue;

            unsigned source_channel =
                output_channel - backend->monitor_channel_start;
            if (source_channel >= VLC2SS_MONITOR_CHANNELS)
                continue;

            for (unsigned frame = 0; frame < frames; ++frame) {
                dst[(size_t)frame * buffer_channels + local_channel] =
                    backend->callback_scratch[
                        (size_t)frame * VLC2SS_MONITOR_CHANNELS +
                        source_channel];
            }
        }

        channel_base += buffer_channels;
    }
}

static OSStatus MonitorIOProc(AudioDeviceID inDevice,
                              const AudioTimeStamp *inNow,
                              const AudioBufferList *inInputData,
                              const AudioTimeStamp *inInputTime,
                              AudioBufferList *outOutputData,
                              const AudioTimeStamp *inOutputTime,
                              void *inClientData)
{
    (void)inDevice;
    (void)inNow;
    (void)inInputData;
    (void)inInputTime;
    (void)inOutputTime;

    vlc2ss_monitor_backend_t *backend = inClientData;
    zero_coreaudio_output_buffers(outOutputData);
    if (backend == NULL || outOutputData == NULL)
        return noErr;

    unsigned requested_frames = coreaudio_output_frame_count(outOutputData);
    if (requested_frames == 0)
        return noErr;

    if (requested_frames > backend->max_block_frames ||
        backend->callback_scratch == NULL) {
        atomic_add_u64(&backend->callback_count, 1);
        atomic_add_u64(&backend->rejected_frames, requested_frames);
        return noErr;
    }

    (void)vlc2ss_monitor_backend_read_interleaved_rt(
        backend, backend->callback_scratch, requested_frames);
    copy_monitor_scratch_to_coreaudio_buffers(backend, outOutputData,
                                              requested_frames);
    return noErr;
}

static int start_platform_stream(vlc2ss_monitor_backend_t *backend)
{
    if (backend->device_uid[0] == '\0') {
        set_state(backend, "failed", "monitor_coreaudio_device_uid_missing");
        return VLC_SUCCESS;
    }

    AudioDeviceID device = kAudioObjectUnknown;
    bool ambiguous = false;
    if (find_device_by_uid(backend->device_uid, &device, &ambiguous)
            != VLC_SUCCESS) {
        set_state(backend, "failed",
                  ambiguous ? "monitor_coreaudio_device_uid_ambiguous"
                            : "monitor_coreaudio_device_not_found");
        return VLC_SUCCESS;
    }

    char actual_uid[128] = "";
    if (get_audio_object_string(device, kAudioDevicePropertyDeviceUID,
                                actual_uid, sizeof(actual_uid))
            != VLC_SUCCESS ||
        strcmp(actual_uid, backend->device_uid) != 0) {
        set_state(backend, "failed", "monitor_coreaudio_device_uid_mismatch");
        return VLC_SUCCESS;
    }
    char actual_name[128] = "";
    if (get_audio_object_string(device, kAudioObjectPropertyName,
                                actual_name, sizeof(actual_name))
            == VLC_SUCCESS)
        copy_text(backend->actual_device_name,
                  sizeof(backend->actual_device_name), actual_name);

    double rate = get_nominal_sample_rate(device);
    double delta = rate > backend->nominal_sample_rate
        ? rate - backend->nominal_sample_rate
        : backend->nominal_sample_rate - rate;
    if (rate <= 0.0 || delta > 0.5) {
        set_state(backend, "failed",
                  "monitor_coreaudio_sample_rate_mismatch");
        return VLC_SUCCESS;
    }

    unsigned output_channels = 0;
    unsigned output_buffer_count = 0;
    unsigned max_channels_per_buffer = 0;
    get_output_stream_configuration(device, &output_channels,
                                    &output_buffer_count,
                                    &max_channels_per_buffer);
    uint64_t monitor_end = (uint64_t)backend->monitor_channel_start +
                           backend->monitor_channel_count;
    if (output_channels < monitor_end ||
        output_buffer_count == 0 || max_channels_per_buffer == 0) {
        set_state(backend, "failed",
                  "monitor_coreaudio_stream_format_unproven");
        return VLC_SUCCESS;
    }

    OSStatus status = AudioDeviceCreateIOProcID(device, MonitorIOProc,
                                                backend,
                                                &backend->io_proc_id);
    if (status != noErr || backend->io_proc_id == NULL) {
        backend->io_proc_id = NULL;
        set_state(backend, "failed",
                  "monitor_coreaudio_ioproc_create_failed");
        return VLC_SUCCESS;
    }

    status = AudioDeviceStart(device, backend->io_proc_id);
    if (status != noErr) {
        AudioDeviceDestroyIOProcID(device, backend->io_proc_id);
        backend->io_proc_id = NULL;
        set_state(backend, "failed", "monitor_coreaudio_stream_start_failed");
        return VLC_SUCCESS;
    }

    backend->device_id = device;
    backend->stream_open = true;
    backend->callback_ready = true;
    backend->physical_proof = false;
    set_state(backend, "active", "monitor_coreaudio_stream_started");
    return VLC_SUCCESS;
}
#endif

static void vlc2ss_monitor_backend_stop_stream(
    vlc2ss_monitor_backend_t *backend)
{
    if (backend == NULL)
        return;

#ifdef __APPLE__
    if (backend->stream_open && backend->io_proc_id != NULL &&
        backend->device_id != kAudioObjectUnknown) {
        AudioDeviceStop(backend->device_id, backend->io_proc_id);
        AudioDeviceDestroyIOProcID(backend->device_id,
                                   backend->io_proc_id);
    }
    backend->io_proc_id = NULL;
    backend->device_id = kAudioObjectUnknown;
#endif
    backend->stream_open = false;
}

int vlc2ss_monitor_backend_start(vlc2ss_monitor_backend_t *backend)
{
    if (backend == NULL)
        return VLC_EGENERIC;

    backend->start_requested = true;
    backend->physical_proof = false;
    backend->stream_open = false;

    if (!backend->physical_output_enabled) {
        set_state(backend, "preview-only",
                  "monitor_physical_output_disabled");
        return VLC_SUCCESS;
    }

    if (!backend->prepared || !backend->handoff_ready ||
        backend->handoff_buffer == NULL || backend->callback_scratch == NULL ||
        !backend->callback_ready) {
        set_state(backend, "failed", "monitor_backend_not_ready");
        return VLC_SUCCESS;
    }

#ifndef __APPLE__
    set_state(backend, "failed", "monitor_coreaudio_stream_unsupported");
    return VLC_SUCCESS;
#else
    return start_platform_stream(backend);
#endif
}

static float route_test_triangle_sample(unsigned sample_index,
                                        unsigned sample_rate)
{
    if (sample_rate == 0)
        return 0.0f;

    const unsigned frequency = 660;
    unsigned phase_samples = sample_rate / frequency;
    if (phase_samples < 8)
        phase_samples = 8;

    unsigned phase = sample_index % phase_samples;
    float normalized = (float)phase / (float)phase_samples;
    if (normalized < 0.5f)
        return normalized * 4.0f - 1.0f;
    return 3.0f - normalized * 4.0f;
}

static void fill_route_test_chunk(float *samples, unsigned frames,
                                  unsigned sample_offset,
                                  unsigned sample_rate,
                                  unsigned active_channel)
{
    const float level = 0.03f;
    for (unsigned frame = 0; frame < frames; ++frame) {
        float value = route_test_triangle_sample(sample_offset + frame,
                                                 sample_rate) * level;
        samples[(size_t)frame * VLC2SS_MONITOR_CHANNELS + 0] =
            active_channel == 0 ? value : 0.0f;
        samples[(size_t)frame * VLC2SS_MONITOR_CHANNELS + 1] =
            active_channel == 1 ? value : 0.0f;
    }
}

static void fill_route_test_silence(float *samples, unsigned frames)
{
    memset(samples, 0, (size_t)frames * VLC2SS_MONITOR_CHANNELS *
           sizeof(float));
}

static int push_route_test_segment(vlc2ss_monitor_backend_t *backend,
                                   float *chunk,
                                   unsigned sample_rate,
                                   unsigned frames,
                                   int active_channel,
                                   unsigned *sample_offset)
{
    enum { chunk_frames = 128, retry_limit = 8 };
    vlc_tick_t retry_sleep = VLC_HARD_MIN_SLEEP;
    unsigned remaining = frames;
    while (remaining > 0) {
        unsigned n = remaining > chunk_frames ? chunk_frames : remaining;
        if (active_channel >= 0)
            fill_route_test_chunk(chunk, n, *sample_offset, sample_rate,
                                  (unsigned)active_channel);
        else
            fill_route_test_silence(chunk, n);

        int ret = VLC_EGENERIC;
        for (unsigned attempt = 0; attempt < retry_limit; ++attempt) {
            ret = vlc2ss_monitor_backend_push_rt(backend, chunk, n);
            if (ret == VLC_SUCCESS)
                break;
            vlc_tick_sleep(retry_sleep);
        }
        if (ret != VLC_SUCCESS)
            return ret;

        if (active_channel >= 0)
            *sample_offset += n;
        remaining -= n;
        vlc_tick_t duration = vlc_tick_from_samples(n, sample_rate);
        if (duration > 0)
            vlc_tick_sleep(duration);
    }
    return VLC_SUCCESS;
}

int vlc2ss_monitor_backend_play_route_test(
    vlc2ss_monitor_backend_t *backend,
    unsigned sample_rate,
    vlc2ss_route_test_result_t *result)
{
    if (backend == NULL || result == NULL)
        return VLC_EGENERIC;

    result->operator_gate_required = true;
    result->low_level = true;
    if (!result->operator_approved) {
        copy_text(result->state, sizeof(result->state), "operator_gated");
        copy_text(result->result, sizeof(result->result), "not_run");
        copy_text(result->message, sizeof(result->message),
                  "monitor_route_test_operator_approval_required");
        result->physical_proof = false;
        return VLC_SUCCESS;
    }

    if (!backend->physical_output_enabled || !backend->prepared ||
        !backend->stream_open || !backend->handoff_ready ||
        !backend->callback_ready || backend->handoff_buffer == NULL ||
        sample_rate == 0) {
        copy_text(result->state, sizeof(result->state), "failed");
        copy_text(result->result, sizeof(result->result), "failed");
        copy_text(result->message, sizeof(result->message),
                  !backend->stream_open ? "monitor_stream_not_open"
                                        : "monitor_route_test_backend_not_ready");
        result->physical_proof = false;
        return VLC_SUCCESS;
    }

    enum { chunk_frames = 128 };
    float chunk[chunk_frames * VLC2SS_MONITOR_CHANNELS];
    unsigned left_frames = sample_rate / 5;
    unsigned gap_frames = sample_rate / 13;
    unsigned right_frames = sample_rate / 5;
    if (left_frames == 0 || right_frames == 0)
        left_frames = right_frames = 1;

    result->start_time_unix_ms = now_unix_ms();
    uint64_t callback_before = atomic_load_u64(&backend->callback_count);
    unsigned sample_offset = 0;
    int ret = push_route_test_segment(backend, chunk, sample_rate,
                                      left_frames, 0, &sample_offset);
    if (ret == VLC_SUCCESS)
        ret = push_route_test_segment(backend, chunk, sample_rate,
                                      gap_frames, -1, &sample_offset);
    if (ret == VLC_SUCCESS)
        ret = push_route_test_segment(backend, chunk, sample_rate,
                                      right_frames, 1, &sample_offset);
    result->stop_time_unix_ms = now_unix_ms();

    if (ret != VLC_SUCCESS) {
        copy_text(result->state, sizeof(result->state), "failed");
        copy_text(result->result, sizeof(result->result), "failed");
        copy_text(result->message, sizeof(result->message),
                  "monitor_route_test_handoff_full");
        result->physical_proof = false;
        return VLC_SUCCESS;
    }

    vlc_tick_t callback_settle = VLC_HARD_MIN_SLEEP;
    vlc_tick_sleep(callback_settle);
    if (atomic_load_u64(&backend->callback_count) <= callback_before) {
        copy_text(result->state, sizeof(result->state), "failed");
        copy_text(result->result, sizeof(result->result), "failed");
        copy_text(result->message, sizeof(result->message),
                  "monitor_route_test_callback_not_observed");
        result->physical_proof = false;
        return VLC_SUCCESS;
    }

    backend->physical_proof = true;
    set_state(backend, "active", "monitor_route_test_played");
    copy_text(result->state, sizeof(result->state), "played");
    copy_text(result->result, sizeof(result->result), "played");
    copy_text(result->message, sizeof(result->message),
              "monitor_route_test_played");
    result->physical_proof = true;
    return VLC_SUCCESS;
}

void vlc2ss_monitor_backend_get_diagnostics(
    const vlc2ss_monitor_backend_t *backend,
    vlc2ss_monitor_backend_diagnostics_t *diagnostics)
{
    if (diagnostics == NULL)
        return;
    memset(diagnostics, 0, sizeof(*diagnostics));
    if (backend == NULL)
        return;

    diagnostics->available = true;
    diagnostics->physical_output_enabled = backend->physical_output_enabled;
    diagnostics->prepared = backend->prepared;
    diagnostics->stream_open = backend->stream_open;
    diagnostics->physical_proof = backend->physical_proof;
    diagnostics->handoff_ready = backend->handoff_ready;
    diagnostics->callback_ready = backend->callback_ready;
    diagnostics->handoff_capacity_frames = backend->handoff_capacity_frames;
    diagnostics->handoff_available_frames = backend->handoff_available_frames;
    diagnostics->device_output_channels = backend->probe.output_channels;
    diagnostics->device_output_buffer_count =
        backend->probe.output_buffer_count;
    diagnostics->device_max_channels_per_buffer =
        backend->probe.max_channels_per_buffer;
    diagnostics->configured_channel_start = backend->monitor_channel_start;
    diagnostics->configured_channel_count = backend->monitor_channel_count;
    diagnostics->device_sample_rate_match = backend->probe.sample_rate_match;
    diagnostics->device_format_facts_ready = backend->probe.format_facts_ready;
    diagnostics->device_nominal_sample_rate =
        backend->probe.nominal_sample_rate;
    diagnostics->handoff_write_count =
        atomic_load_u64(&backend->handoff_write_count);
    diagnostics->handoff_read_count =
        atomic_load_u64(&backend->handoff_read_count);
    diagnostics->handoff_overrun_frames =
        atomic_load_u64(&backend->handoff_overrun_frames);
    diagnostics->handoff_underrun_frames =
        atomic_load_u64(&backend->handoff_underrun_frames);
    diagnostics->callback_count = atomic_load_u64(&backend->callback_count);
    diagnostics->accepted_frames = atomic_load_u64(&backend->accepted_frames);
    diagnostics->rejected_frames = atomic_load_u64(&backend->rejected_frames);
    copy_text(diagnostics->selected_device_uid,
              sizeof(diagnostics->selected_device_uid), backend->device_uid);
    copy_text(diagnostics->name_snapshot, sizeof(diagnostics->name_snapshot),
              backend->device_name);
    copy_text(diagnostics->actual_device_name,
              sizeof(diagnostics->actual_device_name),
              backend->actual_device_name);
    copy_text(diagnostics->route_state, sizeof(diagnostics->route_state),
              backend->route_state);
    copy_text(diagnostics->message, sizeof(diagnostics->message),
              backend->message);
}
