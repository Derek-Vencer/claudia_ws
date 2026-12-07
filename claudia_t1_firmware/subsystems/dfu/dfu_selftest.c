#include "dfu_policy.h"
#include <errno.h>
#include <stddef.h>

#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)
static const struct claudia_dfu_config cfg = {1, 10, 5, 128};
static const struct claudia_dfu_gate ok = {true,true,true,true,true,true};
static const struct claudia_dfu_image img = {1, 128, 11, 5, {1,2,3}};
static int stage(struct claudia_dfu_policy *d)
{
    uint32_t token;
    CHECK(claudia_dfu_begin(d, &img, ok, true) == 0);
    CHECK(claudia_dfu_prepare(d, ok, 0, img.size, &token) == 0);
    CHECK(claudia_dfu_written(d, ok, token, 0) == 0);
    CHECK(claudia_dfu_finish(d, ok) == 0);
    CHECK(claudia_dfu_verified(d, ok, &img, true) == 0);
    return 0;
}
int claudia_dfu_selftest(void)
{
    struct claudia_dfu_policy d = {0};
    struct claudia_dfu_image bad = img;
    struct claudia_dfu_gate g = ok;
    uint32_t token, old;
    CHECK(claudia_dfu_busy(&d));
    CHECK(claudia_dfu_init(&d, (struct claudia_dfu_config){0}) == -EINVAL);
    CHECK(claudia_dfu_init(&d, cfg) == 0 && !claudia_dfu_busy(&d));
    g.power_ok = false;
    CHECK(claudia_dfu_begin(&d, &img, g, true) == -EACCES);
    g = ok; g.revert_supported = false;
    CHECK(claudia_dfu_begin(&d, &img, g, true) == -EACCES);
    g = ok; g.current_confirmed = false;
    CHECK(claudia_dfu_begin(&d, &img, g, true) == -EACCES);
    CHECK(claudia_dfu_begin(&d, &img, ok, false) == -EACCES);
    bad.target = 2;
    CHECK(claudia_dfu_begin(&d, &bad, ok, true) == -EPERM);
    bad = img; bad.release = 10;
    CHECK(claudia_dfu_begin(&d, &bad, ok, true) == -EPERM);
    bad = img; bad.security_counter = 4;
    CHECK(claudia_dfu_begin(&d, &bad, ok, true) == -EPERM);
    bad = img; bad.size = 129;
    CHECK(claudia_dfu_begin(&d, &bad, ok, true) == -ERANGE);
    bad.size = 0;
    CHECK(claudia_dfu_begin(&d, &bad, ok, true) == -ERANGE);
    CHECK(claudia_dfu_begin(&d, &img, ok, true) == 0 && claudia_dfu_busy(&d));
    CHECK(claudia_dfu_begin(&d, &img, ok, true) == -EBUSY);
    CHECK(claudia_dfu_request_test(&d, ok) == -EPERM);
    CHECK(claudia_dfu_finish(&d, ok) == -EAGAIN);
    CHECK(claudia_dfu_prepare(&d, ok, 0, UINT32_MAX, &token) == -ERANGE);
    CHECK(claudia_dfu_prepare(&d, ok, 1, 1, &token) == -ERANGE);
    CHECK(claudia_dfu_prepare(&d, ok, 0, 0, &token) == -EINVAL);
    CHECK(claudia_dfu_prepare(&d, ok, 0, 64, &token) == 0);
    old = token;
    CHECK(claudia_dfu_prepare(&d, ok, 0, 64, &token) == -EBUSY);
    CHECK(claudia_dfu_finish(&d, ok) == -EBUSY);
    CHECK(claudia_dfu_written(&d, ok, token + 1, 0) == -ESTALE && !d.written);
    CHECK(claudia_dfu_written(&d, ok, token, 0) == 0 && d.written == 64);
    CHECK(claudia_dfu_written(&d, ok, token, 0) == -ESTALE);
    CHECK(claudia_dfu_prepare(&d, ok, 0, 64, &token) == -ERANGE);
    CHECK(claudia_dfu_prepare(&d, ok, 64, 65, &token) == -ERANGE);
    CHECK(claudia_dfu_prepare(&d, ok, 64, 64, &token) == 0);
    CHECK(claudia_dfu_written(&d, ok, token, 0) == 0 && d.written == 128);
    CHECK(claudia_dfu_finish(&d, ok) == 0 && d.state == CLAUDIA_DFU_VERIFYING);
    bad = img; bad.sha256[31] ^= 1;
    CHECK(claudia_dfu_verified(&d, ok, &bad, true) == -EBADMSG && d.state == CLAUDIA_DFU_ABORT_REQUIRED);
    CHECK(claudia_dfu_cleanup(&d, false, true, true) == -EBUSY && claudia_dfu_busy(&d));
    CHECK(claudia_dfu_cleanup(&d, true, true, true) == 0 && !claudia_dfu_busy(&d));
    CHECK(claudia_dfu_begin(&d, &img, ok, true) == 0);
    CHECK(claudia_dfu_prepare(&d, ok, 0, 128, &token) == 0 && token > old);
    CHECK(claudia_dfu_written(&d, ok, old, 0) == -ESTALE);
    g = ok; g.power_ok = false;
    CHECK(claudia_dfu_written(&d, g, token, 0) == -EACCES && d.state == CLAUDIA_DFU_ABORT_REQUIRED);
    CHECK(claudia_dfu_cleanup(&d, true, true, true) == 0);
    CHECK(claudia_dfu_begin(&d, &img, ok, true) == 0);
    CHECK(claudia_dfu_prepare(&d, ok, 0, 1, &token) == 0);
    CHECK(claudia_dfu_written(&d, ok, token, -EIO) == -EIO && d.state == CLAUDIA_DFU_ABORT_REQUIRED);
    CHECK(claudia_dfu_cleanup(&d, true, true, true) == 0);
    CHECK(claudia_dfu_begin(&d, &img, ok, true) == 0);
    CHECK(claudia_dfu_prepare(&d, ok, 0, 128, &token) == 0);
    claudia_dfu_cancel(&d);
    CHECK(claudia_dfu_written(&d, ok, token, 0) == -ESTALE);
    CHECK(claudia_dfu_cleanup(&d, true, true, false) == -EBUSY);
    CHECK(claudia_dfu_cleanup(&d, true, true, true) == 0);
    CHECK(claudia_dfu_begin(&d, &img, ok, true) == 0);
    CHECK(claudia_dfu_prepare(&d, ok, 0, 128, &token) == 0);
    CHECK(claudia_dfu_written(&d, ok, token, 0) == 0);
    CHECK(claudia_dfu_finish(&d, ok) == 0);
    CHECK(claudia_dfu_verified(&d, ok, &img, false) == -EBADMSG);
    CHECK(claudia_dfu_cleanup(&d, true, true, true) == 0);
    CHECK(stage(&d) == 0);
    CHECK(claudia_dfu_request_test(&d, ok) == 0 && d.state == CLAUDIA_DFU_MARKING);
    CHECK(claudia_dfu_request_test(&d, ok) == -EPERM);
    CHECK(claudia_dfu_test_marked(&d, ok, -EIO) == -EIO && d.state == CLAUDIA_DFU_RECOVERY_REQUIRED);
    CHECK(claudia_dfu_cleanup(&d, true, true, true) == -EPERM);
    /* Independent fixtures: no actual boot operation was issued. */
    CHECK(claudia_dfu_init(&d, cfg) == 0 && stage(&d) == 0);
    CHECK(claudia_dfu_request_test(&d, ok) == 0);
    CHECK(claudia_dfu_reboot_check(&d, ok) == -EPERM);
    CHECK(claudia_dfu_test_marked(&d, ok, 0) == 0 && d.state == CLAUDIA_DFU_REBOOT_READY);
    CHECK(claudia_dfu_reboot_check(&d, ok) == 0 && claudia_dfu_busy(&d));
    g = ok; g.io_quiet = false;
    CHECK(claudia_dfu_reboot_check(&d, g) == -EACCES && d.state == CLAUDIA_DFU_RECOVERY_REQUIRED);
    CHECK(claudia_dfu_init(&d, cfg) == 0 && stage(&d) == 0);
    claudia_dfu_cancel(&d);
    CHECK(claudia_dfu_cleanup(&d, true, false, true) == -EPERM && d.state == CLAUDIA_DFU_RECOVERY_REQUIRED);
    CHECK(claudia_dfu_init(&d, cfg) == 0);
    CHECK(claudia_dfu_begin(&d, &img, ok, true) == 0);
    d.next_token = UINT32_MAX;
    CHECK(claudia_dfu_prepare(&d, ok, 0, 1, &token) == -EOVERFLOW);
    CHECK(claudia_dfu_trial_decide(&img, &img, true, true, true, true, CLAUDIA_DFU_HEALTH_PENDING) == CLAUDIA_DFU_HOLD);
    CHECK(claudia_dfu_trial_decide(&img, &img, true, true, true, true, CLAUDIA_DFU_HEALTH_PASS) == CLAUDIA_DFU_CONFIRM_ELIGIBLE);
    CHECK(claudia_dfu_trial_decide(&img, &img, true, true, true, true, CLAUDIA_DFU_HEALTH_FAIL) == CLAUDIA_DFU_REVERT_REQUEST);
    CHECK(claudia_dfu_trial_decide(&img, &bad, true, true, true, true, CLAUDIA_DFU_HEALTH_PASS) == CLAUDIA_DFU_HOLD);
    CHECK(claudia_dfu_trial_decide(&img, &img, false, true, true, true, CLAUDIA_DFU_HEALTH_PASS) == CLAUDIA_DFU_HOLD);
    CHECK(claudia_dfu_trial_decide(&img, &img, true, false, true, true, CLAUDIA_DFU_HEALTH_PASS) == CLAUDIA_DFU_HOLD);
    CHECK(claudia_dfu_trial_decide(&img, &img, true, true, false, true, CLAUDIA_DFU_HEALTH_FAIL) == CLAUDIA_DFU_HOLD);
    CHECK(claudia_dfu_trial_decide(&img, &img, true, true, true, false, CLAUDIA_DFU_HEALTH_PASS) == CLAUDIA_DFU_HOLD);
    return 0;
}
