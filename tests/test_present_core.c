#include "present_core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include <sys/mman.h>
int main(void) {
    _Static_assert(offsetof(PwPresentData,clip)==136 && offsetof(PwPresentData,clip_active)==152,"Native clip stub ABI");
    uint8_t *a=mmap((void *)0x10000000,0x8000,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
    uint8_t *gp=mmap((void *)0x10000,0x4000,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
    PwPresentData *d=(PwPresentData *)(void *)a;uint8_t *t=a+0x6000,*r=a+0x6200;
    uint16_t *g=(uint16_t *)(void *)(gp+0x3610);uint32_t *mode=(uint32_t *)(void *)(a+0x6100);uint64_t out;unsigned int i,c;
    assert(a==(void *)0x10000000 && gp==(void *)0x10000);
    memset(a,0,0x8000);memset(gp,0,0x4000);memcpy(t,"\0\0\344\60\366\305",6);
    {const unsigned char row[]={64,72,96,96,72,10,91,20,5};memcpy(r,row,9);}
    *mode=12;d->enabled=1;d->mode_address=(uint32_t)(uintptr_t)mode;d->original_table=(uint32_t)(uintptr_t)t;d->resolution_base=(uint32_t)(uintptr_t)r;
    g[2]=624;g[3]=3184;g[4]=37;g[5]=293;g[6]=320;g[7]=288;
    out=pw_present_run(d,(uint32_t)(uintptr_t)t,gp,1,(uint32_t)(uintptr_t)r);
    assert((uint32_t)out==(uint32_t)(uintptr_t)d->coefficients && (uint32_t)(out>>32)==(uint32_t)(uintptr_t)d->resolution);
    assert(d->last_delta==4 && d->delta_x==-4 && d->target_left==0 && d->target_top==15 && !d->fitted);
    for(i=0;i<500;++i) {g[0]=(i&1)?320:0;pw_present_run(d,(uint32_t)(uintptr_t)t,gp,1,(uint32_t)(uintptr_t)r);assert(d->last_delta==4 && d->delta_x==-4 && d->clear_requests==2);}
    assert(d->recomputed==1 && d->cached==500); /* No coefficient rebuilding on steady frames. */
    d->enabled=3;pw_present_run(d,(uint32_t)(uintptr_t)t,gp,1,(uint32_t)(uintptr_t)r);
    assert(d->fitted && d->last_delta==-12 && d->target_top==0 && d->coefficients[5]==228 && d->coefficients[2]==250);
    assert(d->coefficients[3]==48 && d->resolution[3]==96); /* No extra horizontal projection compensation. */
    assert((g[5]-g[4])*((int8_t)d->coefficients[5]+300)/256==272);
    assert(d->clip_active && d->clip[0]==0 && d->clip[1]==0 && d->clip[2]==479 && d->clip[3]==271);
    assert(!memcmp(t,"\0\0\344\60\366\305",6) && r[3]==96); /* Original data remain read-only. */
    /* Fit off returns to verified Sony scale and centering. */
    d->enabled=1;pw_present_run(d,(uint32_t)(uintptr_t)t,gp,1,(uint32_t)(uintptr_t)r);assert(!d->fitted && d->coefficients[5]==197 && d->last_delta==4);
    /* Narrow cinematic area retains its scale; declared active range is not a black-pixel detector. */
    g[5]=213;d->enabled=3;pw_present_run(d,(uint32_t)(uintptr_t)t,gp,1,(uint32_t)(uintptr_t)r);assert(!d->fitted && d->coefficients[5]==197);
    /* Interlaced input uses field line counts, not double vertical scaling. */
    g[5]=293;g[7]=576;pw_present_run(d,(uint32_t)(uintptr_t)t,gp,1,(uint32_t)(uintptr_t)r);assert(d->fitted && d->coefficients[5]==228);
    /* Legitimate source mode change and odd horizontal placement. */
    g[7]=240;g[4]=16;g[5]=240;g[2]=628;g[3]=3188;
    pw_present_run(d,(uint32_t)(uintptr_t)t,gp,0,(uint32_t)(uintptr_t)r);assert(d->fitted && d->coefficients[4]==11 && d->target_left==0);
    /* Optional fit without center-only correction is independent. */
    d->enabled=2;pw_present_run(d,(uint32_t)(uintptr_t)t,gp,0,(uint32_t)(uintptr_t)r);assert(d->fitted && d->target_top==0);
    /* Modest declared horizontal padding changes both scale and the private
       sprite step, preserving source extent rather than cropping side content. */
    g[3]=g[2]+2400;pw_present_run(d,(uint32_t)(uintptr_t)t,gp,0,(uint32_t)(uintptr_t)r);
    assert(d->fitted && d->coefficients[3]==51 && d->resolution[3]==102 && r[3]==96);
    assert(d->target_left==1);g[3]=g[2]+2560;
    /* Actual hardware report's early NTSC 640x480 state: fractional 271.68
       active output rows still cover row 271, not just 0..270. */
    g[2]=620;g[3]=3180;g[4]=16;g[5]=255;g[6]=640;g[7]=480;r[7]=40;r[6]=108;r[3]=48;
    pw_present_run(d,(uint32_t)(uintptr_t)t,gp,0,(uint32_t)(uintptr_t)r);
    assert(d->fitted && !d->delta_x && !d->last_delta && d->clip[2]==479 && d->clip[3]==271);
    c=d->clear_requests;--g[3];pw_present_run(d,(uint32_t)(uintptr_t)t,gp,0,(uint32_t)(uintptr_t)r);
    assert(d->clip[2]==478 && d->clear_requests==c+1); /* Edge-only shrink clears exposed old pixels. */
    ++g[3];pw_present_run(d,(uint32_t)(uintptr_t)t,gp,0,(uint32_t)(uintptr_t)r);
    c=d->clear_requests;*mode=11;
    out=pw_present_run(d,(uint32_t)(uintptr_t)t,gp,0,(uint32_t)(uintptr_t)r);
    assert((uint32_t)out==(uint32_t)(uintptr_t)t && (uint32_t)(out>>32)==(uint32_t)(uintptr_t)r && !d->cache_valid && !d->clip_active && d->clear_requests==c+1);
    *mode=12;gp[0x3664]=1;pw_present_run(d,(uint32_t)(uintptr_t)t,gp,0,(uint32_t)(uintptr_t)r);assert(!d->cache_valid);
    gp[0x3664]=0;g[6]=999;pw_present_run(d,(uint32_t)(uintptr_t)t,gp,0,(uint32_t)(uintptr_t)r);assert(!d->cache_valid);
    d->enabled=0;assert((uint32_t)pw_present_run(d,(uint32_t)(uintptr_t)t,gp,0,(uint32_t)(uintptr_t)r)==(uint32_t)(uintptr_t)t);
    puts("Presentation: two-axis centering, active-area fit/restore, cache, transitions, interlace, cinematic fallback and clear passed");
    return 0;
}
