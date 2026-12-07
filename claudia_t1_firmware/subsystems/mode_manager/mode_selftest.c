#include "mode_manager.h"
#include "rf_frame.h"
#include <errno.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)
static bool release(const struct claudia_mode_action *a)
{
    if (a->op != CLAUDIA_OP_SEND) return false;
    unsigned int offset = a->mode == CLAUDIA_MODE_RF ? 3u : 0u;
    for (unsigned int i = offset; i < a->len; ++i) if (a->data[i]) return false;
    return a->len > offset;
}
int claudia_mode_selftest(void)
{
    struct claudia_mode_manager m;
    struct claudia_mode_action a;
    struct claudia_mode_link link = {0};
    struct claudia_key_state empty = {0}, held = {0}, invalid = {0};
    held.bits[0] = UINT32_C(1) << 4;
    invalid.bits[0] = 1;
    claudia_mode_init(&m);
    CHECK(claudia_mode_request(&m, (enum claudia_mode)99) == -EINVAL);
    CHECK(claudia_mode_tick(&m, link, &held, 0, &a) == 0);
    CHECK(claudia_mode_request(&m, CLAUDIA_MODE_USB) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 1, &a) == 1 && a.op == CLAUDIA_OP_START);
    CHECK(a.mode == CLAUDIA_MODE_USB && a.session == a.token);
    CHECK(claudia_mode_tick(&m, link, &held, 2, &a) == 0);
    CHECK(claudia_mode_complete(&m, a.token + 1, 0, 2) == -ESTALE && m.pending);
    CHECK(claudia_mode_complete(&m, a.token, 0, 2) == 0);
    link = (struct claudia_mode_link){CLAUDIA_MODE_USB, a.session + 1, 1, true};
    CHECK(claudia_mode_tick(&m, link, &held, 3, &a) == 0);
    link.session = a.session;
    CHECK(claudia_mode_tick(&m, link, &held, 4, &a) == 1 && a.len == 29 && release(&a));
    CHECK(claudia_mode_complete(&m, a.token, 0, 5) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 6, &a) == 0 && m.phase == CLAUDIA_PHASE_WAIT_CLEAR);
    CHECK(claudia_mode_tick(&m, link, NULL, 7, &a) == 0 && m.phase == CLAUDIA_PHASE_WAIT_CLEAR);
    CHECK(claudia_mode_tick(&m, link, &empty, 8, &a) == 0 && m.phase == CLAUDIA_PHASE_ACTIVE);
    CHECK(claudia_mode_tick(&m, link, &held, 9, &a) == 1 && a.data[1] == 1);
    CHECK(claudia_mode_complete(&m, a.token, 0, 10) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 11, &a) == 0);
    CHECK(claudia_mode_request(&m, CLAUDIA_MODE_BLE) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 12, &a) == 1 && a.mode == CLAUDIA_MODE_USB && release(&a));
    uint32_t old_token = a.token;
    CHECK(claudia_mode_tick(&m, link, &held, 13, &a) == 0);
    CHECK(claudia_mode_complete(&m, old_token, 0, 13) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 14, &a) == 1 && a.op == CLAUDIA_OP_STOP);
    CHECK(claudia_mode_complete(&m, old_token, 0, 15) == -ESTALE);
    CHECK(claudia_mode_complete(&m, a.token, 0, 15) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 16, &a) == 1 && a.mode == CLAUDIA_MODE_BLE && a.op == CLAUDIA_OP_START);
    CHECK(claudia_mode_complete(&m, a.token, 0, 17) == 0);
    link = (struct claudia_mode_link){CLAUDIA_MODE_BLE, a.session, 1, true};
    CHECK(claudia_mode_tick(&m, link, &held, 18, &a) == 1 && a.len == 8 && release(&a));
    CHECK(claudia_mode_complete(&m, a.token, 0, 19) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 20, &a) == 0);
    CHECK(claudia_mode_tick(&m, link, &empty, 21, &a) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 22, &a) == 1 && a.data[2] == 4);
    CHECK(claudia_mode_complete(&m, a.token, 0, 23) == 0);
    ++link.epoch;
    CHECK(claudia_mode_tick(&m, link, &held, 24, &a) == 1 && release(&a));
    CHECK(claudia_mode_complete(&m, a.token, 0, 25) == 0);
    CHECK(claudia_mode_tick(&m, link, &empty, 26, &a) == 0);
    CHECK(claudia_mode_tick(&m, link, &invalid, 27, &a) == 1 && release(&a));
    CHECK(claudia_mode_complete(&m, a.token, 0, 28) == 0);
    CHECK(claudia_mode_tick(&m, link, &invalid, 29, &a) == 0 && m.phase == CLAUDIA_PHASE_WAIT_CLEAR);
    link.ready = false;
    CHECK(claudia_mode_request(&m, CLAUDIA_MODE_RF) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 30, &a) == 1 && a.op == CLAUDIA_OP_STOP && m.release_skipped == 1);
    CHECK(claudia_mode_complete(&m, a.token, 0, 31) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 32, &a) == 1 && a.mode == CLAUDIA_MODE_RF && a.op == CLAUDIA_OP_START);
    CHECK(claudia_mode_complete(&m, a.token, 0, 33) == 0);
    link = (struct claudia_mode_link){CLAUDIA_MODE_RF, a.session, 1, true};
    CHECK(claudia_mode_tick(&m, link, &held, 34, &a) == 1 && a.len == 32 && release(&a));
    CHECK(a.data[0] == CLAUDIA_RF_TAG && a.data[1] == 0 && a.data[2] == 0);
    CHECK(claudia_mode_complete(&m, a.token, 0, 35) == 0);
    CHECK(claudia_mode_tick(&m, link, &empty, 36, &a) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 37, &a) == 1 && a.data[1] == 1 && a.data[4] == 1);
    CHECK(claudia_mode_complete(&m, a.token, 0, 38) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 39, &a) == 0);
    link.ready = false;
    CHECK(claudia_mode_tick(&m, link, &held, 40, &a) == 0 && m.phase == CLAUDIA_PHASE_WAIT_LINK);
    link.ready = true;
    CHECK(claudia_mode_tick(&m, link, &held, 41, &a) == 1 && release(&a));
    CHECK(claudia_mode_complete(&m, a.token, 0, 42) == 0);
    CHECK(claudia_mode_request(&m, CLAUDIA_MODE_OFF) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 43, &a) == 1 && release(&a));
    CHECK(claudia_mode_complete(&m, a.token, 0, 44) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 45, &a) == 1 && a.op == CLAUDIA_OP_STOP);
    CHECK(claudia_mode_request(&m, CLAUDIA_MODE_USB) == 0);
    CHECK(claudia_mode_tick(&m, link, &held, 46, &a) == 0);
    CHECK(claudia_mode_complete(&m, a.token, -EIO, 47) == -EIO && m.phase == CLAUDIA_PHASE_FAULT);
    CHECK(claudia_mode_tick(&m, link, &empty, 48, &a) == -EIO);
    CHECK(claudia_mode_request(&m, CLAUDIA_MODE_OFF) == -EIO);
    claudia_mode_init(&m);
    CHECK(claudia_mode_request(&m, CLAUDIA_MODE_USB) == 0);
    CHECK(claudia_mode_tick(&m, link, &empty, UINT32_MAX - 499u, &a) == 1);
    CHECK(claudia_mode_tick(&m, link, &empty, 499, &a) == 0);
    CHECK(claudia_mode_tick(&m, link, &empty, 500, &a) == -ETIMEDOUT);
    CHECK(claudia_mode_complete(&m, a.token, 0, 501) == -ESTALE);
    claudia_mode_init(&m);
    CHECK(claudia_mode_request(&m, CLAUDIA_MODE_BLE) == 0);
    CHECK(claudia_mode_tick(&m, link, &empty, 0, &a) == 1);
    CHECK(claudia_mode_complete(&m, a.token, 0, 1000) == -ETIMEDOUT);
    return 0;
}
