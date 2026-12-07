#ifndef CLAUDIA_POWER_POLICY_H
#define CLAUDIA_POWER_POLICY_H
#include <stdbool.h>
#include <stdint.h>

#define CLAUDIA_POWER_BATTERY_UNKNOWN 255u

enum claudia_power_source { CLAUDIA_SOURCE_UNKNOWN, CLAUDIA_SOURCE_EXTERNAL, CLAUDIA_SOURCE_BATTERY };
enum claudia_battery_health { CLAUDIA_BAT_UNKNOWN, CLAUDIA_BAT_NORMAL, CLAUDIA_BAT_LOW, CLAUDIA_BAT_CRITICAL };
enum claudia_power_level { CLAUDIA_POWER_ACTIVE, CLAUDIA_POWER_DIM,
    CLAUDIA_POWER_SLEEP_CANDIDATE, CLAUDIA_POWER_SHUTDOWN_REQUEST };
enum claudia_power_block {
    CLAUDIA_BLOCK_SOURCE = 1u << 0, CLAUDIA_BLOCK_BATTERY = 1u << 1,
    CLAUDIA_BLOCK_INPUT = 1u << 2, CLAUDIA_BLOCK_ACTIVITY = 1u << 3,
    CLAUDIA_BLOCK_WORK = 1u << 4, CLAUDIA_BLOCK_UPDATE = 1u << 5,
    CLAUDIA_BLOCK_USB = 1u << 6, CLAUDIA_BLOCK_WAKE = 1u << 7,
    CLAUDIA_BLOCK_TRANSPORT = 1u << 8, CLAUDIA_BLOCK_TIMER = 1u << 9,
    CLAUDIA_BLOCK_CRITICAL = 1u << 10
};
struct claudia_power_config {
    uint32_t dim_after_ms, sleep_after_ms, max_gap_ms;
    uint8_t dim_cap_pct, low_cap_pct;
};
struct claudia_power_inputs {
    enum claudia_power_source source;
    enum claudia_battery_health battery;
    uint8_t battery_pct;
    bool input_valid, activity, keys_held, work_pending, update_busy;
    bool usb_active, wake_verified, transport_sleep_ok;
};
struct claudia_power_decision {
    enum claudia_power_level level;
    uint32_t idle_ms, blockers;
    uint8_t aux_cap_pct, battery_pct;
};
struct claudia_power_policy {
    struct claudia_power_config cfg;
    struct claudia_power_inputs previous;
    uint32_t last_ms, idle_ms;
    bool initialized, seen;
};
/* Pure policy, single owner. No ADC conversion or PM/GPIO operations.
 * Battery class and source must be qualified by a future hardware adapter;
 * stale or unknown samples must be reported as unknown. Caps are logical
 * brightness limits, not a current or voltage limit. Sleep/shutdown are
 * recommendations only, never authorization to cut power. */
int claudia_power_init(struct claudia_power_policy *p, struct claudia_power_config cfg);
/* Ordered uint32_t ms samples with gaps < half range. A long gap restarts
 * inactivity. Recheck all wake/work/transport conditions at actual entry.
 * Invalid data returns an error and an ACTIVE/aux-off decision. */
int claudia_power_update(struct claudia_power_policy *p, const struct claudia_power_inputs *in,
                         uint32_t now, struct claudia_power_decision *out);
int claudia_power_selftest(void);
#endif
