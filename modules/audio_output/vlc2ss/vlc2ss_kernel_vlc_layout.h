#ifndef VLC2SS_KERNEL_VLC_LAYOUT_H
#define VLC2SS_KERNEL_VLC_LAYOUT_H

#include <stddef.h>
#include <vlc_aout.h>
#include <vlc_common.h>

#define VLC2SS_KERNEL_MAX_INPUT_ROLES 32
#define VLC2SS_KERNEL_ROLE_NAME_MAX 32

typedef struct {
    char layout_name[64];
    unsigned count;
    char roles[VLC2SS_KERNEL_MAX_INPUT_ROLES][VLC2SS_KERNEL_ROLE_NAME_MAX];
} vlc2ss_kernel_vlc_layout_t;

int vlc2ss_kernel_vlc_layout_from_format(const audio_sample_format_t *fmt,
                                     vlc2ss_kernel_vlc_layout_t *out,
                                     char *err, size_t errlen);
int vlc2ss_kernel_vlc_layout_from_name(const char *layout_name,
                                   vlc2ss_kernel_vlc_layout_t *out,
                                   char *err, size_t errlen);

#endif
