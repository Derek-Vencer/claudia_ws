#ifndef NRF54LM20A_USB_DEBUG_HID_H
#define NRF54LM20A_USB_DEBUG_HID_H

#if NRF54LM20A_USB_DEBUG
/* Diagnostic producers only; no key capture or host command handling.
 * Thread context, bounded format/queue, never wait for queue space.
 * One printable ASCII line (max 63 chars including a truncation marker
 * if needed) + newline, NUL-padded to 64 bytes. */
void nrf54lm20a_usb_debug_printf(const char *fmt, ...);
int nrf54lm20a_usb_debug_register(void);
/* Single owner main-loop service. Caller gates by USB config/suspend. */
void nrf54lm20a_usb_debug_pump(void);
void nrf54lm20a_usb_debug_stats(void);
#else
#define nrf54lm20a_usb_debug_printf(...) ((void)0)
#endif

#endif
