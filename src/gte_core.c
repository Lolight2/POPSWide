/* Independently authored projection arithmetic; no emulator or Sony code copied. */
#ifndef POPSWIDE_GTE_EMBEDDED
#include "native_pops.h"
#include <string.h>
#endif
static uint32_t r(unsigned int rs,unsigned int rt,unsigned int rd,unsigned int shift,unsigned int f) {
    return rs<<21|rt<<16|rd<<11|shift<<6|f;
}
uint32_t pw_gte_context_crc_at(const uint32_t *words,uint32_t base,uint32_t begin) {
    unsigned int i;uint32_t crc=~0U;
    for(i=0;i<(PW_GTE_END-PW_GTE_BEGIN)/4;++i) {
        uint32_t w=words[i];unsigned int b,j;
        if((w>>26)==2 || (w>>26)==3) {
            uint32_t target=(w&0x03FFFFFFU)<<2,relative=(target-(base&0x0FFFFFFFU))&0x0FFFFFFFU;
            if(relative<begin || relative>=begin+PW_GTE_END-PW_GTE_BEGIN) return 0;
            w=(w&0xFC000000U)|((relative-begin+PW_GTE_BEGIN)>>2);
        }
        for(b=0;b<4;++b) {crc^=(w>>(b*8))&255U;for(j=0;j<8;++j) crc=(crc>>1)^((0U-(crc&1U))&0xEDB88320U);}
    }
    return ~crc;
}
uint32_t pw_gte_context_crc(const uint32_t *words,uint32_t base) {
    return pw_gte_context_crc_at(words,base,PW_GTE_BEGIN);
}
unsigned int pw_gte_build(uint32_t *out,uint32_t hook,uint32_t counter) {
    unsigned int n=0;
    if(counter) {
        out[n++]=0x3C180000U|((counter+0x8000U)>>16);
        out[n++]=0x8F070000U|(counter&0xFFFFU);
        out[n++]=0x24E70001U;out[n++]=0xAF070000U|(counter&0xFFFFU);
    }
    out[n++]=r(0,8,14,1,0);out[n++]=r(14,8,14,0,0x21);out[n++]=r(14,11,0,0,0x18);
    out[n++]=r(0,0,14,0,0x12);out[n++]=r(0,0,15,0,0x10);
    out[n++]=r(0,15,24,31,3);out[n++]=0x33180003;
    out[n++]=r(14,24,7,0,0x21);out[n++]=r(7,14,24,0,0x2B);out[n++]=r(15,24,15,0,0x21);
    out[n++]=r(0,7,7,2,2);out[n++]=r(0,15,14,30,0);out[n++]=r(14,7,14,0,0x25);out[n++]=r(0,15,15,2,3);
    out[n++]=r(14,12,7,0,0x21);out[n++]=r(7,14,24,0,0x2B);out[n++]=r(0,12,14,31,3);
    out[n++]=r(15,14,15,0,0x21);out[n++]=r(15,24,15,0,0x21);
    out[n++]=r(7,0,0,0,0x13);out[n++]=r(15,0,0,0,0x11);
    out[n++]=0x08000000U|(((hook+8)>>2)&0x03FFFFFFU);out[n++]=0;
    return n;
}
/* Optional bridge-runtime probe. Only dead a3/t6/t7/t8 are scratch. The
   ordinary 23-instruction arithmetic is emitted verbatim on both paths.
   Data: enable, hits, IR1, quotient, OFX, LO, HI, seqlock. No PRX pointers. */
unsigned int pw_gte_build_observed(uint32_t *out,uint32_t hook,uint32_t data) {
    unsigned int n=0,j,branch,plain;uint32_t body[28];
    out[n++]=0x3C180000U|(data>>16);out[n++]=0x37180000U|(data&0xFFFFU);
    out[n++]=0x8F070000U;
    branch=n;out[n++]=0;out[n++]=0;
    out[n++]=0x8F070000U|28U;
    out[n++]=0x24E70001U;out[n++]=0xAF070000U|28U;
    out[n++]=0x8F070000U|4U;
    out[n++]=0x24E70001U;out[n++]=0xAF070000U|4U;
    out[n++]=0xAF080000U|8U;
    out[n++]=0xAF0B0000U|12U;
    out[n++]=0xAF0C0000U|16U;
    j=pw_gte_build(body,hook,0);
    memcpy(out+n,body,(j-2)*4);n+=j-2;
    out[n++]=0x3C180000U|(data>>16);out[n++]=0x37180000U|(data&0xFFFFU);
    out[n++]=0xAF070000U|20U;
    out[n++]=0xAF0F0000U|24U;
    out[n++]=0x8F070000U|28U;
    out[n++]=0x24E70001U;out[n++]=0xAF070000U|28U;
    out[n++]=body[j-2];out[n++]=0;
    plain=n;out[branch]=0x10E00000U|(plain-branch-1);
    memcpy(out+n,body,j*4);return n+j;
}
int pw_center_offset(int top,int bottom,unsigned int active,unsigned int nominal,int owned,int *offset) {
    int height=bottom-top,delta,active_height;
    if(!offset || nominal<200 || nominal>288 || active<160 || active>nominal ||
       height<160 || height>300 || top< -64 || bottom>360 || owned< -48 || owned>48) return 0;
    active_height=(height*(int)active+(int)nominal/2)/(int)nominal;
    delta=(272-active_height)/2-(top-owned);
    if(delta< -48 || delta>48) return 0;
    *offset=delta;return 1;
}
