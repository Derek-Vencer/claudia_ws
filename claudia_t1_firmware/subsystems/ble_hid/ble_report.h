#ifndef CLAUDIA_BLE_REPORT_H
#define CLAUDIA_BLE_REPORT_H
#include "matrix_filter.h"
#define CLAUDIA_BLE_KBD_SIZE 8u
extern const uint8_t claudia_ble_report_map[];
extern const uint16_t claudia_ble_report_map_size;
/* Eight-byte keyboard report, no Report ID. More than six non-modifier
 * usages produce ErrorRollOver in all six array slots. */
int claudia_ble_encode(const struct claudia_key_state *keys,
                       uint8_t out[CLAUDIA_BLE_KBD_SIZE]);
int claudia_ble_selftest(void);
#endif
