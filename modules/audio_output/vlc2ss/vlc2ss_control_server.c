#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <vlc_common.h>
#include <vlc_threads.h>

#include "vlc2ss_control_server.h"

struct vlc2ss_control_server {
    vlc_object_t *log_obj;
    vlc_thread_t thread;
    atomic_bool stop_requested;
    vlc_mutex_t state_lock;
    int listen_fd;
    char provider_id[64];
    char socket_path[PATH_MAX];
    char registry_path[PATH_MAX];
    char active_renderer_id[64];
    char requested_renderer_mode[64];
    bool restart_required;
    bool thread_started;
    void *userdata;
    int (*set_renderer_mode)(void *userdata, const char *mode,
                             bool *restart_required);
    int (*reload_active_profile)(void *userdata,
                                 char *requested_renderer_mode,
                                 size_t requested_renderer_mode_size,
                                 bool *restart_required);
    int (*route_test)(void *userdata, const char *target,
                      bool operator_approved,
                      vlc2ss_route_test_result_t *result);
    int (*probe_production_route)(
        void *userdata, vlc2ss_coreaudio_probe_result_t *result);
    int (*probe_monitor_route)(
        void *userdata, vlc2ss_coreaudio_probe_result_t *result);
    int (*backend_diagnostics)(
        void *userdata, vlc2ss_backend_diagnostics_t *diagnostics);
    void (*restart_output)(void *userdata);
};

static bool valid_mode(const char *mode)
{
    return mode != NULL &&
           (!strcmp(mode, "auto") || !strcmp(mode, "equal_mono_31"));
}

static const char *mode_or_auto(const char *mode)
{
    return valid_mode(mode) ? mode : "auto";
}

static void token_copy(char *out, size_t out_size, const char *text)
{
    if (out_size == 0)
        return;
    size_t pos = 0;
    const char *src = text != NULL ? text : "";
    while (src[0] != '\0' && pos + 1 < out_size) {
        unsigned char c = (unsigned char)*src++;
        out[pos++] = (c <= ' ' || c == '=') ? '_' : (char)c;
    }
    out[pos] = '\0';
}

static bool route_test_option_approved(const char *option)
{
    return option != NULL &&
           (!strcmp(option, "approve=1") ||
            !strcmp(option, "approved=1") ||
            !strcmp(option, "operator_approved=1"));
}

static void parse_route_test_command(const char *text, char *target,
                                     size_t target_size,
                                     bool *operator_approved)
{
    if (target_size > 0)
        target[0] = '\0';
    if (operator_approved != NULL)
        *operator_approved = false;
    if (text == NULL)
        return;

    while (*text == ' ' || *text == '\t')
        text++;

    size_t pos = 0;
    while (text[0] != '\0' && text[0] != ' ' && text[0] != '\t') {
        if (pos + 1 < target_size)
            target[pos++] = text[0];
        text++;
    }
    if (target_size > 0)
        target[pos] = '\0';

    while (*text != '\0') {
        while (*text == ' ' || *text == '\t')
            text++;
        if (*text == '\0')
            break;

        char option[48];
        pos = 0;
        while (text[0] != '\0' && text[0] != ' ' && text[0] != '\t') {
            if (pos + 1 < sizeof(option))
                option[pos++] = text[0];
            text++;
        }
        option[pos] = '\0';
        if (operator_approved != NULL &&
            route_test_option_approved(option))
            *operator_approved = true;
    }
}

int vlc2ss_control_registry_dir(char *out, size_t out_size)
{
    const char *tmp = getenv("TMPDIR");
    if (tmp == NULL || tmp[0] == '\0')
        tmp = "/tmp";
    int n = snprintf(out, out_size, "%s/vlc2ss/vlc-controls", tmp);
    return n > 0 && (size_t)n < out_size ? VLC_SUCCESS : VLC_EGENERIC;
}

static int make_control_dirs(void)
{
    const char *tmp = getenv("TMPDIR");
    if (tmp == NULL || tmp[0] == '\0')
        tmp = "/tmp";

    char base[PATH_MAX];
    int n = snprintf(base, sizeof(base), "%s/vlc2ss", tmp);
    if (n <= 0 || (size_t)n >= sizeof(base))
        return VLC_EGENERIC;
    if (mkdir(base, 0700) != 0 && errno != EEXIST)
        return VLC_EGENERIC;

    char controls[PATH_MAX];
    if (vlc2ss_control_registry_dir(controls, sizeof(controls)) != VLC_SUCCESS)
        return VLC_EGENERIC;
    if (mkdir(controls, 0700) != 0 && errno != EEXIST)
        return VLC_EGENERIC;
    return VLC_SUCCESS;
}

static int write_registry_file(vlc2ss_control_server_t *server)
{
    char dir[PATH_MAX];
    if (vlc2ss_control_registry_dir(dir, sizeof(dir)) != VLC_SUCCESS)
        return VLC_EGENERIC;

    int n = snprintf(server->registry_path, sizeof(server->registry_path),
                     "%s/%s.control", dir, server->provider_id);
    if (n <= 0 || (size_t)n >= sizeof(server->registry_path))
        return VLC_EGENERIC;

    char tmp_path[PATH_MAX];
    n = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%ld",
                 server->registry_path, (long)getpid());
    if (n <= 0 || (size_t)n >= sizeof(tmp_path))
        return VLC_EGENERIC;

    FILE *file = fopen(tmp_path, "w");
    if (file == NULL)
        return VLC_EGENERIC;

    vlc_mutex_lock(&server->state_lock);
    fprintf(file, "provider_id=%s\n", server->provider_id);
    fprintf(file, "socket_path=%s\n", server->socket_path);
    fprintf(file, "pid=%ld\n", (long)getpid());
    fprintf(file, "active_renderer_id=%s\n", server->active_renderer_id);
    fprintf(file, "requested_renderer_mode=%s\n",
            server->requested_renderer_mode);
    fprintf(file, "restart_required=%d\n", server->restart_required ? 1 : 0);
    vlc_mutex_unlock(&server->state_lock);

    int ret = fclose(file) == 0 ? VLC_SUCCESS : VLC_EGENERIC;
    if (ret == VLC_SUCCESS && rename(tmp_path, server->registry_path) != 0)
        ret = VLC_EGENERIC;
    if (ret != VLC_SUCCESS)
        unlink(tmp_path);
    return ret;
}

static void format_state(vlc2ss_control_server_t *server, char *out,
                         size_t out_size, const char *prefix,
                         bool restart_requested)
{
    vlc_mutex_lock(&server->state_lock);
    snprintf(out, out_size,
             "ok %sactive_renderer=%s requested_renderer=%s "
             "restart_required=%d restart_requested=%d\n",
             prefix != NULL ? prefix : "",
             server->active_renderer_id,
             server->requested_renderer_mode,
             server->restart_required ? 1 : 0,
             restart_requested ? 1 : 0);
    vlc_mutex_unlock(&server->state_lock);
}

static void format_coreaudio_probe_state(vlc2ss_control_server_t *server,
                                         char *response,
                                         size_t response_size,
                                         const char *route,
                                         const vlc2ss_coreaudio_probe_result_t *result,
                                         bool restart_requested)
{
    char device_uid[128];
    char device_name[128];
    char device_name_snapshot[128];
    char message[96];
    token_copy(device_uid, sizeof(device_uid), result->device_uid);
    token_copy(device_name, sizeof(device_name), result->device_name);
    token_copy(device_name_snapshot, sizeof(device_name_snapshot),
               result->device_name_snapshot);
    token_copy(message, sizeof(message), result->message);

    char prefix[1120];
    snprintf(prefix, sizeof(prefix),
             "coreaudio_probe=1 probe_route=%s probe_state=%s "
             "probe_ready=%d physical_proof=%d probe_device_uid=%s "
             "probe_device_name=%s probe_output_channels=%u "
             "probe_output_buffers=%u probe_max_channels_per_buffer=%u "
             "probe_nominal_sample_rate=%.2f probe_sample_rate_match=%d "
             "probe_format_facts_ready=%d probe_device_name_snapshot=%s "
             "probe_name_snapshot_match=%d probe_start=%u probe_count=%u "
             "message=%s ",
             route, result->state, result->ready ? 1 : 0,
             result->physical_proof ? 1 : 0, device_uid, device_name,
             result->output_channels, result->output_buffer_count,
             result->max_channels_per_buffer, result->nominal_sample_rate,
             result->sample_rate_match ? 1 : 0,
             result->format_facts_ready ? 1 : 0, device_name_snapshot,
             result->name_snapshot_match ? 1 : 0, result->channel_start,
             result->channel_count, message);
    format_state(server, response, response_size, prefix, restart_requested);
}

static void format_backend_diagnostics_state(
    vlc2ss_control_server_t *server, char *response, size_t response_size,
    const vlc2ss_backend_diagnostics_t *diagnostics)
{
    char state[32];
    char message[96];
    char selected_device_uid[128];
    char name_snapshot[128];
    char actual_device_name[128];
    token_copy(state, sizeof(state), diagnostics->state);
    token_copy(message, sizeof(message), diagnostics->message);
    token_copy(selected_device_uid, sizeof(selected_device_uid),
               diagnostics->selected_device_uid);
    token_copy(name_snapshot, sizeof(name_snapshot), diagnostics->name_snapshot);
    token_copy(actual_device_name, sizeof(actual_device_name),
               diagnostics->actual_device_name);

    char prefix[1800];
    snprintf(prefix, sizeof(prefix),
             "backend_diagnostics=1 backend_diagnostics_available=%d "
             "backend_dry_run=%d physical_proof=%d backend_stream_open=%d "
             "backend_handoff_ready=%d backend_callback_ready=%d "
             "backend_handoff_capacity_frames=%u "
             "backend_handoff_available_frames=%u "
             "backend_device_output_channels=%u "
             "backend_device_output_buffer_count=%u "
             "backend_device_max_channels_per_buffer=%u "
             "backend_configured_channel_start=%u "
             "backend_configured_channel_count=%u "
             "backend_device_nominal_sample_rate=%.2f "
             "backend_device_sample_rate_match=%d "
             "backend_device_format_facts_ready=%d "
             "backend_selected_device_uid=%s "
             "backend_name_snapshot=%s "
             "backend_actual_device_name=%s "
             "backend_handoff_write_count=%llu "
             "backend_handoff_read_count=%llu "
             "backend_handoff_overrun_frames=%llu "
             "backend_handoff_underrun_frames=%llu "
             "backend_callback_count=%llu backend_accepted_frames=%llu "
             "backend_rejected_frames=%llu backend_state=%s "
             "backend_message=%s ",
             diagnostics->available ? 1 : 0,
             diagnostics->dry_run ? 1 : 0,
             diagnostics->physical_proof ? 1 : 0,
             diagnostics->stream_open ? 1 : 0,
             diagnostics->handoff_ready ? 1 : 0,
             diagnostics->callback_ready ? 1 : 0,
             diagnostics->handoff_capacity_frames,
             diagnostics->handoff_available_frames,
             diagnostics->device_output_channels,
             diagnostics->device_output_buffer_count,
             diagnostics->device_max_channels_per_buffer,
             diagnostics->configured_channel_start,
             diagnostics->configured_channel_count,
             diagnostics->device_nominal_sample_rate,
             diagnostics->device_sample_rate_match ? 1 : 0,
             diagnostics->device_format_facts_ready ? 1 : 0,
             selected_device_uid,
             name_snapshot[0] != '\0' ? name_snapshot : "unavailable",
             actual_device_name[0] != '\0' ? actual_device_name : "unavailable",
             (unsigned long long)diagnostics->handoff_write_count,
             (unsigned long long)diagnostics->handoff_read_count,
             (unsigned long long)diagnostics->handoff_overrun_frames,
             (unsigned long long)diagnostics->handoff_underrun_frames,
             (unsigned long long)diagnostics->callback_count,
             (unsigned long long)diagnostics->accepted_frames,
             (unsigned long long)diagnostics->rejected_frames,
             state[0] != '\0' ? state : "unavailable",
             message[0] != '\0' ? message : "unavailable");
    format_state(server, response, response_size, prefix, false);
}

static void handle_command(vlc2ss_control_server_t *server, const char *request,
                           char *response, size_t response_size)
{
    char command[128];
    snprintf(command, sizeof(command), "%s", request != NULL ? request : "");
    command[strcspn(command, "\r\n")] = '\0';

    if (!strcmp(command, "get_renderer_mode")) {
        format_state(server, response, response_size, "", false);
        return;
    }

    if (!strcmp(command, "restart_output_if_required")) {
        bool should_restart;
        vlc_mutex_lock(&server->state_lock);
        should_restart = server->restart_required;
        vlc_mutex_unlock(&server->state_lock);
        if (should_restart && server->restart_output != NULL)
            server->restart_output(server->userdata);
        format_state(server, response, response_size, "", should_restart);
        return;
    }

    if (!strcmp(command, "reload_active_profile")) {
        char requested_mode[64] = "auto";
        bool restart_required = false;
        int ret = server->reload_active_profile != NULL
                    ? server->reload_active_profile(
                        server->userdata, requested_mode,
                        sizeof(requested_mode), &restart_required)
                    : VLC_EGENERIC;
        if (ret != VLC_SUCCESS) {
            snprintf(response, response_size,
                     "error message=reload_active_profile_failed\n");
            return;
        }

        vlc_mutex_lock(&server->state_lock);
        snprintf(server->requested_renderer_mode,
                 sizeof(server->requested_renderer_mode), "%s",
                 mode_or_auto(requested_mode));
        server->restart_required = restart_required;
        vlc_mutex_unlock(&server->state_lock);
        write_registry_file(server);
        format_state(server, response, response_size,
                     "active_profile_reloaded=1 ", false);
        return;
    }

    if (!strcmp(command, "probe_production_route")) {
        vlc2ss_coreaudio_probe_result_t result;
        int ret = server->probe_production_route != NULL
                    ? server->probe_production_route(server->userdata,
                                                     &result)
                    : VLC_EGENERIC;
        if (ret != VLC_SUCCESS) {
            snprintf(response, response_size,
                     "error message=probe_production_route_failed\n");
            return;
        }

        format_coreaudio_probe_state(server, response, response_size,
                                     "production", &result, false);
        return;
    }

    if (!strcmp(command, "activate_production_route")) {
        vlc2ss_coreaudio_probe_result_t result;
        int ret = server->probe_production_route != NULL
                    ? server->probe_production_route(server->userdata,
                                                     &result)
                    : VLC_EGENERIC;
        if (ret != VLC_SUCCESS) {
            snprintf(response, response_size,
                     "error message=activate_production_route_probe_failed\n");
            return;
        }

        bool restart_requested = false;
        if (result.ready && server->restart_output != NULL) {
            server->restart_output(server->userdata);
            restart_requested = true;
        }
        format_coreaudio_probe_state(server, response, response_size,
                                     "production", &result,
                                     restart_requested);
        return;
    }

    if (!strcmp(command, "probe_monitor_route")) {
        vlc2ss_coreaudio_probe_result_t result;
        int ret = server->probe_monitor_route != NULL
                    ? server->probe_monitor_route(server->userdata,
                                                  &result)
                    : VLC_EGENERIC;
        if (ret != VLC_SUCCESS) {
            snprintf(response, response_size,
                     "error message=probe_monitor_route_failed\n");
            return;
        }

        format_coreaudio_probe_state(server, response, response_size,
                                     "monitor", &result, false);
        return;
    }

    if (!strcmp(command, "backend_diagnostics")) {
        vlc2ss_backend_diagnostics_t diagnostics;
        int ret = server->backend_diagnostics != NULL
                    ? server->backend_diagnostics(server->userdata,
                                                  &diagnostics)
                    : VLC_EGENERIC;
        if (ret != VLC_SUCCESS) {
            snprintf(response, response_size,
                     "error message=backend_diagnostics_failed\n");
            return;
        }

        format_backend_diagnostics_state(server, response, response_size,
                                         &diagnostics);
        return;
    }

    const char route_prefix[] = "route_test ";
    if (strncmp(command, route_prefix, sizeof(route_prefix) - 1) == 0) {
        char target[64];
        bool operator_approved = false;
        parse_route_test_command(command + sizeof(route_prefix) - 1,
                                 target, sizeof(target),
                                 &operator_approved);
        vlc2ss_route_test_result_t result;
        int ret = server->route_test != NULL
                    ? server->route_test(server->userdata, target,
                                         operator_approved, &result)
                    : VLC_EGENERIC;
        if (ret != VLC_SUCCESS) {
            snprintf(response, response_size,
                     "error message=unsupported_route_test_target\n");
            return;
        }

        char expected_route[64];
        char proof_result[32];
        char message[96];
        token_copy(expected_route, sizeof(expected_route), result.expected_route);
        token_copy(proof_result, sizeof(proof_result), result.result);
        token_copy(message, sizeof(message), result.message);

        char prefix[640];
        snprintf(prefix, sizeof(prefix),
                 "route_test=1 route_test_target=%s route_test_route=%s "
                 "route_test_state=%s physical_proof=%d "
                 "route_test_expected_route=%s route_test_channel_index=%u "
                 "route_test_start=%u route_test_count=%u "
                 "route_test_start_time_unix_ms=%llu "
                 "route_test_stop_time_unix_ms=%llu "
                 "route_test_result=%s route_test_low_level=%d "
                 "route_test_operator_gate_required=%d "
                 "route_test_operator_approved=%d message=%s ",
                 result.target, result.route, result.state,
                 result.physical_proof ? 1 : 0,
                 expected_route, result.channel_index,
                 result.channel_start, result.channel_count,
                 (unsigned long long)result.start_time_unix_ms,
                 (unsigned long long)result.stop_time_unix_ms,
                 proof_result,
                 result.low_level ? 1 : 0,
                 result.operator_gate_required ? 1 : 0,
                 result.operator_approved ? 1 : 0,
                 message);
        format_state(server, response, response_size, prefix, false);
        return;
    }

    const char prefix[] = "set_renderer_mode ";
    if (strncmp(command, prefix, sizeof(prefix) - 1) == 0) {
        const char *mode = command + sizeof(prefix) - 1;
        if (!valid_mode(mode)) {
            snprintf(response, response_size,
                     "error message=unsupported_renderer_mode\n");
            return;
        }

        bool restart_required = false;
        int ret = server->set_renderer_mode != NULL
                    ? server->set_renderer_mode(server->userdata, mode,
                                                &restart_required)
                    : VLC_EGENERIC;
        if (ret != VLC_SUCCESS) {
            snprintf(response, response_size,
                     "error message=set_renderer_mode_failed\n");
            return;
        }

        vlc_mutex_lock(&server->state_lock);
        snprintf(server->requested_renderer_mode,
                 sizeof(server->requested_renderer_mode), "%s", mode);
        server->restart_required = restart_required;
        vlc_mutex_unlock(&server->state_lock);
        write_registry_file(server);
        format_state(server, response, response_size, "", false);
        return;
    }

    snprintf(response, response_size, "error message=unknown_command\n");
}

static void handle_client(vlc2ss_control_server_t *server, int fd)
{
    char request[256] = "";
    ssize_t n = read(fd, request, sizeof(request) - 1);
    if (n < 0)
        return;
    request[n] = '\0';

    char response[4096];
    handle_command(server, request, response, sizeof(response));
    (void)write(fd, response, strlen(response));
}

static void *ControlThread(void *opaque)
{
    vlc2ss_control_server_t *server = opaque;

    while (!atomic_load_explicit(&server->stop_requested,
                                 memory_order_acquire)) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(server->listen_fd, &rfds);
        struct timeval timeout = {
            .tv_sec = 0,
            .tv_usec = 100000,
        };
        int ret = select(server->listen_fd + 1, &rfds, NULL, NULL, &timeout);
        if (ret < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (ret == 0 || !FD_ISSET(server->listen_fd, &rfds))
            continue;

        int client = accept(server->listen_fd, NULL, NULL);
        if (client < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        handle_client(server, client);
        close(client);
    }

    return NULL;
}

int vlc2ss_control_server_start(const vlc2ss_control_server_config_t *config,
                                vlc2ss_control_server_t **out_server)
{
    if (config == NULL || out_server == NULL ||
        config->provider_id == NULL || config->provider_id[0] == '\0')
        return VLC_EGENERIC;
    if (make_control_dirs() != VLC_SUCCESS)
        return VLC_EGENERIC;

    const char *fail_reason = "unknown";
    vlc2ss_control_server_t *server = calloc(1, sizeof(*server));
    if (server == NULL)
        return VLC_ENOMEM;

    server->log_obj = config->log_obj;
    server->listen_fd = -1;
    server->userdata = config->userdata;
    server->set_renderer_mode = config->set_renderer_mode;
    server->reload_active_profile = config->reload_active_profile;
    server->route_test = config->route_test;
    server->probe_production_route = config->probe_production_route;
    server->probe_monitor_route = config->probe_monitor_route;
    server->backend_diagnostics = config->backend_diagnostics;
    server->restart_output = config->restart_output;
    snprintf(server->provider_id, sizeof(server->provider_id), "%s",
             config->provider_id);
    snprintf(server->active_renderer_id, sizeof(server->active_renderer_id),
             "%s", config->active_renderer_id != NULL
                    ? config->active_renderer_id : "");
    snprintf(server->requested_renderer_mode,
             sizeof(server->requested_renderer_mode), "%s",
             mode_or_auto(config->requested_renderer_mode));
    atomic_init(&server->stop_requested, false);
    vlc_mutex_init(&server->state_lock);

    const char *socket_dir = getenv("VLC2SS_CONTROL_SOCKET_DIR");
    if (socket_dir == NULL || socket_dir[0] == '\0')
        socket_dir = "/private/tmp";
    int n = snprintf(server->socket_path, sizeof(server->socket_path),
                     "%s/vlc2ss-%s.sock", socket_dir, server->provider_id);
    if (n <= 0 || (size_t)n >= sizeof(server->socket_path)) {
        fail_reason = "socket path is too long";
        goto fail;
    }

    server->listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server->listen_fd < 0) {
        fail_reason = "socket creation failed";
        goto fail;
    }
    unlink(server->socket_path);

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (strlen(server->socket_path) >= sizeof(addr.sun_path)) {
        fail_reason = "socket path exceeds sun_path";
        goto fail;
    }
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", server->socket_path);
    if (bind(server->listen_fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        fail_reason = "socket bind failed";
        goto fail;
    }
    if (listen(server->listen_fd, 4) != 0) {
        fail_reason = "socket listen failed";
        goto fail;
    }
    if (write_registry_file(server) != VLC_SUCCESS) {
        fail_reason = "control registry write failed";
        goto fail;
    }

    if (vlc_clone(&server->thread, ControlThread, server,
                  VLC_THREAD_PRIORITY_LOW) != 0) {
        fail_reason = "control thread creation failed";
        goto fail;
    }
    server->thread_started = true;

    *out_server = server;
    return VLC_SUCCESS;

fail:
    if (server->log_obj != NULL)
        VLC2SS_LOG_ERROR(server->log_obj,
                         "VLC2SS: control startup: %s: %s",
                         fail_reason, strerror(errno));
    if (server->registry_path[0] != '\0')
        unlink(server->registry_path);
    if (server->listen_fd >= 0)
        close(server->listen_fd);
    if (server->socket_path[0] != '\0')
        unlink(server->socket_path);
    free(server);
    return VLC_EGENERIC;
}

void vlc2ss_control_server_stop(vlc2ss_control_server_t *server)
{
    if (server == NULL)
        return;
    atomic_store_explicit(&server->stop_requested, true, memory_order_release);
    if (server->thread_started)
        vlc_join(server->thread, NULL);
    if (server->listen_fd >= 0)
        close(server->listen_fd);
    if (server->registry_path[0] != '\0')
        unlink(server->registry_path);
    if (server->socket_path[0] != '\0')
        unlink(server->socket_path);
    free(server);
}

int vlc2ss_control_socket_for_provider(const char *provider_id,
                                       char *out, size_t out_size)
{
    if (provider_id == NULL || provider_id[0] == '\0' ||
        out == NULL || out_size == 0)
        return VLC_EGENERIC;

    char dir[PATH_MAX];
    if (vlc2ss_control_registry_dir(dir, sizeof(dir)) != VLC_SUCCESS)
        return VLC_EGENERIC;

    char path[PATH_MAX];
    int n = snprintf(path, sizeof(path), "%s/%s.control", dir, provider_id);
    if (n <= 0 || (size_t)n >= sizeof(path))
        return VLC_EGENERIC;

    FILE *file = fopen(path, "r");
    if (file == NULL)
        return VLC_EGENERIC;

    int ret = VLC_EGENERIC;
    char line[PATH_MAX + 32];
    while (fgets(line, sizeof(line), file) != NULL) {
        const char key[] = "socket_path=";
        if (strncmp(line, key, sizeof(key) - 1) == 0) {
            char *value = line + sizeof(key) - 1;
            value[strcspn(value, "\r\n")] = '\0';
            if (value[0] != '\0') {
                snprintf(out, out_size, "%s", value);
                ret = strlen(out) < out_size ? VLC_SUCCESS : VLC_EGENERIC;
            }
            break;
        }
    }
    fclose(file);
    return ret;
}

int vlc2ss_control_send_command(const char *socket_path,
                                const char *command,
                                char *response,
                                size_t response_size)
{
    if (socket_path == NULL || command == NULL ||
        response == NULL || response_size == 0)
        return VLC_EGENERIC;
    response[0] = '\0';

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return VLC_EGENERIC;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (strlen(socket_path) >= sizeof(addr.sun_path)) {
        close(fd);
        return VLC_EGENERIC;
    }
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", socket_path);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return VLC_EGENERIC;
    }

    char request[160];
    snprintf(request, sizeof(request), "%s\n", command);
    if (write(fd, request, strlen(request)) < 0) {
        close(fd);
        return VLC_EGENERIC;
    }

    ssize_t n = read(fd, response, response_size - 1);
    close(fd);
    if (n <= 0)
        return VLC_EGENERIC;
    response[n] = '\0';
    return VLC_SUCCESS;
}

static int parse_bool_token(const char *response, const char *key,
                            bool *out)
{
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "%s=", key);
    const char *p = strstr(response, pattern);
    if (p == NULL)
        return VLC_EGENERIC;
    p += strlen(pattern);
    *out = p[0] == '1';
    return VLC_SUCCESS;
}

static int parse_string_token(const char *response, const char *key,
                              char *out, size_t out_size)
{
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "%s=", key);
    const char *p = strstr(response, pattern);
    if (p == NULL)
        return VLC_EGENERIC;
    p += strlen(pattern);
    size_t len = strcspn(p, " \r\n");
    if (len >= out_size)
        len = out_size - 1;
    memcpy(out, p, len);
    out[len] = '\0';
    return VLC_SUCCESS;
}

int vlc2ss_control_parse_reply(const char *response,
                               vlc2ss_control_reply_t *reply)
{
    if (response == NULL || reply == NULL)
        return VLC_EGENERIC;
    memset(reply, 0, sizeof(*reply));

    if (!strncmp(response, "ok ", 3)) {
        reply->status = 0;
        parse_string_token(response, "active_renderer",
                           reply->active_renderer_id,
                           sizeof(reply->active_renderer_id));
        parse_string_token(response, "requested_renderer",
                           reply->requested_renderer_mode,
                           sizeof(reply->requested_renderer_mode));
        parse_bool_token(response, "restart_required",
                         &reply->restart_required);
        parse_bool_token(response, "restart_requested",
                         &reply->restart_requested);
        return VLC_SUCCESS;
    }

    reply->status = -1;
    parse_string_token(response, "message", reply->message,
                       sizeof(reply->message));
    return VLC_EGENERIC;
}
