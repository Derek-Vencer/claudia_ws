/* Claudia T1 v0.1.0: official DK smoke test, not product firmware. */
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

int main(void)
{
    printk("Claudia T1 keyboard v0.1.0 - DK smoke test\n");
    while (1) {
        k_sleep(K_SECONDS(5));
        printk("keyboard heartbeat\n");
    }
    return 0;
}
