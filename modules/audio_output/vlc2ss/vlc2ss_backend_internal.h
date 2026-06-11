#ifndef VLC2SS_BACKEND_INTERNAL_H
#define VLC2SS_BACKEND_INTERNAL_H

#include <stdint.h>

#include "vlc2ss_backend.h"
#include "vlc2ss_backend_coreaudio.h"

typedef struct {
    int (*write)(void *, const float *, unsigned, vlc_tick_t);
    int (*flush)(void *);
    int (*pause)(void *, bool, vlc_tick_t);
    int (*drain)(void *);
    int (*latency)(void *, double *);
    uint64_t (*overruns)(void *);
    int (*diagnostics)(void *, vlc2ss_backend_diagnostics_t *);
    void (*destroy)(void *);
} vlc2ss_backend_ops_t;

struct vlc2ss_backend {
    void *sys;
    vlc2ss_backend_ops_t ops;
};

int vlc2ss_backend_null_open(const vlc2ss_backend_config_t *config,
                             vlc2ss_backend_t *backend);
int vlc2ss_backend_file_open(const vlc2ss_backend_config_t *config,
                             vlc2ss_backend_t *backend);

#endif
