#ifndef CLAUDIA_MODE_MANAGER_H
#define CLAUDIA_MODE_MANAGER_H
#include "matrix_filter.h"

#define CLAUDIA_MODE_ACTION_TIMEOUT_MS 1000u
#define CLAUDIA_MODE_WIRE_MAX 32u

enum claudia_mode { CLAUDIA_MODE_OFF, CLAUDIA_MODE_USB, CLAUDIA_MODE_BLE, CLAUDIA_MODE_RF };
enum claudia_mode_phase { CLAUDIA_PHASE_OFF, CLAUDIA_PHASE_STARTING,
    CLAUDIA_PHASE_WAIT_LINK, CLAUDIA_PHASE_INITIAL_RELEASE, CLAUDIA_PHASE_WAIT_CLEAR,
    CLAUDIA_PHASE_ACTIVE, CLAUDIA_PHASE_RELEASE_OLD, CLAUDIA_PHASE_STOPPING,
    CLAUDIA_PHASE_FAULT };
enum claudia_mode_op { CLAUDIA_OP_START, CLAUDIA_OP_SEND, CLAUDIA_OP_STOP };

struct claudia_mode_link {
    enum claudia_mode mode;
    uint32_t session, epoch;
    bool ready;
};
struct claudia_mode_action {
    enum claudia_mode_op op;
    enum claudia_mode mode;
    uint32_t token, session, epoch;
    uint8_t len, data[CLAUDIA_MODE_WIRE_MAX];
};
struct claudia_mode_manager {
    enum claudia_mode requested, active;
    enum claudia_mode_phase phase;
    struct claudia_mode_action action;
    uint32_t next_token, session, epoch, issued_ms, release_skipped;
    uint16_t rf_seq;
    uint8_t last_len, last[29];
    bool pending, link_known;
    int error;
};
/* Single caller, no driver activation. Init only after all adapters and old
 * callbacks are quiesced. Tokens are unique within a bounded init session. */
void claudia_mode_init(struct claudia_mode_manager *m);
int claudia_mode_request(struct claudia_mode_manager *m, enum claudia_mode mode);
/* Returns 1 with a new action, 0 when waiting, negative on error. Dispatch
 * each action once and copy it before returning to caller. NULL keys means
 * no trustworthy current snapshot. Link status must match START session;
 * adapter increments epoch on every connection/USB protocol reset. */
int claudia_mode_tick(struct claudia_mode_manager *m, struct claudia_mode_link link,
                      const struct claudia_key_state *keys, uint32_t now_ms,
                      struct claudia_mode_action *out);
/* Adapter completes START after initialization, STOP only after quiescing
 * hardware and transfers, SEND after transport-specific completion. A zero
 * result is not proof of host consumption. On failure/timeout supervisor
 * must quiesce all adapters; manager refuses further actions. Time units
 * modulo 2^32 ms, ordered calls less than half range apart. */
int claudia_mode_complete(struct claudia_mode_manager *m, uint32_t token,
                          int status, uint32_t now_ms);
int claudia_mode_selftest(void);
#endif
