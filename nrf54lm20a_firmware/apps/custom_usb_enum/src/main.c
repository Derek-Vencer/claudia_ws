/* Provisional custom-board USB / matrix diagnostic lab. No nonzero
 * keyboard reports. Do not use on an unqualified board. */
#include <errno.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>
#include <zephyr/usb/usbd.h>
#include <zephyr/usb/class/usbd_hid.h>
#include "hid_report.h"
#include "debug_hid.h"
#if NRF54LM20A_MATRIX_GPIO
#include "matrix_probe.h"
#include "matrix_gpio_lab.h"
#endif

#if !defined(CONFIG_BOARD_NRF54LM20A_KBD)
#error "custom USB enumeration lab is for the nRF54LM20A provisional board"
#endif
BUILD_ASSERT(DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(usbhs)));
BUILD_ASSERT(DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(vregusb)));
BUILD_ASSERT(!DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(usbhs_bc12)));
BUILD_ASSERT(!DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(radio)));
BUILD_ASSERT(!DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(gpio0)));
#if NRF54LM20A_MATRIX_GPIO
BUILD_ASSERT(NRF54LM20A_USB_DEBUG);
BUILD_ASSERT(NRF54LM20A_USB_ENUM_HS);
BUILD_ASSERT(DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(gpio1)));
BUILD_ASSERT(DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(gpio2)));
BUILD_ASSERT(IS_ENABLED(CONFIG_GPIO));
#else
BUILD_ASSERT(!DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(gpio1)));
BUILD_ASSERT(!DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(gpio2)));
BUILD_ASSERT(!IS_ENABLED(CONFIG_GPIO));
#endif
BUILD_ASSERT(!DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(gpio3)));
BUILD_ASSERT(IS_ENABLED(CONFIG_RTT_CONSOLE));
#if NRF54LM20A_USB_ENUM_HS
BUILD_ASSERT(IS_ENABLED(CONFIG_UDC_DRIVER_HIGH_SPEED_SUPPORT_ENABLED));
BUILD_ASSERT(IS_ENABLED(CONFIG_USBD_MAX_SPEED_HIGH));
BUILD_ASSERT(USBD_SUPPORTS_HIGH_SPEED);
#else
BUILD_ASSERT(!IS_ENABLED(CONFIG_UDC_DRIVER_HIGH_SPEED_SUPPORT_ENABLED));
BUILD_ASSERT(IS_ENABLED(CONFIG_USBD_MAX_SPEED_FULL));
#endif
BUILD_ASSERT(DT_PROP(DT_NODELABEL(hid_dev_0), in_polling_period_us) == 1000u);
BUILD_ASSERT(DT_PROP(DT_NODELABEL(hid_dev_0), in_report_size) == NRF54LM20A_NKRO_SIZE);

static volatile unsigned int lab_enable = NRF54LM20A_USB_TEST_ENABLE;
USBD_DEVICE_DEFINE(enum_usbd, DEVICE_DT_GET(DT_NODELABEL(zephyr_udc0)),
                   NRF54LM20A_USB_VID, NRF54LM20A_USB_PID);
USBD_DESC_LANG_DEFINE(enum_lang);
USBD_DESC_MANUFACTURER_DEFINE(enum_mfr, "nRF54LM20A Lab");
#if NRF54LM20A_MATRIX_GPIO
USBD_DESC_PRODUCT_DEFINE(enum_product, "nRF54LM20A USB Matrix Lab");
#elif NRF54LM20A_USB_DEBUG
USBD_DESC_PRODUCT_DEFINE(enum_product, "nRF54LM20A USB Debug Lab");
#else
USBD_DESC_PRODUCT_DEFINE(enum_product, "nRF54LM20A USB Enum Lab");
#endif
/* Wired bus-powered internal function only. Power is 2 mA units. */
USBD_CONFIGURATION_DEFINE(enum_fs, 0, NRF54LM20A_USB_POWER_MA / 2, NULL);
#if NRF54LM20A_USB_ENUM_HS
USBD_CONFIGURATION_DEFINE(enum_hs, 0, NRF54LM20A_USB_POWER_MA / 2, NULL);
#endif
static const struct device *const udc_dev = DEVICE_DT_GET(DT_NODELABEL(zephyr_udc0));
static const struct device *const hid_dev = DEVICE_DT_GET(DT_NODELABEL(hid_dev_0));
#if NRF54LM20A_USB_DEBUG
BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(zephyr_hid_device) == 2);
#if DT_SAME_NODE(DT_INST(0, zephyr_hid_device), DT_NODELABEL(hid_dev_0))
#define KBD_CLASS "hid_0"
#define DEBUG_CLASS "hid_1"
BUILD_ASSERT(DT_SAME_NODE(DT_INST(1, zephyr_hid_device), DT_NODELABEL(hid_debug)));
#else
#define KBD_CLASS "hid_1"
#define DEBUG_CLASS "hid_0"
BUILD_ASSERT(DT_SAME_NODE(DT_INST(0, zephyr_hid_device), DT_NODELABEL(hid_debug)));
BUILD_ASSERT(DT_SAME_NODE(DT_INST(1, zephyr_hid_device), DT_NODELABEL(hid_dev_0)));
#endif
#else
BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(zephyr_hid_device) == 1);
#define KBD_CLASS "hid_0"
#endif
UDC_STATIC_BUF_DEFINE(release_report, NRF54LM20A_NKRO_SIZE);

static atomic_t vbus_events, reset_events, configuration, enabled, ready;
static atomic_t epoch, busy, fault, leds, idle_ms, submitted, completed, rejected;

static void iface_ready(const struct device *dev, bool active)
{
    ARG_UNUSED(dev);
    atomic_set(&ready, active);
    atomic_clear(&leds);
    atomic_clear(&idle_ms);
    atomic_inc(&epoch);
    printk("[USB] HID interface ready=%d\n", (int)active);
    nrf54lm20a_usb_debug_printf("[USB] keyboard ready=%d", (int)active);
    /* Leave any outstanding buffer owned until its callback. */
}
static void input_done(const struct device *dev, const uint8_t *const report)
{
    ARG_UNUSED(dev);
    if (report != release_report || !atomic_cas(&busy, 1, 0)) {
        atomic_set(&fault, 1);
        return;
    }
    atomic_inc(&completed); /* Completion callback, not proof of bus delivery. */
}
static int get_report(const struct device *dev, uint8_t type, uint8_t id,
                      uint16_t len, uint8_t *const buf)
{
    ARG_UNUSED(dev);
    if (id || !buf) return -ENOTSUP;
    if (type == HID_REPORT_TYPE_INPUT) {
        unsigned int n = MIN(len, NRF54LM20A_NKRO_SIZE);
        memset(buf, 0, n);
        return (int)n;
    }
    if (type == HID_REPORT_TYPE_OUTPUT && len >= 1) {
        buf[0] = (uint8_t)atomic_get(&leds);
        return 1;
    }
    return -ENOTSUP;
}
static int set_report(const struct device *dev, uint8_t type, uint8_t id,
                      uint16_t len, const uint8_t *const buf)
{
    ARG_UNUSED(dev);
    if (type != HID_REPORT_TYPE_OUTPUT || id || len != 1 || !buf) return -ENOTSUP;
    atomic_set(&leds, buf[0] & NRF54LM20A_LED_MASK);
    nrf54lm20a_usb_debug_printf("[HID] LED mask=0x%02x", (unsigned int)(buf[0] & NRF54LM20A_LED_MASK));
    return 0;
}
static void set_idle(const struct device *dev, uint8_t id, uint32_t ms)
{
    ARG_UNUSED(dev);
    if (!id) atomic_set(&idle_ms, (atomic_val_t)ms);
}
static const struct hid_device_ops ops = {
    .iface_ready = iface_ready, .get_report = get_report,
    .set_report = set_report, .set_idle = set_idle, .input_report_done = input_done,
};

static void usb_msg(struct usbd_context *const ctx, const struct usbd_msg *const msg)
{
    int rc = 0;
    switch (msg->type) {
    case USBD_MSG_VBUS_READY:
        atomic_inc(&vbus_events);
        printk("[USB] VBUS_READY\n");
        nrf54lm20a_usb_debug_printf("[USB] VBUS_READY");
        if (!atomic_get(&fault) && !atomic_get(&enabled)) {
            rc = usbd_enable(ctx);
            if (!rc || rc == -EALREADY) {
                atomic_set(&enabled, 1);
                printk("[USB] enabled (awaiting host reset)\n");
                nrf54lm20a_usb_debug_printf("[USB] enabled");
                rc = 0;
            }
        }
        break;
    case USBD_MSG_VBUS_REMOVED:
        atomic_clear(&ready);
        atomic_clear(&configuration);
        atomic_inc(&epoch);
        printk("[USB] VBUS_REMOVED\n");
        nrf54lm20a_usb_debug_printf("[USB] VBUS_REMOVED");
        if (atomic_cas(&enabled, 1, 0)) {
            rc = usbd_disable(ctx);
            if (rc == -EALREADY) rc = 0;
        }
        break;
    case USBD_MSG_RESET:
        atomic_inc(&reset_events);
        atomic_clear(&configuration);
        atomic_inc(&epoch);
        printk("[USB] RESET speed=%s\n", usbd_bus_speed(ctx) == USBD_SPEED_HS ? "HS" : "FS");
        nrf54lm20a_usb_debug_printf("[USB] RESET speed=%s", usbd_bus_speed(ctx) == USBD_SPEED_HS ? "HS" : "FS");
        break;
    case USBD_MSG_CONFIGURATION:
        atomic_set(&configuration, msg->status);
        atomic_inc(&epoch);
        printk("[USB] CONFIGURATION=%d speed=%s\n", msg->status,
               usbd_bus_speed(ctx) == USBD_SPEED_HS ? "HS" : "FS");
        nrf54lm20a_usb_debug_printf("[USB] CONFIG=%d speed=%s", msg->status,
                                    usbd_bus_speed(ctx) == USBD_SPEED_HS ? "HS" : "FS");
        break;
    case USBD_MSG_SUSPEND:
        printk("[USB] SUSPEND\n");
        nrf54lm20a_usb_debug_printf("[USB] SUSPEND");
        break;
    case USBD_MSG_RESUME:
        atomic_inc(&epoch);
        printk("[USB] RESUME\n");
        nrf54lm20a_usb_debug_printf("[USB] RESUME");
        break;
    case USBD_MSG_UDC_ERROR:
    case USBD_MSG_STACK_ERROR:
        atomic_set(&fault, 1);
        printk("[USB] ERROR type=%d status=%d\n", (int)msg->type, msg->status);
        nrf54lm20a_usb_debug_printf("[USB] ERROR type=%d status=%d", (int)msg->type, msg->status);
        break;
    default:
        break;
    }
    if (rc) {
        atomic_set(&fault, 1);
        printk("[USB] VBUS operation failed=%d; reset for another attempt\n", rc);
    }
}

#define CHECK_STEP(expr) do { int result = (expr); \
    printk("[USB] " #expr " => %d\n", result); if (result) return result; \
} while (0)
static int usb_start(void)
{
    printk("[USB] UDC ready=%d HID ready=%d\n",
           (int)device_is_ready(udc_dev), (int)device_is_ready(hid_dev));
    if (!device_is_ready(udc_dev) || !device_is_ready(hid_dev)) return -ENODEV;
    CHECK_STEP(hid_device_register(hid_dev, nrf54lm20a_nkro_descriptor,
                                  nrf54lm20a_nkro_descriptor_size, &ops));
#if NRF54LM20A_USB_DEBUG
    CHECK_STEP(nrf54lm20a_usb_debug_register());
    nrf54lm20a_usb_debug_printf("[INIT] keyboard + debug HID registered");
#endif
    CHECK_STEP(usbd_add_descriptor(&enum_usbd, &enum_lang));
    CHECK_STEP(usbd_add_descriptor(&enum_usbd, &enum_mfr));
    CHECK_STEP(usbd_add_descriptor(&enum_usbd, &enum_product));
    /* USBD_DEVICE_DEFINE defaults to EF/02/01 (IAD composite convention).
     * This lab exposes independent HID interface(s), with no IAD.
     * Class is defined by the interface descriptor, not the device. */
    CHECK_STEP(usbd_device_set_code_triple(&enum_usbd, USBD_SPEED_FS, 0, 0, 0));
    CHECK_STEP(usbd_device_set_bcd_device(&enum_usbd, 0x0255));
#if NRF54LM20A_USB_ENUM_HS
    if (usbd_caps_speed(&enum_usbd) != USBD_SPEED_HS) {
        printk("[USB] HS requested but controller lacks HS capability\n");
        return -ENOTSUP;
    }
    CHECK_STEP(usbd_device_set_code_triple(&enum_usbd, USBD_SPEED_HS, 0, 0, 0));
    CHECK_STEP(usbd_add_configuration(&enum_usbd, USBD_SPEED_HS, &enum_hs));
    CHECK_STEP(usbd_register_class(&enum_usbd, KBD_CLASS, USBD_SPEED_HS, 1));
#if NRF54LM20A_USB_DEBUG
    CHECK_STEP(usbd_register_class(&enum_usbd, DEBUG_CLASS, USBD_SPEED_HS, 1));
#endif
#endif
    CHECK_STEP(usbd_add_configuration(&enum_usbd, USBD_SPEED_FS, &enum_fs));
    CHECK_STEP(usbd_register_class(&enum_usbd, KBD_CLASS, USBD_SPEED_FS, 1));
#if NRF54LM20A_USB_DEBUG
    CHECK_STEP(usbd_register_class(&enum_usbd, DEBUG_CLASS, USBD_SPEED_FS, 1));
#endif
    printk("[USB] class=00/00/00 bcdDevice=0255 kbd_poll_us=1000 debug=%d\n", NRF54LM20A_USB_DEBUG);
    usbd_self_powered(&enum_usbd, false);
    CHECK_STEP(usbd_msg_register_cb(&enum_usbd, usb_msg));
    CHECK_STEP(usbd_init(&enum_usbd));
    /* Nordic VBUS regulator event must drive attach. Do not force enable. */
    if (!usbd_can_detect_vbus(&enum_usbd)) return -ENOTSUP;
    printk("[USB] init complete; waiting for VBUS_READY (may already be queued)\n");
    return 0;
}
int main(void)
{
    printk("\nnRF54LM20A custom USB enumeration lab v" NRF54LM20A_FW_VERSION "\n");
    printk("[BOOT] board=%s soc=%s; RTT; %s; no key input\n",
           CONFIG_BOARD_TARGET, CONFIG_SOC,
           NRF54LM20A_USB_ENUM_HS ? "HS-enabled, FS fallback" : "FS-only");
    nrf54lm20a_usb_debug_printf("[BOOT] nRF54LM20A v" NRF54LM20A_FW_VERSION);
    int rc = nrf54lm20a_hid_selftest();
    if (rc) { printk("[HID_SELFTEST] FAIL line=%d\n", rc); return 1; }
    printk("[HID_SELFTEST] PASS (report encoding only)\n");
    nrf54lm20a_usb_debug_printf("[HID_SELFTEST] PASS (report encoding only)");
#if NRF54LM20A_MATRIX_GPIO
    rc = nrf54lm20a_probe_selftest();
    if (rc) { printk("[MATRIX_PROBE_SELFTEST] FAIL line=%d\n", rc); return 1; }
    printk("[MATRIX_PROBE_SELFTEST] PASS (mock GPIO ports only)\n");
    nrf54lm20a_usb_debug_printf("[MATRIX_PROBE_SELFTEST] PASS (mock GPIO)");
#endif
    memset(release_report, 0, NRF54LM20A_NKRO_SIZE);
    if (!lab_enable || !NRF54LM20A_USB_VID || !NRF54LM20A_USB_PID || !NRF54LM20A_USB_POWER_MA) {
        printk("[USB] BLOCKED: enable, authorized VID/PID and reviewed power required\n");
        return 0;
    }
    printk("[USB] VID=0x%04x PID=0x%04x bus_power_ma=%u\n",
           (unsigned int)NRF54LM20A_USB_VID, (unsigned int)NRF54LM20A_USB_PID,
           (unsigned int)NRF54LM20A_USB_POWER_MA);
    rc = usb_start();
    if (rc) { printk("[USB] init failed=%d\n", rc); return rc; }
    nrf54lm20a_usb_debug_printf("[INIT] USB stack initialized");
    atomic_val_t seen = -1;
    bool initial = true;
    int64_t last_ms = 0, next_log = k_uptime_get() + 2000;
    for (;;) {
        atomic_val_t current = atomic_get(&epoch);
        int64_t now = k_uptime_get();
        if (current != seen) {
#if NRF54LM20A_MATRIX_GPIO
            nrf54lm20a_matrix_gpio_service(false, now);
#endif
            seen = current;
            initial = true;
        }
        atomic_val_t idle = atomic_get(&idle_ms);
        if (atomic_get(&ready) && atomic_get(&configuration) &&
            !atomic_get(&fault) && !usbd_is_suspended(&enum_usbd) &&
            (initial || (idle > 0 && now - last_ms >= idle)) &&
            atomic_cas(&busy, 0, 1)) {
            if (atomic_get(&epoch) != current || !atomic_get(&ready)) {
                atomic_clear(&busy);
            } else {
                rc = hid_device_submit_report(hid_dev, NRF54LM20A_NKRO_SIZE, release_report);
                if (rc) {
                    atomic_clear(&busy);
                    atomic_inc(&rejected);
                } else {
                    atomic_inc(&submitted);
                    initial = false;
                    last_ms = now;
                }
            }
        }
#if NRF54LM20A_USB_DEBUG
        if (atomic_get(&configuration) && !usbd_is_suspended(&enum_usbd))
            nrf54lm20a_usb_debug_pump();
#endif
#if NRF54LM20A_MATRIX_GPIO
        nrf54lm20a_matrix_gpio_service(atomic_get(&enabled) && atomic_get(&ready) &&
            atomic_get(&configuration) && !atomic_get(&fault) &&
            !usbd_is_suspended(&enum_usbd), now);
#endif
        if (now >= next_log) {
            printk("[USB_STATUS] vbus_ready_count=%d enabled=%d reset_count=%d config=%d hid_ready=%d fault=%d submit=%d callback=%d reject=%d busy=%d leds=0x%02x\n",
                   (int)atomic_get(&vbus_events), (int)atomic_get(&enabled),
                   (int)atomic_get(&reset_events), (int)atomic_get(&configuration),
                   (int)atomic_get(&ready), (int)atomic_get(&fault),
                   (int)atomic_get(&submitted), (int)atomic_get(&completed),
                   (int)atomic_get(&rejected), (int)atomic_get(&busy),
                   (unsigned int)atomic_get(&leds));
#if NRF54LM20A_USB_DEBUG
            nrf54lm20a_usb_debug_printf("[ALIVE] v%s t=%ums cfg=%d speed=%s", NRF54LM20A_FW_VERSION,
                (unsigned int)now, (int)atomic_get(&configuration),
                usbd_bus_speed(&enum_usbd) == USBD_SPEED_HS ? "HS" : "FS");
            nrf54lm20a_usb_debug_printf("[HID] ready=%d sub=%u cb=%u rej=%u led=%02x",
                (int)atomic_get(&ready), (unsigned int)atomic_get(&submitted),
                (unsigned int)atomic_get(&completed), (unsigned int)atomic_get(&rejected),
                (unsigned int)atomic_get(&leds));
            nrf54lm20a_usb_debug_stats();
#if NRF54LM20A_MATRIX_GPIO
            nrf54lm20a_matrix_gpio_status();
#endif
#endif
            next_log = now + 2000;
        }
        k_sleep(K_MSEC(5));
    }
}
