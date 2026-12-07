#include "dfu_policy.h"
#include <errno.h>
#include <string.h>

static bool gates(struct claudia_dfu_gate g)
{
    return g.authorized && g.power_ok && g.io_quiet && g.storage_ok &&
        g.current_confirmed && g.revert_supported;
}
static bool same_image(const struct claudia_dfu_image *a, const struct claudia_dfu_image *b)
{
    return a && b && a->target == b->target && a->size == b->size &&
        a->release == b->release && a->security_counter == b->security_counter &&
        !memcmp(a->sha256, b->sha256, CLAUDIA_DFU_DIGEST_SIZE);
}
int claudia_dfu_init(struct claudia_dfu_policy *d, struct claudia_dfu_config cfg)
{
    if (!d || !cfg.target || !cfg.staging_capacity) return -EINVAL;
    memset(d, 0, sizeof(*d));
    d->cfg = cfg;
    d->initialized = true;
    return 0;
}
bool claudia_dfu_busy(const struct claudia_dfu_policy *d)
{
    return !d || !d->initialized || d->state != CLAUDIA_DFU_IDLE;
}
void claudia_dfu_cancel(struct claudia_dfu_policy *d)
{
    if (!d || !d->initialized || d->state == CLAUDIA_DFU_IDLE) return;
    if (d->state == CLAUDIA_DFU_MARKING || d->state == CLAUDIA_DFU_REBOOT_READY ||
        d->state == CLAUDIA_DFU_RECOVERY_REQUIRED) d->state = CLAUDIA_DFU_RECOVERY_REQUIRED;
    else d->state = CLAUDIA_DFU_ABORT_REQUIRED;
    /* Backend still owns any outstanding operation, even after cancellation. */
}
static int require(struct claudia_dfu_policy *d, enum claudia_dfu_state state, struct claudia_dfu_gate gate)
{
    if (!d || !d->initialized) return -EINVAL;
    if (d->state != state) return -EPERM;
    if (!gates(gate)) { claudia_dfu_cancel(d); return -EACCES; }
    return 0;
}
int claudia_dfu_begin(struct claudia_dfu_policy *d, const struct claudia_dfu_image *image,
                       struct claudia_dfu_gate gate, bool manifest_authenticated)
{
    if (!d || !d->initialized || !image) return -EINVAL;
    if (d->state != CLAUDIA_DFU_IDLE) return -EBUSY;
    if (!gates(gate) || !manifest_authenticated) return -EACCES;
    if (image->target != d->cfg.target || image->release <= d->cfg.active_release ||
        image->security_counter < d->cfg.security_floor) return -EPERM;
    if (!image->size || image->size > d->cfg.staging_capacity) return -ERANGE;
    d->image = *image;
    d->written = 0;
    d->state = CLAUDIA_DFU_RECEIVING;
    return 0;
}
int claudia_dfu_prepare(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate,
                         uint32_t offset, uint32_t len, uint32_t *token)
{
    int rc = require(d, CLAUDIA_DFU_RECEIVING, gate);
    if (rc) return rc;
    if (!token || !len) return -EINVAL;
    if (d->pending_len) return -EBUSY;
    if (offset != d->written || len > d->image.size - d->written) return -ERANGE;
    if (d->next_token == UINT32_MAX) { claudia_dfu_cancel(d); return -EOVERFLOW; }
    d->token = ++d->next_token;
    d->pending_len = len;
    *token = d->token;
    return 0;
}
int claudia_dfu_written(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate,
                         uint32_t token, int status)
{
    if (!d || !d->initialized) return -EINVAL;
    if (d->state != CLAUDIA_DFU_RECEIVING || !d->pending_len || token != d->token) return -ESTALE;
    int rc = require(d, CLAUDIA_DFU_RECEIVING, gate);
    if (rc) return rc;
    if (status) { claudia_dfu_cancel(d); return status < 0 ? status : -EIO; }
    d->written += d->pending_len;
    d->pending_len = 0;
    return 0;
}
int claudia_dfu_finish(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate)
{
    int rc = require(d, CLAUDIA_DFU_RECEIVING, gate);
    if (rc) return rc;
    if (d->pending_len) return -EBUSY;
    if (d->written != d->image.size) return -EAGAIN;
    d->state = CLAUDIA_DFU_VERIFYING;
    return 0;
}
int claudia_dfu_verified(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate,
                          const struct claudia_dfu_image *actual, bool authenticated)
{
    int rc = require(d, CLAUDIA_DFU_VERIFYING, gate);
    if (rc) return rc;
    if (!authenticated || !same_image(&d->image, actual)) {
        claudia_dfu_cancel(d); return -EBADMSG;
    }
    d->state = CLAUDIA_DFU_VERIFIED;
    return 0;
}
int claudia_dfu_request_test(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate)
{
    int rc = require(d, CLAUDIA_DFU_VERIFIED, gate);
    if (rc) return rc;
    d->state = CLAUDIA_DFU_MARKING;
    return 0;
}
int claudia_dfu_test_marked(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate, int status)
{
    int rc = require(d, CLAUDIA_DFU_MARKING, gate);
    if (rc) return rc;
    if (status) { claudia_dfu_cancel(d); return status < 0 ? status : -EIO; }
    d->state = CLAUDIA_DFU_REBOOT_READY;
    return 0;
}
int claudia_dfu_reboot_check(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate)
{
    return require(d, CLAUDIA_DFU_REBOOT_READY, gate);
}
int claudia_dfu_cleanup(struct claudia_dfu_policy *d, bool quiesced,
                         bool no_boot_request, bool staging_safe)
{
    if (!d || !d->initialized) return -EINVAL;
    if (d->state != CLAUDIA_DFU_ABORT_REQUIRED) return -EPERM;
    if (!no_boot_request) { d->state = CLAUDIA_DFU_RECOVERY_REQUIRED; return -EPERM; }
    if (!quiesced || !staging_safe) return -EBUSY;
    memset(&d->image, 0, sizeof(d->image));
    d->written = 0; d->pending_len = 0; d->token = 0;
    d->state = CLAUDIA_DFU_IDLE; /* next_token retained, no stale reuse. */
    return 0;
}
enum claudia_dfu_trial claudia_dfu_trial_decide(const struct claudia_dfu_image *expected,
    const struct claudia_dfu_image *running, bool verified_trial, bool revert_supported,
    bool power_ok, bool io_quiet, enum claudia_dfu_health health)
{
    if (!verified_trial || !revert_supported || !power_ok || !io_quiet ||
        !expected || !expected->target || !expected->size || !same_image(expected, running))
        return CLAUDIA_DFU_HOLD;
    if (health == CLAUDIA_DFU_HEALTH_PASS) return CLAUDIA_DFU_CONFIRM_ELIGIBLE;
    if (health == CLAUDIA_DFU_HEALTH_FAIL) return CLAUDIA_DFU_REVERT_REQUEST;
    return CLAUDIA_DFU_HOLD;
}
