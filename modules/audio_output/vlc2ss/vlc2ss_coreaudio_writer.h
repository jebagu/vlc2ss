#ifndef VLC2SS_COREAUDIO_WRITER_H
#define VLC2SS_COREAUDIO_WRITER_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <vlc_common.h>

#ifdef __APPLE__
# include <CoreAudio/CoreAudio.h>
#endif

#include "vlc2ss_backend.h"
#include "vlc2ss_coreaudio_probe.h"

typedef struct {
    bool ready;
    bool dry_run_only;
    bool physical_proof;
    unsigned sample_rate;
    unsigned channel_start;
    unsigned channel_count;
    unsigned max_block_frames;
    unsigned bytes_per_frame;
    unsigned output_buffer_count;
    unsigned max_channels_per_buffer;
    double nominal_sample_rate;
    char device_uid[128];
    char device_name[128];
    char state[32];
    char message[96];
} vlc2ss_coreaudio_writer_plan_t;

typedef struct {
    bool ready;
    bool dry_run_only;
    bool physical_proof;
    bool stream_open;
    unsigned sample_rate;
    unsigned channel_start;
    unsigned channel_count;
    unsigned max_block_frames;
    unsigned max_block_bytes;
    uint32_t format_id;
    uint32_t format_flags;
    uint32_t bytes_per_packet;
    uint32_t frames_per_packet;
    uint32_t bytes_per_frame;
    uint32_t channels_per_frame;
    uint32_t bits_per_channel;
    unsigned output_buffer_count;
    unsigned max_channels_per_buffer;
    double nominal_sample_rate;
    char device_uid[128];
    char device_name[128];
#ifdef __APPLE__
    AudioStreamBasicDescription stream_format;
#endif
    char state[32];
    char message[96];
} vlc2ss_coreaudio_writer_adapter_t;

typedef struct {
    bool ready;
    bool callback_ready;
    bool dry_run_only;
    bool physical_proof;
    bool stream_open;
    bool start_requested;
    unsigned channel_start;
    unsigned channel_count;
    unsigned max_block_frames;
    unsigned bytes_per_frame;
    unsigned max_block_bytes;
    bool handoff_ready;
    unsigned handoff_capacity_frames;
    unsigned handoff_available_frames;
    uint64_t handoff_write_count;
    uint64_t handoff_read_count;
    uint64_t handoff_overrun_frames;
    uint64_t handoff_underrun_frames;
    uint64_t callback_count;
    uint64_t accepted_frames;
    uint64_t rejected_frames;
    unsigned output_buffer_count;
    unsigned max_channels_per_buffer;
    double nominal_sample_rate;
    char device_uid[128];
    char device_name[128];
    float *handoff_buffer;
    size_t handoff_read_frame;
    size_t handoff_write_frame;
#ifdef __APPLE__
    AudioDeviceID device_id;
    AudioDeviceIOProcID io_proc_id;
#endif
    char state[32];
    char message[96];
} vlc2ss_coreaudio_writer_runtime_t;

typedef struct {
    bool accepted;
    bool physical_proof;
    unsigned frames;
    unsigned bytes;
    char state[32];
    char message[96];
} vlc2ss_coreaudio_writer_callback_result_t;

int vlc2ss_coreaudio_writer_plan(
    const vlc2ss_backend_config_t *config,
    const vlc2ss_coreaudio_probe_result_t *probe,
    vlc2ss_coreaudio_writer_plan_t *plan);

int vlc2ss_coreaudio_writer_prepare_adapter(
    const vlc2ss_coreaudio_writer_plan_t *plan,
    vlc2ss_coreaudio_writer_adapter_t *adapter);

int vlc2ss_coreaudio_writer_prepare_runtime(
    const vlc2ss_coreaudio_writer_adapter_t *adapter,
    vlc2ss_coreaudio_writer_runtime_t *runtime);

int vlc2ss_coreaudio_writer_guarded_start(
    vlc2ss_coreaudio_writer_runtime_t *runtime,
    bool physical_start_enabled);

int vlc2ss_coreaudio_writer_prepare_handoff(
    vlc2ss_coreaudio_writer_runtime_t *runtime,
    unsigned capacity_frames);

void vlc2ss_coreaudio_writer_clean_runtime(
    vlc2ss_coreaudio_writer_runtime_t *runtime);

int vlc2ss_coreaudio_writer_write_handoff(
    vlc2ss_coreaudio_writer_runtime_t *runtime,
    const float *samples,
    unsigned frames);

int vlc2ss_coreaudio_writer_read_handoff_interleaved(
    vlc2ss_coreaudio_writer_runtime_t *runtime,
    float *samples,
    unsigned frames,
    vlc2ss_coreaudio_writer_callback_result_t *result);

void vlc2ss_coreaudio_writer_discard_handoff(
    vlc2ss_coreaudio_writer_runtime_t *runtime);

int vlc2ss_coreaudio_writer_dry_run_callback(
    vlc2ss_coreaudio_writer_runtime_t *runtime,
    const float *samples,
    unsigned frames,
    vlc2ss_coreaudio_writer_callback_result_t *result);

int vlc2ss_coreaudio_writer_dry_run_handoff_callback(
    vlc2ss_coreaudio_writer_runtime_t *runtime,
    unsigned requested_frames,
    vlc2ss_coreaudio_writer_callback_result_t *result);

#endif
