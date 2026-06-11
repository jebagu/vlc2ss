#ifndef VLC2SS_KERNEL_PACKAGE_H
#define VLC2SS_KERNEL_PACKAGE_H

#include <stddef.h>
#include <vlc_aout.h>
#include <vlc_common.h>

#include "vlc2ss_kernel_vlc_layout.h"

typedef struct vlc2ss_kernel_package vlc2ss_kernel_package_t;

int vlc2ss_kernel_package_load(const char *package_path,
                           vlc2ss_kernel_package_t **out_pkg,
                           char *err, size_t errlen);
int vlc2ss_kernel_package_validate_vlc_format(const vlc2ss_kernel_package_t *pkg,
                                          const audio_sample_format_t *fmt,
                                          char *err, size_t errlen);
int vlc2ss_kernel_package_render_f32_interleaved(const vlc2ss_kernel_package_t *pkg,
                                             const float *input,
                                             unsigned frames,
                                             float *output);

const char *vlc2ss_kernel_package_id(const vlc2ss_kernel_package_t *pkg);
const char *vlc2ss_kernel_package_algorithm(const vlc2ss_kernel_package_t *pkg);
const char *vlc2ss_kernel_package_algorithm_version(const vlc2ss_kernel_package_t *pkg);
const char *vlc2ss_kernel_package_runtime_mode(const vlc2ss_kernel_package_t *pkg);
const char *vlc2ss_kernel_package_matrix_hash(const vlc2ss_kernel_package_t *pkg);
const vlc2ss_kernel_vlc_layout_t *vlc2ss_kernel_package_vlc_layout(const vlc2ss_kernel_package_t *pkg);
unsigned vlc2ss_kernel_package_input_count(const vlc2ss_kernel_package_t *pkg);
unsigned vlc2ss_kernel_package_output_count(const vlc2ss_kernel_package_t *pkg);

void vlc2ss_kernel_package_destroy(vlc2ss_kernel_package_t *pkg);

#endif
