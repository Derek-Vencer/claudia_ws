/* Claudia T1 build-only bring-up test; not product firmware. */
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

int main(void)
{
#if defined(CONFIG_BOARD_CLAUDIA_T1)
    printk("Claudia T1 keyboard v" CLAUDIA_FW_VERSION " - custom BSP compile test (RTT)\n");
#else
    printk("Claudia T1 keyboard v" CLAUDIA_FW_VERSION " - DK smoke test\n");
#endif
    while (1) {
        k_sleep(K_SECONDS(5));
        printk("keyboard heartbeat\n");
    }
    return 0;
}
