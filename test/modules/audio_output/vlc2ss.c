#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#define MODULE_NAME test_modules_audio_output_vlc2ss
#undef VLC_DYNAMIC_PLUGIN

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vlc_aout.h>
#include <vlc_common.h>
#include <vlc_plugin.h>
#include <vlc_threads.h>

const char vlc_module_name[] = MODULE_STRING;

#include "../../../modules/audio_output/vlc2ss/vlc2ss_kernel_hash.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_kernel_package.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_kernel_vlc_layout.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_active_profile.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_bass.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_backend.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_backend_coreaudio.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_channelmap.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_coreaudio_probe.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_level_telemetry.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_meter_source.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_monitor_backend.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_monitor_downmix.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_renderer.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_renderer_loader.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_route_test.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_spsc_ring.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_telemetry_publisher.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_telemetry_reader.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_telemetry_schema.h"
#include "../../../modules/audio_output/vlc2ss/vlc2ss_vlc_layout.h"

static char *join2(const char *a, const char *b)
{
    int len = snprintf(NULL, 0, "%s/%s", a, b);
    assert(len > 0);
    char *out = malloc((size_t)len + 1);
    assert(out != NULL);
    snprintf(out, (size_t)len + 1, "%s/%s", a, b);
    return out;
}

static char *renderer_json_path(const char *root, const char *id)
{
    int len = snprintf(NULL, 0, "%s/%s/%s.renderer.json", root, id, id);
    assert(len > 0);
    char *out = malloc((size_t)len + 1);
    assert(out != NULL);
    snprintf(out, (size_t)len + 1, "%s/%s/%s.renderer.json", root, id, id);
    return out;
}

static bool is_file(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static void mkdir_checked(const char *path)
{
    assert(mkdir(path, 0700) == 0 || errno == EEXIST);
}

static void write_text_checked(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(text, 1, strlen(text), f) == strlen(text));
    assert(fclose(f) == 0);
}

static void write_matrix_checked(const char *path, const float *matrix,
                                 size_t count)
{
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    for (size_t i = 0; i < count; ++i) {
        uint32_t bits;
        memcpy(&bits, &matrix[i], sizeof(bits));
        uint8_t bytes[4] = {
            (uint8_t)(bits & 0xffU),
            (uint8_t)((bits >> 8) & 0xffU),
            (uint8_t)((bits >> 16) & 0xffU),
            (uint8_t)((bits >> 24) & 0xffU),
        };
        assert(fwrite(bytes, 1, sizeof(bytes), f) == sizeof(bytes));
    }
    assert(fclose(f) == 0);
}

static void write_shared_checked(const char *path,
                                 const vlc2ss_telemetry_shared_t *shared)
{
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(shared, 1, sizeof(*shared), f) == sizeof(*shared));
    assert(fclose(f) == 0);
}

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
} test_legacy_telemetry_snapshot_t;

typedef struct {
    uint64_t sequence_start;
    test_legacy_telemetry_snapshot_t snapshot;
    uint64_t sequence_end;
} test_legacy_telemetry_shared_t;

_Static_assert(sizeof(test_legacy_telemetry_snapshot_t) == 2976,
               "test legacy telemetry snapshot size changed");
_Static_assert(sizeof(test_legacy_telemetry_shared_t) == 2992,
               "test legacy telemetry shared size changed");

static void write_legacy_shared_checked(
    const char *path, const test_legacy_telemetry_shared_t *shared)
{
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(shared, 1, sizeof(*shared), f) == sizeof(*shared));
    assert(fclose(f) == 0);
}

static char *path2(const char *a, const char *b)
{
    return join2(a, b);
}

static char *path3(const char *a, const char *b, const char *c)
{
    char *ab = path2(a, b);
    char *out = path2(ab, c);
    free(ab);
    return out;
}

static void file_hash_prefixed(const char *path, vlc2ss_kernel_hash_mode_t mode,
                               char out[80])
{
    char err[256];
    char hash[VLC2SS_KERNEL_SHA256_HEX_SIZE];
    assert(vlc2ss_kernel_sha256_file(path, mode, hash, err, sizeof(err)) == VLC_SUCCESS);
    snprintf(out, 80, "sha256:%s", hash);
}

static char *make_temp_root(void)
{
    char tmpl[] = "/tmp/ss-kernel-test-XXXXXX";
    char *root = mkdtemp(tmpl);
    assert(root != NULL);
    return strdup(root);
}

static char *make_kernel_fixture(void)
{
    char *root = make_temp_root();
    char *pkg = path2(root, "kernel.sskernel");
    char *source_docs = path2(pkg, "source_docs");
    char *canonical = path2(pkg, "canonical");
    char *runtime = path2(pkg, "runtime");
    char *patches = path2(pkg, "patches");
    mkdir_checked(pkg);
    mkdir_checked(source_docs);
    mkdir_checked(canonical);
    mkdir_checked(runtime);
    mkdir_checked(patches);

    char *project_xml = path3(pkg, "source_docs", "spatgris_project.xml");
    char *speaker_xml = path3(pkg, "source_docs", "speaker_setup.xml");
    char *source_osc = path3(pkg, "source_docs", "source_positions.osc.txt");
    char *source_json = path3(pkg, "canonical", "source_positions.json");
    char *speaker_json = path3(pkg, "canonical", "speaker_setup.normalized.json");
    char *slots_json = path3(pkg, "canonical", "project_slots.normalized.json");
    char *matrix_f32 = path3(pkg, "runtime", "matrix.f32");
    char *matrix_json = path3(pkg, "runtime", "matrix.json");
    char *patch_json = path3(pkg, "patches", "output_patch_map.json");
    char *manifest = path2(pkg, "manifest.yaml");

    write_text_checked(project_xml,
        "<SPAT_GRIS_PROJECT_DATA><CONFIG spat_mode=\"Cube\"/></SPAT_GRIS_PROJECT_DATA>\n");
    write_text_checked(speaker_xml,
        "<SPEAKER_SETUP><SPEAKER id=\"S1\" x=\"0\" y=\"1\" z=\"0\"/></SPEAKER_SETUP>\n");
    write_text_checked(source_osc,
        "/spat/serv car 0 -0.5 1.0 0.0\n/spat/serv car 1 0.5 1.0 0.0\n");
    write_text_checked(source_json,
        "{\"schema\":\"vlc2ss-source-positions-v1\",\"vlc_input_layout_name\":\"Stereo\",\"vlc_input_roles\":[\"L\",\"R\"],\"sources\":[{\"source_id\":0,\"vlc_role\":\"L\",\"vlc_input_index\":0},{\"source_id\":1,\"vlc_role\":\"R\",\"vlc_input_index\":1}]}\n");
    write_text_checked(speaker_json,
        "{\"schema\":\"vlc2ss-speaker-setup-v1\",\"speakers\":[{\"speaker_id\":\"S1\",\"kernel_output_index\":0},{\"speaker_id\":\"S2\",\"kernel_output_index\":1},{\"speaker_id\":\"S3\",\"kernel_output_index\":2}]}\n");
    write_text_checked(slots_json,
        "{\"schema\":\"vlc2ss-project-slots-v1\",\"slots\":[0,1]}\n");
    float matrix[] = {
        1.0f, 0.5f, 0.0f,
        0.0f, 0.25f, 1.0f,
    };
    write_matrix_checked(matrix_f32, matrix, ARRAY_SIZE(matrix));
    write_text_checked(matrix_json,
        "{\"schema\":\"vlc2ss-static-matrix-v1\",\"file\":\"matrix.f32\",\"input_count\":2,\"output_count\":3,\"input_roles\":[\"L\",\"R\"]}\n");
    write_text_checked(patch_json,
        "{\"schema\":\"vlc2ss-output-patch-map-v1\",\"output_count\":3,\"outputs\":[{\"kernel_output_index\":0,\"speaker_id\":\"S1\"},{\"kernel_output_index\":1,\"speaker_id\":\"S2\"},{\"kernel_output_index\":2,\"speaker_id\":\"S3\"}]}\n");

    char project_hash[80], speaker_xml_hash[80], osc_hash[80], source_hash[80];
    char speaker_hash[80], slots_hash[80], matrix_hash[80], patch_hash[80];
    file_hash_prefixed(project_xml, VLC2SS_KERNEL_HASH_RAW, project_hash);
    file_hash_prefixed(speaker_xml, VLC2SS_KERNEL_HASH_RAW, speaker_xml_hash);
    file_hash_prefixed(source_osc, VLC2SS_KERNEL_HASH_TEXT_LF, osc_hash);
    file_hash_prefixed(source_json, VLC2SS_KERNEL_HASH_RAW, source_hash);
    file_hash_prefixed(speaker_json, VLC2SS_KERNEL_HASH_RAW, speaker_hash);
    file_hash_prefixed(slots_json, VLC2SS_KERNEL_HASH_RAW, slots_hash);
    file_hash_prefixed(matrix_f32, VLC2SS_KERNEL_HASH_RAW, matrix_hash);
    file_hash_prefixed(patch_json, VLC2SS_KERNEL_HASH_RAW, patch_hash);

    char manifest_text[4096];
    snprintf(manifest_text, sizeof(manifest_text),
        "schema: vlc2ss-kernel-manifest-v1\n"
        "algorithm:\n"
        "  name: spatgris-mbap\n"
        "  version: \"1.0\"\n"
        "kernel:\n"
        "  id: spatgris-mbap-v1.0:Stereo:sha256-test\n"
        "  deterministic_inputs_hash: sha256:test\n"
        "vlc:\n"
        "  input_layout_name: Stereo\n"
        "  input_roles:\n"
        "    - L\n"
        "    - R\n"
        "source_docs:\n"
        "  project_xml: source_docs/spatgris_project.xml\n"
        "  project_xml_hash: %s\n"
        "  speaker_setup_xml: source_docs/speaker_setup.xml\n"
        "  speaker_setup_xml_hash: %s\n"
        "  source_positions_osc: source_docs/source_positions.osc.txt\n"
        "  source_positions_osc_hash: %s\n"
        "canonical:\n"
        "  source_positions: canonical/source_positions.json\n"
        "  source_position_hash: %s\n"
        "  speaker_setup: canonical/speaker_setup.normalized.json\n"
        "  speaker_setup_hash: %s\n"
        "  project_slots: canonical/project_slots.normalized.json\n"
        "  project_slots_hash: %s\n"
        "runtime:\n"
        "  mode: static-matrix\n"
        "  sample_format: float32\n"
        "  matrix_file: runtime/matrix.f32\n"
        "  matrix_hash: %s\n"
        "  matrix_layout: row-major-input-source-by-speaker-output\n"
        "  input_count: 2\n"
        "  output_count: 3\n"
        "patching:\n"
        "  output_patch_map: patches/output_patch_map.json\n"
        "  output_patch_map_hash: %s\n",
        project_hash, speaker_xml_hash, osc_hash, source_hash, speaker_hash,
        slots_hash, matrix_hash, patch_hash);
    write_text_checked(manifest, manifest_text);

    free(root);
    free(source_docs);
    free(canonical);
    free(runtime);
    free(patches);
    free(project_xml);
    free(speaker_xml);
    free(source_osc);
    free(source_json);
    free(speaker_json);
    free(slots_json);
    free(matrix_f32);
    free(matrix_json);
    free(patch_json);
    free(manifest);
    return pkg;
}

static void assert_no_nan_or_inf(const float *buf, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        assert(isfinite(buf[i]));
}

static bool has_activity(const float *buf, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        if (fabsf(buf[i]) > 0.000001f)
            return true;
    return false;
}

static bool dome_has_activity(const float *output, unsigned frames)
{
    for (unsigned frame = 0; frame < frames; ++frame)
        if (has_activity(output + (size_t)frame * 31, 30))
            return true;
    return false;
}

static bool sub_has_activity(const float *output, unsigned frames)
{
    for (unsigned frame = 0; frame < frames; ++frame)
        if (fabsf(output[(size_t)frame * 31 + 30]) > 0.000001f)
            return true;
    return false;
}

static void assert_float_close(float got, float expected)
{
    assert(fabsf(got - expected) < 0.00001f);
}

static void assert_level_stats_equal(const vlc2ss_telemetry_level_t *got,
                                     const vlc2ss_telemetry_level_t *expected)
{
    assert(got->sample_count == expected->sample_count);
    assert(got->finite_count == expected->finite_count);
    assert(got->clip_count == expected->clip_count);
    assert(got->nonfinite_count == expected->nonfinite_count);
    assert_float_close(got->sample_peak_linear, expected->sample_peak_linear);
    assert_float_close(got->rms_linear, expected->rms_linear);
}

static int render_reference_from_spec(const vlc2ss_renderer_spec_t *spec,
                                      unsigned sample_rate,
                                      const float *input,
                                      unsigned frames,
                                      float *output_30_1)
{
    memset(output_30_1, 0,
           (size_t)frames * VLC2SS_OUTPUT_CHANNELS * sizeof(float));

    vlc2ss_bass_lowpass_t *bass_filters = NULL;
    if (spec->full_range_bass_count != 0) {
        bass_filters = calloc(spec->full_range_bass_count,
                              sizeof(*bass_filters));
        if (bass_filters == NULL)
            return VLC_ENOMEM;
        for (size_t i = 0; i < spec->full_range_bass_count; ++i) {
            int ret = vlc2ss_bass_lowpass_Init(&bass_filters[i],
                                               spec->lowpass_hz,
                                               spec->slope_db_per_oct,
                                               sample_rate);
            if (ret != VLC_SUCCESS) {
                free(bass_filters);
                return ret;
            }
        }
    }

    for (unsigned frame = 0; frame < frames; ++frame) {
        const float *in = input + (size_t)frame * spec->channel_count;
        float *out = output_30_1 + (size_t)frame * VLC2SS_OUTPUT_CHANNELS;

        for (unsigned ch = 0; ch < spec->channel_count; ++ch) {
            const vlc2ss_kernel_column_t *col = &spec->columns[ch];
            if (col->lfe)
                continue;
            for (size_t g = 0; g < col->gain_count; ++g)
                out[col->gains[g].output_index] +=
                    in[ch] * col->gains[g].gain;
        }

        for (size_t i = 0; i < spec->full_range_bass_count; ++i) {
            const vlc2ss_bass_input_t *bass = &spec->full_range_bass[i];
            const float x = in[bass->channel_index] * bass->gain;
            out[VLC2SS_SUB_OUTPUT_INDEX] +=
                vlc2ss_bass_lowpass_Process(&bass_filters[i], x);
        }

        for (size_t i = 0; i < spec->lfe_bass_count; ++i) {
            const vlc2ss_bass_input_t *bass = &spec->lfe_bass[i];
            out[VLC2SS_SUB_OUTPUT_INDEX] +=
                in[bass->channel_index] * bass->gain;
        }
    }

    free(bass_filters);
    return VLC_SUCCESS;
}

static void assert_float_buffers_exact(const float *got, const float *expected,
                                       size_t count)
{
    for (size_t i = 0; i < count; ++i)
        assert(memcmp(&got[i], &expected[i], sizeof(float)) == 0);
}

static void test_spsc_ring(void)
{
    vlc2ss_spsc_ring_t ring;
    assert(vlc2ss_spsc_ring_Init(&ring, 2, sizeof(int)) == VLC_SUCCESS);
    int a = 1, b = 2, c = 3, out = 0;
    assert(vlc2ss_spsc_ring_Push(&ring, &a));
    assert(vlc2ss_spsc_ring_Push(&ring, &b));
    assert(!vlc2ss_spsc_ring_Push(&ring, &c));
    assert(vlc2ss_spsc_ring_Count(&ring) == 2);
    assert(vlc2ss_spsc_ring_Pop(&ring, &out) && out == 1);
    assert(vlc2ss_spsc_ring_Push(&ring, &c));
    assert(vlc2ss_spsc_ring_Pop(&ring, &out) && out == 2);
    assert(vlc2ss_spsc_ring_Pop(&ring, &out) && out == 3);
    assert(!vlc2ss_spsc_ring_Pop(&ring, &out));
    vlc2ss_spsc_ring_Clean(&ring);
}

static void test_level_stats(void)
{
    assert(VLC2SS_LEVEL_STATS_HZ == 30);

    const float input[] = {
        0.0f, 1.0f,
        -2.0f, NAN,
        INFINITY, -0.5f,
    };
    const float output[] = {
        0.25f, 0.25f, 0.25f,
        -0.25f, -0.25f, -0.25f,
        0.125f, -0.125f, 0.0f,
    };
    const float monitor[] = {
        0.5f, -0.5f,
        0.25f, -0.25f,
        1.0f, -1.0f,
    };
    vlc2ss_level_stats_record_t record;
    vlc2ss_level_stats_compute(&record, input, 2, output, 3, 3);
    assert(record.frames == 3);
    assert(record.input_channels == 2);
    assert(record.output_channels == 3);
    assert(record.input[0].sample_count == 3);
    assert(record.input[0].finite_count == 2);
    assert(record.input[0].nonfinite_count == 1);
    assert(record.input[0].clip_count == 1);
    assert(fabsf(record.input[0].sample_peak_linear - 2.0f) < 0.000001f);
    assert(record.input[1].nonfinite_count == 1);
    assert(record.output[0].finite_count == 3);
    assert(fabsf(record.output[0].sample_peak_linear - 0.25f) < 0.000001f);

    vlc2ss_level_stats_record_t with_monitor;
    vlc2ss_level_stats_compute_with_monitor(
        &with_monitor, input, 2, output, 3, monitor, 2, 3);
    assert(!with_monitor.rms_deferred);
    assert(with_monitor.monitor_channels == 2);
    assert(with_monitor.monitor[0].sample_count == 3);
    assert(with_monitor.monitor[1].sample_count == 3);
    assert(fabsf(with_monitor.monitor[0].sample_peak_linear - 1.0f) < 0.000001f);
    assert(fabsf(with_monitor.monitor[1].sample_peak_linear - 1.0f) < 0.000001f);

    vlc2ss_level_stats_record_t deferred;
    vlc2ss_level_stats_compute_deferred_with_monitor(
        &deferred, input, 2, output, 3, monitor, 2, 3);
    assert(deferred.rms_deferred);
    assert(deferred.output[0].rms_linear == 0.0f);
    assert(deferred.monitor[0].rms_linear == 0.0f);
    for (uint32_t ch = 0; ch < deferred.input_channels; ++ch) {
        vlc2ss_telemetry_level_t finalized = deferred.input[ch];
        vlc2ss_level_stats_finalize(&finalized, deferred.input_sum_squares[ch]);
        assert_float_close(finalized.rms_linear, with_monitor.input[ch].rms_linear);
    }
    for (uint32_t ch = 0; ch < deferred.output_channels; ++ch) {
        vlc2ss_telemetry_level_t finalized = deferred.output[ch];
        vlc2ss_level_stats_finalize(&finalized, deferred.output_sum_squares[ch]);
        assert_float_close(finalized.rms_linear, with_monitor.output[ch].rms_linear);
    }
    for (uint32_t ch = 0; ch < deferred.monitor_channels; ++ch) {
        vlc2ss_telemetry_level_t finalized = deferred.monitor[ch];
        vlc2ss_level_stats_finalize(&finalized, deferred.monitor_sum_squares[ch]);
        assert_float_close(finalized.rms_linear, with_monitor.monitor[ch].rms_linear);
    }

    float repeated_output[3 * VLC2SS_OUTPUT_CHANNELS];
    const float repeated_values[] = { 0.5f, -1.25f, NAN };
    for (uint32_t frame = 0; frame < 3; ++frame) {
        for (uint32_t ch = 0; ch < VLC2SS_OUTPUT_CHANNELS; ++ch)
            repeated_output[(size_t)frame * VLC2SS_OUTPUT_CHANNELS + ch] =
                repeated_values[frame];
    }

    vlc2ss_level_stats_record_t repeated_generic;
    vlc2ss_level_stats_record_t repeated_fast;
    vlc2ss_level_stats_compute_deferred_with_monitor(
        &repeated_generic, input, 2, repeated_output, VLC2SS_OUTPUT_CHANNELS,
        monitor, 2, 3);
    vlc2ss_level_stats_compute_deferred_repeated_output_with_monitor(
        &repeated_fast, input, 2, repeated_output, VLC2SS_OUTPUT_CHANNELS,
        monitor, 2, 3);
    assert(repeated_fast.rms_deferred);
    assert(repeated_fast.output_channels == VLC2SS_OUTPUT_CHANNELS);
    for (uint32_t ch = 0; ch < repeated_fast.input_channels; ++ch) {
        assert_level_stats_equal(&repeated_fast.input[ch],
                                 &repeated_generic.input[ch]);
        assert(fabs(repeated_fast.input_sum_squares[ch] -
                    repeated_generic.input_sum_squares[ch]) < 0.0000001);
    }
    for (uint32_t ch = 0; ch < repeated_fast.output_channels; ++ch) {
        assert_level_stats_equal(&repeated_fast.output[ch],
                                 &repeated_generic.output[ch]);
        assert(fabs(repeated_fast.output_sum_squares[ch] -
                    repeated_generic.output_sum_squares[ch]) < 0.0000001);
    }
    for (uint32_t ch = 0; ch < repeated_fast.monitor_channels; ++ch) {
        assert_level_stats_equal(&repeated_fast.monitor[ch],
                                 &repeated_generic.monitor[ch]);
        assert(fabs(repeated_fast.monitor_sum_squares[ch] -
                    repeated_generic.monitor_sum_squares[ch]) < 0.0000001);
    }

    vlc2ss_telemetry_level_t merged = { 0 };
    vlc2ss_level_stats_merge(&merged, &record.output[0]);
    vlc2ss_level_stats_merge(&merged, &record.output[1]);
    assert(merged.sample_count == 6);
    assert(merged.finite_count == 6);
    assert(fabsf(merged.sample_peak_linear - 0.25f) < 0.000001f);

    vlc2ss_telemetry_level_t merged_deferred = { 0 };
    vlc2ss_level_stats_merge_sum_squares(
        &merged_deferred, &deferred.output[0],
        deferred.output_sum_squares[0]);
    vlc2ss_level_stats_merge_sum_squares(
        &merged_deferred, &deferred.output[1],
        deferred.output_sum_squares[1]);
    assert(merged_deferred.sample_count == merged.sample_count);
    assert(merged_deferred.finite_count == merged.finite_count);
    assert_float_close(merged_deferred.rms_linear, merged.rms_linear);
}

static vlc2ss_meter_source_config_t test_meter_source_config(void)
{
    vlc2ss_meter_source_config_t config = {
        .sample_rate = 48000,
        .input_channels = 2,
        .output_channels = VLC2SS_OUTPUT_CHANNELS,
        .monitor_channels = VLC2SS_MONITOR_CHANNELS,
        .rms_time_constant_seconds = 0.010,
        .vu_time_constant_seconds = 0.300,
    };
    return config;
}

static void test_meter_source(void)
{
    vlc2ss_meter_source_t source;
    vlc2ss_meter_source_config_t config = test_meter_source_config();
    assert(vlc2ss_meter_source_prepare(&source, &config) == VLC_SUCCESS);
    assert(vlc2ss_meter_source_is_lock_free(&source));

    vlc2ss_meter_source_config_t invalid = config;
    invalid.input_channels = VLC2SS_MAX_INPUT_CHANNELS + 1;
    assert(vlc2ss_meter_source_prepare(&source, &invalid) != VLC_SUCCESS);

    assert(vlc2ss_meter_source_prepare(&source, &config) == VLC_SUCCESS);
    uint64_t prepared_generation = vlc2ss_meter_source_generation(&source);
    assert(prepared_generation > 0);
    const float input[] = {
        0.1f, -0.2f,
        0.9f, 1.0f,
        NAN, -0.4f,
        0.3f, INFINITY,
    };
    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_INPUT,
                                    input, 0, 2, 4);
    assert(vlc2ss_meter_source_generation(&source) > prepared_generation);
    vlc2ss_telemetry_level_t pulled = { 0 };
    assert(vlc2ss_meter_source_pull_level(
        &source, VLC2SS_METER_ROLE_INPUT, 0, &pulled));
    assert_float_close(pulled.sample_peak_linear, 0.9f);
    assert(pulled.sample_count == 4);
    assert(pulled.finite_count == 3);
    assert(pulled.nonfinite_count == 1);
    assert(pulled.clip_count == 0);
    assert_float_close(vlc2ss_meter_source_pull_peak(
                           &source, VLC2SS_METER_ROLE_INPUT, 0),
                       0.0f);
    assert_float_close(vlc2ss_meter_source_pull_peak(
                           &source, VLC2SS_METER_ROLE_INPUT, 1),
                       1.0f);
    assert_float_close(vlc2ss_meter_source_pull_peak(
                           &source, VLC2SS_METER_ROLE_INPUT, 0),
                       0.0f);
    assert(vlc2ss_meter_source_pull_clip_flag(
        &source, VLC2SS_METER_ROLE_INPUT, 1));
    assert(!vlc2ss_meter_source_pull_clip_flag(
        &source, VLC2SS_METER_ROLE_INPUT, 1));
    assert(vlc2ss_meter_source_get_rms(
               &source, VLC2SS_METER_ROLE_INPUT, 0) > 0.0f);
    assert(vlc2ss_meter_source_get_rms(
               &source, VLC2SS_METER_ROLE_INPUT, 1) > 0.0f);

    const float quiet[] = {
        0.2f, 0.0f,
        0.4f, 0.0f,
    };
    const float transient[] = {
        0.1f, 0.0f,
        1.25f, 0.0f,
    };
    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_INPUT,
                                    quiet, 0, 2, 2);
    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_INPUT,
                                    transient, 0, 2, 2);
    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_INPUT,
                                    quiet, 0, 2, 2);
    assert_float_close(vlc2ss_meter_source_pull_peak(
                           &source, VLC2SS_METER_ROLE_INPUT, 0),
                       1.25f);
    assert(vlc2ss_meter_source_pull_clip_flag(
        &source, VLC2SS_METER_ROLE_INPUT, 0));

    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_INPUT,
                                    quiet, 0, 2, 0);
    uint64_t before_zero_frame_generation =
        vlc2ss_meter_source_generation(&source);
    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_INPUT,
                                    quiet, 0, 2, 0);
    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_INPUT,
                                    NULL, 0, 2, 2);
    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_INPUT,
                                    quiet, 0, 0, 2);
    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_INPUT,
                                    quiet, 4, 2, 2);
    assert(vlc2ss_meter_source_generation(&source) ==
           before_zero_frame_generation);
    assert_float_close(vlc2ss_meter_source_pull_peak(
                           &source, VLC2SS_METER_ROLE_INPUT, 0),
                       0.0f);

    const float clipped_stride[] = {
        0.30f, 0.70f,
        0.40f, 0.80f,
    };
    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_INPUT,
                                    clipped_stride, 1, 2, 2);
    assert_float_close(vlc2ss_meter_source_pull_peak(
                           &source, VLC2SS_METER_ROLE_INPUT, 1),
                       0.40f);

    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_OUTPUT,
                                    transient, 0, 2, 2);
    assert_float_close(vlc2ss_meter_source_pull_peak(
                           &source, VLC2SS_METER_ROLE_OUTPUT, 0),
                       1.25f);
    assert_float_close(vlc2ss_meter_source_pull_peak(
                           &source, VLC2SS_METER_ROLE_OUTPUT, 1),
                       0.0f);

    vlc2ss_meter_source_reset(&source);
    assert_float_close(vlc2ss_meter_source_pull_peak(
                           &source, VLC2SS_METER_ROLE_INPUT, 0),
                       0.0f);
    assert_float_close(vlc2ss_meter_source_get_rms(
                           &source, VLC2SS_METER_ROLE_INPUT, 0),
                       0.0f);
    assert(!vlc2ss_meter_source_pull_clip_flag(
        &source, VLC2SS_METER_ROLE_INPUT, 0));
}

static void test_meter_source_rms_block_size_stability(void)
{
    vlc2ss_meter_source_config_t config = test_meter_source_config();
    vlc2ss_meter_source_t block_source;
    vlc2ss_meter_source_t sample_source;
    assert(vlc2ss_meter_source_prepare(&block_source, &config) == VLC_SUCCESS);
    assert(vlc2ss_meter_source_prepare(&sample_source, &config) == VLC_SUCCESS);

    const float samples[] = {
        0.1f, -0.1f,
        0.2f, -0.2f,
        0.3f, -0.3f,
        0.4f, -0.4f,
    };
    vlc2ss_meter_source_push_buffer(&block_source, VLC2SS_METER_ROLE_INPUT,
                                    samples, 0, 2, 4);
    for (uint32_t frame = 0; frame < 4; ++frame) {
        vlc2ss_meter_source_push_buffer(&sample_source,
                                        VLC2SS_METER_ROLE_INPUT,
                                        samples + (size_t)frame * 2,
                                        0, 2, 1);
    }

    assert_float_close(vlc2ss_meter_source_get_rms(
                           &block_source, VLC2SS_METER_ROLE_INPUT, 0),
                       vlc2ss_meter_source_get_rms(
                           &sample_source, VLC2SS_METER_ROLE_INPUT, 0));
    assert_float_close(vlc2ss_meter_source_get_rms(
                           &block_source, VLC2SS_METER_ROLE_INPUT, 1),
                       vlc2ss_meter_source_get_rms(
                           &sample_source, VLC2SS_METER_ROLE_INPUT, 1));
    assert_float_close(vlc2ss_meter_source_pull_peak(
                           &block_source, VLC2SS_METER_ROLE_INPUT, 0),
                       vlc2ss_meter_source_pull_peak(
                           &sample_source, VLC2SS_METER_ROLE_INPUT, 0));
    assert_float_close(vlc2ss_meter_source_pull_peak(
                           &block_source, VLC2SS_METER_ROLE_INPUT, 1),
                           vlc2ss_meter_source_pull_peak(
                               &sample_source, VLC2SS_METER_ROLE_INPUT, 1));
}

static void test_meter_source_max_block_bounds(void)
{
    vlc2ss_meter_source_t source;
    vlc2ss_meter_source_config_t config = {
        .sample_rate = 48000,
        .input_channels = VLC2SS_MAX_INPUT_CHANNELS,
        .output_channels = VLC2SS_OUTPUT_CHANNELS,
        .monitor_channels = VLC2SS_MONITOR_CHANNELS,
        .rms_time_constant_seconds = 0.300,
        .vu_time_constant_seconds = 0.300,
    };
    assert(vlc2ss_meter_source_prepare(&source, &config) == VLC_SUCCESS);
    uint64_t initial_generation = vlc2ss_meter_source_generation(&source);

    float input[VLC2SS_MAX_INPUT_CHANNELS * VLC2SS_DEFAULT_MAX_BLOCK_FRAMES];
    float output[VLC2SS_OUTPUT_CHANNELS * VLC2SS_DEFAULT_MAX_BLOCK_FRAMES];
    float monitor[VLC2SS_MONITOR_CHANNELS * VLC2SS_DEFAULT_MAX_BLOCK_FRAMES];

    for (uint32_t frame = 0; frame < VLC2SS_DEFAULT_MAX_BLOCK_FRAMES; ++frame) {
        for (uint32_t ch = 0; ch < VLC2SS_MAX_INPUT_CHANNELS; ++ch)
            input[(size_t)frame * VLC2SS_MAX_INPUT_CHANNELS + ch] =
                ch == 31 ? 0.75f : 0.05f;
        for (uint32_t ch = 0; ch < VLC2SS_OUTPUT_CHANNELS; ++ch)
            output[(size_t)frame * VLC2SS_OUTPUT_CHANNELS + ch] =
                ch == 30 ? 1.0f : 0.04f;
        monitor[(size_t)frame * VLC2SS_MONITOR_CHANNELS] = 0.25f;
        monitor[(size_t)frame * VLC2SS_MONITOR_CHANNELS + 1] = -0.50f;
    }

    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_INPUT,
                                    input, 0, VLC2SS_MAX_INPUT_CHANNELS,
                                    VLC2SS_DEFAULT_MAX_BLOCK_FRAMES);
    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_OUTPUT,
                                    output, 0, VLC2SS_OUTPUT_CHANNELS,
                                    VLC2SS_DEFAULT_MAX_BLOCK_FRAMES);
    vlc2ss_meter_source_push_buffer(&source, VLC2SS_METER_ROLE_MONITOR,
                                    monitor, 0, VLC2SS_MONITOR_CHANNELS,
                                    VLC2SS_DEFAULT_MAX_BLOCK_FRAMES);

    assert(vlc2ss_meter_source_generation(&source) == initial_generation + 3);
    vlc2ss_telemetry_level_t level = { 0 };
    assert(vlc2ss_meter_source_pull_level(
        &source, VLC2SS_METER_ROLE_INPUT, 31, &level));
    assert(level.sample_count == VLC2SS_DEFAULT_MAX_BLOCK_FRAMES);
    assert(level.finite_count == VLC2SS_DEFAULT_MAX_BLOCK_FRAMES);
    assert(level.nonfinite_count == 0);
    assert_float_close(level.sample_peak_linear, 0.75f);
    assert(vlc2ss_meter_source_pull_level(
        &source, VLC2SS_METER_ROLE_OUTPUT, 30, &level));
    assert(level.sample_count == VLC2SS_DEFAULT_MAX_BLOCK_FRAMES);
    assert(level.clip_count == VLC2SS_DEFAULT_MAX_BLOCK_FRAMES);
    assert_float_close(level.sample_peak_linear, 1.0f);
    assert(vlc2ss_meter_source_pull_level(
        &source, VLC2SS_METER_ROLE_MONITOR, 1, &level));
    assert(level.sample_count == VLC2SS_DEFAULT_MAX_BLOCK_FRAMES);
    assert_float_close(level.sample_peak_linear, 0.50f);
}

static void test_monitor_downmix_and_stats(void)
{
    const float mono[] = { 0.25f, -0.5f };
    float monitor[4] = { 0 };
    vlc2ss_monitor_downmix_stereo_f32(monitor, mono, 1,
                                      AOUT_CHAN_CENTER, 2);
    assert_float_close(monitor[0], 0.25f);
    assert_float_close(monitor[1], 0.25f);
    assert_float_close(monitor[2], -0.5f);
    assert_float_close(monitor[3], -0.5f);

    const float stereo[] = {
        0.1f, -0.2f,
        0.3f, -0.4f,
    };
    vlc2ss_monitor_downmix_stereo_f32(monitor, stereo, 2,
                                      AOUT_CHANS_2_0, 2);
    assert_float_close(monitor[0], 0.1f);
    assert_float_close(monitor[1], -0.2f);
    assert_float_close(monitor[2], 0.3f);
    assert_float_close(monitor[3], -0.4f);

    const float minus_3db = 0.7071067811865476f;
    const float five_one[] = {
        1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 99.0f,
    };
    vlc2ss_monitor_downmix_stereo_f32(monitor, five_one, 6,
                                      AOUT_CHANS_5_1, 1);
    assert_float_close(monitor[0],
                       1.0f + minus_3db * 5.0f + minus_3db * 3.0f);
    assert_float_close(monitor[1],
                       2.0f + minus_3db * 5.0f + minus_3db * 4.0f);

    const float seven_one[] = {
        1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 99.0f,
    };
    vlc2ss_monitor_downmix_stereo_f32(monitor, seven_one, 8,
                                      AOUT_CHANS_7_1, 1);
    assert_float_close(monitor[0],
                       1.0f + minus_3db * 7.0f +
                       minus_3db * (3.0f + 5.0f));
    assert_float_close(monitor[1],
                       2.0f + minus_3db * 7.0f +
                       minus_3db * (4.0f + 6.0f));

    vlc2ss_monitor_downmix_stereo_f32(monitor, stereo, 2,
                                      AOUT_CHANS_2_0, 2);

    float output[2 * VLC2SS_OUTPUT_CHANNELS] = { 0 };
    vlc2ss_level_stats_record_t record;
    vlc2ss_level_stats_compute_with_monitor(&record, stereo, 2, output,
                                            VLC2SS_OUTPUT_CHANNELS, monitor,
                                            VLC2SS_MONITOR_CHANNELS, 2);
    assert(record.monitor_channels == VLC2SS_MONITOR_CHANNELS);
    assert(record.monitor[0].sample_count == 2);
    assert(record.monitor[1].sample_count == 2);
    assert(fabsf(record.monitor[0].sample_peak_linear - 0.3f) < 0.000001f);
    assert(fabsf(record.monitor[1].sample_peak_linear - 0.4f) < 0.000001f);
}

static void test_schema_basics(void)
{
    vlc2ss_telemetry_snapshot_t snapshot = {
        .magic = VLC2SS_TELEMETRY_MAGIC,
        .schema_version = VLC2SS_TELEMETRY_SCHEMA_VERSION,
        .struct_size = sizeof(vlc2ss_telemetry_snapshot_t),
    };
    assert(snapshot.magic == VLC2SS_TELEMETRY_MAGIC);
    assert(snapshot.struct_size == sizeof(vlc2ss_telemetry_snapshot_t));
    assert(sizeof(vlc2ss_telemetry_level_t) == 40);
    assert(sizeof(vlc2ss_telemetry_snapshot_t) == 4640);
    assert(sizeof(vlc2ss_telemetry_shared_t) == 4656);
    assert(sizeof(snapshot.provider_id) == VLC2SS_TELEMETRY_PROVIDER_ID_MAX);
    assert(sizeof(snapshot.renderer_id) == VLC2SS_TELEMETRY_RENDERER_ID_MAX);
    assert(sizeof(snapshot.backend_selected_device_uid) ==
           VLC2SS_TELEMETRY_DEVICE_UID_MAX);
    assert(sizeof(snapshot.monitor_backend_selected_device_uid) ==
           VLC2SS_TELEMETRY_DEVICE_UID_MAX);
    assert(sizeof(snapshot.monitor_backend_state) ==
           VLC2SS_TELEMETRY_ROUTE_STATE_MAX);
    assert(sizeof(snapshot.monitor_backend_message) ==
           VLC2SS_TELEMETRY_ERROR_MESSAGE_MAX);
    assert(sizeof(snapshot.output_levels) / sizeof(snapshot.output_levels[0]) ==
           VLC2SS_OUTPUT_CHANNELS);
    assert(!strcmp(vlc2ss_telemetry_status_string(VLC2SS_TELEMETRY_STATUS_ACTIVE),
                   "active"));
}

static vlc2ss_telemetry_shared_t make_test_shared(void)
{
    vlc2ss_telemetry_shared_t shared = {
        .sequence_start = 2,
        .sequence_end = 2,
    };
    shared.snapshot.magic = VLC2SS_TELEMETRY_MAGIC;
    shared.snapshot.schema_version = VLC2SS_TELEMETRY_SCHEMA_VERSION;
    shared.snapshot.struct_size = sizeof(vlc2ss_telemetry_snapshot_t);
    shared.snapshot.status = VLC2SS_TELEMETRY_STATUS_ACTIVE;
    shared.snapshot.writer_pid = (uint32_t)getpid();
    shared.snapshot.heartbeat_unix_ms = vlc2ss_telemetry_now_unix_ms();
    shared.snapshot.sample_rate = 48000;
    shared.snapshot.input_channel_count = 2;
    shared.snapshot.output_channel_count = VLC2SS_OUTPUT_CHANNELS;
    snprintf(shared.snapshot.provider_id, sizeof(shared.snapshot.provider_id),
             "test-provider");
    snprintf(shared.snapshot.renderer_id, sizeof(shared.snapshot.renderer_id),
             "equal_mono_31");
    snprintf(shared.snapshot.backend_name, sizeof(shared.snapshot.backend_name),
             "file");
    return shared;
}

static void set_shared_provider(vlc2ss_telemetry_shared_t *shared,
                                const char *provider)
{
    snprintf(shared->snapshot.provider_id, sizeof(shared->snapshot.provider_id),
             "%s", provider);
}

static void write_provider_registry_checked(const char *providers,
                                            const char *provider,
                                            const char *map_path,
                                            long pid)
{
    int len = snprintf(NULL, 0, "%s/%s.provider", providers, provider);
    assert(len > 0);
    char *registry_path = malloc((size_t)len + 1);
    assert(registry_path != NULL);
    snprintf(registry_path, (size_t)len + 1, "%s/%s.provider",
             providers, provider);

    char registry[4096];
    snprintf(registry, sizeof(registry),
             "provider_id=%s\nshm_name=file:%s\npid=%ld\n",
             provider, map_path, pid);
    write_text_checked(registry_path, registry);
    free(registry_path);
}

static char *provider_registry_path(const char *providers,
                                    const char *provider)
{
    int len = snprintf(NULL, 0, "%s/%s.provider", providers, provider);
    assert(len > 0);
    char *path = malloc((size_t)len + 1);
    assert(path != NULL);
    snprintf(path, (size_t)len + 1, "%s/%s.provider", providers, provider);
    return path;
}

static test_legacy_telemetry_shared_t make_legacy_test_shared(void)
{
    test_legacy_telemetry_shared_t shared = {
        .sequence_start = 2,
        .sequence_end = 2,
    };
    shared.snapshot.magic = VLC2SS_TELEMETRY_MAGIC;
    shared.snapshot.schema_version = VLC2SS_TELEMETRY_SCHEMA_VERSION - 1;
    shared.snapshot.struct_size = sizeof(test_legacy_telemetry_snapshot_t);
    shared.snapshot.status = VLC2SS_TELEMETRY_STATUS_ACTIVE;
    shared.snapshot.writer_pid = (uint32_t)getpid();
    shared.snapshot.heartbeat_unix_ms = vlc2ss_telemetry_now_unix_ms();
    shared.snapshot.stream_generation = 7;
    shared.snapshot.rendered_frames = 4096;
    shared.snapshot.timing_report_count = 3;
    shared.snapshot.sample_rate = 48000;
    shared.snapshot.input_channel_count = 6;
    shared.snapshot.output_channel_count = VLC2SS_OUTPUT_CHANNELS;
    snprintf(shared.snapshot.provider_id, sizeof(shared.snapshot.provider_id),
             "test-provider");
    snprintf(shared.snapshot.renderer_id, sizeof(shared.snapshot.renderer_id),
             "5_1");
    snprintf(shared.snapshot.backend_name, sizeof(shared.snapshot.backend_name),
             "null");
    snprintf(shared.snapshot.input_layout_name,
             sizeof(shared.snapshot.input_layout_name), "3F2M/LFE");
    shared.snapshot.input_levels[0].sample_peak_linear = 0.25f;
    shared.snapshot.output_levels[30].sample_peak_linear = 0.5f;
    return shared;
}

static void test_telemetry_reader(void)
{
    char *old_tmp = getenv("TMPDIR") != NULL ? strdup(getenv("TMPDIR")) : NULL;
    char *root = make_temp_root();
    char *base = path2(root, "vlc2ss");
    char *providers = path2(base, "vlc-providers");
    mkdir_checked(base);
    mkdir_checked(providers);
    assert(setenv("TMPDIR", root, 1) == 0);

    char *map_path = path2(providers, "test-provider.telemetry");
    char *registry_path = path2(providers, "test-provider.provider");
    char registry[4096];
    snprintf(registry, sizeof(registry),
             "provider_id=test-provider\nshm_name=file:%s\npid=%ld\n",
             map_path, (long)getpid());
    write_text_checked(registry_path, registry);

    vlc2ss_telemetry_shared_t shared = make_test_shared();
    vlc2ss_telemetry_read_result_t result;
    write_shared_checked(map_path, &shared);
    assert(vlc2ss_telemetry_read_once("test-provider", 2000, &result) == 0);
    assert(result.status == VLC2SS_TELEMETRY_STATUS_ACTIVE);
    assert(!strcmp(result.snapshot.renderer_id, "equal_mono_31"));

    test_legacy_telemetry_shared_t legacy = make_legacy_test_shared();
    write_legacy_shared_checked(map_path, &legacy);
    assert(vlc2ss_telemetry_read_once("test-provider", 2000, &result) == 0);
    assert(result.status == VLC2SS_TELEMETRY_STATUS_ACTIVE);
    assert(result.snapshot.schema_version == VLC2SS_TELEMETRY_SCHEMA_VERSION);
    assert(result.snapshot.struct_size == sizeof(vlc2ss_telemetry_snapshot_t));
    assert(result.snapshot.stream_generation == 7);
    assert(result.snapshot.rendered_frames == 4096);
    assert(result.snapshot.timing_report_count == 3);
    assert(result.snapshot.input_channel_count == 6);
    assert(result.snapshot.output_channel_count == VLC2SS_OUTPUT_CHANNELS);
    assert(!strcmp(result.snapshot.renderer_id, "5_1"));
    assert(!strcmp(result.snapshot.backend_name, "null"));
    assert(!strcmp(result.snapshot.input_layout_name, "3F2M/LFE"));
    assert(result.snapshot.input_levels[0].sample_peak_linear == 0.25f);
    assert(result.snapshot.output_levels[30].sample_peak_linear == 0.5f);

    shared = make_test_shared();
    shared.snapshot.magic = 0;
    write_shared_checked(map_path, &shared);
    assert(vlc2ss_telemetry_read_once("test-provider", 2000, &result) == 0);
    assert(result.status == VLC2SS_TELEMETRY_STATUS_INVALID);

    shared = make_test_shared();
    shared.snapshot.struct_size = 1;
    write_shared_checked(map_path, &shared);
    assert(vlc2ss_telemetry_read_once("test-provider", 2000, &result) == 0);
    assert(result.status == VLC2SS_TELEMETRY_STATUS_INVALID);

    shared = make_test_shared();
    shared.sequence_start = 3;
    write_shared_checked(map_path, &shared);
    assert(vlc2ss_telemetry_read_once("test-provider", 2000, &result) == 0);
    assert(result.status == VLC2SS_TELEMETRY_STATUS_INVALID);

    shared = make_test_shared();
    shared.snapshot.heartbeat_unix_ms -= 5000;
    write_shared_checked(map_path, &shared);
    assert(vlc2ss_telemetry_read_once("test-provider", 2000, &result) == 0);
    assert(result.status == VLC2SS_TELEMETRY_STATUS_STALE);

    char *stale_map = path2(providers, "stale-provider.telemetry");
    char *dead_map = path2(providers, "dead-provider.telemetry");
    char *missing_map = path2(providers, "missing-provider.telemetry");
    char *mismatch_map = path2(providers, "mismatch-provider.telemetry");
    char *older_map = path2(providers, "older-provider.telemetry");
    char *fresh_map = path2(providers, "fresh-provider.telemetry");

    vlc2ss_telemetry_shared_t stale = make_test_shared();
    set_shared_provider(&stale, "stale-provider");
    stale.snapshot.heartbeat_unix_ms -= 5000;
    write_shared_checked(stale_map, &stale);
    write_provider_registry_checked(providers, "stale-provider", stale_map,
                                    (long)getpid());

    vlc2ss_telemetry_shared_t dead = make_test_shared();
    set_shared_provider(&dead, "dead-provider");
    write_shared_checked(dead_map, &dead);
    write_provider_registry_checked(providers, "dead-provider", dead_map,
                                    99999999L);

    write_provider_registry_checked(providers, "missing-provider", missing_map,
                                    (long)getpid());

    vlc2ss_telemetry_shared_t mismatch = make_test_shared();
    set_shared_provider(&mismatch, "different-provider");
    write_shared_checked(mismatch_map, &mismatch);
    write_provider_registry_checked(providers, "mismatch-provider",
                                    mismatch_map, (long)getpid());

    char *partial_registry = provider_registry_path(providers,
                                                    "partial-provider");
    write_text_checked(partial_registry, "provider_id=partial-provider\n");

    vlc2ss_telemetry_shared_t older = make_test_shared();
    set_shared_provider(&older, "older-provider");
    older.snapshot.heartbeat_unix_ms -= 1000;
    write_shared_checked(older_map, &older);
    write_provider_registry_checked(providers, "older-provider", older_map,
                                    (long)getpid());

    vlc2ss_telemetry_shared_t fresh = make_test_shared();
    set_shared_provider(&fresh, "fresh-provider");
    fresh.snapshot.heartbeat_unix_ms += 10;
    write_shared_checked(fresh_map, &fresh);
    write_provider_registry_checked(providers, "fresh-provider", fresh_map,
                                    (long)getpid());

    assert(vlc2ss_telemetry_read_once(NULL, 2000, &result) == 0);
    assert(result.status == VLC2SS_TELEMETRY_STATUS_ACTIVE);
    assert(!strcmp(result.snapshot.provider_id, "fresh-provider"));

    char *stale_registry = provider_registry_path(providers, "stale-provider");
    char *dead_registry = provider_registry_path(providers, "dead-provider");
    char *missing_registry = provider_registry_path(providers,
                                                   "missing-provider");
    char *mismatch_registry = provider_registry_path(providers,
                                                    "mismatch-provider");
    assert(!is_file(stale_registry));
    assert(!is_file(dead_registry));
    assert(!is_file(missing_registry));
    assert(!is_file(mismatch_registry));
    assert(!is_file(partial_registry));

    if (old_tmp != NULL) {
        assert(setenv("TMPDIR", old_tmp, 1) == 0);
        free(old_tmp);
    } else {
        unsetenv("TMPDIR");
    }
    free(root);
    free(base);
    free(providers);
    free(map_path);
    free(registry_path);
    free(stale_map);
    free(dead_map);
    free(missing_map);
    free(mismatch_map);
    free(older_map);
    free(fresh_map);
    free(partial_registry);
    free(stale_registry);
    free(dead_registry);
    free(missing_registry);
    free(mismatch_registry);
}

static void test_telemetry_publisher_drop_counter(void)
{
    char *old_tmp = getenv("TMPDIR") != NULL ? strdup(getenv("TMPDIR")) : NULL;
    char *root = make_temp_root();
    assert(setenv("TMPDIR", root, 1) == 0);

    vlc2ss_telemetry_publisher_config_t cfg = {
        .renderer_id = "equal_mono_31",
        .backend_name = "file",
        .sample_rate = 48000,
        .input_channels = 2,
        .output_channels = VLC2SS_OUTPUT_CHANNELS,
        .monitor_downmix_policy = "stereo-downmix",
        .monitor_channel_count = VLC2SS_MONITOR_CHANNELS,
    };
    vlc2ss_telemetry_publisher_t *publisher = NULL;
    assert(vlc2ss_telemetry_publisher_start(&cfg, &publisher) == VLC_SUCCESS);
    const char *provider = vlc2ss_telemetry_publisher_provider_id(publisher);
    assert(provider != NULL && provider[0] != '\0');

    float input[] = { 0.25f, -0.25f };
    float output[VLC2SS_OUTPUT_CHANNELS];
    for (unsigned ch = 0; ch < VLC2SS_OUTPUT_CHANNELS; ++ch)
        output[ch] = 0.125f;
    const float monitor[] = { 0.5f, -0.75f };
    vlc2ss_level_stats_record_t record;
    vlc2ss_level_stats_compute_with_monitor(&record, input, 2, output,
                                            VLC2SS_OUTPUT_CHANNELS, monitor,
                                            VLC2SS_MONITOR_CHANNELS, 1);
    for (unsigned i = 0; i < VLC2SS_LEVEL_QUEUE_CAPACITY * 8; ++i)
        vlc2ss_telemetry_publisher_push_stats_rt(publisher, &record);
    vlc2ss_backend_diagnostics_t backend_diagnostics = {
        .available = true,
        .dry_run = true,
        .physical_proof = false,
        .stream_open = false,
        .handoff_ready = true,
        .callback_ready = true,
        .handoff_capacity_frames = 256,
        .handoff_available_frames = 4,
        .device_output_channels = 64,
        .device_output_buffer_count = 2,
        .device_max_channels_per_buffer = 32,
        .configured_channel_start = 0,
        .configured_channel_count = 31,
        .device_nominal_sample_rate = 48000.0,
        .device_sample_rate_match = true,
        .device_format_facts_ready = true,
        .handoff_write_count = 2,
        .handoff_read_count = 1,
        .handoff_overrun_frames = 3,
        .handoff_underrun_frames = 5,
        .callback_count = 7,
        .accepted_frames = 11,
        .rejected_frames = 13,
    };
    snprintf(backend_diagnostics.selected_device_uid,
             sizeof(backend_diagnostics.selected_device_uid), "%s",
             "coreaudio-prod-a");
    snprintf(backend_diagnostics.name_snapshot,
             sizeof(backend_diagnostics.name_snapshot), "%s",
             "Production Device");
    snprintf(backend_diagnostics.actual_device_name,
             sizeof(backend_diagnostics.actual_device_name), "%s",
             "Production Device Renamed");
    vlc2ss_telemetry_publisher_set_backend_diagnostics(publisher,
                                                       &backend_diagnostics);
    vlc2ss_monitor_backend_diagnostics_t monitor_diagnostics = {
        .available = true,
        .physical_output_enabled = true,
        .prepared = true,
        .stream_open = false,
        .physical_proof = false,
        .handoff_ready = true,
        .callback_ready = true,
        .handoff_capacity_frames = 512,
        .handoff_available_frames = 8,
        .device_output_channels = 8,
        .device_output_buffer_count = 1,
        .device_max_channels_per_buffer = 8,
        .configured_channel_start = 0,
        .configured_channel_count = 2,
        .device_nominal_sample_rate = 48000.0,
        .device_sample_rate_match = true,
        .device_format_facts_ready = true,
        .handoff_write_count = 21,
        .handoff_read_count = 20,
        .handoff_overrun_frames = 1,
        .handoff_underrun_frames = 2,
        .callback_count = 30,
        .accepted_frames = 1024,
        .rejected_frames = 3,
    };
    snprintf(monitor_diagnostics.selected_device_uid,
             sizeof(monitor_diagnostics.selected_device_uid), "%s",
             "monitor-device-a");
    snprintf(monitor_diagnostics.name_snapshot,
             sizeof(monitor_diagnostics.name_snapshot), "%s",
             "Studio Monitor");
    snprintf(monitor_diagnostics.actual_device_name,
             sizeof(monitor_diagnostics.actual_device_name), "%s",
             "Studio Monitor Renamed");
    snprintf(monitor_diagnostics.route_state,
             sizeof(monitor_diagnostics.route_state), "%s", "failed");
    snprintf(monitor_diagnostics.message, sizeof(monitor_diagnostics.message),
             "%s", "monitor_coreaudio_device_not_found");
    vlc2ss_telemetry_publisher_set_monitor_backend_diagnostics(
        publisher, &monitor_diagnostics);

    usleep(50000);
    vlc2ss_telemetry_read_result_t result;
    assert(vlc2ss_telemetry_read_once(provider, 2000, &result) == 0);
    assert(result.status == VLC2SS_TELEMETRY_STATUS_ACTIVE);
    assert(result.snapshot.level_stats_drop_count > 0);
    assert(result.snapshot.backend_diagnostics_available == 1);
    assert(result.snapshot.backend_dry_run == 1);
    assert(result.snapshot.backend_physical_proof == 0);
    assert(result.snapshot.backend_stream_open == 0);
    assert(result.snapshot.backend_handoff_ready == 1);
    assert(result.snapshot.backend_callback_ready == 1);
    assert(result.snapshot.backend_handoff_capacity_frames == 256);
    assert(result.snapshot.backend_handoff_available_frames == 4);
    assert(result.snapshot.backend_device_output_channels == 64);
    assert(result.snapshot.backend_device_output_buffer_count == 2);
    assert(result.snapshot.backend_device_max_channels_per_buffer == 32);
    assert(result.snapshot.backend_configured_channel_start == 0);
    assert(result.snapshot.backend_configured_channel_count == 31);
    assert(result.snapshot.backend_device_nominal_sample_rate == 48000.0);
    assert(result.snapshot.backend_device_sample_rate_match == 1);
    assert(result.snapshot.backend_device_format_facts_ready == 1);
    assert(!strcmp(result.snapshot.backend_selected_device_uid,
                   "coreaudio-prod-a"));
    assert(!strcmp(result.snapshot.backend_name_snapshot,
                   "Production Device"));
    assert(!strcmp(result.snapshot.backend_actual_device_name,
                   "Production Device Renamed"));
    assert(result.snapshot.backend_handoff_write_count == 2);
    assert(result.snapshot.backend_handoff_read_count == 1);
    assert(result.snapshot.backend_handoff_overrun_frames == 3);
    assert(result.snapshot.backend_handoff_underrun_frames == 5);
    assert(result.snapshot.backend_callback_count == 7);
    assert(result.snapshot.backend_accepted_frames == 11);
    assert(result.snapshot.backend_rejected_frames == 13);
    assert(result.snapshot.monitor_backend_diagnostics_available == 1);
    assert(result.snapshot.monitor_backend_physical_output_enabled == 1);
    assert(result.snapshot.monitor_backend_prepared == 1);
    assert(result.snapshot.monitor_backend_stream_open == 0);
    assert(result.snapshot.monitor_backend_physical_proof == 0);
    assert(result.snapshot.monitor_backend_handoff_ready == 1);
    assert(result.snapshot.monitor_backend_callback_ready == 1);
    assert(result.snapshot.monitor_backend_handoff_capacity_frames == 512);
    assert(result.snapshot.monitor_backend_handoff_available_frames == 8);
    assert(result.snapshot.monitor_backend_device_output_channels == 8);
    assert(result.snapshot.monitor_backend_device_output_buffer_count == 1);
    assert(result.snapshot.monitor_backend_device_max_channels_per_buffer == 8);
    assert(result.snapshot.monitor_backend_configured_channel_start == 0);
    assert(result.snapshot.monitor_backend_configured_channel_count == 2);
    assert(result.snapshot.monitor_backend_device_nominal_sample_rate
           == 48000.0);
    assert(result.snapshot.monitor_backend_device_sample_rate_match == 1);
    assert(result.snapshot.monitor_backend_device_format_facts_ready == 1);
    assert(!strcmp(result.snapshot.monitor_backend_selected_device_uid,
                   "monitor-device-a"));
    assert(!strcmp(result.snapshot.monitor_backend_name_snapshot,
                   "Studio Monitor"));
    assert(!strcmp(result.snapshot.monitor_backend_actual_device_name,
                   "Studio Monitor Renamed"));
    assert(result.snapshot.monitor_backend_handoff_write_count == 21);
    assert(result.snapshot.monitor_backend_handoff_read_count == 20);
    assert(result.snapshot.monitor_backend_handoff_overrun_frames == 1);
    assert(result.snapshot.monitor_backend_handoff_underrun_frames == 2);
    assert(result.snapshot.monitor_backend_callback_count == 30);
    assert(result.snapshot.monitor_backend_accepted_frames == 1024);
    assert(result.snapshot.monitor_backend_rejected_frames == 3);
    assert(!strcmp(result.snapshot.monitor_backend_state, "failed"));
    assert(!strcmp(result.snapshot.monitor_backend_message,
                   "monitor_coreaudio_device_not_found"));
    assert(result.snapshot.monitor_channel_count == VLC2SS_MONITOR_CHANNELS);
    assert(!strcmp(result.snapshot.monitor_downmix_policy, "stereo-downmix"));

    bool saw_monitor_stats = false;
    for (unsigned attempt = 0; attempt < 100 && !saw_monitor_stats; ++attempt) {
        vlc2ss_telemetry_publisher_push_stats_rt(publisher, &record);
        usleep(5000);
        assert(vlc2ss_telemetry_read_once(provider, 2000, &result) == 0);
        saw_monitor_stats =
            result.snapshot.monitor_levels[0].sample_count > 0 &&
            result.snapshot.monitor_levels[1].sample_count > 0;
    }
    assert(saw_monitor_stats);
    assert(fabsf(result.snapshot.monitor_levels[0].sample_peak_linear - 0.5f)
           < 0.000001f);
    assert(fabsf(result.snapshot.monitor_levels[1].sample_peak_linear - 0.75f)
           < 0.000001f);

    vlc2ss_telemetry_publisher_stop(publisher);
    assert(vlc2ss_telemetry_read_once(provider, 2000, &result) != 0);
    assert(result.status == VLC2SS_TELEMETRY_STATUS_NO_PROVIDER);

    if (old_tmp != NULL) {
        assert(setenv("TMPDIR", old_tmp, 1) == 0);
        free(old_tmp);
    } else {
        unsetenv("TMPDIR");
    }
    free(root);
}

static void test_telemetry_publisher_meter_source(void)
{
    char *old_tmp = getenv("TMPDIR") != NULL ? strdup(getenv("TMPDIR")) : NULL;
    char *root = make_temp_root();
    assert(setenv("TMPDIR", root, 1) == 0);

    vlc2ss_meter_source_t meter_source;
    vlc2ss_meter_source_config_t meter_cfg = {
        .sample_rate = 48000,
        .input_channels = 2,
        .output_channels = VLC2SS_OUTPUT_CHANNELS,
        .monitor_channels = VLC2SS_MONITOR_CHANNELS,
        .rms_time_constant_seconds = 0.010,
        .vu_time_constant_seconds = 0.010,
    };
    assert(vlc2ss_meter_source_prepare(&meter_source, &meter_cfg) ==
           VLC_SUCCESS);

    vlc2ss_telemetry_publisher_config_t cfg = {
        .renderer_id = "equal_mono_31",
        .backend_name = "file",
        .sample_rate = 48000,
        .input_channels = 2,
        .output_channels = VLC2SS_OUTPUT_CHANNELS,
        .monitor_downmix_policy = "stereo-downmix",
        .monitor_channel_count = VLC2SS_MONITOR_CHANNELS,
        .meter_source = &meter_source,
    };
    vlc2ss_telemetry_publisher_t *publisher = NULL;
    assert(vlc2ss_telemetry_publisher_start(&cfg, &publisher) == VLC_SUCCESS);
    const char *provider = vlc2ss_telemetry_publisher_provider_id(publisher);
    assert(provider != NULL && provider[0] != '\0');

    const float input[] = {
        0.05f, 0.10f,
        1.25f, -0.20f,
        0.15f, 0.30f,
    };
    float output[3 * VLC2SS_OUTPUT_CHANNELS] = { 0 };
    output[VLC2SS_OUTPUT_CHANNELS + 5] = -0.875f;
    const float monitor[] = {
        0.05f, -0.10f,
        0.25f, 1.0f,
        0.15f, -0.20f,
    };

    vlc2ss_meter_source_push_buffer(&meter_source, VLC2SS_METER_ROLE_INPUT,
                                    input, 0, 2, 3);
    vlc2ss_meter_source_push_buffer(&meter_source, VLC2SS_METER_ROLE_OUTPUT,
                                    output, 0, VLC2SS_OUTPUT_CHANNELS, 3);
    vlc2ss_meter_source_push_buffer(&meter_source, VLC2SS_METER_ROLE_MONITOR,
                                    monitor, 0, VLC2SS_MONITOR_CHANNELS, 3);

    vlc2ss_telemetry_read_result_t result;
    bool saw_meter = false;
    for (unsigned attempt = 0; attempt < 100 && !saw_meter; ++attempt) {
        usleep(5000);
        assert(vlc2ss_telemetry_read_once(provider, 2000, &result) == 0);
        saw_meter =
            result.snapshot.input_levels[0].sample_peak_linear >= 1.25f &&
            result.snapshot.output_levels[5].sample_peak_linear >= 0.875f &&
            result.snapshot.monitor_levels[1].sample_peak_linear >= 1.0f;
    }
    assert(saw_meter);
    assert(result.snapshot.input_levels[0].sample_count == 3);
    assert(result.snapshot.input_levels[0].finite_count == 3);
    assert(result.snapshot.input_levels[0].nonfinite_count == 0);
    assert(result.snapshot.output_levels[5].sample_count == 3);
    assert(result.snapshot.output_levels[5].finite_count == 3);
    assert(result.snapshot.monitor_levels[1].sample_count == 3);
    assert(result.snapshot.input_levels[0].clip_count == 1);
    assert(result.snapshot.monitor_levels[1].clip_count == 1);
    assert(result.snapshot.input_levels[0].rms_linear > 0.0f);
    assert(result.snapshot.output_levels[5].rms_linear > 0.0f);

    vlc2ss_meter_source_reset(&meter_source);
    vlc2ss_telemetry_publisher_increment_stream_generation(publisher);
    bool saw_reset = false;
    for (unsigned attempt = 0; attempt < 100 && !saw_reset; ++attempt) {
        usleep(5000);
        assert(vlc2ss_telemetry_read_once(provider, 2000, &result) == 0);
        saw_reset =
            result.snapshot.input_levels[0].sample_peak_linear == 0.0f &&
            result.snapshot.output_levels[5].sample_peak_linear == 0.0f &&
            result.snapshot.monitor_levels[1].sample_peak_linear == 0.0f;
    }
    assert(saw_reset);

    vlc2ss_telemetry_publisher_stop(publisher);
    if (old_tmp != NULL) {
        assert(setenv("TMPDIR", old_tmp, 1) == 0);
        free(old_tmp);
    } else {
        unsetenv("TMPDIR");
    }
    free(root);
}

static void render_equal_mono_reference(const float *input,
                                        unsigned input_channels,
                                        unsigned frames,
                                        float *output_30_1)
{
    for (unsigned frame = 0; frame < frames; ++frame) {
        const float *in = input + (size_t)frame * input_channels;
        double sum = 0.0;
        for (unsigned ch = 0; ch < input_channels; ++ch)
            sum += in[ch];
        float mono = (float)(sum / (double)input_channels);
        float *out = output_30_1 + (size_t)frame * VLC2SS_OUTPUT_CHANNELS;
        for (unsigned ch = 0; ch < VLC2SS_OUTPUT_CHANNELS; ++ch)
            out[ch] = mono;
    }
}

static void run_equal_mono_case(const char *root, unsigned input_channels,
                                const float *input, unsigned frames)
{
    vlc2ss_renderer_config_t cfg = {
        .renderer_id = "equal_mono_31",
        .renderer_root = root,
        .target_topology_path = NULL,
        .input_channels = input_channels,
        .output_channels = 31,
        .sample_rate = 48000,
        .max_block_frames = 64,
        .stereo_angle_degrees = 90,
        .declared_latency_seconds = 0.0,
        .debug = false,
    };
    vlc2ss_renderer_t *renderer = NULL;
    assert(vlc2ss_renderer_create(&cfg, &renderer) == VLC_SUCCESS);
    assert(!strcmp(vlc2ss_renderer_id(renderer), "equal_mono_31"));
    assert(vlc2ss_renderer_input_channels(renderer) == input_channels);

    float original[64 * VLC2SS_MAX_INPUT_CHANNELS];
    assert((size_t)frames * input_channels <= ARRAY_SIZE(original));
    memcpy(original, input, (size_t)frames * input_channels * sizeof(float));
    float output[64 * 31];
    assert(vlc2ss_renderer_process_f32_interleaved(renderer, input, frames,
                                                   output) == VLC_SUCCESS);
    float reference[64 * 31];
    render_equal_mono_reference(input, input_channels, frames, reference);
    assert_float_buffers_exact(output, reference, (size_t)frames * 31);
    for (unsigned frame = 0; frame < frames; ++frame) {
        float sum = 0.0f;
        for (unsigned ch = 0; ch < input_channels; ++ch)
            sum += input[(size_t)frame * input_channels + ch];
        float expected = sum / (float)input_channels;
        for (unsigned ch = 0; ch < 31; ++ch) {
            assert(fabsf(output[(size_t)frame * 31 + ch] - expected)
                   < 0.000001f);
            assert(!memcmp(&output[(size_t)frame * 31],
                           &output[(size_t)frame * 31 + ch],
                           sizeof(float)));
        }
    }
    assert(!memcmp(input, original,
                   (size_t)frames * input_channels * sizeof(float)));
    vlc2ss_renderer_destroy(renderer);
}

static void test_equal_mono_31_renderer(const char *root)
{
    const float mono[] = { 0.5f, -0.25f };
    const float stereo[] = {
        1.f, 3.f,
        -1.f, -3.f,
    };
    const float five_one[] = {
        1.f, 2.f, 3.f, 4.f, 5.f, 6.f,
        -1.f, -2.f, -3.f, -4.f, -5.f, -6.f,
    };
    run_equal_mono_case(root, 1, mono, 2);
    run_equal_mono_case(root, 2, stereo, 2);
    run_equal_mono_case(root, 6, five_one, 2);
}

static void test_tree_and_loader(const char *root, const char *target)
{
    static const char *const ids[] = {
        "mono_1_0", "stereo_2_0", "binaural_2_0_narrow", "quad_4_0",
        "5_1", "5_1_2", "5_1_4", "7_1", "7_1_2", "7_1_4",
        "9_1_4", "9_1_6", "harmony_bloom_8ch", "auro_8_0",
        "auro_9_1", "auro_10_1", "auro_11_1_5_1_5h_t",
        "auro_11_1_7_1_4h", "auro_13_1",
    };

    vlc2ss_target_topology_t *topology = NULL;
    assert(vlc2ss_renderer_load_target(target, &topology) == VLC_SUCCESS);
    assert(topology->full_range_outputs == 30);
    assert(topology->lfe_output_index == 30);
    vlc2ss_target_topology_destroy(topology);

    for (size_t i = 0; i < ARRAY_SIZE(ids); ++i) {
        char *path = renderer_json_path(root, ids[i]);
        assert(is_file(path));
        free(path);

        vlc2ss_renderer_load_config_t cfg = {
            .renderer_root = (char *)root,
            .target_path = (char *)target,
            .renderer_id = (char *)ids[i],
            .stereo_angle_degrees = 90,
            .debug = false,
        };
        vlc2ss_renderer_spec_t *spec = NULL;
        int load_ret = vlc2ss_renderer_load_spec(&cfg, &spec);
        if (load_ret != VLC_SUCCESS)
            fprintf(stderr, "failed to load %s ret=%d\n", ids[i], load_ret);
        assert(load_ret == VLC_SUCCESS);
        assert(!strcmp(spec->layout, ids[i]));
        assert(spec->channel_count > 0);
        assert(spec->output_count == 31);
        assert(spec->lfe_output_index == 30);
        for (unsigned ch = 0; ch < spec->channel_count; ++ch) {
            assert(spec->columns[ch].channel_index == ch);
            if (!spec->columns[ch].lfe) {
                for (size_t g = 0; g < spec->columns[ch].gain_count; ++g)
                    assert(spec->columns[ch].gains[g].output_index < 30);
            }
        }
        vlc2ss_renderer_spec_destroy(spec);
    }

    vlc2ss_renderer_load_config_t bad = {
        .renderer_root = (char *)root,
        .target_path = (char *)target,
        .renderer_id = (char *)"not_a_renderer",
        .stereo_angle_degrees = 90,
        .debug = false,
    };
    vlc2ss_renderer_spec_t *spec = NULL;
    assert(vlc2ss_renderer_load_spec(&bad, &spec) != VLC_SUCCESS);

    vlc2ss_renderer_load_config_t stereo_bad = {
        .renderer_root = (char *)root,
        .target_path = (char *)target,
        .renderer_id = (char *)"stereo_2_0",
        .stereo_angle_degrees = 60,
        .debug = false,
    };
    assert(vlc2ss_renderer_load_spec(&stereo_bad, &spec) != VLC_SUCCESS);
}

static void test_lfe_and_dsp(const char *root, const char *target)
{
    vlc2ss_renderer_load_config_t load_cfg = {
        .renderer_root = (char *)root,
        .target_path = (char *)target,
        .renderer_id = (char *)"5_1",
        .stereo_angle_degrees = 90,
        .debug = false,
    };
    vlc2ss_renderer_spec_t *spec = NULL;
    assert(vlc2ss_renderer_load_spec(&load_cfg, &spec) == VLC_SUCCESS);
    assert(spec->channels[3].lfe);
    assert(spec->columns[3].lfe);
    assert(spec->columns[3].gain_count == 0);
    assert(spec->lfe_bass_count == 1);
    assert(spec->lfe_bass[0].channel_index == 3);
    vlc2ss_renderer_spec_destroy(spec);

    vlc2ss_renderer_config_t cfg = {
        .renderer_id = "5_1",
        .renderer_root = root,
        .target_topology_path = target,
        .input_channels = 6,
        .output_channels = 31,
        .sample_rate = 48000,
        .max_block_frames = 64,
        .stereo_angle_degrees = 90,
        .declared_latency_seconds = 0.0,
        .debug = false,
    };
    vlc2ss_renderer_t *renderer = NULL;
    assert(vlc2ss_renderer_create(&cfg, &renderer) == VLC_SUCCESS);

    float input[64 * 6] = { 0 };
    float output[64 * 31] = { 0 };
    input[3] = 1.0f;
    assert(vlc2ss_renderer_process_f32_interleaved(renderer, input, 64, output)
           == VLC_SUCCESS);
    for (unsigned i = 0; i < 30; ++i)
        assert(fabsf(output[i]) < 0.000001f);
    assert(output[30] > 0.99f);
    assert_no_nan_or_inf(output, ARRAY_SIZE(output));

    vlc2ss_renderer_reset(renderer);
    memset(input, 0, sizeof(input));
    memset(output, 0, sizeof(output));
    input[0] = 1.0f;
    assert(vlc2ss_renderer_process_f32_interleaved(renderer, input, 64, output)
           == VLC_SUCCESS);
    bool dome_active = false;
    for (unsigned i = 0; i < 30; ++i)
        dome_active |= fabsf(output[i]) > 0.000001f;
    assert(dome_active);
    assert(output[30] > 0.0f);
    assert_no_nan_or_inf(output, ARRAY_SIZE(output));

    vlc2ss_renderer_destroy(renderer);
}

static float vlc_layout_token(uint32_t bit)
{
    switch (bit) {
        case AOUT_CHAN_LEFT: return 10.0f;
        case AOUT_CHAN_RIGHT: return 20.0f;
        case AOUT_CHAN_MIDDLELEFT: return 30.0f;
        case AOUT_CHAN_MIDDLERIGHT: return 40.0f;
        case AOUT_CHAN_REARLEFT: return 50.0f;
        case AOUT_CHAN_REARRIGHT: return 60.0f;
        case AOUT_CHAN_REARCENTER: return 70.0f;
        case AOUT_CHAN_CENTER: return 80.0f;
        case AOUT_CHAN_LFE: return 90.0f;
    }
    return -1.0f;
}

static audio_sample_format_t vlc_layout_format(uint32_t mask)
{
    audio_sample_format_t fmt = {
        .i_format = VLC_CODEC_FL32,
        .i_rate = 48000,
        .i_physical_channels = mask,
        .channel_type = AUDIO_CHANNEL_TYPE_BITMAP,
    };
    aout_FormatPrepare(&fmt);
    return fmt;
}

static void test_vlc_layout_table_matches_vlc_names(void)
{
    assert(vlc2ss_vlc_layout_count() == 26);
    for (size_t i = 0; i < vlc2ss_vlc_layout_count(); ++i) {
        const vlc2ss_vlc_layout_t *layout = vlc2ss_vlc_layout_at(i);
        assert(layout != NULL);
        audio_sample_format_t fmt = vlc_layout_format(layout->mask);
        assert(aout_FormatNbChannels(&fmt) == layout->channel_count);
        assert(!strcmp(aout_FormatPrintChannels(&fmt), layout->layout_name));

        uint32_t order[VLC2SS_MAX_INPUT_CHANNELS] = { 0 };
        assert(vlc2ss_vlc_layout_order(layout->mask, order,
                                   ARRAY_SIZE(order)) == layout->channel_count);
        for (unsigned ch = 0; ch < layout->channel_count; ++ch) {
            assert(vlc2ss_vlc_layout_role(order[ch]) != NULL);
            assert(vlc2ss_vlc_layout_label(order[ch]) != NULL);
        }
    }
}

static void test_vlc_layout_auto_renderer_selection(void)
{
    for (size_t i = 0; i < vlc2ss_vlc_layout_count(); ++i) {
        const vlc2ss_vlc_layout_t *layout = vlc2ss_vlc_layout_at(i);
        audio_sample_format_t fmt = vlc_layout_format(layout->mask);
        char renderer[64] = "";
        char why[256] = "";
        const char *selected =
            vlc2ss_channelmap_select_renderer(&fmt, layout->channel_count,
                                              renderer, sizeof(renderer),
                                              why, sizeof(why));
        assert(selected != NULL);
        assert(!strcmp(selected, layout->renderer_id));
        assert(!strcmp(renderer, layout->renderer_id));
        assert(why[0] == '\0');
    }

    audio_sample_format_t ambisonics = {
        .i_format = VLC_CODEC_FL32,
        .i_rate = 48000,
        .i_physical_channels = AOUT_CHANS_7_1,
        .channel_type = AUDIO_CHANNEL_TYPE_AMBISONICS,
    };
    char renderer[64] = "";
    char why[256] = "";
    assert(vlc2ss_channelmap_select_renderer(&ambisonics, 4, renderer,
                                         sizeof(renderer), why, sizeof(why))
           == NULL);
    assert(strstr(why, "Ambisonics") != NULL);
}

static void test_vlc_layout_exhaustive_mask_classification(void)
{
    static const uint32_t bits[] = {
        AOUT_CHAN_LEFT, AOUT_CHAN_RIGHT,
        AOUT_CHAN_MIDDLELEFT, AOUT_CHAN_MIDDLERIGHT,
        AOUT_CHAN_REARLEFT, AOUT_CHAN_REARRIGHT, AOUT_CHAN_REARCENTER,
        AOUT_CHAN_CENTER, AOUT_CHAN_LFE,
    };

    unsigned named = 0;
    unsigned unnamed = 0;
    for (unsigned combo = 1; combo < (1u << ARRAY_SIZE(bits)); ++combo) {
        uint32_t mask = 0;
        for (unsigned bit = 0; bit < ARRAY_SIZE(bits); ++bit)
            if (combo & (1u << bit))
                mask |= bits[bit];
        const unsigned count = vlc2ss_vlc_layout_mask_channel_count(mask);
        audio_sample_format_t fmt = vlc_layout_format(mask);
        char renderer[64] = "";
        char why[256] = "";
        const char *selected =
            vlc2ss_channelmap_select_renderer(&fmt, count, renderer,
                                              sizeof(renderer),
                                              why, sizeof(why));
        const vlc2ss_vlc_layout_t *layout =
            vlc2ss_vlc_layout_find(mask, count);
        if (layout != NULL) {
            ++named;
            assert(selected != NULL);
            assert(!strcmp(selected, layout->renderer_id));
            assert(!strcmp(aout_FormatPrintChannels(&fmt),
                           layout->layout_name));
        } else {
            ++unnamed;
            assert(selected == NULL);
            assert(strstr(why, "Unknown-chan-mask / unsupported VLC mask")
                   != NULL);
        }
    }
    assert(named == vlc2ss_vlc_layout_count());
    assert(unnamed == 511 - vlc2ss_vlc_layout_count());
}

static void assert_renderer_role_order(vlc2ss_renderer_spec_t *spec,
                                       const char *const *roles,
                                       unsigned count)
{
    assert(spec->channel_count == count);
    for (unsigned i = 0; i < count; ++i)
        assert(!strcmp(spec->channels[i].role, roles[i]));
}

static void assert_channelmap_for_mask(vlc2ss_renderer_spec_t *spec,
                                       uint32_t mask,
                                       const float *src,
                                       const float *expected)
{
    audio_sample_format_t fmt = vlc_layout_format(mask);
    vlc2ss_channelmap_t map;
    assert(vlc2ss_channelmap_Init(&map, &fmt, spec) == VLC_SUCCESS);
    assert(map.channels == spec->channel_count);

    float dst[VLC2SS_MAX_INPUT_CHANNELS] = { 0 };
    vlc2ss_channelmap_Apply(&map, dst, src, 1);
    for (unsigned ch = 0; ch < spec->channel_count; ++ch)
        assert(dst[ch] == expected[ch]);
}

static void test_vlc_layout_builtin_renderers_and_channelmap(const char *root,
                                                             const char *target)
{
    for (size_t i = 0; i < vlc2ss_vlc_layout_count(); ++i) {
        const vlc2ss_vlc_layout_t *layout = vlc2ss_vlc_layout_at(i);
        vlc2ss_renderer_load_config_t load_cfg = {
            .renderer_root = (char *)root,
            .target_path = (char *)target,
            .renderer_id = (char *)layout->renderer_id,
            .stereo_angle_degrees = 90,
            .debug = false,
        };
        vlc2ss_renderer_spec_t *spec = NULL;
        assert(vlc2ss_renderer_load_spec(&load_cfg, &spec) == VLC_SUCCESS);
        assert(spec->channel_count == layout->channel_count);
        assert(spec->output_count == VLC2SS_OUTPUT_CHANNELS);
        assert(spec->lfe_output_index == VLC2SS_SUB_OUTPUT_INDEX);

        uint32_t order[VLC2SS_MAX_INPUT_CHANNELS] = { 0 };
        assert(vlc2ss_vlc_layout_order(layout->mask, order,
                                   ARRAY_SIZE(order)) == layout->channel_count);
        for (unsigned ch = 0; ch < spec->channel_count; ++ch) {
            assert(!strcmp(spec->channels[ch].role,
                           vlc2ss_vlc_layout_role(order[ch])));
            assert(!strcmp(spec->channels[ch].label,
                           vlc2ss_vlc_layout_label(order[ch])));
            assert(spec->channels[ch].lfe ==
                   vlc2ss_vlc_layout_is_lfe(order[ch]));
        }

        audio_sample_format_t fmt = vlc_layout_format(layout->mask);
        vlc2ss_channelmap_t map;
        assert(vlc2ss_channelmap_Init(&map, &fmt, spec) == VLC_SUCCESS);
        assert(map.channels == spec->channel_count);

        float src[VLC2SS_MAX_INPUT_CHANNELS] = { 0 };
        float mapped[VLC2SS_MAX_INPUT_CHANNELS] = { 0 };
        for (unsigned ch = 0; ch < spec->channel_count; ++ch)
            src[ch] = vlc_layout_token(order[ch]);
        vlc2ss_channelmap_Apply(&map, mapped, src, 1);
        for (unsigned ch = 0; ch < spec->channel_count; ++ch)
            assert(mapped[ch] == vlc_layout_token(order[ch]));

        vlc2ss_renderer_config_t cfg = {
            .renderer_id = layout->renderer_id,
            .renderer_root = root,
            .target_topology_path = target,
            .input_channels = layout->channel_count,
            .output_channels = VLC2SS_OUTPUT_CHANNELS,
            .sample_rate = 48000,
            .max_block_frames = 64,
            .stereo_angle_degrees = 90,
            .declared_latency_seconds = 0.0,
            .debug = false,
        };
        vlc2ss_renderer_t *renderer = NULL;
        assert(vlc2ss_renderer_create(&cfg, &renderer) == VLC_SUCCESS);
        float output[VLC2SS_OUTPUT_CHANNELS] = { 0 };
        assert(vlc2ss_renderer_process_f32_interleaved(renderer, mapped, 1,
                                                       output) == VLC_SUCCESS);
        for (unsigned ch = 0; ch < spec->channel_count; ++ch) {
            const unsigned output_index =
                vlc2ss_vlc_layout_output_index(order[ch]);
            assert(output[output_index] == vlc_layout_token(order[ch]));
        }
        vlc2ss_renderer_destroy(renderer);
        vlc2ss_renderer_spec_destroy(spec);
    }
}

static void test_channelmap_apply_and_renderer_roles(const char *root,
                                                     const char *target)
{
    vlc2ss_renderer_load_config_t load_cfg = {
        .renderer_root = (char *)root,
        .target_path = (char *)target,
        .renderer_id = (char *)"5_1",
        .stereo_angle_degrees = 90,
        .debug = false,
    };
    vlc2ss_renderer_spec_t *spec = NULL;
    assert(vlc2ss_renderer_load_spec(&load_cfg, &spec) == VLC_SUCCESS);

    static const char *const five_one_roles[] = {
        "frontLeft", "frontRight", "center", "lfe", "sideLeft", "sideRight"
    };
    assert_renderer_role_order(spec, five_one_roles,
                               ARRAY_SIZE(five_one_roles));

    const float five_one_src[] = { 10.f, 20.f, 30.f, 40.f, 50.f, 60.f };
    const float five_one_expected[] = { 10.f, 20.f, 50.f, 60.f, 30.f, 40.f };
    assert_channelmap_for_mask(spec, AOUT_CHANS_5_1, five_one_src,
                               five_one_expected);
    assert_channelmap_for_mask(spec, AOUT_CHANS_5_0_MIDDLE | AOUT_CHAN_LFE,
                               five_one_src, five_one_expected);

    vlc2ss_renderer_spec_destroy(spec);

    load_cfg.renderer_id = (char *)"7_1";
    spec = NULL;
    assert(vlc2ss_renderer_load_spec(&load_cfg, &spec) == VLC_SUCCESS);

    static const char *const seven_one_roles[] = {
        "frontLeft", "frontRight", "center", "lfe",
        "sideLeft", "sideRight", "rearLeft", "rearRight"
    };
    assert_renderer_role_order(spec, seven_one_roles,
                               ARRAY_SIZE(seven_one_roles));

    const float seven_one_src[] =
        { 10.f, 20.f, 30.f, 40.f, 50.f, 60.f, 70.f, 80.f };
    const float seven_one_expected[] =
        { 10.f, 20.f, 70.f, 80.f, 30.f, 40.f, 50.f, 60.f };
    assert_channelmap_for_mask(spec, AOUT_CHANS_7_1, seven_one_src,
                               seven_one_expected);

    vlc2ss_renderer_spec_destroy(spec);
}

static void test_mono_and_stereo_dsp(const char *root, const char *target)
{
    static const struct {
        const char *renderer_id;
        unsigned channels;
        unsigned impulse_channel;
    } cases[] = {
        { "mono_1_0", 1, 0 },
        { "stereo_2_0", 2, 0 },
    };

    for (size_t i = 0; i < ARRAY_SIZE(cases); ++i) {
        vlc2ss_renderer_config_t cfg = {
            .renderer_id = cases[i].renderer_id,
            .renderer_root = root,
            .target_topology_path = target,
            .input_channels = cases[i].channels,
            .output_channels = 31,
            .sample_rate = 48000,
            .max_block_frames = 64,
            .stereo_angle_degrees = 90,
            .declared_latency_seconds = 0.0,
            .debug = false,
        };
        vlc2ss_renderer_t *renderer = NULL;
        assert(vlc2ss_renderer_create(&cfg, &renderer) == VLC_SUCCESS);

        float input[64 * 2] = { 0 };
        float output[64 * 31 + 1] = { 0 };
        output[64 * 31] = 1234.0f;
        input[cases[i].impulse_channel] = 1.0f;

        assert(vlc2ss_renderer_process_f32_interleaved(renderer, input, 64,
                                                       output) == VLC_SUCCESS);
        assert(output[64 * 31] == 1234.0f);
        assert(dome_has_activity(output, 64));
        assert(sub_has_activity(output, 64));
        assert_no_nan_or_inf(output, 64 * 31);

        vlc2ss_renderer_destroy(renderer);
    }
}

static void fill_renderer_test_input(float *input, unsigned channels,
                                     unsigned frames, unsigned salt)
{
    for (unsigned frame = 0; frame < frames; ++frame) {
        for (unsigned ch = 0; ch < channels; ++ch) {
            int raw = (int)((frame * 19 + ch * 7 + salt * 11) % 41) - 20;
            float value = (float)raw / 13.0f;
            if (((frame + ch + salt) % 7) == 0)
                value *= -0.25f;
            input[(size_t)frame * channels + ch] = value;
        }
    }
}

static void test_renderer_output_plan_matches_reference(const char *root,
                                                        const char *target)
{
    static const char *const renderer_ids[] = {
        "mono_1_0",
        "stereo_2_0",
        "5_1",
        "7_1",
        "9_1_6",
    };

    for (size_t i = 0; i < ARRAY_SIZE(renderer_ids); ++i) {
        vlc2ss_renderer_load_config_t load_cfg = {
            .renderer_root = (char *)root,
            .target_path = (char *)target,
            .renderer_id = (char *)renderer_ids[i],
            .stereo_angle_degrees = 90,
            .debug = false,
        };
        vlc2ss_renderer_spec_t *spec = NULL;
        assert(vlc2ss_renderer_load_spec(&load_cfg, &spec) == VLC_SUCCESS);
        assert(spec->channel_count <= VLC2SS_MAX_INPUT_CHANNELS);

        vlc2ss_renderer_config_t cfg = {
            .renderer_id = renderer_ids[i],
            .renderer_root = root,
            .target_topology_path = target,
            .input_channels = spec->channel_count,
            .output_channels = VLC2SS_OUTPUT_CHANNELS,
            .sample_rate = 48000,
            .max_block_frames = 64,
            .stereo_angle_degrees = 90,
            .declared_latency_seconds = 0.0,
            .debug = false,
        };
        vlc2ss_renderer_t *renderer = NULL;
        assert(vlc2ss_renderer_create(&cfg, &renderer) == VLC_SUCCESS);

        enum { frames = 37 };
        float input[frames * VLC2SS_MAX_INPUT_CHANNELS] = { 0 };
        float output[frames * VLC2SS_OUTPUT_CHANNELS] = { 0 };
        float reference[frames * VLC2SS_OUTPUT_CHANNELS] = { 0 };

        fill_renderer_test_input(input, spec->channel_count, frames,
                                 (unsigned)i + 1);
        assert(render_reference_from_spec(spec, 48000, input, frames,
                                          reference) == VLC_SUCCESS);
        assert(vlc2ss_renderer_process_f32_interleaved(renderer, input,
                                                       frames, output)
               == VLC_SUCCESS);
        assert_float_buffers_exact(output, reference,
                                   frames * VLC2SS_OUTPUT_CHANNELS);

        vlc2ss_renderer_reset(renderer);
        memset(output, 0, sizeof(output));
        memset(reference, 0, sizeof(reference));
        fill_renderer_test_input(input, spec->channel_count, frames,
                                 (unsigned)i + 9);
        assert(render_reference_from_spec(spec, 48000, input, frames,
                                          reference) == VLC_SUCCESS);
        assert(vlc2ss_renderer_process_f32_interleaved(renderer, input,
                                                       frames, output)
               == VLC_SUCCESS);
        assert_float_buffers_exact(output, reference,
                                   frames * VLC2SS_OUTPUT_CHANNELS);

        vlc2ss_renderer_destroy(renderer);
        vlc2ss_renderer_spec_destroy(spec);
    }
}

static void test_renderer_input_mismatch(const char *root, const char *target)
{
    vlc2ss_renderer_config_t cfg = {
        .renderer_id = "5_1",
        .renderer_root = root,
        .target_topology_path = target,
        .input_channels = 2,
        .output_channels = 31,
        .sample_rate = 48000,
        .max_block_frames = 64,
        .stereo_angle_degrees = 90,
        .declared_latency_seconds = 0.0,
        .debug = false,
    };
    vlc2ss_renderer_t *renderer = NULL;
    assert(vlc2ss_renderer_create(&cfg, &renderer) != VLC_SUCCESS);
    assert(renderer == NULL);
}

static void test_kernel_hashing(void)
{
    char abc[VLC2SS_KERNEL_SHA256_HEX_SIZE];
    vlc2ss_kernel_sha256_bytes("abc", 3, abc);
    assert(!strcmp(abc, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

    char *root = make_temp_root();
    char *xml1 = path2(root, "a.xml");
    char *xml2 = path2(root, "b.xml");
    char *osc1 = path2(root, "a.osc");
    char *osc2 = path2(root, "b.osc");
    write_text_checked(xml1, "<ROOT>\n  <A x=\"1\"/>\n</ROOT>\n");
    write_text_checked(xml2, "<ROOT><A x=\"1\"/></ROOT>\n");
    write_text_checked(osc1, "/spat/serv car 0 0 1 0\n");
    write_text_checked(osc2, "/spat/serv car 0 0 1 0\r\n");

    char err[256];
    char h1[VLC2SS_KERNEL_SHA256_HEX_SIZE], h2[VLC2SS_KERNEL_SHA256_HEX_SIZE];
    assert(vlc2ss_kernel_sha256_file(xml1, VLC2SS_KERNEL_HASH_XML_SEMANTIC, h1,
                                 err, sizeof(err)) == VLC_SUCCESS);
    assert(vlc2ss_kernel_sha256_file(xml2, VLC2SS_KERNEL_HASH_XML_SEMANTIC, h2,
                                 err, sizeof(err)) == VLC_SUCCESS);
    assert(!strcmp(h1, h2));
    assert(vlc2ss_kernel_sha256_file(osc1, VLC2SS_KERNEL_HASH_TEXT_LF, h1,
                                 err, sizeof(err)) == VLC_SUCCESS);
    assert(vlc2ss_kernel_sha256_file(osc2, VLC2SS_KERNEL_HASH_TEXT_LF, h2,
                                 err, sizeof(err)) == VLC_SUCCESS);
    assert(!strcmp(h1, h2));

    free(root);
    free(xml1);
    free(xml2);
    free(osc1);
    free(osc2);
}

static void test_active_profile_loads_route_fields(void)
{
    char *root = make_temp_root();
    char *profile_path = path2(root, "active-profile.json");
    write_text_checked(profile_path,
        "{\n"
        "  \"schema_version\" : 1,\n"
        "  \"renderer_id\" : \"auto\",\n"
        "  \"renderer_mode\" : \"equal_mono_31\",\n"
        "  \"production_coreaudio_device_uid\" : \"coreaudio-prod-a\",\n"
        "  \"production_coreaudio_device_name_snapshot\" : \"Sonic Sphere Bridge\",\n"
        "  \"production_output_channel_start\" : 0,\n"
        "  \"production_output_channel_count\" : 31,\n"
        "  \"monitor_enabled\" : true,\n"
        "  \"monitor_coreaudio_device_uid\" : \"coreaudio-monitor-a\",\n"
        "  \"monitor_coreaudio_device_name_snapshot\" : \"Studio Monitor\",\n"
        "  \"monitor_output_channel_start\" : 0,\n"
        "  \"monitor_output_channel_count\" : 2,\n"
        "  \"monitor_downmix_policy\" : \"dolby-loro-minus3db-v1\",\n"
        "  \"sample_rate_policy\" : \"follow-vlc\",\n"
        "  \"buffer_policy\" : \"vlc-default\",\n"
        "  \"fallback_policy\" : \"fail-closed\",\n"
        "  \"telemetry_enabled\" : true\n"
        "}\n");

    vlc2ss_active_profile_t profile;
    assert(vlc2ss_active_profile_Load(profile_path, &profile) == VLC_SUCCESS);
    assert(profile.schema_version == 1);
    assert(!strcmp(profile.renderer_mode, "equal_mono_31"));
    assert(!strcmp(profile.production_coreaudio_device_uid, "coreaudio-prod-a"));
    assert(!strcmp(profile.production_coreaudio_device_name_snapshot,
                   "Sonic Sphere Bridge"));
    assert(profile.production_output_channel_start == 0);
    assert(profile.production_output_channel_count == 31);
    assert(profile.monitor_enabled);
    assert(!strcmp(profile.monitor_coreaudio_device_name_snapshot,
                   "Studio Monitor"));
    assert(profile.monitor_output_channel_count == 2);
    vlc2ss_active_profile_Clean(&profile);

    free(profile_path);
    free(root);
}

static void test_active_profile_defaults_and_schema_guard(void)
{
    char *root = make_temp_root();
    char *profile_path = path2(root, "active-profile.json");
    write_text_checked(profile_path, "{\"schema_version\":1}\n");

    vlc2ss_active_profile_t profile;
    assert(vlc2ss_active_profile_Load(profile_path, &profile) == VLC_SUCCESS);
    assert(!strcmp(profile.renderer_id, "auto"));
    assert(!strcmp(profile.production_coreaudio_device_uid, "not-set"));
    assert(profile.production_output_channel_count == 31);
    assert(profile.monitor_enabled);
    assert(profile.monitor_output_channel_count == 2);
    assert(!strcmp(profile.monitor_downmix_policy,
                   "dolby-loro-minus3db-v1"));
    vlc2ss_active_profile_Clean(&profile);

    write_text_checked(profile_path, "{\"schema_version\":99}\n");
    assert(vlc2ss_active_profile_Load(profile_path, &profile) != VLC_SUCCESS);
    free(profile_path);
    free(root);
}

static void test_active_profile_route_contract_validation(void)
{
    vlc2ss_active_profile_t profile;
    char error[128];
    assert(vlc2ss_active_profile_InitDefaults(&profile) == VLC_SUCCESS);

    assert(vlc2ss_active_profile_ValidateRouteContract(&profile, error,
                                                       sizeof(error))
           == VLC_SUCCESS);
    assert(error[0] == '\0');

    free(profile.production_coreaudio_device_uid);
    profile.production_coreaudio_device_uid = strdup("system-default");
    assert(profile.production_coreaudio_device_uid != NULL);
    assert(vlc2ss_active_profile_ValidateRouteContract(&profile, error,
                                                       sizeof(error))
           != VLC_SUCCESS);
    assert(!strcmp(error, "production_monitor_channel_overlap"));

    profile.monitor_output_channel_start = 31;
    assert(vlc2ss_active_profile_ValidateRouteContract(&profile, error,
                                                       sizeof(error))
           == VLC_SUCCESS);
    assert(error[0] == '\0');

    profile.monitor_output_channel_start = 0;
    free(profile.monitor_coreaudio_device_uid);
    profile.monitor_coreaudio_device_uid = strdup("monitor-device-a");
    assert(profile.monitor_coreaudio_device_uid != NULL);
    assert(vlc2ss_active_profile_ValidateRouteContract(&profile, error,
                                                       sizeof(error))
           == VLC_SUCCESS);

    profile.monitor_output_channel_count = 0;
    assert(vlc2ss_active_profile_ValidateRouteContract(&profile, error,
                                                       sizeof(error))
           != VLC_SUCCESS);
    assert(!strcmp(error, "invalid_monitor_range"));

    profile.production_output_channel_count = 0;
    assert(vlc2ss_active_profile_ValidateRouteContract(&profile, error,
                                                       sizeof(error))
           != VLC_SUCCESS);
    assert(!strcmp(error, "invalid_production_range"));

    vlc2ss_active_profile_Clean(&profile);

    char *root = make_temp_root();
    char *profile_path = path2(root, "active-profile.json");
    write_text_checked(profile_path,
        "{\n"
        "  \"schema_version\" : 1,\n"
        "  \"production_coreaudio_device_uid\" : \"same-device\",\n"
        "  \"production_output_channel_start\" : 0,\n"
        "  \"production_output_channel_count\" : 31,\n"
        "  \"monitor_enabled\" : true,\n"
        "  \"monitor_coreaudio_device_uid\" : \"same-device\",\n"
        "  \"monitor_output_channel_start\" : 0,\n"
        "  \"monitor_output_channel_count\" : 2\n"
        "}\n");
    assert(vlc2ss_active_profile_Load(profile_path, &profile) != VLC_SUCCESS);
    free(profile_path);
    free(root);
}

static void test_route_test_validation(void)
{
    vlc2ss_route_test_config_t cfg = {
        .backend_name = "null",
        .output_channels = 31,
        .production_channel_start = 0,
        .production_channel_count = 31,
        .monitor_enabled = false,
        .monitor_physical_output_enabled = false,
        .monitor_stream_open = false,
        .monitor_operator_approved = false,
        .monitor_channel_start = 0,
        .monitor_channel_count = 2,
    };
    vlc2ss_route_test_result_t result;

    assert(vlc2ss_route_test_validate(&cfg, "production_1", &result)
           == VLC_SUCCESS);
    assert(!strcmp(result.target, "production_1"));
    assert(!strcmp(result.route, "production"));
    assert(!strcmp(result.expected_route, "production_single_output"));
    assert(!strcmp(result.state, "validation_only"));
    assert(!strcmp(result.result, "not_run"));
    assert(!strcmp(result.message, "preview_backend_no_physical_proof"));
    assert(result.channel_index == 0);
    assert(result.channel_start == 0);
    assert(result.channel_count == 1);
    assert(result.start_time_unix_ms == 0);
    assert(result.stop_time_unix_ms == 0);
    assert(result.low_level);
    assert(result.operator_gate_required);
    assert(!result.operator_approved);
    assert(!result.physical_proof);

    assert(vlc2ss_route_test_validate(&cfg, "production_31", &result)
           == VLC_SUCCESS);
    assert(!strcmp(result.expected_route, "production_single_output"));
    assert(result.channel_index == 30);
    assert(result.channel_start == 30);
    assert(result.channel_count == 1);

    assert(vlc2ss_route_test_validate(&cfg,
                                      "production_all_spatial_low",
                                      &result) == VLC_SUCCESS);
    assert(!strcmp(result.expected_route,
                   "production_outputs_1_30_low_level"));
    assert(result.channel_index == 0);
    assert(result.channel_start == 0);
    assert(result.channel_count == 30);
    assert(result.low_level);
    assert(result.operator_gate_required);
    assert(!result.operator_approved);
    assert(!result.physical_proof);

    assert(vlc2ss_route_test_validate(&cfg, "production_sub_lfe", &result)
           == VLC_SUCCESS);
    assert(!strcmp(result.expected_route, "production_output_31_sub_lfe"));
    assert(result.channel_index == 30);
    assert(result.channel_start == 30);
    assert(result.channel_count == 1);
    assert(!result.physical_proof);

    assert(vlc2ss_route_test_validate(&cfg, "monitor_lr", &result)
           == VLC_SUCCESS);
    assert(!strcmp(result.route, "monitor"));
    assert(!strcmp(result.expected_route, "monitor_left_right"));
    assert(!strcmp(result.state, "unavailable"));
    assert(!strcmp(result.result, "not_run"));
    assert(!strcmp(result.message, "monitor_disabled"));
    assert(result.channel_index == 0);
    assert(result.channel_start == 0);
    assert(result.channel_count == 0);
    assert(result.low_level);
    assert(result.operator_gate_required);
    assert(!result.operator_approved);
    assert(!result.physical_proof);

    cfg.monitor_enabled = true;
    cfg.monitor_channel_start = 4;
    assert(vlc2ss_route_test_validate(&cfg, "monitor_lr", &result)
           == VLC_SUCCESS);
    assert(!strcmp(result.state, "validation_only"));
    assert(!strcmp(result.message, "monitor_preview_only_no_physical_backend"));
    assert(result.channel_index == 4);
    assert(result.channel_start == 4);
    assert(result.channel_count == 2);
    assert(!result.physical_proof);

    cfg.monitor_physical_output_enabled = true;
    assert(vlc2ss_route_test_validate(&cfg, "monitor_lr", &result)
           == VLC_SUCCESS);
    assert(!strcmp(result.state, "unavailable"));
    assert(!strcmp(result.message, "monitor_stream_not_open"));
    assert(result.channel_start == 4);
    assert(result.channel_count == 2);
    assert(!result.operator_approved);
    assert(!result.physical_proof);

    cfg.monitor_stream_open = true;
    assert(vlc2ss_route_test_validate(&cfg, "monitor_lr", &result)
           == VLC_SUCCESS);
    assert(!strcmp(result.state, "operator_gated"));
    assert(!strcmp(result.message,
                   "monitor_route_test_operator_approval_required"));
    assert(!result.operator_approved);
    assert(!result.physical_proof);

    cfg.monitor_operator_approved = true;
    assert(vlc2ss_route_test_validate(&cfg, "monitor_lr", &result)
           == VLC_SUCCESS);
    assert(!strcmp(result.state, "ready_to_play"));
    assert(!strcmp(result.message, "monitor_route_test_ready"));
    assert(result.operator_approved);
    assert(!result.physical_proof);

    cfg.production_channel_count = 30;
    assert(vlc2ss_route_test_validate(&cfg, "production_31", &result)
           == VLC_SUCCESS);
    assert(!strcmp(result.state, "unavailable"));
    assert(!strcmp(result.message, "target_outside_production_range"));

    assert(vlc2ss_route_test_validate(&cfg, "production_32", &result)
           != VLC_SUCCESS);
}

static void test_coreaudio_probe_validation(void)
{
    vlc2ss_coreaudio_probe_request_t request = {
        .route_name = "production",
        .device_uid = "coreaudio-prod-a",
        .device_name_snapshot = "Production Device",
        .channel_start = 0,
        .channel_count = 31,
        .required_output_channels = 31,
        .sample_rate = 48000,
    };
    vlc2ss_coreaudio_probe_result_t result;

    assert(vlc2ss_coreaudio_probe_validate_facts(&request, NULL, &result)
           == VLC_SUCCESS);
    assert(!result.ready);
    assert(!result.physical_proof);
    assert(!strcmp(result.state, "unavailable"));
    assert(!strcmp(result.message, "device_not_found"));

    request.device_uid = "not-set";
    assert(vlc2ss_coreaudio_probe_validate_facts(&request, NULL, &result)
           == VLC_SUCCESS);
    assert(!result.ready);
    assert(!strcmp(result.state, "not_ready"));
    assert(!strcmp(result.message, "device_uid_missing"));
    request.device_uid = "coreaudio-prod-a";

    vlc2ss_coreaudio_device_facts_t facts = {
        .found = true,
        .uid = "coreaudio-prod-a",
        .name = "Production Device",
        .output_channels = 2,
        .output_buffer_count = 1,
        .max_channels_per_buffer = 2,
        .nominal_sample_rate = 48000.0,
    };
    assert(vlc2ss_coreaudio_probe_validate_facts(&request, &facts, &result)
           == VLC_SUCCESS);
    assert(!result.ready);
    assert(!strcmp(result.state, "not_ready"));
    assert(!strcmp(result.message, "insufficient_output_channels"));
    assert(result.output_channels == 2);

    facts.output_channels = 31;
    facts.max_channels_per_buffer = 31;
    facts.nominal_sample_rate = 0.0;
    assert(vlc2ss_coreaudio_probe_validate_facts(&request, &facts, &result)
           == VLC_SUCCESS);
    assert(!result.ready);
    assert(!strcmp(result.message, "sample_rate_unproven"));

    facts.output_channels = 64;
    facts.max_channels_per_buffer = 64;
    facts.nominal_sample_rate = 48000.0;
    request.channel_start = 34;
    assert(vlc2ss_coreaudio_probe_validate_facts(&request, &facts, &result)
           == VLC_SUCCESS);
    assert(!result.ready);
    assert(!strcmp(result.message, "invalid_channel_range"));

    request.channel_start = 0;
    request.channel_count = 30;
    assert(vlc2ss_coreaudio_probe_validate_facts(&request, &facts, &result)
           == VLC_SUCCESS);
    assert(!result.ready);
    assert(!strcmp(result.message, "production_count_below_required"));

    request.channel_count = 31;
    facts.output_buffer_count = 0;
    facts.max_channels_per_buffer = 0;
    assert(vlc2ss_coreaudio_probe_validate_facts(&request, &facts, &result)
           == VLC_SUCCESS);
    assert(!result.ready);
    assert(!result.format_facts_ready);
    assert(!strcmp(result.message, "output_stream_config_unproven"));

    facts.output_buffer_count = 2;
    facts.max_channels_per_buffer = 32;
    facts.nominal_sample_rate = 44100.0;
    assert(vlc2ss_coreaudio_probe_validate_facts(&request, &facts, &result)
           == VLC_SUCCESS);
    assert(!result.ready);
    assert(!result.sample_rate_match);
    assert(!result.format_facts_ready);
    assert(!strcmp(result.message, "sample_rate_mismatch"));

    facts.nominal_sample_rate = 48000.0;
    request.channel_count = 31;
    assert(vlc2ss_coreaudio_probe_validate_facts(&request, &facts, &result)
           == VLC_SUCCESS);
    assert(result.ready);
    assert(result.sample_rate_match);
    assert(result.format_facts_ready);
    assert(!result.physical_proof);
    assert(!strcmp(result.state, "ready"));
    assert(!strcmp(result.message, "coreaudio_capability_ok"));
    assert(!strcmp(result.device_uid, "coreaudio-prod-a"));
    assert(!strcmp(result.device_name_snapshot, "Production Device"));
    assert(!strcmp(result.device_name, "Production Device"));
    assert(result.name_snapshot_match);
    assert(result.output_channels == 64);
    assert(result.output_buffer_count == 2);
    assert(result.max_channels_per_buffer == 32);
    assert(result.nominal_sample_rate == 48000.0);

    facts.name = "Production Device Renamed";
    assert(vlc2ss_coreaudio_probe_validate_facts(&request, &facts, &result)
           == VLC_SUCCESS);
    assert(result.ready);
    assert(!result.name_snapshot_match);
    assert(!strcmp(result.device_name_snapshot, "Production Device"));
    assert(!strcmp(result.device_name, "Production Device Renamed"));
    facts.name = "Production Device";

    request = (vlc2ss_coreaudio_probe_request_t) {
        .route_name = "monitor",
        .device_uid = "coreaudio-monitor-a",
        .device_name_snapshot = "Monitor Device",
        .channel_start = 0,
        .channel_count = 2,
        .required_output_channels = 2,
        .sample_rate = 48000,
    };
    facts = (vlc2ss_coreaudio_device_facts_t) {
        .found = true,
        .uid = "coreaudio-monitor-a",
        .name = "Monitor Device",
        .output_channels = 2,
        .output_buffer_count = 1,
        .max_channels_per_buffer = 2,
        .nominal_sample_rate = 48000.0,
    };
    assert(vlc2ss_coreaudio_probe_validate_facts(&request, &facts, &result)
           == VLC_SUCCESS);
    assert(result.ready);
    assert(!strcmp(result.state, "ready"));
    assert(!strcmp(result.message, "coreaudio_capability_ok"));
    assert(!strcmp(result.device_uid, "coreaudio-monitor-a"));
    assert(result.output_channels == 2);
    assert(result.output_buffer_count == 1);
    assert(result.max_channels_per_buffer == 2);

    request.channel_count = 1;
    assert(vlc2ss_coreaudio_probe_validate_facts(&request, &facts, &result)
           == VLC_SUCCESS);
    assert(!result.ready);
    assert(!strcmp(result.message, "monitor_count_below_required"));
}

static void test_coreaudio_writer_plan(void)
{
    vlc2ss_backend_config_t cfg = {
        .backend_name = "coreaudio",
        .sample_rate = 48000,
        .channels = VLC2SS_OUTPUT_CHANNELS,
        .max_block_frames = 64,
        .production_channel_start = 0,
        .production_channel_count = VLC2SS_OUTPUT_CHANNELS,
        .production_coreaudio_device_uid = "coreaudio-prod-a",
        .production_coreaudio_device_name_snapshot = "Production Device",
    };
    vlc2ss_coreaudio_probe_result_t probe = {
        .ready = false,
        .format_facts_ready = true,
        .sample_rate_match = true,
        .output_buffer_count = 1,
        .max_channels_per_buffer = VLC2SS_OUTPUT_CHANNELS,
        .nominal_sample_rate = 48000.0,
        .channel_start = 0,
        .channel_count = VLC2SS_OUTPUT_CHANNELS,
    };
    snprintf(probe.device_uid, sizeof(probe.device_uid), "%s",
             "coreaudio-prod-a");
    snprintf(probe.device_name, sizeof(probe.device_name), "%s",
             "Production Device");
    vlc2ss_coreaudio_writer_plan_t plan;

    assert(vlc2ss_coreaudio_writer_plan(&cfg, &probe, &plan)
           == VLC_SUCCESS);
    assert(!plan.ready);
    assert(plan.dry_run_only);
    assert(!plan.physical_proof);
    assert(!strcmp(plan.message, "probe_not_ready"));

    probe.ready = true;
    cfg.channels = 30;
    assert(vlc2ss_coreaudio_writer_plan(&cfg, &probe, &plan)
           == VLC_SUCCESS);
    assert(!plan.ready);
    assert(!strcmp(plan.message, "invalid_coreaudio_writer_config"));

    cfg.channels = VLC2SS_OUTPUT_CHANNELS;
    probe.channel_start = 1;
    assert(vlc2ss_coreaudio_writer_plan(&cfg, &probe, &plan)
           == VLC_SUCCESS);
    assert(!plan.ready);
    assert(!strcmp(plan.message, "coreaudio_route_contract_mismatch"));

    probe.channel_start = 0;
    assert(vlc2ss_coreaudio_writer_plan(&cfg, &probe, &plan)
           == VLC_SUCCESS);
    assert(plan.ready);
    assert(plan.dry_run_only);
    assert(!plan.physical_proof);
    assert(!strcmp(plan.state, "ready"));
    assert(!strcmp(plan.message, "coreaudio_writer_plan_ready"));
    assert(plan.sample_rate == 48000);
    assert(plan.channel_start == 0);
    assert(plan.channel_count == VLC2SS_OUTPUT_CHANNELS);
    assert(plan.max_block_frames == 64);
    assert(plan.bytes_per_frame == VLC2SS_OUTPUT_CHANNELS * sizeof(float));
    assert(!strcmp(plan.device_uid, "coreaudio-prod-a"));
    assert(plan.output_buffer_count == 1);
    assert(plan.max_channels_per_buffer == VLC2SS_OUTPUT_CHANNELS);
    assert(plan.nominal_sample_rate == 48000.0);
}

static void test_coreaudio_writer_adapter_prepare(void)
{
    vlc2ss_coreaudio_writer_plan_t plan = {
        .ready = false,
        .dry_run_only = true,
        .physical_proof = false,
        .sample_rate = 48000,
        .channel_start = 0,
        .channel_count = VLC2SS_OUTPUT_CHANNELS,
        .max_block_frames = 64,
        .bytes_per_frame = VLC2SS_OUTPUT_CHANNELS * sizeof(float),
        .output_buffer_count = 1,
        .max_channels_per_buffer = VLC2SS_OUTPUT_CHANNELS,
        .nominal_sample_rate = 48000.0,
    };
    snprintf(plan.device_uid, sizeof(plan.device_uid), "%s",
             "coreaudio-prod-a");
    snprintf(plan.device_name, sizeof(plan.device_name), "%s",
             "Production Device");
    vlc2ss_coreaudio_writer_adapter_t adapter;

    assert(vlc2ss_coreaudio_writer_prepare_adapter(&plan, &adapter)
           == VLC_SUCCESS);
    assert(!adapter.ready);
    assert(adapter.dry_run_only);
    assert(!adapter.physical_proof);
    assert(!adapter.stream_open);
    assert(!strcmp(adapter.message, "writer_plan_not_ready"));

    plan.ready = true;
    assert(vlc2ss_coreaudio_writer_prepare_adapter(&plan, &adapter)
           == VLC_SUCCESS);
    assert(adapter.ready);
    assert(adapter.dry_run_only);
    assert(!adapter.physical_proof);
    assert(!adapter.stream_open);
    assert(!strcmp(adapter.state, "prepared"));
    assert(!strcmp(adapter.message, "coreaudio_writer_adapter_prepared"));
    assert(adapter.sample_rate == 48000);
    assert(adapter.channel_start == 0);
    assert(adapter.channel_count == VLC2SS_OUTPUT_CHANNELS);
    assert(adapter.max_block_frames == 64);
    assert(adapter.bytes_per_frame == VLC2SS_OUTPUT_CHANNELS * sizeof(float));
    assert(adapter.max_block_bytes ==
           64 * VLC2SS_OUTPUT_CHANNELS * sizeof(float));
    assert(adapter.frames_per_packet == 1);
    assert(adapter.bytes_per_packet == adapter.bytes_per_frame);
    assert(adapter.channels_per_frame == VLC2SS_OUTPUT_CHANNELS);
    assert(adapter.bits_per_channel == 32);
    assert(adapter.output_buffer_count == 1);
    assert(adapter.max_channels_per_buffer == VLC2SS_OUTPUT_CHANNELS);
    assert(adapter.nominal_sample_rate == 48000.0);
    assert(!strcmp(adapter.device_uid, "coreaudio-prod-a"));
#ifdef __APPLE__
    assert(adapter.format_id == kAudioFormatLinearPCM);
    assert(adapter.format_flags & kAudioFormatFlagIsFloat);
    assert(adapter.format_flags & kAudioFormatFlagIsPacked);
    assert(!(adapter.format_flags & kAudioFormatFlagIsNonInterleaved));
    assert(adapter.stream_format.mSampleRate == 48000.0);
    assert(adapter.stream_format.mFormatID == kAudioFormatLinearPCM);
    assert(adapter.stream_format.mFormatFlags == adapter.format_flags);
    assert(adapter.stream_format.mBytesPerPacket ==
           adapter.bytes_per_packet);
    assert(adapter.stream_format.mFramesPerPacket ==
           adapter.frames_per_packet);
    assert(adapter.stream_format.mBytesPerFrame ==
           adapter.bytes_per_frame);
    assert(adapter.stream_format.mChannelsPerFrame ==
           adapter.channels_per_frame);
    assert(adapter.stream_format.mBitsPerChannel ==
           adapter.bits_per_channel);
#endif

    plan.bytes_per_frame = 0;
    assert(vlc2ss_coreaudio_writer_prepare_adapter(&plan, &adapter)
           == VLC_SUCCESS);
    assert(!adapter.ready);
    assert(!strcmp(adapter.message, "invalid_coreaudio_writer_plan"));
}

static void test_coreaudio_writer_runtime_guard(void)
{
    vlc2ss_coreaudio_writer_adapter_t adapter = {
        .ready = false,
        .dry_run_only = true,
        .physical_proof = false,
        .stream_open = false,
        .channel_count = VLC2SS_OUTPUT_CHANNELS,
        .max_block_frames = 64,
        .bytes_per_frame = VLC2SS_OUTPUT_CHANNELS * sizeof(float),
        .max_block_bytes = 64 * VLC2SS_OUTPUT_CHANNELS * sizeof(float),
        .output_buffer_count = 1,
        .max_channels_per_buffer = VLC2SS_OUTPUT_CHANNELS,
        .nominal_sample_rate = 48000.0,
    };
    snprintf(adapter.device_uid, sizeof(adapter.device_uid), "%s",
             "coreaudio-prod-a");
    snprintf(adapter.device_name, sizeof(adapter.device_name), "%s",
             "Production Device");
    vlc2ss_coreaudio_writer_runtime_t runtime;

    assert(vlc2ss_coreaudio_writer_prepare_runtime(&adapter, &runtime)
           == VLC_SUCCESS);
    assert(!runtime.ready);
    assert(!runtime.callback_ready);
    assert(runtime.dry_run_only);
    assert(!runtime.physical_proof);
    assert(!runtime.stream_open);
    assert(!strcmp(runtime.message, "writer_adapter_not_ready"));

    adapter.ready = true;
    assert(vlc2ss_coreaudio_writer_prepare_runtime(&adapter, &runtime)
           == VLC_SUCCESS);
    assert(runtime.ready);
    assert(runtime.callback_ready);
    assert(runtime.dry_run_only);
    assert(!runtime.physical_proof);
    assert(!runtime.stream_open);
    assert(!runtime.start_requested);
    assert(!strcmp(runtime.state, "prepared"));
    assert(!strcmp(runtime.message, "coreaudio_writer_runtime_prepared"));
    assert(runtime.channel_start == 0);
    assert(runtime.channel_count == VLC2SS_OUTPUT_CHANNELS);
    assert(runtime.max_block_frames == 64);
    assert(runtime.bytes_per_frame == VLC2SS_OUTPUT_CHANNELS * sizeof(float));
    assert(runtime.max_block_bytes ==
           64 * VLC2SS_OUTPUT_CHANNELS * sizeof(float));
    assert(runtime.output_buffer_count == 1);
    assert(runtime.max_channels_per_buffer == VLC2SS_OUTPUT_CHANNELS);
    assert(runtime.nominal_sample_rate == 48000.0);
    assert(!strcmp(runtime.device_uid, "coreaudio-prod-a"));

    assert(vlc2ss_coreaudio_writer_guarded_start(&runtime, false)
           == VLC_SUCCESS);
    assert(runtime.ready);
    assert(runtime.callback_ready);
    assert(!runtime.start_requested);
    assert(!runtime.stream_open);
    assert(!runtime.physical_proof);
    assert(!strcmp(runtime.state, "guarded"));
    assert(!strcmp(runtime.message, "coreaudio_writer_start_disabled"));

    float samples[128 * VLC2SS_OUTPUT_CHANNELS] = { 0 };
    vlc2ss_coreaudio_writer_callback_result_t callback;
    assert(vlc2ss_coreaudio_writer_dry_run_callback(&runtime, samples, 2,
                                                    &callback) == VLC_SUCCESS);
    assert(callback.accepted);
    assert(!callback.physical_proof);
    assert(callback.frames == 2);
    assert(callback.bytes ==
           2 * VLC2SS_OUTPUT_CHANNELS * sizeof(float));
    assert(!strcmp(callback.message, "coreaudio_writer_callback_dry_run"));
    assert(runtime.callback_count == 1);
    assert(runtime.accepted_frames == 2);
    assert(runtime.rejected_frames == 0);

    assert(vlc2ss_coreaudio_writer_dry_run_callback(&runtime, NULL, 1,
                                                    &callback) == VLC_SUCCESS);
    assert(!callback.accepted);
    assert(!strcmp(callback.message,
                   "coreaudio_writer_callback_missing_samples"));
    assert(runtime.rejected_frames == 1);

    assert(vlc2ss_coreaudio_writer_dry_run_callback(&runtime, samples, 65,
                                                    &callback) == VLC_SUCCESS);
    assert(!callback.accepted);
    assert(!strcmp(callback.message,
                   "coreaudio_writer_callback_block_too_large"));
    assert(runtime.rejected_frames == 66);

    assert(vlc2ss_coreaudio_writer_prepare_handoff(&runtime, 32)
           == VLC_SUCCESS);
    assert(!runtime.handoff_ready);
    assert(!strcmp(runtime.message, "coreaudio_handoff_capacity_too_small"));

    assert(vlc2ss_coreaudio_writer_prepare_handoff(&runtime, 128)
           == VLC_SUCCESS);
    assert(runtime.handoff_ready);
    assert(runtime.handoff_capacity_frames == 128);
    assert(runtime.handoff_available_frames == 0);
    assert(!strcmp(runtime.message, "coreaudio_writer_handoff_prepared"));

    for (unsigned frame = 0; frame < 4; ++frame) {
        for (unsigned channel = 0; channel < VLC2SS_OUTPUT_CHANNELS;
             ++channel) {
            samples[frame * VLC2SS_OUTPUT_CHANNELS + channel] =
                (float)(frame * 100 + channel);
        }
    }

    assert(vlc2ss_coreaudio_writer_write_handoff(&runtime, samples, 4)
           == VLC_SUCCESS);
    assert(runtime.handoff_write_count == 1);
    assert(runtime.handoff_available_frames == 4);
    assert(runtime.handoff_overrun_frames == 0);

    float callback_samples[3 * VLC2SS_OUTPUT_CHANNELS] = { 0 };
    assert(vlc2ss_coreaudio_writer_read_handoff_interleaved(
               &runtime, callback_samples, 2, &callback)
           == VLC_SUCCESS);
    assert(callback.accepted);
    assert(!callback.physical_proof);
    assert(callback.frames == 2);
    assert(callback.bytes ==
           2 * VLC2SS_OUTPUT_CHANNELS * sizeof(float));
    assert(!strcmp(callback.message,
                   "coreaudio_writer_handoff_callback"));
    for (unsigned i = 0; i < 2 * VLC2SS_OUTPUT_CHANNELS; ++i)
        assert(callback_samples[i] == samples[i]);
    assert(runtime.handoff_read_count == 1);
    assert(runtime.handoff_available_frames == 2);
    assert(runtime.callback_count == 2);
    assert(runtime.accepted_frames == 4);

    memset(callback_samples, 0xff, sizeof(callback_samples));
    assert(vlc2ss_coreaudio_writer_read_handoff_interleaved(
               &runtime, callback_samples, 3, &callback)
           == VLC_SUCCESS);
    assert(!callback.accepted);
    assert(!strcmp(callback.message, "coreaudio_writer_handoff_underrun"));
    assert(callback.bytes == 2 * VLC2SS_OUTPUT_CHANNELS * sizeof(float));
    for (unsigned i = 0; i < 2 * VLC2SS_OUTPUT_CHANNELS; ++i) {
        assert(callback_samples[i] ==
               samples[(2 * VLC2SS_OUTPUT_CHANNELS) + i]);
    }
    for (unsigned i = 2 * VLC2SS_OUTPUT_CHANNELS;
         i < 3 * VLC2SS_OUTPUT_CHANNELS; ++i) {
        assert(callback_samples[i] == 0.0f);
    }
    assert(runtime.handoff_read_count == 2);
    assert(runtime.handoff_underrun_frames == 1);
    assert(runtime.handoff_available_frames == 0);
    assert(runtime.callback_count == 3);
    assert(runtime.accepted_frames == 6);
    assert(runtime.rejected_frames == 67);

    assert(vlc2ss_coreaudio_writer_write_handoff(&runtime, samples, 128)
           == VLC_SUCCESS);
    assert(runtime.handoff_available_frames == 128);
    assert(vlc2ss_coreaudio_writer_write_handoff(&runtime, samples, 1)
           == VLC_SUCCESS);
    assert(runtime.handoff_overrun_frames == 1);
    assert(runtime.handoff_available_frames == 128);

    vlc2ss_coreaudio_writer_discard_handoff(&runtime);
    assert(runtime.handoff_available_frames == 0);

    assert(vlc2ss_coreaudio_writer_guarded_start(&runtime, true)
           == VLC_SUCCESS);
    assert(runtime.start_requested);
    assert(!runtime.stream_open);
    assert(!runtime.physical_proof);
    assert(!strcmp(runtime.message, "coreaudio_stream_device_not_found"));
    vlc2ss_coreaudio_writer_clean_runtime(&runtime);
    assert(!runtime.handoff_ready);
    assert(runtime.handoff_buffer == NULL);
}

static void test_coreaudio_backend_fail_closed(void)
{
    vlc2ss_backend_config_t cfg = {
        .backend_name = "coreaudio",
        .sample_rate = 48000,
        .channels = 31,
        .max_block_frames = 64,
        .production_coreaudio_device_uid =
            "vlc2ss-test-missing-coreaudio-device",
        .production_coreaudio_device_name_snapshot = "Missing Test Device",
        .production_channel_start = 0,
        .production_channel_count = 31,
        .coreaudio_output_enabled = false,
    };
    vlc2ss_backend_t *backend = NULL;
    assert(vlc2ss_backend_create(&cfg, &backend) == VLC_SUCCESS);
    assert(backend != NULL);
    vlc2ss_backend_diagnostics_t diagnostics;
    assert(vlc2ss_backend_get_diagnostics(backend, &diagnostics)
           == VLC_SUCCESS);
    assert(diagnostics.available);
    assert(diagnostics.dry_run);
    assert(!diagnostics.stream_open);
    assert(!strcmp(diagnostics.state, "guarded"));
    assert(!strcmp(diagnostics.message, "device_not_found") ||
           !strcmp(diagnostics.message, "coreaudio_stream_device_not_found") ||
           !strcmp(diagnostics.message, "coreaudio_probe_failed"));
    vlc2ss_backend_destroy(backend);
    backend = NULL;

    cfg.backend_name = "default";
    assert(vlc2ss_backend_create(&cfg, &backend) == VLC_SUCCESS);
    assert(backend != NULL);
    assert(vlc2ss_backend_get_diagnostics(backend, &diagnostics)
           == VLC_SUCCESS);
    assert(diagnostics.available);
    assert(diagnostics.dry_run);
    assert(!diagnostics.stream_open);
    assert(!strcmp(diagnostics.state, "guarded"));
    vlc2ss_backend_destroy(backend);
    backend = NULL;

    vlc2ss_coreaudio_probe_result_t probe = {
        .ready = false,
    };
    snprintf(probe.state, sizeof(probe.state), "%s", "not_ready");
    snprintf(probe.message, sizeof(probe.message), "%s",
             "insufficient_output_channels");
    vlc2ss_coreaudio_backend_plan_t plan;
    assert(vlc2ss_backend_coreaudio_plan_open(&cfg, &probe, &plan)
           == VLC_SUCCESS);
    assert(!plan.open_allowed);
    assert(plan.fail_closed);
    assert(!plan.physical_proof);
    assert(!strcmp(plan.state, "not_ready"));
    assert(!strcmp(plan.message, "insufficient_output_channels"));

    probe.ready = true;
    probe.format_facts_ready = true;
    probe.sample_rate_match = true;
    probe.output_buffer_count = 1;
    probe.output_channels = 64;
    probe.max_channels_per_buffer = VLC2SS_OUTPUT_CHANNELS;
    probe.nominal_sample_rate = 48000.0;
    probe.channel_start = cfg.production_channel_start;
    probe.channel_count = cfg.production_channel_count;
    snprintf(probe.device_uid, sizeof(probe.device_uid), "%s",
             cfg.production_coreaudio_device_uid);
    snprintf(probe.device_name, sizeof(probe.device_name), "%s",
             cfg.production_coreaudio_device_name_snapshot);
    snprintf(probe.state, sizeof(probe.state), "%s", "ready");
    snprintf(probe.message, sizeof(probe.message), "%s",
             "coreaudio_capability_ok");
    cfg.coreaudio_output_enabled = false;
    assert(vlc2ss_backend_coreaudio_plan_open(&cfg, &probe, &plan)
           == VLC_SUCCESS);
    assert(!plan.open_allowed);
    assert(plan.fail_closed);
    assert(!strcmp(plan.state, "not_ready"));
    assert(!strcmp(plan.message, "coreaudio_output_disabled"));

    cfg.coreaudio_output_enabled = true;
    probe.format_facts_ready = false;
    assert(vlc2ss_backend_coreaudio_plan_open(&cfg, &probe, &plan)
           == VLC_SUCCESS);
    assert(!plan.open_allowed);
    assert(plan.fail_closed);
    assert(!plan.writer_plan_ready);
    assert(!strcmp(plan.message, "coreaudio_format_facts_unproven"));

    probe.format_facts_ready = true;
    assert(vlc2ss_backend_coreaudio_plan_open(&cfg, &probe, &plan)
           == VLC_SUCCESS);
    assert(plan.open_allowed);
    assert(!plan.fail_closed);
    assert(plan.writer_plan_ready);
    assert(plan.writer_plan.ready);
    assert(plan.writer_adapter_ready);
    assert(plan.writer_adapter.ready);
    assert(!plan.writer_adapter.stream_open);
    assert(plan.writer_runtime_ready);
    assert(plan.writer_runtime.ready);
    assert(plan.writer_runtime.callback_ready);
    assert(!plan.writer_runtime.start_requested);
    assert(!plan.writer_runtime.stream_open);
    assert(!strcmp(plan.writer_runtime.message,
                   "coreaudio_writer_runtime_prepared"));
    assert(plan.writer_adapter.max_block_bytes ==
           cfg.max_block_frames * VLC2SS_OUTPUT_CHANNELS * sizeof(float));
    assert(plan.writer_plan.bytes_per_frame ==
           VLC2SS_OUTPUT_CHANNELS * sizeof(float));
    assert(plan.open_allowed);
    assert(!plan.fail_closed);
    assert(!strcmp(plan.state, "ready"));
    assert(!strcmp(plan.message, "coreaudio_stream_start_ready"));

    cfg.configured_latency_seconds = 0.023;
    vlc2ss_backend_t *dry_backend = NULL;
    assert(vlc2ss_backend_coreaudio_create_dry_run(&cfg, &probe,
                                                   &dry_backend)
           == VLC_SUCCESS);
    assert(dry_backend != NULL);

    double latency = -1.0;
    assert(vlc2ss_backend_get_latency(dry_backend, &latency) == VLC_SUCCESS);
    assert(latency == 0.023);
    assert(vlc2ss_backend_get_diagnostics(dry_backend, &diagnostics)
           == VLC_SUCCESS);
    assert(diagnostics.available);
    assert(diagnostics.dry_run);
    assert(!diagnostics.physical_proof);
    assert(!diagnostics.stream_open);
    assert(diagnostics.handoff_ready);
    assert(diagnostics.callback_ready);
    assert(diagnostics.handoff_capacity_frames == cfg.max_block_frames * 4);
    assert(diagnostics.handoff_available_frames == 0);
    assert(diagnostics.device_output_channels == 64);
    assert(diagnostics.device_output_buffer_count == 1);
    assert(diagnostics.device_max_channels_per_buffer ==
           VLC2SS_OUTPUT_CHANNELS);
    assert(diagnostics.configured_channel_start ==
           cfg.production_channel_start);
    assert(diagnostics.configured_channel_count ==
           cfg.production_channel_count);
    assert(diagnostics.device_nominal_sample_rate == 48000.0);
    assert(diagnostics.device_sample_rate_match);
    assert(diagnostics.device_format_facts_ready);
    assert(!strcmp(diagnostics.selected_device_uid,
                   cfg.production_coreaudio_device_uid));
    assert(!strcmp(diagnostics.name_snapshot,
                   cfg.production_coreaudio_device_name_snapshot));
    assert(!strcmp(diagnostics.actual_device_name,
                   cfg.production_coreaudio_device_name_snapshot));
    assert(diagnostics.handoff_write_count == 0);
    assert(diagnostics.handoff_read_count == 0);
    assert(diagnostics.handoff_overrun_frames == 0);
    assert(diagnostics.handoff_underrun_frames == 0);
    assert(diagnostics.callback_count == 0);
    assert(diagnostics.accepted_frames == 0);
    assert(diagnostics.rejected_frames == 0);
    assert(!strcmp(diagnostics.state, "guarded"));
    assert(!strcmp(diagnostics.message, "coreaudio_writer_start_disabled"));

    float dry_samples[4 * VLC2SS_OUTPUT_CHANNELS] = { 0 };
    assert(vlc2ss_backend_write_f32_interleaved(dry_backend, dry_samples, 4,
                                                0) == VLC_SUCCESS);
    assert(vlc2ss_backend_get_overrun_count(dry_backend) == 0);
    assert(vlc2ss_backend_get_diagnostics(dry_backend, &diagnostics)
           == VLC_SUCCESS);
    assert(diagnostics.handoff_available_frames == 4);
    assert(diagnostics.handoff_write_count == 1);
    assert(diagnostics.handoff_read_count == 0);
    assert(diagnostics.callback_count == 0);
    assert(vlc2ss_backend_flush(dry_backend) == VLC_SUCCESS);
    assert(vlc2ss_backend_get_diagnostics(dry_backend, &diagnostics)
           == VLC_SUCCESS);
    assert(diagnostics.handoff_available_frames == 0);
    assert(diagnostics.handoff_write_count == 1);
    assert(diagnostics.handoff_read_count == 1);
    assert(diagnostics.callback_count == 1);
    assert(diagnostics.accepted_frames == 4);
    assert(vlc2ss_backend_drain(dry_backend) == VLC_SUCCESS);
    assert(vlc2ss_backend_pause(dry_backend, true, 0) == VLC_SUCCESS);

    float too_many[257 * VLC2SS_OUTPUT_CHANNELS] = { 0 };
    assert(vlc2ss_backend_write_f32_interleaved(dry_backend, too_many, 257,
                                                0) == VLC_SUCCESS);
    assert(vlc2ss_backend_get_overrun_count(dry_backend) == 257);
    assert(vlc2ss_backend_get_diagnostics(dry_backend, &diagnostics)
           == VLC_SUCCESS);
    assert(diagnostics.handoff_available_frames == 0);
    assert(diagnostics.handoff_write_count == 1);
    assert(diagnostics.handoff_read_count == 1);
    assert(diagnostics.handoff_overrun_frames == 257);
    assert(diagnostics.handoff_underrun_frames == 0);
    assert(diagnostics.callback_count == 1);
    assert(diagnostics.accepted_frames == 4);
    assert(diagnostics.rejected_frames == 0);
    vlc2ss_backend_destroy(dry_backend);

    cfg.backend_name = "null";
    assert(vlc2ss_backend_create(&cfg, &backend) == VLC_SUCCESS);
    assert(backend != NULL);
    assert(vlc2ss_backend_get_diagnostics(backend, &diagnostics)
           == VLC_SUCCESS);
    assert(!diagnostics.available);
    vlc2ss_backend_destroy(backend);
}

static vlc2ss_monitor_backend_config_t monitor_backend_test_config(void)
{
    return (vlc2ss_monitor_backend_config_t) {
        .monitor_enabled = true,
        .physical_output_enabled = false,
        .monitor_coreaudio_device_uid = "monitor-device",
        .monitor_coreaudio_device_name_snapshot = "Monitor Device",
        .monitor_channel_start = 0,
        .monitor_channel_count = VLC2SS_MONITOR_CHANNELS,
        .production_coreaudio_device_uid = "production-device",
        .production_channel_start = 0,
        .production_channel_count = VLC2SS_OUTPUT_CHANNELS,
        .sample_rate = 48000,
        .max_block_frames = 64,
        .configured_latency_seconds = 0.010,
    };
}

static vlc2ss_coreaudio_probe_result_t monitor_backend_ready_probe(
    const vlc2ss_monitor_backend_config_t *config)
{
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
    vlc2ss_coreaudio_device_facts_t facts = {
        .found = true,
        .uid = "monitor-device",
        .name = "Monitor Device",
        .output_channels = 8,
        .output_buffer_count = 1,
        .max_channels_per_buffer = 8,
        .nominal_sample_rate = (double)config->sample_rate,
    };
    vlc2ss_coreaudio_probe_result_t probe;
    assert(vlc2ss_coreaudio_probe_validate_facts(&request, &facts, &probe)
           == VLC_SUCCESS);
    assert(probe.ready);
    return probe;
}

static void test_monitor_backend_prepare(void)
{
    vlc2ss_monitor_backend_config_t cfg = monitor_backend_test_config();
    vlc2ss_monitor_backend_t backend = { 0 };

    assert(vlc2ss_monitor_backend_prepare_from_probe(&cfg, NULL, &backend)
           == VLC_SUCCESS);
    assert(!backend.prepared);
    assert(!backend.physical_output_enabled);
    assert(!backend.stream_open);
    assert(!backend.physical_proof);
    assert(!strcmp(backend.route_state, "preview-only"));
    assert(backend.handoff_buffer == NULL);
    vlc2ss_monitor_backend_diagnostics_t diagnostics;
    vlc2ss_monitor_backend_get_diagnostics(&backend, &diagnostics);
    assert(diagnostics.available);
    assert(!diagnostics.physical_output_enabled);
    assert(!diagnostics.prepared);
    assert(!diagnostics.stream_open);
    assert(!strcmp(diagnostics.route_state, "preview-only"));
    assert(!strcmp(diagnostics.message, "monitor_physical_output_disabled"));
    vlc2ss_monitor_backend_discard_handoff(&backend);
    vlc2ss_monitor_backend_get_diagnostics(&backend, &diagnostics);
    assert(!diagnostics.prepared);
    assert(!diagnostics.handoff_ready);
    assert(diagnostics.handoff_available_frames == 0);

    cfg.physical_output_enabled = true;
    vlc2ss_coreaudio_probe_result_t probe =
        monitor_backend_ready_probe(&cfg);
    assert(vlc2ss_monitor_backend_prepare_from_probe(&cfg, &probe, &backend)
           == VLC_SUCCESS);
    assert(backend.prepared);
    assert(backend.physical_output_enabled);
    assert(!backend.stream_open);
    assert(!backend.physical_proof);
    assert(!strcmp(backend.route_state, "starting"));
    assert(!strcmp(backend.message, "monitor_backend_prepared"));
    assert(backend.handoff_capacity_frames >= cfg.max_block_frames * 2);
    assert(backend.handoff_buffer != NULL);
    assert(backend.callback_scratch != NULL);
    assert(backend.handoff_buffer[0] == 0.0f);

    const float monitor_frames[] = {
        0.10f, -0.10f,
        0.25f, -0.25f,
    };
    assert(vlc2ss_monitor_backend_push_rt(&backend, monitor_frames, 2)
           == VLC_SUCCESS);
    vlc2ss_monitor_backend_get_diagnostics(&backend, &diagnostics);
    assert(diagnostics.handoff_ready);
    assert(diagnostics.handoff_available_frames == 2);
    assert(diagnostics.handoff_write_count == 1);
    assert(diagnostics.handoff_overrun_frames == 0);

    float callback_frames[4] = { 0 };
    assert(vlc2ss_monitor_backend_read_interleaved_rt(&backend,
                                                      callback_frames, 1)
           == VLC_SUCCESS);
    assert(callback_frames[0] == 0.10f);
    assert(callback_frames[1] == -0.10f);
    vlc2ss_monitor_backend_get_diagnostics(&backend, &diagnostics);
    assert(diagnostics.handoff_available_frames == 1);
    assert(diagnostics.handoff_read_count == 1);
    assert(diagnostics.callback_count == 1);
    assert(diagnostics.accepted_frames == 1);

    memset(callback_frames, 0xff, sizeof(callback_frames));
    assert(vlc2ss_monitor_backend_read_interleaved_rt(&backend,
                                                      callback_frames, 2)
           != VLC_SUCCESS);
    assert(callback_frames[0] == 0.25f);
    assert(callback_frames[1] == -0.25f);
    assert(callback_frames[2] == 0.0f);
    assert(callback_frames[3] == 0.0f);
    vlc2ss_monitor_backend_get_diagnostics(&backend, &diagnostics);
    assert(diagnostics.handoff_available_frames == 0);
    assert(diagnostics.handoff_read_count == 2);
    assert(diagnostics.handoff_underrun_frames == 1);
    assert(diagnostics.callback_count == 2);
    assert(diagnostics.accepted_frames == 2);
    assert(diagnostics.rejected_frames == 1);

    const float discard_frame[] = { 0.5f, -0.5f };
    assert(vlc2ss_monitor_backend_push_rt(&backend, discard_frame, 1)
           == VLC_SUCCESS);
    vlc2ss_monitor_backend_get_diagnostics(&backend, &diagnostics);
    assert(diagnostics.handoff_available_frames == 1);
    vlc2ss_monitor_backend_discard_handoff(&backend);
    vlc2ss_monitor_backend_get_diagnostics(&backend, &diagnostics);
    assert(diagnostics.handoff_available_frames == 0);

    assert(vlc2ss_monitor_backend_start(&backend) == VLC_SUCCESS);
    assert(!backend.stream_open);
    assert(!backend.physical_proof);
    assert(!strcmp(backend.route_state, "failed"));
#ifdef __APPLE__
    assert(!strcmp(backend.message, "monitor_coreaudio_device_not_found"));
#else
    assert(!strcmp(backend.message, "monitor_coreaudio_stream_unsupported"));
#endif
    vlc2ss_monitor_backend_clean(&backend);
    assert(backend.handoff_buffer == NULL);
    assert(backend.callback_scratch == NULL);

    cfg.monitor_channel_count = 1;
    assert(vlc2ss_monitor_backend_prepare_from_probe(&cfg, &probe, &backend)
           == VLC_SUCCESS);
    assert(!backend.prepared);
    assert(!strcmp(backend.route_state, "failed"));
    assert(!strcmp(backend.message, "invalid_monitor_range"));

    cfg = monitor_backend_test_config();
    cfg.physical_output_enabled = true;
    cfg.production_coreaudio_device_uid = "monitor-device";
    cfg.production_channel_start = 0;
    cfg.production_channel_count = 4;
    cfg.monitor_channel_start = 1;
    cfg.monitor_channel_count = 2;
    probe = monitor_backend_ready_probe(&cfg);
    assert(vlc2ss_monitor_backend_prepare_from_probe(&cfg, &probe, &backend)
           == VLC_SUCCESS);
    assert(!backend.prepared);
    assert(!strcmp(backend.route_state, "failed"));
    assert(!strcmp(backend.message, "monitor_production_range_overlap"));

    cfg.production_channel_start = 4;
    cfg.production_channel_count = 4;
    assert(vlc2ss_monitor_backend_prepare_from_probe(&cfg, &probe, &backend)
           == VLC_SUCCESS);
    assert(backend.prepared);
    assert(!strcmp(backend.route_state, "starting"));
    vlc2ss_monitor_backend_clean(&backend);

    cfg = monitor_backend_test_config();
    cfg.physical_output_enabled = true;
    cfg.max_block_frames = 2;
    cfg.configured_latency_seconds = 0.0;
    probe = monitor_backend_ready_probe(&cfg);
    assert(vlc2ss_monitor_backend_prepare_from_probe(&cfg, &probe, &backend)
           == VLC_SUCCESS);
    assert(backend.handoff_capacity_frames == 8);
    float fill[8 * VLC2SS_MONITOR_CHANNELS] = { 0 };
    assert(vlc2ss_monitor_backend_push_rt(&backend, fill, 8)
           == VLC_SUCCESS);
    assert(vlc2ss_monitor_backend_push_rt(&backend, fill, 1)
           != VLC_SUCCESS);
    vlc2ss_monitor_backend_get_diagnostics(&backend, &diagnostics);
    assert(diagnostics.handoff_available_frames == 8);
    assert(diagnostics.handoff_write_count == 1);
    assert(diagnostics.handoff_overrun_frames == 1);
    assert(diagnostics.rejected_frames == 1);
    vlc2ss_monitor_backend_clean(&backend);
}

typedef struct {
    vlc2ss_monitor_backend_t *backend;
    atomic_bool stop;
} monitor_route_test_consumer_t;

static void *monitor_route_test_consumer(void *opaque)
{
    monitor_route_test_consumer_t *ctx = opaque;
    float scratch[64 * VLC2SS_MONITOR_CHANNELS];
    vlc_tick_t delay = VLC_TICK_FROM_MS(20);
    while (!atomic_load_explicit(&ctx->stop, memory_order_acquire)) {
        (void)vlc2ss_monitor_backend_read_interleaved_rt(
            ctx->backend, scratch, 64);
        vlc_tick_sleep(delay);
    }
    return NULL;
}

static void test_monitor_backend_route_test(void)
{
    vlc2ss_monitor_backend_config_t cfg = monitor_backend_test_config();
    cfg.physical_output_enabled = true;
    cfg.sample_rate = 1000;
    cfg.max_block_frames = 256;
    cfg.configured_latency_seconds = 0.0;

    vlc2ss_coreaudio_probe_result_t probe =
        monitor_backend_ready_probe(&cfg);
    vlc2ss_monitor_backend_t backend = { 0 };
    assert(vlc2ss_monitor_backend_prepare_from_probe(&cfg, &probe, &backend)
           == VLC_SUCCESS);
    assert(backend.prepared);
    backend.stream_open = true;
    backend.callback_ready = true;

    vlc2ss_route_test_config_t route_cfg = {
        .backend_name = "coreaudio",
        .output_channels = VLC2SS_OUTPUT_CHANNELS,
        .production_channel_start = 0,
        .production_channel_count = VLC2SS_OUTPUT_CHANNELS,
        .monitor_enabled = true,
        .monitor_physical_output_enabled = true,
        .monitor_stream_open = true,
        .monitor_operator_approved = true,
        .monitor_channel_start = cfg.monitor_channel_start,
        .monitor_channel_count = cfg.monitor_channel_count,
    };
    vlc2ss_route_test_result_t result;
    assert(vlc2ss_route_test_validate(&route_cfg, "monitor_lr", &result)
           == VLC_SUCCESS);
    assert(!strcmp(result.state, "ready_to_play"));
    assert(result.operator_approved);

    monitor_route_test_consumer_t consumer = {
        .backend = &backend,
    };
    atomic_init(&consumer.stop, false);
    vlc_thread_t consumer_thread;
    assert(vlc_clone(&consumer_thread, monitor_route_test_consumer,
                     &consumer, VLC_THREAD_PRIORITY_LOW) == 0);
    assert(vlc2ss_monitor_backend_play_route_test(&backend, cfg.sample_rate,
                                                  &result) == VLC_SUCCESS);
    atomic_store_explicit(&consumer.stop, true, memory_order_release);
    vlc_join(consumer_thread, NULL);
    assert(!strcmp(result.state, "played"));
    assert(!strcmp(result.result, "played"));
    assert(!strcmp(result.message, "monitor_route_test_played"));
    assert(result.start_time_unix_ms > 0);
    assert(result.stop_time_unix_ms >= result.start_time_unix_ms);
    assert(result.physical_proof);
    assert(backend.physical_proof);
    vlc2ss_monitor_backend_diagnostics_t diagnostics;
    vlc2ss_monitor_backend_get_diagnostics(&backend, &diagnostics);
    assert(diagnostics.handoff_write_count > 0);
    assert(diagnostics.callback_count > 0);
    assert(diagnostics.accepted_frames > 0);
    assert(diagnostics.physical_proof);
    assert(!strcmp(diagnostics.route_state, "active"));
    assert(!strcmp(diagnostics.message, "monitor_route_test_played"));

    vlc2ss_monitor_backend_clean(&backend);
}

static void assert_roles(const char *layout_name, const char *const *roles,
                         unsigned count)
{
    vlc2ss_kernel_vlc_layout_t layout;
    char err[256];
    assert(vlc2ss_kernel_vlc_layout_from_name(layout_name, &layout, err,
                                          sizeof(err)) == VLC_SUCCESS);
    assert(layout.count == count);
    for (unsigned i = 0; i < count; ++i)
        assert(!strcmp(layout.roles[i], roles[i]));
}

static void test_kernel_vlc_layout_roles(void)
{
    static const char *const stereo[] = { "L", "R" };
    static const char *const five_one_rear[] =
        { "L", "R", "rear-left", "rear-right", "C", "LFE" };
    static const char *const five_one_middle[] =
        { "L", "R", "middle-left", "middle-right", "C", "LFE" };
    static const char *const seven_one[] =
        { "L", "R", "middle-left", "middle-right",
          "rear-left", "rear-right", "C", "LFE" };

    assert_roles("Stereo", stereo, ARRAY_SIZE(stereo));
    assert_roles("3F2R/LFE", five_one_rear, ARRAY_SIZE(five_one_rear));
    assert_roles("3F2M/LFE", five_one_middle, ARRAY_SIZE(five_one_middle));
    assert_roles("3F2M2R/LFE", seven_one, ARRAY_SIZE(seven_one));

    vlc2ss_kernel_vlc_layout_t layout;
    char err[256];
    assert(vlc2ss_kernel_vlc_layout_from_name("Unknown-chan-mask", &layout, err,
                                          sizeof(err)) != VLC_SUCCESS);
}

static void test_kernel_package_load_render_and_failures(void)
{
    char err[512];
    char *pkg_path = make_kernel_fixture();
    vlc2ss_kernel_package_t *pkg = NULL;
    assert(vlc2ss_kernel_package_load(pkg_path, &pkg, err, sizeof(err)) == VLC_SUCCESS);
    assert(!strcmp(vlc2ss_kernel_package_id(pkg),
                   "spatgris-mbap-v1.0:Stereo:sha256-test"));
    assert(vlc2ss_kernel_package_input_count(pkg) == 2);
    assert(vlc2ss_kernel_package_output_count(pkg) == 3);

    audio_sample_format_t stereo = {
        .i_format = VLC_CODEC_FL32,
        .i_rate = 48000,
        .i_physical_channels = AOUT_CHANS_2_0,
        .channel_type = AUDIO_CHANNEL_TYPE_BITMAP,
    };
    assert(vlc2ss_kernel_package_validate_vlc_format(pkg, &stereo, err,
                                                 sizeof(err)) == VLC_SUCCESS);
    audio_sample_format_t five_one = stereo;
    five_one.i_physical_channels = AOUT_CHANS_5_1;
    assert(vlc2ss_kernel_package_validate_vlc_format(pkg, &five_one, err,
                                                 sizeof(err)) != VLC_SUCCESS);

    float input[] = { 1.0f, 2.0f, 3.0f, 4.0f };
    float output[2 * 3] = { 0 };
    assert(vlc2ss_kernel_package_render_f32_interleaved(pkg, input, 2, output)
           == VLC_SUCCESS);
    assert(fabsf(output[0] - 1.0f) < 0.000001f);
    assert(fabsf(output[1] - 1.0f) < 0.000001f);
    assert(fabsf(output[2] - 2.0f) < 0.000001f);
    assert(fabsf(output[3] - 3.0f) < 0.000001f);
    assert(fabsf(output[4] - 2.5f) < 0.000001f);
    assert(fabsf(output[5] - 4.0f) < 0.000001f);
    vlc2ss_kernel_package_destroy(pkg);

    char *source_json = path3(pkg_path, "canonical", "source_positions.json");
    write_text_checked(source_json, "{\"changed\":true}\n");
    assert(vlc2ss_kernel_package_load(pkg_path, &pkg, err, sizeof(err)) != VLC_SUCCESS);
    free(source_json);
    free(pkg_path);

    pkg_path = make_kernel_fixture();
    char *matrix = path3(pkg_path, "runtime", "matrix.f32");
    FILE *f = fopen(matrix, "r+b");
    assert(f != NULL);
    assert(fputc(1, f) != EOF);
    assert(fclose(f) == 0);
    assert(vlc2ss_kernel_package_load(pkg_path, &pkg, err, sizeof(err)) != VLC_SUCCESS);
    free(matrix);
    free(pkg_path);

    pkg_path = make_kernel_fixture();
    char *patch = path3(pkg_path, "patches", "output_patch_map.json");
    write_text_checked(patch,
        "{\"schema\":\"vlc2ss-output-patch-map-v1\",\"output_count\":2,\"outputs\":[{\"kernel_output_index\":0},{\"kernel_output_index\":1}]}\n");
    assert(vlc2ss_kernel_package_load(pkg_path, &pkg, err, sizeof(err)) != VLC_SUCCESS);
    free(patch);
    free(pkg_path);
}

int main(void)
{
    char *root = join2(TOP_SRCDIR, "modules/audio_output/vlc2ss/renderers");
    char *target = join2(root, "sphere-fey-30.1.json");
    test_spsc_ring();
    test_level_stats();
    test_meter_source();
    test_meter_source_rms_block_size_stability();
    test_meter_source_max_block_bounds();
    test_monitor_downmix_and_stats();
    test_schema_basics();
    test_telemetry_reader();
    test_telemetry_publisher_drop_counter();
    test_telemetry_publisher_meter_source();
    test_equal_mono_31_renderer(root);
    test_tree_and_loader(root, target);
    test_mono_and_stereo_dsp(root, target);
    test_renderer_output_plan_matches_reference(root, target);
    test_lfe_and_dsp(root, target);
    test_vlc_layout_table_matches_vlc_names();
    test_vlc_layout_auto_renderer_selection();
    test_vlc_layout_exhaustive_mask_classification();
    test_vlc_layout_builtin_renderers_and_channelmap(root, target);
    test_channelmap_apply_and_renderer_roles(root, target);
    test_renderer_input_mismatch(root, target);
    test_active_profile_loads_route_fields();
    test_active_profile_defaults_and_schema_guard();
    test_active_profile_route_contract_validation();
    test_route_test_validation();
    test_coreaudio_probe_validation();
    test_coreaudio_writer_plan();
    test_coreaudio_writer_adapter_prepare();
    test_coreaudio_writer_runtime_guard();
    test_coreaudio_backend_fail_closed();
    test_monitor_backend_prepare();
    test_monitor_backend_route_test();
    test_kernel_hashing();
    test_kernel_vlc_layout_roles();
    test_kernel_package_load_render_and_failures();
    free(target);
    free(root);
    return 0;
}
