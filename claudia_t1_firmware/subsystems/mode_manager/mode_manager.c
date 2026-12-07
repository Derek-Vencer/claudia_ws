#include "mode_manager.h"
#include "hid_report.h"
#include "ble_report.h"
#include "rf_frame.h"
#include <errno.h>
#include <string.h>

_Static_assert(CLAUDIA_RF_FRAME_SIZE == CLAUDIA_MODE_WIRE_MAX, "wire size");
_Static_assert(CLAUDIA_RF_REPORT_SIZE == CLAUDIA_NKRO_SIZE, "report size");

static bool valid_mode(enum claudia_mode mode)
{
    return mode == CLAUDIA_MODE_OFF || mode == CLAUDIA_MODE_USB ||
           mode == CLAUDIA_MODE_BLE || mode == CLAUDIA_MODE_RF;
}
static bool valid_keys(const struct claudia_key_state *keys)
{
    return keys && !(keys->bits[0] & UINT32_C(0x0f)) &&
           !(keys->bits[7] & UINT32_C(0xffffff00));
}
static bool empty_keys(const struct claudia_key_state *keys)
{
    if (!valid_keys(keys)) return false;
    for (unsigned int i = 0; i < 8; ++i) if (keys->bits[i]) return false;
    return true;
}

void claudia_mode_init(struct claudia_mode_manager *m)
{
    memset(m, 0, sizeof(*m));
}
int claudia_mode_request(struct claudia_mode_manager *m, enum claudia_mode mode)
{
    if (!m || !valid_mode(mode)) return -EINVAL;
    if (m->phase == CLAUDIA_PHASE_FAULT) return -EIO;
    m->requested = mode;
    return 0;
}
static int fail(struct claudia_mode_manager *m, int error)
{
    m->pending = false;
    m->phase = CLAUDIA_PHASE_FAULT;
    m->error = error < 0 ? error : -EIO;
    return m->error;
}
static int issue(struct claudia_mode_manager *m, enum claudia_mode_op op,
                 const uint8_t *data, uint8_t len, uint32_t now,
                 struct claudia_mode_action *out)
{
    struct claudia_mode_action a = {0};
    if (++m->next_token == 0) ++m->next_token;
    if (op == CLAUDIA_OP_START) m->session = m->next_token;
    a.op = op; a.mode = m->active; a.token = m->next_token;
    a.session = m->session; a.epoch = m->epoch; a.len = len;
    if (len) memcpy(a.data, data, len);
    m->action = a; m->issued_ms = now; m->pending = true;
    *out = a;
    return 1;
}
static int send_keys(struct claudia_mode_manager *m, const struct claudia_key_state *keys,
                     bool force, uint32_t now, struct claudia_mode_action *out)
{
    uint8_t data[CLAUDIA_MODE_WIRE_MAX] = {0};
    uint8_t len = m->active == CLAUDIA_MODE_BLE ? CLAUDIA_BLE_KBD_SIZE : CLAUDIA_NKRO_SIZE;
    int rc = m->active == CLAUDIA_MODE_BLE ? claudia_ble_encode(keys, data) :
                                            claudia_nkro_encode(keys, data);
    if (rc) return fail(m, rc);
    if (!force && len == m->last_len && !memcmp(data, m->last, len)) return 0;
    if (m->active == CLAUDIA_MODE_RF) {
        struct claudia_rf_frame frame = {.seq = m->rf_seq};
        memcpy(frame.report, data, sizeof(frame.report));
        rc = claudia_rf_encode(&frame, data);
        if (rc) return fail(m, rc);
        ++m->rf_seq;
        len = CLAUDIA_RF_FRAME_SIZE;
    }
    return issue(m, CLAUDIA_OP_SEND, data, len, now, out);
}

int claudia_mode_tick(struct claudia_mode_manager *m, struct claudia_mode_link link,
                      const struct claudia_key_state *keys, uint32_t now_ms,
                      struct claudia_mode_action *out)
{
    const struct claudia_key_state empty = {0};
    if (!m || !out) return -EINVAL;
    if (m->phase == CLAUDIA_PHASE_FAULT) return -EIO;
    if (m->pending) {
        if (now_ms - m->issued_ms >= CLAUDIA_MODE_ACTION_TIMEOUT_MS)
            return fail(m, -ETIMEDOUT);
        return 0;
    }
    if (m->phase == CLAUDIA_PHASE_STOPPING)
        return issue(m, CLAUDIA_OP_STOP, NULL, 0, now_ms, out);
    if (m->phase == CLAUDIA_PHASE_OFF) {
        if (m->requested == CLAUDIA_MODE_OFF) return 0;
        m->active = m->requested;
        m->phase = CLAUDIA_PHASE_STARTING;
        return issue(m, CLAUDIA_OP_START, NULL, 0, now_ms, out);
    }
    bool ready = link.ready && link.mode == m->active && link.session == m->session;
    if (m->requested != m->active) {
        if (ready) {
            m->epoch = link.epoch;
            m->phase = CLAUDIA_PHASE_RELEASE_OLD;
            return send_keys(m, &empty, true, now_ms, out);
        }
        ++m->release_skipped;
        m->phase = CLAUDIA_PHASE_STOPPING;
        return issue(m, CLAUDIA_OP_STOP, NULL, 0, now_ms, out);
    }
    if (!ready) {
        m->phase = CLAUDIA_PHASE_WAIT_LINK;
        m->link_known = false;
        return 0;
    }
    if (!m->link_known || link.epoch != m->epoch || m->phase == CLAUDIA_PHASE_WAIT_LINK) {
        m->link_known = true;
        m->epoch = link.epoch;
        m->phase = CLAUDIA_PHASE_INITIAL_RELEASE;
        return send_keys(m, &empty, true, now_ms, out);
    }
    if (m->phase == CLAUDIA_PHASE_WAIT_CLEAR) {
        if (empty_keys(keys)) m->phase = CLAUDIA_PHASE_ACTIVE;
        return 0;
    }
    if (m->phase != CLAUDIA_PHASE_ACTIVE) return fail(m, -EIO);
    if (!valid_keys(keys)) {
        m->phase = CLAUDIA_PHASE_INITIAL_RELEASE;
        return send_keys(m, &empty, true, now_ms, out);
    }
    return send_keys(m, keys, false, now_ms, out);
}

int claudia_mode_complete(struct claudia_mode_manager *m, uint32_t token,
                          int status, uint32_t now_ms)
{
    if (!m) return -EINVAL;
    if (!m->pending || m->action.token != token) return -ESTALE;
    if (now_ms - m->issued_ms >= CLAUDIA_MODE_ACTION_TIMEOUT_MS)
        return fail(m, -ETIMEDOUT);
    if (status) return fail(m, status);
    m->pending = false;
    switch (m->action.op) {
    case CLAUDIA_OP_START:
        m->phase = CLAUDIA_PHASE_WAIT_LINK;
        m->link_known = false;
        m->last_len = 0;
        m->rf_seq = 0;
        break;
    case CLAUDIA_OP_STOP:
        m->active = CLAUDIA_MODE_OFF;
        m->phase = CLAUDIA_PHASE_OFF;
        m->session = 0;
        m->link_known = false;
        m->last_len = 0;
        break;
    case CLAUDIA_OP_SEND:
        if (m->active == CLAUDIA_MODE_RF) {
            m->last_len = CLAUDIA_RF_REPORT_SIZE;
            memcpy(m->last, &m->action.data[3], m->last_len);
        } else {
            m->last_len = m->action.len;
            memcpy(m->last, m->action.data, m->last_len);
        }
        if (m->phase == CLAUDIA_PHASE_RELEASE_OLD) m->phase = CLAUDIA_PHASE_STOPPING;
        else if (m->phase == CLAUDIA_PHASE_INITIAL_RELEASE) m->phase = CLAUDIA_PHASE_WAIT_CLEAR;
        break;
    default:
        return fail(m, -EIO);
    }
    return 0;
}
