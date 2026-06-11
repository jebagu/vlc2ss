#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vlc2ss_route_test.h"

static void set_text(char *out, size_t out_size, const char *text)
{
    if (out_size == 0)
        return;
    snprintf(out, out_size, "%s", text != NULL ? text : "");
}

static void set_result(vlc2ss_route_test_result_t *result,
                       const char *target, const char *route,
                       const char *expected_route,
                       const char *state, const char *message,
                       unsigned channel_start, unsigned channel_count)
{
    set_text(result->target, sizeof(result->target), target);
    set_text(result->route, sizeof(result->route), route);
    set_text(result->expected_route, sizeof(result->expected_route),
             expected_route);
    set_text(result->state, sizeof(result->state), state);
    set_text(result->result, sizeof(result->result), "not_run");
    set_text(result->message, sizeof(result->message), message);
    result->start_time_unix_ms = 0;
    result->stop_time_unix_ms = 0;
    result->channel_index = channel_start;
    result->channel_start = channel_start;
    result->channel_count = channel_count;
    result->low_level = true;
    result->operator_gate_required = true;
    result->operator_approved = false;
    result->physical_proof = false;
}

static bool production_range_valid(const vlc2ss_route_test_config_t *cfg)
{
    return cfg->output_channels > 0 &&
           cfg->production_channel_count > 0 &&
           cfg->production_channel_count <= cfg->output_channels &&
           cfg->production_channel_start <=
                cfg->output_channels - cfg->production_channel_count;
}

static const char *validation_message(const vlc2ss_route_test_config_t *cfg)
{
    const char *backend = cfg->backend_name != NULL ? cfg->backend_name : "";
    if (!strcmp(backend, "null") || !strcmp(backend, "file"))
        return "preview_backend_no_physical_proof";
    return "physical_route_test_not_implemented";
}

static const char *expected_route_for_target(const char *target,
                                             const char *route)
{
    if (!strcmp(target, "production_all_spatial_low"))
        return "production_outputs_1_30_low_level";
    if (!strcmp(target, "production_sub_lfe"))
        return "production_output_31_sub_lfe";
    if (!strcmp(target, "monitor_lr"))
        return "monitor_left_right";
    return route != NULL && !strcmp(route, "production") ?
           "production_single_output" : "unknown";
}

static int parse_production_output(const char *target, unsigned *out_index)
{
    const char prefix[] = "production_";
    if (strncmp(target, prefix, sizeof(prefix) - 1) != 0)
        return VLC_EGENERIC;

    const char *text = target + sizeof(prefix) - 1;
    if (text[0] == '\0')
        return VLC_EGENERIC;

    char *end = NULL;
    errno = 0;
    unsigned long value = strtoul(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' ||
        value < 1 || value > 31)
        return VLC_EGENERIC;

    *out_index = (unsigned)value - 1;
    return VLC_SUCCESS;
}

static void validate_production_target(const vlc2ss_route_test_config_t *cfg,
                                       const char *target,
                                       unsigned index,
                                       unsigned requested_count,
                                       vlc2ss_route_test_result_t *result)
{
    if (!production_range_valid(cfg)) {
        set_result(result, target, "production",
                   expected_route_for_target(target, "production"),
                   "unavailable",
                   "invalid_production_range", 0, 0);
        return;
    }

    if (index >= cfg->production_channel_count ||
        requested_count > cfg->production_channel_count - index) {
        set_result(result, target, "production",
                   expected_route_for_target(target, "production"),
                   "unavailable",
                   "target_outside_production_range", 0, 0);
        return;
    }

    set_result(result, target, "production",
               expected_route_for_target(target, "production"),
               "validation_only",
               validation_message(cfg),
               cfg->production_channel_start + index, requested_count);
}

int vlc2ss_route_test_validate(const vlc2ss_route_test_config_t *cfg,
                               const char *target,
                               vlc2ss_route_test_result_t *result)
{
    if (cfg == NULL || target == NULL || result == NULL)
        return VLC_EGENERIC;

    memset(result, 0, sizeof(*result));

    if (!strcmp(target, "production_all_spatial_low")) {
        validate_production_target(cfg, target, 0, 30, result);
        return VLC_SUCCESS;
    }

    if (!strcmp(target, "production_sub_lfe")) {
        validate_production_target(cfg, target, 30, 1, result);
        return VLC_SUCCESS;
    }

    if (!strcmp(target, "monitor_lr")) {
        if (!cfg->monitor_enabled) {
            set_result(result, target, "monitor",
                       expected_route_for_target(target, "monitor"),
                       "unavailable",
                       "monitor_disabled", 0, 0);
            return VLC_SUCCESS;
        }
        if (cfg->monitor_channel_count < 2) {
            set_result(result, target, "monitor",
                       expected_route_for_target(target, "monitor"),
                       "unavailable",
                       "invalid_monitor_range", 0, 0);
            return VLC_SUCCESS;
        }
        if (!cfg->monitor_physical_output_enabled) {
            set_result(result, target, "monitor",
                       expected_route_for_target(target, "monitor"),
                       "validation_only",
                       "monitor_preview_only_no_physical_backend",
                       cfg->monitor_channel_start, 2);
            return VLC_SUCCESS;
        }
        if (!cfg->monitor_stream_open) {
            set_result(result, target, "monitor",
                       expected_route_for_target(target, "monitor"),
                       "unavailable",
                       "monitor_stream_not_open",
                       cfg->monitor_channel_start, 2);
            return VLC_SUCCESS;
        }
        if (!cfg->monitor_operator_approved) {
            set_result(result, target, "monitor",
                       expected_route_for_target(target, "monitor"),
                       "operator_gated",
                       "monitor_route_test_operator_approval_required",
                       cfg->monitor_channel_start, 2);
            return VLC_SUCCESS;
        }

        set_result(result, target, "monitor",
                   expected_route_for_target(target, "monitor"),
                   "ready_to_play",
                   "monitor_route_test_ready",
                   cfg->monitor_channel_start, 2);
        result->operator_approved = true;
        return VLC_SUCCESS;
    }

    unsigned index = 0;
    if (parse_production_output(target, &index) == VLC_SUCCESS) {
        validate_production_target(cfg, target, index, 1, result);
        return VLC_SUCCESS;
    }

    return VLC_EGENERIC;
}
