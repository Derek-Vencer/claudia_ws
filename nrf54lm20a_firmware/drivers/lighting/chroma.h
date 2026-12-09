#ifndef NRF54LM20A_CHROMA_H
#define NRF54LM20A_CHROMA_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#define CHROMA_GCC_LAB 4u
#define CHROMA_MAX_OPS 32u
struct chroma_op { uint8_t reg, value; bool read; };
struct chroma_plan { struct chroma_op ops[CHROMA_MAX_OPS]; size_t count; };
/* Coordinates are 1-based; chips with 6 switches use the same 18-byte
 * register row stride as 12-switch chips, with unused address gaps. */
int chroma_pwm_location(unsigned int switches,unsigned int sw,unsigned int cs,uint8_t *page,uint8_t *reg);
int chroma_media_address(const uint8_t addresses[4],uint8_t ack,uint8_t *address);
int chroma_reset_plan(struct chroma_plan *p);
int chroma_pixel_plan(struct chroma_plan *p,unsigned int switches,unsigned int sw,unsigned int group,
                      uint8_t red,uint8_t green,uint8_t blue);
#endif
