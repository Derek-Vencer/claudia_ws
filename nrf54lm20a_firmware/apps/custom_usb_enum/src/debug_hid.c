/* Vendor HID text transport. No host write/feature report or key logging. */
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>
#include <zephyr/usb/usbd.h>
#include <zephyr/usb/class/usbd_hid.h>
#include "debug_hid.h"

#define DEBUG_SIZE 64u
#define DEBUG_QUEUE_DEPTH 32u
BUILD_ASSERT(DT_PROP(DT_NODELABEL(hid_debug), in_report_size) == DEBUG_SIZE);
BUILD_ASSERT(DT_PROP(DT_NODELABEL(hid_debug), in_polling_period_us) == 4000);
static const struct device *const debug_dev = DEVICE_DT_GET(DT_NODELABEL(hid_debug));

/* Usage Page 0xFF00, Usage 1, Application collection, Input Data/Var/Abs.
 * Exactly 64 bytes; no report ID, OUT or Feature item. */
static const uint8_t descriptor[] = {
    0x06, 0x00, 0xff, 0x09, 0x01, 0xa1, 0x01,
    0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08,
    0x95, 0x40, 0x09, 0x02, 0x81, 0x02, 0xc0,
};
K_MSGQ_DEFINE(debug_queue, DEBUG_SIZE, DEBUG_QUEUE_DEPTH, 4);
UDC_STATIC_BUF_DEFINE(debug_report, DEBUG_SIZE);
static atomic_t debug_ready, debug_busy, debug_fault;
static atomic_t debug_dropped, debug_submitted, debug_completed, debug_rejected;
static atomic_t debug_epoch;

void nrf54lm20a_usb_debug_printf(const char *fmt, ...)
{
    uint8_t report[DEBUG_SIZE] = {0};
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintk((char *)report, sizeof(report), fmt, ap);
    va_end(ap);
    if (n < 0) {
        atomic_inc(&debug_dropped);
        return;
    }
    size_t len = MIN((size_t)n, DEBUG_SIZE - 1u);
    if (len > 0 && report[len - 1u] == '\n') --len;
    for (size_t i = 0; i < len; ++i) {
        if (report[i] < 32u || report[i] > 126u) report[i] = ' ';
    }
    if ((size_t)n >= DEBUG_SIZE) report[len - 1u] = '~';
    report[len++] = '\n';
    memset(report + len, 0, sizeof(report) - len);
    if (k_msgq_put(&debug_queue, report, K_NO_WAIT)) atomic_inc(&debug_dropped);
}
static void debug_iface(const struct device *dev, bool ready)
{
    ARG_UNUSED(dev);
    atomic_set(&debug_ready, ready);
    atomic_inc(&debug_epoch);
    /* Do not clear debug_busy: SDK still owns an accepted buffer until callback. */
}
static void debug_done(const struct device *dev, const uint8_t *const report)
{
    if (dev != debug_dev || report != debug_report ||
        !atomic_cas(&debug_busy, 1, 0)) {
        atomic_set(&debug_fault, 1);
        return;
    }
    /* Includes cancelled transfers in this SDK; not a delivery acknowledgement. */
    atomic_inc(&debug_completed);
}
static int debug_get_report(const struct device *dev, uint8_t type, uint8_t id,
                            uint16_t len, uint8_t *const buf)
{
    ARG_UNUSED(dev);
    if (!buf || id || type != HID_REPORT_TYPE_INPUT) return -ENOTSUP;
    unsigned int n = MIN(len, DEBUG_SIZE);
    memset(buf, 0, n);
    return (int)n;
}
static void debug_set_idle(const struct device *dev, uint8_t id, uint32_t ms)
{
    /* Event stream only: do not repeat stale log text for an idle request. */
    ARG_UNUSED(dev);
    ARG_UNUSED(id);
    ARG_UNUSED(ms);
}
static const struct hid_device_ops debug_ops = {
    .iface_ready = debug_iface, .get_report = debug_get_report,
    .set_idle = debug_set_idle, .input_report_done = debug_done,
};
int nrf54lm20a_usb_debug_register(void)
{
    if (!device_is_ready(debug_dev)) return -ENODEV;
    return hid_device_register(debug_dev, descriptor, sizeof(descriptor), &debug_ops);
}
void nrf54lm20a_usb_debug_pump(void)
{
    atomic_val_t epoch = atomic_get(&debug_epoch);
    if (!atomic_get(&debug_ready) || atomic_get(&debug_fault) ||
        !atomic_cas(&debug_busy, 0, 1)) return;
    if (k_msgq_get(&debug_queue, debug_report, K_NO_WAIT)) {
        atomic_clear(&debug_busy);
        return;
    }
    if (atomic_get(&debug_epoch) != epoch || !atomic_get(&debug_ready)) {
        atomic_clear(&debug_busy);
        atomic_inc(&debug_dropped);
        return;
    }
    int rc = hid_device_submit_report(debug_dev, DEBUG_SIZE, debug_report);
    if (rc) {
        atomic_clear(&debug_busy);
        atomic_inc(&debug_rejected);
        atomic_inc(&debug_dropped);
    } else {
        atomic_inc(&debug_submitted);
    }
}
void nrf54lm20a_usb_debug_stats(void)
{
    unsigned int q = k_msgq_num_used_get(&debug_queue);
    unsigned int d = (unsigned int)atomic_get(&debug_dropped);
    unsigned int s = (unsigned int)atomic_get(&debug_submitted);
    unsigned int c = (unsigned int)atomic_get(&debug_completed);
    unsigned int r = (unsigned int)atomic_get(&debug_rejected);
    printk("[USB_DEBUG] ready=%d busy=%d fault=%d q=%u drop=%u sub=%u cb=%u reject=%u\n",
           (int)atomic_get(&debug_ready), (int)atomic_get(&debug_busy),
           (int)atomic_get(&debug_fault), q, d, s, c, r);
    nrf54lm20a_usb_debug_printf("[DEBUG] q=%u drop=%u sub=%u cb=%u rej=%u", q, d, s, c, r);
}
