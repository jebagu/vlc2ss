#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <string.h>
#include <vlc_common.h>

#include "vlc2ss_bass.h"
#include "vlc2ss_renderer.h"
#include "vlc2ss_renderer_loader.h"

typedef struct {
    unsigned input_index;
    float gain;
} vlc2ss_renderer_output_op_t;

typedef struct {
    unsigned output_index;
    size_t first_op;
    size_t op_count;
} vlc2ss_renderer_output_plan_t;

struct vlc2ss_renderer {
    vlc2ss_renderer_spec_t *spec;
    unsigned input_channels;
    unsigned sample_rate;
    vlc2ss_bass_lowpass_t *bass_filters;
    vlc2ss_renderer_output_op_t *output_ops;
    size_t output_op_count;
    vlc2ss_renderer_output_plan_t *output_plans;
    size_t output_plan_count;
    bool equal_mono_31;
};

static char *join2(const char *a, const char *b)
{
    int len = snprintf(NULL, 0, "%s/%s", a, b);
    if (len < 0)
        return NULL;
    char *out = malloc((size_t)len + 1);
    if (out == NULL)
        return NULL;
    snprintf(out, (size_t)len + 1, "%s/%s", a, b);
    return out;
}

static int build_output_plans(vlc2ss_renderer_t *renderer)
{
    const vlc2ss_renderer_spec_t *spec = renderer->spec;
    size_t output_counts[VLC2SS_DOME_OUTPUTS] = { 0 };
    size_t count = 0;
    for (unsigned ch = 0; ch < spec->channel_count; ++ch) {
        const vlc2ss_kernel_column_t *col = &spec->columns[ch];
        if (!col->lfe)
            for (size_t g = 0; g < col->gain_count; ++g) {
                if (col->gains[g].output_index >= VLC2SS_DOME_OUTPUTS)
                    return VLC_EGENERIC;
                output_counts[col->gains[g].output_index]++;
                count++;
            }
    }

    renderer->output_op_count = count;
    if (count == 0)
        return VLC_SUCCESS;

    size_t plan_count = 0;
    for (unsigned out = 0; out < VLC2SS_DOME_OUTPUTS; ++out)
        if (output_counts[out] != 0)
            plan_count++;

    renderer->output_ops = vlc_alloc(count, sizeof(*renderer->output_ops));
    renderer->output_plans = vlc_alloc(plan_count,
                                       sizeof(*renderer->output_plans));
    if (renderer->output_ops == NULL || renderer->output_plans == NULL)
        return VLC_ENOMEM;

    size_t write_offsets[VLC2SS_DOME_OUTPUTS] = { 0 };
    size_t cursor = 0;
    size_t plan_index = 0;
    for (unsigned out = 0; out < VLC2SS_DOME_OUTPUTS; ++out) {
        if (output_counts[out] == 0)
            continue;
        renderer->output_plans[plan_index++] =
            (vlc2ss_renderer_output_plan_t) {
                .output_index = out,
                .first_op = cursor,
                .op_count = output_counts[out],
            };
        write_offsets[out] = cursor;
        cursor += output_counts[out];
    }
    renderer->output_plan_count = plan_count;

    size_t next_offsets[VLC2SS_DOME_OUTPUTS];
    memcpy(next_offsets, write_offsets, sizeof(next_offsets));
    for (unsigned ch = 0; ch < spec->channel_count; ++ch) {
        const vlc2ss_kernel_column_t *col = &spec->columns[ch];
        if (col->lfe)
            continue;
        for (size_t g = 0; g < col->gain_count; ++g) {
            const unsigned output_index = col->gains[g].output_index;
            const size_t index = next_offsets[output_index]++;
            renderer->output_ops[index] = (vlc2ss_renderer_output_op_t) {
                .input_index = ch,
                .gain = col->gains[g].gain,
            };
        }
    }
    return VLC_SUCCESS;
}

#define VLC2SS_WRITE_EQUAL_MONO_31(out_, mono_) \
    do { \
        float *vlc2ss_out_ = (out_); \
        const float vlc2ss_mono_ = (mono_); \
        vlc2ss_out_[0] = vlc2ss_mono_; \
        vlc2ss_out_[1] = vlc2ss_mono_; \
        vlc2ss_out_[2] = vlc2ss_mono_; \
        vlc2ss_out_[3] = vlc2ss_mono_; \
        vlc2ss_out_[4] = vlc2ss_mono_; \
        vlc2ss_out_[5] = vlc2ss_mono_; \
        vlc2ss_out_[6] = vlc2ss_mono_; \
        vlc2ss_out_[7] = vlc2ss_mono_; \
        vlc2ss_out_[8] = vlc2ss_mono_; \
        vlc2ss_out_[9] = vlc2ss_mono_; \
        vlc2ss_out_[10] = vlc2ss_mono_; \
        vlc2ss_out_[11] = vlc2ss_mono_; \
        vlc2ss_out_[12] = vlc2ss_mono_; \
        vlc2ss_out_[13] = vlc2ss_mono_; \
        vlc2ss_out_[14] = vlc2ss_mono_; \
        vlc2ss_out_[15] = vlc2ss_mono_; \
        vlc2ss_out_[16] = vlc2ss_mono_; \
        vlc2ss_out_[17] = vlc2ss_mono_; \
        vlc2ss_out_[18] = vlc2ss_mono_; \
        vlc2ss_out_[19] = vlc2ss_mono_; \
        vlc2ss_out_[20] = vlc2ss_mono_; \
        vlc2ss_out_[21] = vlc2ss_mono_; \
        vlc2ss_out_[22] = vlc2ss_mono_; \
        vlc2ss_out_[23] = vlc2ss_mono_; \
        vlc2ss_out_[24] = vlc2ss_mono_; \
        vlc2ss_out_[25] = vlc2ss_mono_; \
        vlc2ss_out_[26] = vlc2ss_mono_; \
        vlc2ss_out_[27] = vlc2ss_mono_; \
        vlc2ss_out_[28] = vlc2ss_mono_; \
        vlc2ss_out_[29] = vlc2ss_mono_; \
        vlc2ss_out_[30] = vlc2ss_mono_; \
    } while (0)

static int process_equal_mono_31(vlc2ss_renderer_t *renderer,
                                 const float *input,
                                 unsigned frames,
                                 float *output_30_1)
{
    if (renderer->input_channels == 2) {
        for (unsigned frame = 0; frame < frames; ++frame) {
            const float *in = input + (size_t)frame * 2;
            float mono = (float)(((double)in[0] + (double)in[1]) / 2.0);
            float *out = output_30_1 + (size_t)frame * VLC2SS_OUTPUT_CHANNELS;
            VLC2SS_WRITE_EQUAL_MONO_31(out, mono);
        }
        return VLC_SUCCESS;
    }

    for (unsigned frame = 0; frame < frames; ++frame) {
        const float *in = input + (size_t)frame * renderer->input_channels;
        double sum = 0.0;
        for (unsigned ch = 0; ch < renderer->input_channels; ++ch)
            sum += in[ch];
        float mono = (float)(sum / (double)renderer->input_channels);
        float *out = output_30_1 + (size_t)frame * VLC2SS_OUTPUT_CHANNELS;
        VLC2SS_WRITE_EQUAL_MONO_31(out, mono);
    }
    return VLC_SUCCESS;
}

int vlc2ss_renderer_create(const vlc2ss_renderer_config_t *config,
                           vlc2ss_renderer_t **out_renderer)
{
    if (config == NULL || out_renderer == NULL ||
        config->renderer_id == NULL || config->renderer_root == NULL ||
        config->output_channels != VLC2SS_OUTPUT_CHANNELS ||
        config->input_channels == 0 ||
        config->input_channels > VLC2SS_MAX_INPUT_CHANNELS)
        return VLC_EGENERIC;

    if (!strcmp(config->renderer_id, "equal_mono_31")) {
        vlc2ss_renderer_t *renderer = calloc(1, sizeof(*renderer));
        if (renderer == NULL)
            return VLC_ENOMEM;
        renderer->input_channels = config->input_channels;
        renderer->sample_rate = config->sample_rate;
        renderer->equal_mono_31 = true;
        *out_renderer = renderer;
        return VLC_SUCCESS;
    }

    char *target = NULL;
    if (config->target_topology_path != NULL &&
        config->target_topology_path[0] != '\0')
        target = strdup(config->target_topology_path);
    else
        target = join2(config->renderer_root, "sphere-fey-30.1.json");
    if (target == NULL)
        return VLC_ENOMEM;

    vlc2ss_target_topology_t *topology = NULL;
    int ret = vlc2ss_renderer_load_target(target, &topology);
    if (ret != VLC_SUCCESS) {
        free(target);
        return ret;
    }

    vlc2ss_renderer_load_config_t load_cfg = {
        .renderer_root = (char *)config->renderer_root,
        .target_path = target,
        .renderer_id = (char *)config->renderer_id,
        .stereo_angle_degrees = config->stereo_angle_degrees,
        .debug = config->debug,
    };
    vlc2ss_renderer_spec_t *spec = NULL;
    ret = vlc2ss_renderer_load_spec(&load_cfg, &spec);
    free(target);
    vlc2ss_target_topology_destroy(topology);
    if (ret != VLC_SUCCESS)
        return ret;

    if (spec->channel_count != config->input_channels) {
        vlc2ss_renderer_spec_destroy(spec);
        return VLC_EGENERIC;
    }

    vlc2ss_renderer_t *renderer = calloc(1, sizeof(*renderer));
    if (renderer == NULL) {
        vlc2ss_renderer_spec_destroy(spec);
        return VLC_ENOMEM;
    }
    renderer->spec = spec;
    renderer->input_channels = config->input_channels;
    renderer->sample_rate = config->sample_rate;
    renderer->bass_filters = calloc(spec->full_range_bass_count,
                                    sizeof(*renderer->bass_filters));
    if (spec->full_range_bass_count != 0 && renderer->bass_filters == NULL) {
        vlc2ss_renderer_destroy(renderer);
        return VLC_ENOMEM;
    }
    for (size_t i = 0; i < spec->full_range_bass_count; ++i) {
        ret = vlc2ss_bass_lowpass_Init(&renderer->bass_filters[i],
                                       spec->lowpass_hz,
                                       spec->slope_db_per_oct,
                                       config->sample_rate);
        if (ret != VLC_SUCCESS) {
            vlc2ss_renderer_destroy(renderer);
            return ret;
        }
    }
    ret = build_output_plans(renderer);
    if (ret != VLC_SUCCESS) {
        vlc2ss_renderer_destroy(renderer);
        return ret;
    }

    *out_renderer = renderer;
    return VLC_SUCCESS;
}

int vlc2ss_renderer_process_f32_interleaved(vlc2ss_renderer_t *renderer,
                                            const float *input,
                                            unsigned frames,
                                            float *output_30_1)
{
    if (renderer == NULL || input == NULL || output_30_1 == NULL)
        return VLC_EGENERIC;

    if (renderer->equal_mono_31)
        return process_equal_mono_31(renderer, input, frames, output_30_1);

    vlc2ss_renderer_spec_t *spec = renderer->spec;
    memset(output_30_1, 0,
           (size_t)frames * VLC2SS_OUTPUT_CHANNELS * sizeof(float));

    for (unsigned frame = 0; frame < frames; ++frame) {
        const float *in = input + (size_t)frame * renderer->input_channels;
        float *out = output_30_1 + (size_t)frame * VLC2SS_OUTPUT_CHANNELS;

        for (size_t plan_index = 0; plan_index < renderer->output_plan_count;
             ++plan_index) {
            const vlc2ss_renderer_output_plan_t *plan =
                &renderer->output_plans[plan_index];
            const vlc2ss_renderer_output_op_t *ops =
                renderer->output_ops + plan->first_op;
            float acc = 0.0f;
            for (size_t op_index = 0; op_index < plan->op_count; ++op_index) {
                const vlc2ss_renderer_output_op_t *op = &ops[op_index];
                acc += in[op->input_index] * op->gain;
            }
            out[plan->output_index] = acc;
        }

        for (size_t i = 0; i < spec->full_range_bass_count; ++i) {
            const vlc2ss_bass_input_t *bass = &spec->full_range_bass[i];
            const float x = in[bass->channel_index] * bass->gain;
            out[VLC2SS_SUB_OUTPUT_INDEX] +=
                vlc2ss_bass_lowpass_Process(&renderer->bass_filters[i], x);
        }

        for (size_t i = 0; i < spec->lfe_bass_count; ++i) {
            const vlc2ss_bass_input_t *bass = &spec->lfe_bass[i];
            out[VLC2SS_SUB_OUTPUT_INDEX] += in[bass->channel_index] * bass->gain;
        }
    }

    return VLC_SUCCESS;
}

void vlc2ss_renderer_reset(vlc2ss_renderer_t *renderer)
{
    if (renderer == NULL)
        return;
    if (renderer->equal_mono_31)
        return;
    for (size_t i = 0; i < renderer->spec->full_range_bass_count; ++i)
        vlc2ss_bass_lowpass_Reset(&renderer->bass_filters[i]);
}

void vlc2ss_renderer_destroy(vlc2ss_renderer_t *renderer)
{
    if (renderer == NULL)
        return;
    vlc2ss_renderer_spec_destroy(renderer->spec);
    free(renderer->bass_filters);
    free(renderer->output_ops);
    free(renderer->output_plans);
    free(renderer);
}

const char *vlc2ss_renderer_id(const vlc2ss_renderer_t *renderer)
{
    if (renderer == NULL)
        return "";
    if (renderer->equal_mono_31)
        return "equal_mono_31";
    return renderer->spec != NULL ? renderer->spec->layout : "";
}

unsigned vlc2ss_renderer_input_channels(const vlc2ss_renderer_t *renderer)
{
    return renderer != NULL ? renderer->input_channels : 0;
}
