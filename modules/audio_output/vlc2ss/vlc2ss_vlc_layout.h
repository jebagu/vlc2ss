#ifndef VLC2SS_VLC_LAYOUT_H
#define VLC2SS_VLC_LAYOUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <vlc_aout.h>
#include <vlc_common.h>

typedef struct {
    const char *layout_name;
    const char *renderer_id;
    uint32_t mask;
    unsigned channel_count;
} vlc2ss_vlc_layout_t;

size_t vlc2ss_vlc_layout_count(void);
const vlc2ss_vlc_layout_t *vlc2ss_vlc_layout_at(size_t index);
const vlc2ss_vlc_layout_t *vlc2ss_vlc_layout_find(uint32_t mask,
                                                  unsigned channel_count);
const vlc2ss_vlc_layout_t *vlc2ss_vlc_layout_find_by_renderer_id(
    const char *renderer_id);

unsigned vlc2ss_vlc_layout_mask_channel_count(uint32_t mask);
unsigned vlc2ss_vlc_layout_order(uint32_t mask, uint32_t *order,
                                 size_t order_cap);
const char *vlc2ss_vlc_layout_role(uint32_t channel_bit);
const char *vlc2ss_vlc_layout_label(uint32_t channel_bit);
unsigned vlc2ss_vlc_layout_output_index(uint32_t channel_bit);
bool vlc2ss_vlc_layout_is_lfe(uint32_t channel_bit);

const char *vlc2ss_vlc_layout_select_renderer(
    const audio_sample_format_t *fmt, unsigned input_channels,
    char *buf, size_t buflen, char *why, size_t whylen);

#endif
