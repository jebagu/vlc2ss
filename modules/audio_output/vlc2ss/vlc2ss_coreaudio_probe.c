#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __APPLE__
# include <CoreAudio/CoreAudio.h>
# include <CoreFoundation/CoreFoundation.h>
#endif

#include "vlc2ss_coreaudio_probe.h"

static void copy_text(char *out, size_t out_size, const char *text)
{
    if (out_size == 0)
        return;
    snprintf(out, out_size, "%s", text != NULL ? text : "");
}

static void set_result(vlc2ss_coreaudio_probe_result_t *result,
                       const vlc2ss_coreaudio_probe_request_t *request,
                       const vlc2ss_coreaudio_device_facts_t *facts,
                       const char *state, const char *message, bool ready)
{
    memset(result, 0, sizeof(*result));
    result->ready = ready;
    result->physical_proof = false;
    result->channel_start = request != NULL ? request->channel_start : 0;
    result->channel_count = request != NULL ? request->channel_count : 0;
    if (request != NULL) {
        copy_text(result->device_name_snapshot,
                  sizeof(result->device_name_snapshot),
                  request->device_name_snapshot);
    }
    if (facts != NULL) {
        result->output_channels = facts->output_channels;
        result->output_buffer_count = facts->output_buffer_count;
        result->max_channels_per_buffer = facts->max_channels_per_buffer;
        result->nominal_sample_rate = facts->nominal_sample_rate;
        if (request != NULL && request->sample_rate > 0 &&
            facts->nominal_sample_rate > 0.0) {
            double requested = (double)request->sample_rate;
            double delta = facts->nominal_sample_rate > requested
                ? facts->nominal_sample_rate - requested
                : requested - facts->nominal_sample_rate;
            result->sample_rate_match = delta <= 0.5;
        }
        result->format_facts_ready =
            facts->found &&
            facts->output_buffer_count > 0 &&
            facts->max_channels_per_buffer > 0 &&
            result->sample_rate_match;
        copy_text(result->device_uid, sizeof(result->device_uid), facts->uid);
        copy_text(result->device_name, sizeof(result->device_name),
                  facts->name);
        result->name_snapshot_match =
            request == NULL ||
            request->device_name_snapshot == NULL ||
            request->device_name_snapshot[0] == '\0' ||
            facts->name == NULL ||
            !strcmp(request->device_name_snapshot, facts->name);
    } else if (request != NULL) {
        copy_text(result->device_uid, sizeof(result->device_uid),
                  request->device_uid);
        copy_text(result->device_name, sizeof(result->device_name),
                  request->device_name_snapshot);
        result->name_snapshot_match = true;
    }
    copy_text(result->state, sizeof(result->state), state);
    copy_text(result->message, sizeof(result->message), message);
}

int vlc2ss_coreaudio_probe_validate_facts(
    const vlc2ss_coreaudio_probe_request_t *request,
    const vlc2ss_coreaudio_device_facts_t *facts,
    vlc2ss_coreaudio_probe_result_t *result)
{
    if (request == NULL || result == NULL)
        return VLC_EGENERIC;

    if (request->channel_count == 0) {
        set_result(result, request, facts, "not_ready",
                   "invalid_channel_range", false);
        return VLC_SUCCESS;
    }

    if (request->channel_count < request->required_output_channels) {
        const char *message =
            request->route_name != NULL &&
            !strcmp(request->route_name, "monitor")
                ? "monitor_count_below_required"
                : "production_count_below_required";
        set_result(result, request, facts, "not_ready",
                   message, false);
        return VLC_SUCCESS;
    }

    if (request->device_uid == NULL || request->device_uid[0] == '\0' ||
        !strcmp(request->device_uid, "not-set")) {
        set_result(result, request, facts, "not_ready",
                   "device_uid_missing", false);
        return VLC_SUCCESS;
    }

    if (facts == NULL || !facts->found) {
        set_result(result, request, facts, "unavailable",
                   "device_not_found", false);
        return VLC_SUCCESS;
    }

    if (facts->output_channels < request->required_output_channels) {
        set_result(result, request, facts, "not_ready",
                   "insufficient_output_channels", false);
        return VLC_SUCCESS;
    }

    if (request->channel_count > facts->output_channels) {
        set_result(result, request, facts, "not_ready",
                   "invalid_channel_range", false);
        return VLC_SUCCESS;
    }

    if (request->channel_start >
            facts->output_channels - request->channel_count) {
        set_result(result, request, facts, "not_ready",
                   "invalid_channel_range", false);
        return VLC_SUCCESS;
    }

    if (request->sample_rate == 0 || facts->nominal_sample_rate <= 0.0) {
        set_result(result, request, facts, "not_ready",
                   "sample_rate_unproven", false);
        return VLC_SUCCESS;
    }

    if (facts->output_buffer_count == 0 ||
        facts->max_channels_per_buffer == 0) {
        set_result(result, request, facts, "not_ready",
                   "output_stream_config_unproven", false);
        return VLC_SUCCESS;
    }

    double requested_sample_rate = (double)request->sample_rate;
    double sample_rate_delta =
        facts->nominal_sample_rate > requested_sample_rate
            ? facts->nominal_sample_rate - requested_sample_rate
            : requested_sample_rate - facts->nominal_sample_rate;
    if (sample_rate_delta > 0.5) {
        set_result(result, request, facts, "not_ready",
                   "sample_rate_mismatch", false);
        return VLC_SUCCESS;
    }

    set_result(result, request, facts, "ready",
               "coreaudio_capability_ok", true);
    return VLC_SUCCESS;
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

static int get_default_output_device(AudioDeviceID *out_device)
{
    AudioObjectPropertyAddress address = {
        .mSelector = kAudioHardwarePropertyDefaultOutputDevice,
        .mScope = kAudioObjectPropertyScopeGlobal,
        .mElement = kAudioObjectPropertyElementMain,
    };
    UInt32 size = sizeof(*out_device);
    OSStatus status = AudioObjectGetPropertyData(kAudioObjectSystemObject,
                                                 &address, 0, NULL, &size,
                                                 out_device);
    return status == noErr && *out_device != kAudioObjectUnknown
        ? VLC_SUCCESS : VLC_EGENERIC;
}

static int find_device_by_uid(const char *uid, AudioDeviceID *out_device,
                              bool *out_ambiguous)
{
    if (uid == NULL || uid[0] == '\0')
        return VLC_EGENERIC;
    if (out_ambiguous != NULL)
        *out_ambiguous = false;

    if (!strcmp(uid, "system-default"))
        return get_default_output_device(out_device);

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
#endif

int vlc2ss_coreaudio_probe_route(
    const vlc2ss_coreaudio_probe_request_t *request,
    vlc2ss_coreaudio_probe_result_t *result)
{
    if (request == NULL || result == NULL)
        return VLC_EGENERIC;

#ifndef __APPLE__
    vlc2ss_coreaudio_device_facts_t facts = {
        .found = false,
        .uid = request->device_uid,
        .name = request->device_name_snapshot,
    };
    set_result(result, request, &facts, "unavailable",
               "coreaudio_probe_unsupported", false);
    return VLC_SUCCESS;
#else
    AudioDeviceID device = kAudioObjectUnknown;
    bool ambiguous = false;
    if (find_device_by_uid(request->device_uid, &device, &ambiguous)
            != VLC_SUCCESS) {
        vlc2ss_coreaudio_device_facts_t facts = {
            .found = false,
            .uid = request->device_uid,
            .name = request->device_name_snapshot,
        };
        if (ambiguous) {
            set_result(result, request, &facts, "not_ready",
                       "device_uid_ambiguous", false);
            return VLC_SUCCESS;
        }
        return vlc2ss_coreaudio_probe_validate_facts(request, &facts, result);
    }

    char uid[128] = "";
    char name[128] = "";
    if (get_audio_object_string(device, kAudioDevicePropertyDeviceUID,
                                uid, sizeof(uid)) != VLC_SUCCESS)
        copy_text(uid, sizeof(uid), request->device_uid);
    if (get_audio_object_string(device, kAudioObjectPropertyName,
                                name, sizeof(name)) != VLC_SUCCESS)
        copy_text(name, sizeof(name), request->device_name_snapshot);

    unsigned output_channels = 0;
    unsigned output_buffer_count = 0;
    unsigned max_channels_per_buffer = 0;
    get_output_stream_configuration(device, &output_channels,
                                    &output_buffer_count,
                                    &max_channels_per_buffer);

    vlc2ss_coreaudio_device_facts_t facts = {
        .found = true,
        .uid = uid,
        .name = name,
        .output_channels = output_channels,
        .output_buffer_count = output_buffer_count,
        .max_channels_per_buffer = max_channels_per_buffer,
        .nominal_sample_rate = get_nominal_sample_rate(device),
    };
    return vlc2ss_coreaudio_probe_validate_facts(request, &facts, result);
#endif
}

int vlc2ss_coreaudio_probe_production_route(
    const vlc2ss_coreaudio_probe_request_t *request,
    vlc2ss_coreaudio_probe_result_t *result)
{
    return vlc2ss_coreaudio_probe_route(request, result);
}
