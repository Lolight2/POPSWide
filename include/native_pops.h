#ifndef POPSWIDE_NATIVE_POPS_H
#define POPSWIDE_NATIVE_POPS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define PW_GTE_BEGIN 0x106ACU
#define PW_GTE_END 0x10B14U
#define PW_GTE_CRC 0x9810D77EU
#define PW_UNRESOLVED_IMPORT 0x8002013AU
int pw_ppsspp_pops(unsigned int firmware);
#define PW_NATIVE_BYTES 512U
#define PW_GTE_PROBES 2U
typedef struct {
    uint32_t offset,crc,entry_words,paired_projection;
    uint32_t words[24]; /* Eight words at entry, RTPT hook and RTPS hook. */
} PwGteProbe;
typedef struct {
    uint32_t hits,ir1,quotient,ofx,lo,hi,sequence;
} PwGteObservation;
typedef struct {
    uint32_t base, text_size, mode_address, table_address, stub_address,module_id,context_crc,gte_begin;
    uint32_t hook[2], jump[2], counter[2];
    int emulator;
    int block, supported, installed, presentation, offset, metrics;
    unsigned int stable, last_check;
    uint32_t observation[2];
    uint32_t display_key;
    unsigned int presentation_state;
    uint16_t display[8];int16_t rectangle[4];
    uint32_t present_hook,present_crc,present_stub,present_jump,present_data,present_clip_jump;
    int present_block,present_installed,present_failed,offset_x,fitted;
    uint32_t resolution_base;
    int32_t clip[4];int clip_active;
    uint32_t clip_applied,clip_rejected;
    /* Startup-only read-only discovery; never used to authorize a partial hook. */
    uint32_t scan_bytes,entry_candidates,projection_candidates,exact_contexts;
    uint32_t text_fingerprint,bridge_original,bridge_relocated,probe_count;
    PwGteProbe probes[PW_GTE_PROBES];
    uint32_t present_candidates,present_contexts,mode_candidates;
    const char *reason;
    const char *presentation_reason;
} PwNative;
/* CRC of complete RTPT+RTPS bodies, normalizing only their local relocated J. */
uint32_t pw_gte_context_crc(const uint32_t *words,uint32_t base);
uint32_t pw_gte_context_crc_at(const uint32_t *words,uint32_t base,uint32_t begin);
unsigned int pw_gte_build(uint32_t *out,uint32_t hook,uint32_t counter);
unsigned int pw_gte_build_observed(uint32_t *,uint32_t hook,uint32_t data);
int pw_native_hooks_owned(const PwNative *);
int pw_native_observe(const PwNative *,unsigned int,PwGteObservation *);
void pw_native_probe_stop(PwNative *);
/* Center the metadata-defined active lines, preserving both endpoint distance. */
int pw_center_offset(int top,int bottom,unsigned int active,unsigned int nominal,int owned,int *offset);
int pw_native_prepare(PwNative *,unsigned int firmware);
int pw_native_install(PwNative *,int metrics);
void pw_native_stop(PwNative *);
void pw_native_presentation(PwNative *,unsigned int now,int enabled);
unsigned int pw_native_mode(const PwNative *);
uint32_t pw_native_vertices(const PwNative *);
int pw_present_signature(const PwNative *);
int pw_present_prepare(PwNative *);
int pw_present_install(PwNative *);
void pw_present_stop(PwNative *);
void pw_present_poll(PwNative *,int enabled);
#ifdef __cplusplus
}
#endif
#endif
