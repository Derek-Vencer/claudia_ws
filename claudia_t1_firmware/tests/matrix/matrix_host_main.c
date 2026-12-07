#include "matrix_selftest.h"
#include "matrix_filter.h"
#include "hid_report.h"
#include "ble_report.h"
#include "rf_frame.h"
#include "rf_bridge.h"
#include "mode_manager.h"
#include "rgb_core.h"
#include "chroma.h"
#include "lcd_sync.h"
#include "controls.h"
#include "power_policy.h"
#include "dfu_policy.h"
#include <stdio.h>
int main(void)
{
    int rc = claudia_matrix_selftest();
    if (rc) { fprintf(stderr, "[MATRIX_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[MATRIX_SELFTEST] PASS (simulated I/O only)");
    rc = claudia_filter_selftest();
    if (rc) { fprintf(stderr, "[FILTER_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[FILTER_SELFTEST] PASS (synthetic input only)");
    rc = claudia_hid_selftest();
    if (rc) { fprintf(stderr, "[HID_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[HID_SELFTEST] PASS (report encoding only)");
    rc = claudia_ble_selftest();
    if (rc) { fprintf(stderr, "[BLE_REPORT_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[BLE_REPORT_SELFTEST] PASS (encoding only)");
    rc = claudia_rf_selftest();
    if (rc) { fprintf(stderr, "[RF_FRAME_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[RF_FRAME_SELFTEST] PASS (codec and sequence only)");
    rc = claudia_bridge_selftest();
    if (rc) { fprintf(stderr, "[BRIDGE_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[BRIDGE_SELFTEST] PASS (release-only queue)");
    rc = claudia_mode_selftest();
    if (rc) { fprintf(stderr, "[MODE_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[MODE_SELFTEST] PASS (simulated transport actions only)");
    rc = claudia_rgb_selftest();
    if (rc) { fprintf(stderr, "[RGB_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[RGB_SELFTEST] PASS (logical channel mapping only)");
    rc = claudia_chroma_selftest();
    if (rc) { fprintf(stderr, "[CHROMA_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[CHROMA_SELFTEST] PASS (mock register bus only)");
    rc = claudia_lcd_selftest();
    if (rc) { fprintf(stderr, "[LCD_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[LCD_SELFTEST] PASS (semantic status sync only)");
    rc = claudia_controls_selftest();
    if (rc) { fprintf(stderr, "[CONTROLS_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[CONTROLS_SELFTEST] PASS (synthetic encoder and media actions only)");
    rc = claudia_power_selftest();
    if (rc) { fprintf(stderr, "[POWER_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[POWER_SELFTEST] PASS (synthetic policy only)");
    rc = claudia_dfu_selftest();
    if (rc) { fprintf(stderr, "[DFU_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[DFU_SELFTEST] PASS (simulated policy only)");
    return 0;
}
