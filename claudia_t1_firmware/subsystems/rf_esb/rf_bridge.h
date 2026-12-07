#ifndef CLAUDIA_RF_BRIDGE_H
#define CLAUDIA_RF_BRIDGE_H
#include "rf_frame.h"

#define CLAUDIA_BRIDGE_TIMEOUT_MS 100u
/* Single-thread lab state. Only all-release reports are eligible.
 * Times are monotonic milliseconds modulo 2^32; session < 2^31 ms. */
struct claudia_bridge {
    struct claudia_rf_tracker tracker;
    uint32_t accepted, invalid, nonzero, duplicate, old, missing;
    uint32_t offline_drop, replaced, expired, epoch_drop, submitted;
    uint32_t last_rx_ms, pending_ms, max_queue_ms, link_timeouts;
    uint16_t pending_seq;
    bool online, pending, link_alive;
};
void claudia_bridge_usb_epoch(struct claudia_bridge *b, bool online);
void claudia_bridge_ingest(struct claudia_bridge *b, uint8_t pipe,
                           const uint8_t *data, size_t len, uint32_t now_ms);
void claudia_bridge_expire(struct claudia_bridge *b, uint32_t now_ms);
/* Call only after USB stack accepts the pending release report. */
void claudia_bridge_submitted(struct claudia_bridge *b, uint32_t now_ms);
int claudia_bridge_selftest(void);
#endif
