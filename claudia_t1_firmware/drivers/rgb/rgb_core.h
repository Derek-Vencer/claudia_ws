#ifndef CLAUDIA_RGB_CORE_H
#define CLAUDIA_RGB_CORE_H
#include <stddef.h>
#include <stdint.h>

#define CLAUDIA_RGB_BANKS 3u
#define CLAUDIA_RGB_CHANNELS 540u
#define CLAUDIA_RGB_MAX_PIXELS (CLAUDIA_RGB_CHANNELS / 3u)
#define CLAUDIA_RGB_ALL_BANKS 0x07u

/* Software layout only: 12x18, 12x18 and 6x18. Not register order. */
struct claudia_rgb_frame { uint8_t level[CLAUDIA_RGB_CHANNELS]; };
struct claudia_rgb_color { uint8_t r, g, b; };
/* bank: zero based. SW and CS: one based. Explicit color routing. */
struct claudia_rgb_route { uint8_t bank, sw, r_cs, g_cs, b_cs; };

/* Validate every route before writing. Duplicate channel ownership is
 * rejected. Invalid input leaves out unchanged. Unassigned channels zero.
 * count==0 permits NULL routes/colors and clears the frame. All buffers
 * must be non-overlapping. Single caller. Brightness is 0..255, not mA. */
int claudia_rgb_render(const struct claudia_rgb_route *routes,
                        const struct claudia_rgb_color *colors,
                        size_t count, uint8_t brightness,
                        struct claudia_rgb_frame *out);
/* Read-only view into a frame, valid until frame modification. */
const uint8_t *claudia_rgb_bank(const struct claudia_rgb_frame *frame,
                               unsigned int bank, size_t *len);
/* Return changed bank mask; unknown prior/current frame means all dirty. */
uint8_t claudia_rgb_dirty_banks(const struct claudia_rgb_frame *previous,
                                const struct claudia_rgb_frame *next);
int claudia_rgb_selftest(void);
#endif
