#ifndef CLAUDIA_HID_REPORT_H
#define CLAUDIA_HID_REPORT_H
#include <stdint.h>
#include "matrix_filter.h"

#define CLAUDIA_NKRO_SIZE 29u
#define CLAUDIA_LED_MASK 0x1fu
extern const uint8_t claudia_nkro_descriptor[];
extern const uint16_t claudia_nkro_descriptor_size;

/* No report ID. Byte 0 = modifiers E0..E7; bytes 1..28 = usages
 * 04..DF, LSB first, final four bits padding. Output: one LED byte.
 * Reject bits 00..03 and E8..FF, leaving output unchanged on error. */
int claudia_nkro_encode(const struct claudia_key_state *keys,
                        uint8_t out[CLAUDIA_NKRO_SIZE]);
int claudia_hid_selftest(void);
#endif
