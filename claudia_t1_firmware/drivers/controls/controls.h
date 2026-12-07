#ifndef CLAUDIA_CONTROLS_H
#define CLAUDIA_CONTROLS_H
#include <stdbool.h>
#include <stdint.h>

#define CLAUDIA_ENCODERS 2u
/* AB = (A << 1) | B. Full-step uses one detent state; half-step also
 * uses its bitwise opposite. Direction is a configurable convention. */
struct claudia_encoder_config { uint8_t detent_ab, edges; bool reverse; };
struct claudia_encoder {
    struct claudia_encoder_config cfg;
    uint8_t previous;
    int8_t partial;
    bool initialized, synced;
    uint32_t invalid;
};
int claudia_encoder_init(struct claudia_encoder *e, struct claudia_encoder_config cfg);
/* Re-arm after power, input error or sampling gap; no synthetic steps. */
void claudia_encoder_resync(struct claudia_encoder *e);
/* Valid coherent sample only. Returns status; *step = -1, 0 or +1. */
int claudia_encoder_sample(struct claudia_encoder *e, uint8_t ab, int8_t *step);

/* Consumer page 0x0C, separate from keyboard page 0x07.
 * Speaker mute is not microphone mute. No product assignments implied. */
enum claudia_media_usage {
    CLAUDIA_MEDIA_RELEASE = 0, CLAUDIA_MEDIA_NEXT = 0xb5,
    CLAUDIA_MEDIA_PREV = 0xb6, CLAUDIA_MEDIA_PLAY_PAUSE = 0xcd,
    CLAUDIA_MEDIA_MUTE = 0xe2, CLAUDIA_MEDIA_VOL_UP = 0xe9,
    CLAUDIA_MEDIA_VOL_DOWN = 0xea
};
#define CLAUDIA_MEDIA_CAPACITY 16u
#define CLAUDIA_MEDIA_TIMEOUT_MS 1000u
/* Semantic consumer action, not a combined USB/BLE/RF wire format. */
struct claudia_media_action { uint32_t token, epoch; uint16_t usage; };
struct claudia_media {
    uint16_t queue[CLAUDIA_MEDIA_CAPACITY];
    uint8_t head, count;
    bool ready, synced, pressed, pending;
    uint32_t epoch, next_token, issued_ms, dropped;
    int fault;
    struct claudia_media_action in_flight;
};
/* Single owner. Init only after quiescing old transport/callbacks. */
void claudia_media_init(struct claudia_media *m);
/* On a changed link/epoch, discard old events; adapter must quiesce
 * old sends before marking a new link ready. */
int claudia_media_link(struct claudia_media *m, bool ready, uint32_t epoch);
/* Accept one pulse only when synchronized and ready. Full queue rejects
 * newest event. Local actions (profile, mic, haptic etc.) are not usages. */
int claudia_media_enqueue(struct claudia_media *m, uint16_t usage);
/* 1 = copy and dispatch once; 0 = wait; negative = fault/error.
 * Initial zero, then press/release pairs; completion before next action.
 * Time in ordered uint32_t milliseconds with gaps < half range. */
int claudia_media_tick(struct claudia_media *m, uint32_t now, struct claudia_media_action *out);
int claudia_media_complete(struct claudia_media *m, uint32_t token, uint32_t epoch,
                           int status, uint32_t now);
int claudia_controls_selftest(void);
#endif
