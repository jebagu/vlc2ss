#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vlc2ss_coreaudio_writer.h"
#include "vlc2ss_realtime.h"

#ifdef __APPLE__
# include <CoreFoundation/CoreFoundation.h>
# define VLC2SS_COREAUDIO_FORMAT_LINEAR_PCM kAudioFormatLinearPCM
# define VLC2SS_COREAUDIO_FORMAT_FL32_FLAGS \
    (kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | \
     kAudioFormatFlagsNativeEndian)
#else
# define VLC2SS_COREAUDIO_FORMAT_LINEAR_PCM UINT32_C(0x6c70636d)
# define VLC2SS_COREAUDIO_FORMAT_FL32_FLAGS UINT32_C(0)
#endif

static void copy_text(char *out, size_t out_size, const char *text)
{
    if (out_size == 0)
        return;
    snprintf(out, out_size, "%s", text != NULL ? text : "");
}

static size_t atomic_load_size(const size_t *value)
{
    return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}

static void atomic_store_size(size_t *value, size_t new_value)
{
    __atomic_store_n(value, new_value, __ATOMIC_RELEASE);
}

static void atomic_add_u64(uint64_t *value, uint64_t delta)
{
    __atomic_fetch_add(value, delta, __ATOMIC_RELAXED);
}

static void atomic_store_unsigned(unsigned *value, unsigned new_value)
{
    __atomic_store_n(value, new_value, __ATOMIC_RELEASE);
}

static void update_handoff_available(
    vlc2ss_coreaudio_writer_runtime_t *runtime);

static void set_writer_plan(vlc2ss_coreaudio_writer_plan_t *plan,
                            const vlc2ss_backend_config_t *config,
                            const vlc2ss_coreaudio_probe_result_t *probe,
                            const char *state, const char *message,
                            bool ready)
{
    memset(plan, 0, sizeof(*plan));
    plan->ready = ready;
    plan->dry_run_only = true;
    plan->physical_proof = false;
    if (config != NULL) {
        plan->sample_rate = config->sample_rate;
        plan->channel_start = config->production_channel_start;
        plan->channel_count = config->channels;
        plan->max_block_frames = config->max_block_frames;
        plan->bytes_per_frame = config->channels * (unsigned)sizeof(float);
    }
    if (probe != NULL) {
        plan->output_buffer_count = probe->output_buffer_count;
        plan->max_channels_per_buffer = probe->max_channels_per_buffer;
        plan->nominal_sample_rate = probe->nominal_sample_rate;
        copy_text(plan->device_uid, sizeof(plan->device_uid),
                  probe->device_uid);
        copy_text(plan->device_name, sizeof(plan->device_name),
                  probe->device_name);
    }
    copy_text(plan->state, sizeof(plan->state), state);
    copy_text(plan->message, sizeof(plan->message), message);
}

int vlc2ss_coreaudio_writer_plan(
    const vlc2ss_backend_config_t *config,
    const vlc2ss_coreaudio_probe_result_t *probe,
    vlc2ss_coreaudio_writer_plan_t *plan)
{
    if (config == NULL || probe == NULL || plan == NULL)
        return VLC_EGENERIC;

    if (!probe->ready) {
        set_writer_plan(plan, config, probe, "not_ready",
                        "probe_not_ready", false);
        return VLC_SUCCESS;
    }

    if (!probe->format_facts_ready || !probe->sample_rate_match ||
        probe->output_buffer_count == 0 ||
        probe->max_channels_per_buffer == 0 ||
        probe->nominal_sample_rate <= 0.0) {
        set_writer_plan(plan, config, probe, "not_ready",
                        "coreaudio_format_facts_unproven", false);
        return VLC_SUCCESS;
    }

    if (config->sample_rate == 0 ||
        config->channels != VLC2SS_OUTPUT_CHANNELS ||
        config->production_channel_count != VLC2SS_OUTPUT_CHANNELS ||
        config->max_block_frames == 0) {
        set_writer_plan(plan, config, probe, "not_ready",
                        "invalid_coreaudio_writer_config", false);
        return VLC_SUCCESS;
    }

    if (probe->channel_start != config->production_channel_start ||
        probe->channel_count != config->production_channel_count) {
        set_writer_plan(plan, config, probe, "not_ready",
                        "coreaudio_route_contract_mismatch", false);
        return VLC_SUCCESS;
    }

    set_writer_plan(plan, config, probe, "ready",
                    "coreaudio_writer_plan_ready", true);
    return VLC_SUCCESS;
}

static void set_adapter(vlc2ss_coreaudio_writer_adapter_t *adapter,
                        const vlc2ss_coreaudio_writer_plan_t *plan,
                        const char *state, const char *message,
                        bool ready)
{
    memset(adapter, 0, sizeof(*adapter));
    adapter->ready = ready;
    adapter->dry_run_only = true;
    adapter->physical_proof = false;
    adapter->stream_open = false;
    if (plan != NULL) {
        adapter->sample_rate = plan->sample_rate;
        adapter->channel_start = plan->channel_start;
        adapter->channel_count = plan->channel_count;
        adapter->max_block_frames = plan->max_block_frames;
        adapter->bytes_per_frame = plan->bytes_per_frame;
        if (plan->bytes_per_frame > 0 &&
            plan->max_block_frames <= UINT32_MAX / plan->bytes_per_frame)
            adapter->max_block_bytes =
                plan->max_block_frames * plan->bytes_per_frame;
        adapter->output_buffer_count = plan->output_buffer_count;
        adapter->max_channels_per_buffer = plan->max_channels_per_buffer;
        adapter->nominal_sample_rate = plan->nominal_sample_rate;
        copy_text(adapter->device_uid, sizeof(adapter->device_uid),
                  plan->device_uid);
        copy_text(adapter->device_name, sizeof(adapter->device_name),
                  plan->device_name);
    }
    copy_text(adapter->state, sizeof(adapter->state), state);
    copy_text(adapter->message, sizeof(adapter->message), message);
}

int vlc2ss_coreaudio_writer_prepare_adapter(
    const vlc2ss_coreaudio_writer_plan_t *plan,
    vlc2ss_coreaudio_writer_adapter_t *adapter)
{
    if (plan == NULL || adapter == NULL)
        return VLC_EGENERIC;

    if (!plan->ready) {
        set_adapter(adapter, plan, "not_ready", "writer_plan_not_ready",
                    false);
        return VLC_SUCCESS;
    }

    if (plan->sample_rate == 0 || plan->channel_count == 0 ||
        plan->max_block_frames == 0 || plan->bytes_per_frame == 0 ||
        plan->bytes_per_frame != plan->channel_count * sizeof(float)) {
        set_adapter(adapter, plan, "not_ready",
                    "invalid_coreaudio_writer_plan", false);
        return VLC_SUCCESS;
    }

    if (plan->max_block_frames > UINT32_MAX / plan->bytes_per_frame) {
        set_adapter(adapter, plan, "not_ready",
                    "coreaudio_writer_block_size_overflow", false);
        return VLC_SUCCESS;
    }

    set_adapter(adapter, plan, "prepared",
                "coreaudio_writer_adapter_prepared", true);
    adapter->format_id = VLC2SS_COREAUDIO_FORMAT_LINEAR_PCM;
    adapter->format_flags = VLC2SS_COREAUDIO_FORMAT_FL32_FLAGS;
    adapter->bytes_per_packet = adapter->bytes_per_frame;
    adapter->frames_per_packet = 1;
    adapter->channels_per_frame = adapter->channel_count;
    adapter->bits_per_channel = 8 * (uint32_t)sizeof(float);

#ifdef __APPLE__
    adapter->stream_format = (AudioStreamBasicDescription) {
        .mSampleRate = (Float64)adapter->sample_rate,
        .mFormatID = adapter->format_id,
        .mFormatFlags = adapter->format_flags,
        .mBytesPerPacket = adapter->bytes_per_packet,
        .mFramesPerPacket = adapter->frames_per_packet,
        .mBytesPerFrame = adapter->bytes_per_frame,
        .mChannelsPerFrame = adapter->channels_per_frame,
        .mBitsPerChannel = adapter->bits_per_channel,
    };
#endif
    return VLC_SUCCESS;
}

static void set_runtime(vlc2ss_coreaudio_writer_runtime_t *runtime,
                        const vlc2ss_coreaudio_writer_adapter_t *adapter,
                        const char *state, const char *message,
                        bool ready)
{
    memset(runtime, 0, sizeof(*runtime));
    runtime->ready = ready;
    runtime->callback_ready = ready;
    runtime->dry_run_only = true;
    runtime->physical_proof = false;
    runtime->stream_open = false;
    runtime->start_requested = false;
    if (adapter != NULL) {
        runtime->channel_start = adapter->channel_start;
        runtime->channel_count = adapter->channel_count;
        runtime->max_block_frames = adapter->max_block_frames;
        runtime->bytes_per_frame = adapter->bytes_per_frame;
        runtime->max_block_bytes = adapter->max_block_bytes;
        runtime->output_buffer_count = adapter->output_buffer_count;
        runtime->max_channels_per_buffer = adapter->max_channels_per_buffer;
        runtime->nominal_sample_rate = adapter->nominal_sample_rate;
        copy_text(runtime->device_uid, sizeof(runtime->device_uid),
                  adapter->device_uid);
        copy_text(runtime->device_name, sizeof(runtime->device_name),
                  adapter->device_name);
    }
#ifdef __APPLE__
    runtime->device_id = kAudioObjectUnknown;
    runtime->io_proc_id = NULL;
#endif
    copy_text(runtime->state, sizeof(runtime->state), state);
    copy_text(runtime->message, sizeof(runtime->message), message);
}

int vlc2ss_coreaudio_writer_prepare_runtime(
    const vlc2ss_coreaudio_writer_adapter_t *adapter,
    vlc2ss_coreaudio_writer_runtime_t *runtime)
{
    if (adapter == NULL || runtime == NULL)
        return VLC_EGENERIC;

    if (!adapter->ready) {
        set_runtime(runtime, adapter, "not_ready",
                    "writer_adapter_not_ready", false);
        return VLC_SUCCESS;
    }

    if (adapter->stream_open || adapter->physical_proof ||
        adapter->channel_count == 0 || adapter->max_block_frames == 0 ||
        adapter->bytes_per_frame == 0 || adapter->max_block_bytes == 0) {
        set_runtime(runtime, adapter, "not_ready",
                    "invalid_coreaudio_writer_adapter", false);
        return VLC_SUCCESS;
    }

    set_runtime(runtime, adapter, "prepared",
                "coreaudio_writer_runtime_prepared", true);
    return VLC_SUCCESS;
}

static int prepare_handoff_read(vlc2ss_coreaudio_writer_runtime_t *runtime,
                                unsigned requested_frames,
                                size_t *out_read_frame,
                                unsigned *out_accepted_frames,
                                unsigned *out_missing_frames,
                                const char **out_message)
{
    *out_read_frame = 0;
    *out_accepted_frames = 0;
    *out_missing_frames = 0;
    *out_message = "coreaudio_writer_handoff_callback";

    if (!runtime->handoff_ready || runtime->handoff_buffer == NULL ||
        !runtime->ready || !runtime->callback_ready ||
        runtime->handoff_capacity_frames == 0) {
        atomic_add_u64(&runtime->callback_count, 1);
        atomic_add_u64(&runtime->rejected_frames, requested_frames);
        *out_message = "coreaudio_writer_handoff_not_ready";
        return VLC_EGENERIC;
    }

    if (requested_frames > runtime->max_block_frames) {
        atomic_add_u64(&runtime->callback_count, 1);
        atomic_add_u64(&runtime->rejected_frames, requested_frames);
        *out_message = "coreaudio_writer_callback_block_too_large";
        return VLC_EGENERIC;
    }

    size_t read_frame = atomic_load_size(&runtime->handoff_read_frame);
    size_t write_frame = atomic_load_size(&runtime->handoff_write_frame);
    size_t available = write_frame - read_frame;
    unsigned accepted = requested_frames;
    if (available < accepted)
        accepted = (unsigned)available;

    *out_read_frame = read_frame;
    *out_accepted_frames = accepted;
    *out_missing_frames = requested_frames - accepted;
    if (*out_missing_frames > 0)
        *out_message = "coreaudio_writer_handoff_underrun";
    return VLC_SUCCESS;
}

static void commit_handoff_read(vlc2ss_coreaudio_writer_runtime_t *runtime,
                                size_t read_frame,
                                unsigned requested_frames,
                                unsigned accepted_frames,
                                unsigned missing_frames)
{
    atomic_store_size(&runtime->handoff_read_frame,
                      read_frame + accepted_frames);
    atomic_add_u64(&runtime->handoff_read_count, 1);
    atomic_add_u64(&runtime->callback_count, 1);
    atomic_add_u64(&runtime->accepted_frames, accepted_frames);
    if (missing_frames > 0) {
        atomic_add_u64(&runtime->handoff_underrun_frames, missing_frames);
        atomic_add_u64(&runtime->rejected_frames, missing_frames);
    }

    (void)requested_frames;
    update_handoff_available(runtime);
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

static void copy_handoff_to_coreaudio_buffers(
    vlc2ss_coreaudio_writer_runtime_t *runtime,
    AudioBufferList *buffers,
    size_t read_frame,
    unsigned accepted_frames)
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
            if (output_channel < runtime->channel_start ||
                output_channel >= runtime->channel_start +
                                  runtime->channel_count)
                continue;

            unsigned source_channel = output_channel - runtime->channel_start;
            for (unsigned frame = 0; frame < accepted_frames; ++frame) {
                size_t source_frame =
                    (read_frame + frame) %
                    runtime->handoff_capacity_frames;
                dst[(size_t)frame * buffer_channels + local_channel] =
                    runtime->handoff_buffer[
                        source_frame * runtime->channel_count +
                        source_channel];
            }
        }

        channel_base += buffer_channels;
    }
}

static OSStatus HandoffIOProc(AudioDeviceID inDevice,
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
    vlc2ss_coreaudio_writer_runtime_t *runtime = inClientData;
    zero_coreaudio_output_buffers(outOutputData);
    if (runtime == NULL || outOutputData == NULL)
        return noErr;

    unsigned requested_frames = coreaudio_output_frame_count(outOutputData);
    if (requested_frames == 0)
        return noErr;

    size_t read_frame = 0;
    unsigned accepted_frames = 0;
    unsigned missing_frames = 0;
    const char *message = NULL;
    if (prepare_handoff_read(runtime, requested_frames, &read_frame,
                             &accepted_frames, &missing_frames,
                             &message) == VLC_SUCCESS) {
        copy_handoff_to_coreaudio_buffers(runtime, outOutputData, read_frame,
                                          accepted_frames);
        commit_handoff_read(runtime, read_frame, requested_frames,
                            accepted_frames, missing_frames);
    }
    return noErr;
}

static int guarded_start_platform_stream(
    vlc2ss_coreaudio_writer_runtime_t *runtime)
{
    if (runtime->device_uid[0] == '\0') {
        copy_text(runtime->state, sizeof(runtime->state), "not_ready");
        copy_text(runtime->message, sizeof(runtime->message),
                  "coreaudio_stream_device_uid_missing");
        return VLC_SUCCESS;
    }

    AudioDeviceID device = kAudioObjectUnknown;
    bool ambiguous = false;
    if (find_device_by_uid(runtime->device_uid, &device, &ambiguous)
            != VLC_SUCCESS) {
        copy_text(runtime->state, sizeof(runtime->state), "not_ready");
        copy_text(runtime->message, sizeof(runtime->message),
                  ambiguous ? "coreaudio_stream_device_uid_ambiguous"
                            : "coreaudio_stream_device_not_found");
        return VLC_SUCCESS;
    }

    char actual_uid[128] = "";
    if (get_audio_object_string(device, kAudioDevicePropertyDeviceUID,
                                actual_uid, sizeof(actual_uid))
            != VLC_SUCCESS ||
        strcmp(actual_uid, runtime->device_uid) != 0) {
        copy_text(runtime->state, sizeof(runtime->state), "not_ready");
        copy_text(runtime->message, sizeof(runtime->message),
                  "coreaudio_stream_device_uid_mismatch");
        return VLC_SUCCESS;
    }

    double rate = get_nominal_sample_rate(device);
    double delta = rate > runtime->nominal_sample_rate
        ? rate - runtime->nominal_sample_rate
        : runtime->nominal_sample_rate - rate;
    if (rate <= 0.0 || delta > 0.5) {
        copy_text(runtime->state, sizeof(runtime->state), "not_ready");
        copy_text(runtime->message, sizeof(runtime->message),
                  "coreaudio_stream_sample_rate_mismatch");
        return VLC_SUCCESS;
    }

    unsigned output_channels = 0;
    unsigned output_buffer_count = 0;
    unsigned max_channels_per_buffer = 0;
    get_output_stream_configuration(device, &output_channels,
                                    &output_buffer_count,
                                    &max_channels_per_buffer);
    if (output_channels < runtime->channel_count ||
        output_buffer_count == 0 || max_channels_per_buffer == 0) {
        copy_text(runtime->state, sizeof(runtime->state), "not_ready");
        copy_text(runtime->message, sizeof(runtime->message),
                  "coreaudio_stream_format_unproven");
        return VLC_SUCCESS;
    }

    OSStatus status = AudioDeviceCreateIOProcID(device, HandoffIOProc,
                                                runtime,
                                                &runtime->io_proc_id);
    if (status != noErr || runtime->io_proc_id == NULL) {
        runtime->io_proc_id = NULL;
        copy_text(runtime->state, sizeof(runtime->state), "not_ready");
        copy_text(runtime->message, sizeof(runtime->message),
                  "coreaudio_stream_ioproc_create_failed");
        return VLC_SUCCESS;
    }

    status = AudioDeviceStart(device, runtime->io_proc_id);
    if (status != noErr) {
        AudioDeviceDestroyIOProcID(device, runtime->io_proc_id);
        runtime->io_proc_id = NULL;
        copy_text(runtime->state, sizeof(runtime->state), "not_ready");
        copy_text(runtime->message, sizeof(runtime->message),
                  "coreaudio_stream_start_failed");
        return VLC_SUCCESS;
    }

    runtime->device_id = device;
    runtime->dry_run_only = false;
    runtime->stream_open = true;
    runtime->callback_ready = true;
    runtime->physical_proof = false;
    copy_text(runtime->state, sizeof(runtime->state), "started");
    copy_text(runtime->message, sizeof(runtime->message),
              "coreaudio_stream_started");
    return VLC_SUCCESS;
}
#endif

int vlc2ss_coreaudio_writer_guarded_start(
    vlc2ss_coreaudio_writer_runtime_t *runtime,
    bool physical_start_enabled)
{
    if (runtime == NULL)
        return VLC_EGENERIC;

    runtime->physical_proof = false;
    runtime->stream_open = false;
    runtime->start_requested = physical_start_enabled;

    if (!runtime->ready) {
        runtime->callback_ready = false;
        copy_text(runtime->state, sizeof(runtime->state), "not_ready");
        copy_text(runtime->message, sizeof(runtime->message),
                  "writer_runtime_not_ready");
        return VLC_SUCCESS;
    }

    runtime->callback_ready = true;
    if (!physical_start_enabled) {
        copy_text(runtime->state, sizeof(runtime->state), "guarded");
        copy_text(runtime->message, sizeof(runtime->message),
                  "coreaudio_writer_start_disabled");
        return VLC_SUCCESS;
    }

#ifndef __APPLE__
    copy_text(runtime->state, sizeof(runtime->state), "not_ready");
    copy_text(runtime->message, sizeof(runtime->message),
              "coreaudio_stream_unsupported");
    return VLC_SUCCESS;
#else
    return guarded_start_platform_stream(runtime);
#endif
}

void vlc2ss_coreaudio_writer_clean_runtime(
    vlc2ss_coreaudio_writer_runtime_t *runtime)
{
    if (runtime == NULL)
        return;

#ifdef __APPLE__
    if (runtime->stream_open && runtime->io_proc_id != NULL &&
        runtime->device_id != kAudioObjectUnknown) {
        AudioDeviceStop(runtime->device_id, runtime->io_proc_id);
        AudioDeviceDestroyIOProcID(runtime->device_id, runtime->io_proc_id);
    }
    runtime->io_proc_id = NULL;
    runtime->device_id = kAudioObjectUnknown;
#endif
    runtime->stream_open = false;
    free(runtime->handoff_buffer);
    runtime->handoff_buffer = NULL;
    runtime->handoff_ready = false;
    atomic_store_unsigned(&runtime->handoff_capacity_frames, 0);
    atomic_store_unsigned(&runtime->handoff_available_frames, 0);
    atomic_store_size(&runtime->handoff_read_frame, 0);
    atomic_store_size(&runtime->handoff_write_frame, 0);
}

int vlc2ss_coreaudio_writer_prepare_handoff(
    vlc2ss_coreaudio_writer_runtime_t *runtime,
    unsigned capacity_frames)
{
    if (runtime == NULL)
        return VLC_EGENERIC;

    vlc2ss_coreaudio_writer_clean_runtime(runtime);

    if (!runtime->ready || runtime->channel_count == 0 ||
        runtime->bytes_per_frame == 0 || runtime->max_block_frames == 0) {
        copy_text(runtime->state, sizeof(runtime->state), "not_ready");
        copy_text(runtime->message, sizeof(runtime->message),
                  "writer_runtime_not_ready");
        return VLC_SUCCESS;
    }

    if (capacity_frames == 0) {
        if (runtime->max_block_frames > UINT32_MAX / 4) {
            copy_text(runtime->state, sizeof(runtime->state), "not_ready");
            copy_text(runtime->message, sizeof(runtime->message),
                      "coreaudio_handoff_capacity_overflow");
            return VLC_SUCCESS;
        }
        capacity_frames = runtime->max_block_frames * 4;
    }
    if (capacity_frames < runtime->max_block_frames) {
        copy_text(runtime->state, sizeof(runtime->state), "not_ready");
        copy_text(runtime->message, sizeof(runtime->message),
                  "coreaudio_handoff_capacity_too_small");
        return VLC_SUCCESS;
    }
    if (capacity_frames > SIZE_MAX / runtime->channel_count) {
        copy_text(runtime->state, sizeof(runtime->state), "not_ready");
        copy_text(runtime->message, sizeof(runtime->message),
                  "coreaudio_handoff_capacity_overflow");
        return VLC_SUCCESS;
    }

    runtime->handoff_buffer =
        vlc_alloc((size_t)capacity_frames * runtime->channel_count,
                  sizeof(float));
    if (runtime->handoff_buffer == NULL) {
        copy_text(runtime->state, sizeof(runtime->state), "not_ready");
        copy_text(runtime->message, sizeof(runtime->message),
                  "coreaudio_handoff_allocation_failed");
        return VLC_ENOMEM;
    }

    runtime->handoff_ready = true;
    atomic_store_unsigned(&runtime->handoff_capacity_frames, capacity_frames);
    atomic_store_unsigned(&runtime->handoff_available_frames, 0);
    atomic_store_size(&runtime->handoff_read_frame, 0);
    atomic_store_size(&runtime->handoff_write_frame, 0);
    copy_text(runtime->state, sizeof(runtime->state), "prepared");
    copy_text(runtime->message, sizeof(runtime->message),
              "coreaudio_writer_handoff_prepared");
    return VLC_SUCCESS;
}

static void update_handoff_available(
    vlc2ss_coreaudio_writer_runtime_t *runtime)
{
    size_t write_frame = atomic_load_size(&runtime->handoff_write_frame);
    size_t read_frame = atomic_load_size(&runtime->handoff_read_frame);
    atomic_store_unsigned(&runtime->handoff_available_frames,
                          (unsigned)(write_frame - read_frame));
}

int vlc2ss_coreaudio_writer_write_handoff(
    vlc2ss_coreaudio_writer_runtime_t *runtime,
    const float *samples,
    unsigned frames)
{
    if (runtime == NULL)
        return VLC_EGENERIC;
    if (frames == 0)
        return VLC_SUCCESS;
    if (!runtime->handoff_ready || runtime->handoff_buffer == NULL ||
        !runtime->ready)
        return VLC_EGENERIC;
    if (samples == NULL) {
        runtime->rejected_frames += frames;
        return VLC_EGENERIC;
    }

    size_t write_frame = atomic_load_size(&runtime->handoff_write_frame);
    size_t read_frame = atomic_load_size(&runtime->handoff_read_frame);
    size_t used = write_frame - read_frame;
    size_t free_frames = runtime->handoff_capacity_frames - used;
    if ((size_t)frames > free_frames) {
        atomic_add_u64(&runtime->handoff_overrun_frames, frames);
        update_handoff_available(runtime);
        return VLC_SUCCESS;
    }

    unsigned remaining = frames;
    unsigned src_offset = 0;
    while (remaining > 0) {
        size_t offset =
            write_frame % runtime->handoff_capacity_frames;
        size_t contiguous = runtime->handoff_capacity_frames - offset;
        if (contiguous > remaining)
            contiguous = remaining;
        memcpy(runtime->handoff_buffer + offset * runtime->channel_count,
               samples + src_offset * runtime->channel_count,
               contiguous * runtime->channel_count * sizeof(float));
        write_frame += contiguous;
        src_offset += contiguous;
        remaining -= contiguous;
    }

    atomic_store_size(&runtime->handoff_write_frame, write_frame);
    atomic_add_u64(&runtime->handoff_write_count, 1);
    update_handoff_available(runtime);
    return VLC_SUCCESS;
}

static void set_callback_result(
    vlc2ss_coreaudio_writer_callback_result_t *result,
    const char *state, const char *message, bool accepted,
    unsigned frames, unsigned bytes)
{
    if (result == NULL)
        return;
    memset(result, 0, sizeof(*result));
    result->accepted = accepted;
    result->physical_proof = false;
    result->frames = frames;
    result->bytes = bytes;
    copy_text(result->state, sizeof(result->state), state);
    copy_text(result->message, sizeof(result->message), message);
}

int vlc2ss_coreaudio_writer_read_handoff_interleaved(
    vlc2ss_coreaudio_writer_runtime_t *runtime,
    float *samples,
    unsigned frames,
    vlc2ss_coreaudio_writer_callback_result_t *result)
{
    if (runtime == NULL)
        return VLC_EGENERIC;

    if (samples != NULL && frames > 0) {
        memset(samples, 0,
               (size_t)frames * runtime->channel_count * sizeof(float));
    }

    size_t read_frame = 0;
    unsigned accepted_frames = 0;
    unsigned missing_frames = 0;
    const char *message = NULL;
    if (prepare_handoff_read(runtime, frames, &read_frame, &accepted_frames,
                             &missing_frames, &message) != VLC_SUCCESS) {
        set_callback_result(result, "not_ready", message, false, frames, 0);
        return VLC_SUCCESS;
    }

    if (samples != NULL && accepted_frames > 0) {
        unsigned remaining = accepted_frames;
        unsigned dst_offset = 0;
        while (remaining > 0) {
            size_t source_frame =
                (read_frame + dst_offset) %
                runtime->handoff_capacity_frames;
            size_t contiguous =
                runtime->handoff_capacity_frames - source_frame;
            if (contiguous > remaining)
                contiguous = remaining;
            memcpy(samples + (size_t)dst_offset * runtime->channel_count,
                   runtime->handoff_buffer +
                   source_frame * runtime->channel_count,
                   contiguous * runtime->channel_count * sizeof(float));
            dst_offset += (unsigned)contiguous;
            remaining -= (unsigned)contiguous;
        }
    }

    commit_handoff_read(runtime, read_frame, frames, accepted_frames,
                        missing_frames);

    bool accepted = missing_frames == 0;
    set_callback_result(result, accepted ? "accepted" : "not_ready",
                        message, accepted, frames,
                        accepted_frames * runtime->bytes_per_frame);
    return VLC_SUCCESS;
}

void vlc2ss_coreaudio_writer_discard_handoff(
    vlc2ss_coreaudio_writer_runtime_t *runtime)
{
    if (runtime == NULL || !runtime->handoff_ready)
        return;

    size_t write_frame = atomic_load_size(&runtime->handoff_write_frame);
    atomic_store_size(&runtime->handoff_read_frame, write_frame);
    update_handoff_available(runtime);
}

int vlc2ss_coreaudio_writer_dry_run_callback(
    vlc2ss_coreaudio_writer_runtime_t *runtime,
    const float *samples,
    unsigned frames,
    vlc2ss_coreaudio_writer_callback_result_t *result)
{
    if (runtime == NULL)
        return VLC_EGENERIC;

    if (!runtime->ready || !runtime->callback_ready) {
        runtime->rejected_frames += frames;
        set_callback_result(result, "not_ready",
                            "coreaudio_writer_callback_not_ready", false,
                            frames, 0);
        return VLC_SUCCESS;
    }

    if (frames > runtime->max_block_frames) {
        runtime->rejected_frames += frames;
        set_callback_result(result, "not_ready",
                            "coreaudio_writer_callback_block_too_large",
                            false, frames, 0);
        return VLC_SUCCESS;
    }

    if (frames > 0 && samples == NULL) {
        runtime->rejected_frames += frames;
        set_callback_result(result, "not_ready",
                            "coreaudio_writer_callback_missing_samples",
                            false, frames, 0);
        return VLC_SUCCESS;
    }

    unsigned bytes = frames * runtime->bytes_per_frame;
    runtime->callback_count++;
    runtime->accepted_frames += frames;
    set_callback_result(result, "accepted",
                        "coreaudio_writer_callback_dry_run", true,
                        frames, bytes);
    return VLC_SUCCESS;
}

int vlc2ss_coreaudio_writer_dry_run_handoff_callback(
    vlc2ss_coreaudio_writer_runtime_t *runtime,
    unsigned requested_frames,
    vlc2ss_coreaudio_writer_callback_result_t *result)
{
    return vlc2ss_coreaudio_writer_read_handoff_interleaved(
        runtime, NULL, requested_frames, result);
}
