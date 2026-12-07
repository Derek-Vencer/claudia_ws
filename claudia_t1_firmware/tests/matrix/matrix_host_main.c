#include "matrix_selftest.h"
#include <stdio.h>
int main(void)
{
    int rc = claudia_matrix_selftest();
    if (rc) { fprintf(stderr, "[MATRIX_SELFTEST] FAIL line=%d\n", rc); return 1; }
    puts("[MATRIX_SELFTEST] PASS (simulated I/O only)");
    return 0;
}
