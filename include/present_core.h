#ifndef PW_PRESENT_CORE_H
#define PW_PRESENT_CORE_H
#include <stdint.h>
/* Standalone user-mode code/data: no kernel/PRX pointers, imports or callbacks. */
typedef struct {
    uint32_t enabled,mode_address,original_table,calls,applied,declined;
    int32_t original_top,target_top,last_delta;
    uint32_t nominal,active,last_nominal,clear_pending,clear_requests;
    uint8_t coefficients[8];
    uint32_t resolution_base;
    int32_t original_left,target_left,delta_x;
    uint32_t fitted,recomputed,cached,cache_valid,key[4];
    uint16_t source[6];
    uint8_t resolution[12];
    int32_t clip[4]; /* Inclusive panel bounds: left,top,right,bottom. */
    uint32_t clip_active;
    uint32_t clip_applied,clip_rejected;
} PwPresentData;
#define PW_PRESENT_CENTER 1U
#define PW_PRESENT_FIT 2U
uint64_t pw_present_run(volatile PwPresentData *,uint32_t table,volatile uint8_t *gp,uint32_t pal,uint32_t resolution);
unsigned int pw_present_trampoline(uint32_t *out,uint32_t stub,uint32_t function,uint32_t data,uint32_t hook,uint32_t original);
unsigned int pw_present_clip_trampoline(uint32_t *out,uint32_t data,uint32_t hook);
#endif
