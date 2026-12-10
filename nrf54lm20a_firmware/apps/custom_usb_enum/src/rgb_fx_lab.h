#ifndef CLAUDIA_RGB_FX_LAB_H
#define CLAUDIA_RGB_FX_LAB_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define RGB_FX_SET 0xe6u
#define RGB_FX_INFO 0xe7u
#define RGB_FX_PIXEL 0xe8u
#define RGB_FX_BIND 0xe9u
bool rgb_fx_quiet(void);
bool rgb_fx_running(void);
void rgb_fx_stop(void);
void rgb_fx_keys(const uint32_t stable[8]);
int rgb_fx_api(const uint8_t *q,size_t len,uint8_t out[32],
               bool available,bool can_start);
#endif
