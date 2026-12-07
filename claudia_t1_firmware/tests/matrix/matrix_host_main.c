#include "matrix_selftest.h"
#include "matrix_filter.h"
#include "hid_report.h"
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
    return 0;
}
