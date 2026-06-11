#ifndef VLC2SS_CONTROL_SERVER_H
#define VLC2SS_CONTROL_SERVER_H

#include <stdbool.h>
#include <vlc_common.h>

#include "vlc2ss_backend.h"
#include "vlc2ss_coreaudio_probe.h"
#include "vlc2ss_route_test.h"

typedef struct vlc2ss_control_server vlc2ss_control_server_t;

typedef struct {
    vlc_object_t *log_obj;
    const char *provider_id;
    const char *active_renderer_id;
    const char *requested_renderer_mode;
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
} vlc2ss_control_server_config_t;

typedef struct {
    int status;
    bool restart_required;
    bool restart_requested;
    char active_renderer_id[64];
    char requested_renderer_mode[64];
    char message[128];
} vlc2ss_control_reply_t;

int vlc2ss_control_server_start(const vlc2ss_control_server_config_t *config,
                                vlc2ss_control_server_t **out_server);
void vlc2ss_control_server_stop(vlc2ss_control_server_t *server);

int vlc2ss_control_registry_dir(char *out, size_t out_size);
int vlc2ss_control_socket_for_provider(const char *provider_id,
                                       char *out, size_t out_size);
int vlc2ss_control_send_command(const char *socket_path,
                                const char *command,
                                char *response,
                                size_t response_size);
int vlc2ss_control_parse_reply(const char *response,
                               vlc2ss_control_reply_t *reply);

#endif
