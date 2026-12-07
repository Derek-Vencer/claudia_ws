#ifndef CLAUDIA_DFU_POLICY_H
#define CLAUDIA_DFU_POLICY_H
#include <stdbool.h>
#include <stdint.h>

#define CLAUDIA_DFU_DIGEST_SIZE 32u

enum claudia_dfu_state { CLAUDIA_DFU_IDLE, CLAUDIA_DFU_RECEIVING,
    CLAUDIA_DFU_VERIFYING, CLAUDIA_DFU_VERIFIED, CLAUDIA_DFU_MARKING,
    CLAUDIA_DFU_REBOOT_READY, CLAUDIA_DFU_ABORT_REQUIRED,
    CLAUDIA_DFU_RECOVERY_REQUIRED };
/* Values must come from trusted local configuration and an authenticated
 * manifest. This module does not authenticate, parse, hash or sign images. */
struct claudia_dfu_config {
    uint32_t target, active_release, security_floor, staging_capacity;
};
struct claudia_dfu_image {
    uint32_t target, size, release, security_counter;
    uint8_t sha256[CLAUDIA_DFU_DIGEST_SIZE];
};
struct claudia_dfu_gate {
    bool authorized, power_ok, io_quiet, storage_ok, current_confirmed, revert_supported;
};
struct claudia_dfu_policy {
    struct claudia_dfu_config cfg;
    struct claudia_dfu_image image;
    enum claudia_dfu_state state;
    uint32_t written, pending_len, token, next_token;
    bool initialized;
};
/* Single owner. Initialize only with reconciled boot metadata and no old
 * operations/callbacks. Never reset this RAM state to clear a live fault. */
int claudia_dfu_init(struct claudia_dfu_policy *d, struct claudia_dfu_config cfg);
int claudia_dfu_begin(struct claudia_dfu_policy *d, const struct claudia_dfu_image *image,
                       struct claudia_dfu_gate gate, bool manifest_authenticated);
/* Prepare exactly one sequential staging write. No primary-slot writes.
 * Backend owns data and performs bounded writes; completion only after durable
 * success. Tokens protect chunk callbacks within one initialized instance. */
int claudia_dfu_prepare(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate,
                         uint32_t offset, uint32_t len, uint32_t *token);
int claudia_dfu_written(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate,
                         uint32_t token, int status);
int claudia_dfu_finish(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate);
/* Trusted verifier must authenticate the exact immutable staged image and
 * its metadata, and report the digest of that image, not a host assertion. */
int claudia_dfu_verified(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate,
                          const struct claudia_dfu_image *actual, bool authenticated);
/* One test-only boot request; no permanent-upgrade request. Backend must
 * recheck gates, maintain staging ownership and use a revert-capable mode. */
int claudia_dfu_request_test(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate);
int claudia_dfu_test_marked(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate, int status);
int claudia_dfu_reboot_check(struct claudia_dfu_policy *d, struct claudia_dfu_gate gate);
void claudia_dfu_cancel(struct claudia_dfu_policy *d);
/* Cleanup only before boot marking, after backend confirms safe staging,
 * no boot request and quiescence. Post-mark ambiguity needs boot recovery. */
int claudia_dfu_cleanup(struct claudia_dfu_policy *d, bool quiesced,
                         bool no_boot_request, bool staging_safe);
bool claudia_dfu_busy(const struct claudia_dfu_policy *d);

enum claudia_dfu_health { CLAUDIA_DFU_HEALTH_PENDING, CLAUDIA_DFU_HEALTH_PASS, CLAUDIA_DFU_HEALTH_FAIL };
enum claudia_dfu_trial { CLAUDIA_DFU_HOLD, CLAUDIA_DFU_CONFIRM_ELIGIBLE, CLAUDIA_DFU_REVERT_REQUEST };
/* Evaluate after reboot from trusted boot metadata and persisted, authenticated
 * expected image identity. No RAM state or host-provided flags are trusted
 * across reset. Caller still owns actual confirmation/revert/reboot. */
enum claudia_dfu_trial claudia_dfu_trial_decide(const struct claudia_dfu_image *expected,
    const struct claudia_dfu_image *running, bool verified_trial, bool revert_supported,
    bool power_ok, bool io_quiet, enum claudia_dfu_health health);
int claudia_dfu_selftest(void);
#endif
