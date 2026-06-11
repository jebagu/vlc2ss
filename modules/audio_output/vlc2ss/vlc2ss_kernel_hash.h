#ifndef VLC2SS_KERNEL_HASH_H
#define VLC2SS_KERNEL_HASH_H

#include <stddef.h>

#define VLC2SS_KERNEL_SHA256_HEX_SIZE 65

typedef enum {
    VLC2SS_KERNEL_HASH_RAW,
    VLC2SS_KERNEL_HASH_TEXT_LF,
    VLC2SS_KERNEL_HASH_XML_SEMANTIC,
} vlc2ss_kernel_hash_mode_t;

void vlc2ss_kernel_sha256_bytes(const void *data, size_t len,
                            char out_hex[VLC2SS_KERNEL_SHA256_HEX_SIZE]);
int vlc2ss_kernel_sha256_file(const char *path, vlc2ss_kernel_hash_mode_t mode,
                          char out_hex[VLC2SS_KERNEL_SHA256_HEX_SIZE],
                          char *err, size_t errlen);

#endif
