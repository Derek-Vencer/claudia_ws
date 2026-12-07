#include "matrix_filter.h"
#include <errno.h>
#include <string.h>

static bool frame_valid(const struct claudia_matrix_frame *f)
{
    if (!f) return false;
    for (unsigned int s = 0; s < CLAUDIA_MATRIX_S; ++s)
        if (f->s[s] & ~CLAUDIA_MATRIX_R_MASK) return false;
    return true;
}

int claudia_debounce_init(struct claudia_debounce *d, struct claudia_debounce_config cfg)
{
    if (!d || !cfg.max_gap_us || cfg.max_gap_us > INT32_MAX ||
        cfg.press_us > INT32_MAX || cfg.release_us > INT32_MAX) return -EINVAL;
    memset(d, 0, sizeof(*d));
    d->cfg = cfg;
    d->initialized = true;
    return 0;
}

int claudia_debounce_update(struct claudia_debounce *d,
                            const struct claudia_matrix_frame *raw, uint32_t now_us)
{
    int edges = 0;
    if (!d || !d->initialized || !raw) return -EINVAL;
    if (!frame_valid(raw)) return -ERANGE;
    uint32_t gap = now_us - d->last_us;
    if (d->started && gap > INT32_MAX) return -ERANGE;
    bool restart = !d->started || gap > d->cfg.max_gap_us;
    for (unsigned int s = 0; s < CLAUDIA_MATRIX_S; ++s) {
        for (unsigned int r = 0; r < CLAUDIA_MATRIX_R; ++r) {
            uint32_t bit = UINT32_C(1) << r;
            bool pressed = (raw->s[s] & bit) != 0u;
            bool stable = (d->stable.s[s] & bit) != 0u;
            bool candidate = (d->candidate.s[s] & bit) != 0u;
            if (restart || pressed != candidate || pressed == stable) {
                d->since[s][r] = now_us;
                if (pressed) d->candidate.s[s] |= bit;
                else d->candidate.s[s] &= ~bit;
            }
            if (pressed == stable) continue;
            uint32_t threshold = pressed ? d->cfg.press_us : d->cfg.release_us;
            if (now_us - d->since[s][r] >= threshold) {
                if (pressed) d->stable.s[s] |= bit;
                else d->stable.s[s] &= ~bit;
                ++edges;
            }
        }
    }
    d->last_us = now_us;
    d->started = true;
    return edges;
}

int claudia_keymap_apply(const struct claudia_keymap *map,
                         const struct claudia_matrix_frame *stable,
                         struct claudia_key_state *out)
{
    struct claudia_key_state next = {0};
    if (!map || !stable || !out) return -EINVAL;
    if (!frame_valid(stable)) return -ERANGE;
    for (unsigned int s = 0; s < CLAUDIA_MATRIX_S; ++s) {
        for (unsigned int r = 0; r < CLAUDIA_MATRIX_R; ++r) {
            uint8_t usage = map->usage[s][r];
            if (!usage) continue;
            if (usage < 4u || usage > 0xe7u) return -ERANGE;
            if (stable->s[s] & (UINT32_C(1) << r))
                next.bits[usage / 32u] |= UINT32_C(1) << (usage % 32u);
        }
    }
    *out = next;
    return 0;
}

bool claudia_key_pressed(const struct claudia_key_state *state, uint8_t usage)
{
    return state && (state->bits[usage / 32u] & (UINT32_C(1) << (usage % 32u))) != 0u;
}
