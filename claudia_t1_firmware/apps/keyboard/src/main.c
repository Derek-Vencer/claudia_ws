/* Compile-only bring-up diagnostics. No product GPIO activation. */
#include <zephyr/kernel.h>
#include "bringup.h"

int main(void)
{
    claudia_bringup_report("keyboard");
    while (1) {
        k_sleep(K_SECONDS(5));
        claudia_bringup_heartbeat("keyboard");
    }
    return 0;
}
