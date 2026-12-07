#ifndef CLAUDIA_RF_FRAME_H
#define CLAUDIA_RF_FRAME_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CLAUDIA_RF_FRAME_SIZE 32u
#define CLAUDIA_RF_REPORT_SIZE 29u
#define CLAUDIA_RF_TAG 0xc1u

/* v1 lab wire format: tag, LE16 sequence, 29-byte NKRO report.
 * No authentication or replay protection; not a production protocol. */
struct claudia_rf_frame {
    uint16_t seq;
    uint8_t report[CLAUDIA_RF_REPORT_SIZE];
};
int claudia_rf_encode(const struct claudia_rf_frame *frame,
                      uint8_t out[CLAUDIA_RF_FRAME_SIZE]);
int claudia_rf_decode(const uint8_t *data, size_t len,
                      struct claudia_rf_frame *out);

enum claudia_rf_order { CLAUDIA_RF_FIRST, CLAUDIA_RF_NEXT,
                        CLAUDIA_RF_GAP, CLAUDIA_RF_DUP, CLAUDIA_RF_OLD };
struct claudia_rf_tracker {
    bool valid;
    uint16_t last;
};
/* Single sender/session only; initialize to zero at session start.
 * Half-range ordering is ambiguous for jumps >= 32768. Missing is an
 * estimate of skipped application sequences, not a measured air PER. */
enum claudia_rf_order claudia_rf_track(struct claudia_rf_tracker *tracker,
                                       uint16_t seq, uint16_t *missing);
int claudia_rf_selftest(void);
#endif
