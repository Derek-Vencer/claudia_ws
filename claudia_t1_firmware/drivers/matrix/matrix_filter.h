#ifndef CLAUDIA_MATRIX_FILTER_H
#define CLAUDIA_MATRIX_FILTER_H
#include "matrix_scan.h"

/* Timestamp units: microseconds, modulo 2^32. Single caller only. */
struct claudia_debounce_config {
    uint32_t press_us, release_us, max_gap_us;
};
struct claudia_debounce {
    struct claudia_debounce_config cfg;
    struct claudia_matrix_frame stable, candidate;
    uint32_t since[CLAUDIA_MATRIX_S][CLAUDIA_MATRIX_R];
    uint32_t last_us;
    bool started, initialized;
};
/* All keys initially released. Reinitialize after an ambiguous time gap. */
int claudia_debounce_init(struct claudia_debounce *d, struct claudia_debounce_config cfg);
/* Only submit successful complete scans. Returns committed edge count or
 * negative errno. Invalid input leaves state unchanged. A gap exceeding
 * max_gap_us restarts pending candidates, not the committed state. */
int claudia_debounce_update(struct claudia_debounce *d,
                            const struct claudia_matrix_frame *raw, uint32_t now_us);

/* Logical Keyboard/Keypad usage IDs (page 0x07); 0 means unassigned.
 * Numeric range check is not a full USB usage-table validity check. */
struct claudia_keymap { uint8_t usage[CLAUDIA_MATRIX_S][CLAUDIA_MATRIX_R]; };
struct claudia_key_state { uint32_t bits[8]; };
int claudia_keymap_apply(const struct claudia_keymap *map,
                         const struct claudia_matrix_frame *stable,
                         struct claudia_key_state *out);
bool claudia_key_pressed(const struct claudia_key_state *state, uint8_t usage);
int claudia_filter_selftest(void);
#endif
