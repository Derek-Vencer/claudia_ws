#ifndef NRF54LM20A_KEYMAP_NV_H
#define NRF54LM20A_KEYMAP_NV_H
#include "keymap_store.h"
#define KM_NV_STATUS_GET 0x6au
#define KM_NV_FACTORY_RESET 0x03u
void km_nv_init(struct km_state *k);
void km_nv_changed(void);
void km_nv_service(const struct km_state *k,bool idle);
int km_nv_factory(const struct km_state *defaults);
void km_nv_reply(const struct km_state *k,int operation_rc,uint8_t out[32]);
void km_nv_status(void);
#endif
