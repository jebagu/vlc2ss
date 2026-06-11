#ifndef VLC2SS_TELEMETRY_READER_H
#define VLC2SS_TELEMETRY_READER_H

#include <stddef.h>
#include <stdint.h>

#include "vlc2ss_telemetry_schema.h"

typedef struct {
    int status;
    uint64_t sequence;
    vlc2ss_telemetry_snapshot_t snapshot;
    char error[VLC2SS_TELEMETRY_ERROR_MESSAGE_MAX];
} vlc2ss_telemetry_read_result_t;

int vlc2ss_telemetry_registry_dir(char *out, size_t out_size);
const char *vlc2ss_telemetry_status_string(int status);
uint64_t vlc2ss_telemetry_now_unix_ms(void);
int vlc2ss_telemetry_read_once(const char *provider,
                               uint64_t stale_after_ms,
                               vlc2ss_telemetry_read_result_t *result);

#endif
