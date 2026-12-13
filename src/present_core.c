/* Original metadata-only policy. No imports, floating point, allocations or I/O.
 * The same function runs in host tests and self-contained Allegrex user memory. */
#include "present_core.h"
#include <stddef.h>
uint64_t pw_present_run(volatile PwPresentData *d,uint32_t table,volatile uint8_t *gp,uint32_t pal,uint32_t resolution) {
    volatile uint16_t *gpu=(volatile uint16_t *)(gp+0x3610);
    volatile uint8_t *t=(volatile uint8_t *)(uintptr_t)table,*r=(volatile uint8_t *)(uintptr_t)resolution;
    unsigned int i,nominal,lines,clocks,xf=48,yf,canvas,width,height,fit=0,same;
    int x,y,dx=0,dy=0,bottom=-28,step,cl,ct,cr,cb;
    ++d->calls;
    if(!d->enabled || (uintptr_t)gp!=0x10000 || pal>1 || table!=d->original_table ||
       resolution<d->resolution_base || resolution-d->resolution_base>36 || (resolution-d->resolution_base)%9 ||
       *(volatile uint32_t *)(uintptr_t)d->mode_address!=12 || gp[0x3664] ||
       t[0] || t[1] || t[2]!=228 || t[3]!=48 || t[4]!=246 || t[5]!=197) goto decline;
    same=d->cache_valid && d->key[0]==d->enabled && d->key[1]==pal && d->key[2]==resolution;
    for(i=0;i<6;++i) if(d->source[i]!=gpu[i+2]) same=0;
    if(same) {++d->cached;goto accepted;}
    nominal=gpu[7];canvas=nominal>288?nominal/2:nominal;
    lines=gpu[5]>gpu[4]?gpu[5]-gpu[4]:0;
    clocks=gpu[3]>gpu[2]?gpu[3]-gpu[2]:0;
    if(!((nominal>=200 && nominal<=288) || nominal==480 || nominal==576) ||
       lines<160 || lines>canvas+2 || clocks<2048 || clocks>3200 ||
       gpu[6]!=(unsigned int)r[7]*16U || r[3]<48 || r[3]>120) goto decline;
    if(lines>canvas) lines=canvas;
    yf=pal?241:290;
    /* Center-only preserves the proven Sony scale. Active-area fit recovers
     * declared scan padding (at most 20%), never searches/crops black pixels.
     * Narrow cinematic ranges keep Sony scale. No GTE/projection adjustment. */
    if((d->enabled&PW_PRESENT_FIT) && lines*5U>=canvas*4U) {
        unsigned int proposed=(272U*256U+lines/2U)/lines;
        if(proposed>=yf && proposed<=yf*5U/4U && proposed>=172 && proposed<=427) {yf=proposed;fit=1;}
        if(fit && clocks<2560 && clocks>=2304) xf=(480U*256U+clocks/2U)/clocks;
    }
    /* Sony's integer clock-to-panel mapping and exact signed floor rounding. */
    x=((int)gpu[2]-(1792+(int)r[6]))*(int)xf+128;
    x=240+(x>=0?x/256:-((-x+255)/256));
    y=((int)gpu[4]-(pal?25:16))*(int)yf;
    y=y>=0?y/256:-((-y+255)/256);
    width=(clocks*xf)/256U;
    /* A fractional final scanline still covers a raster row. Scissor ends
       are inclusive; truncation here incorrectly discarded that last row. */
    height=(lines*yf+255U)/256U;
    /* Retain the known 0.5.7 center-only vertical rounding. */
    if(!fit) height=(272U*lines+canvas/2U)/canvas;
    if((d->enabled&PW_PRESENT_CENTER) || fit) {
        dx=(480-(int)width)/2-x;dy=(272-(int)height)/2-y;
    }
    if(dx<-48 || dx>48 || dy<(fit?-96:-48) || dy>48 || height>274 || width>482) goto decline;
    step=((unsigned int)r[3]*xf+24U)/48U;
    if(step<1 || step>127) goto decline;
    if(fit) bottom=(int)((canvas*yf+128U)/256U)-300+dy;
    else bottom=-28+dy;
    if(bottom<-128 || bottom>127) goto decline;
    if(dx!=d->delta_x || dy!=d->last_delta || nominal!=d->last_nominal ||
       d->coefficients[3]!=xf || d->coefficients[pal?5:4]!=(uint8_t)((int)yf-300)) d->clear_pending=2;
    d->delta_x=dx;d->last_delta=dy;d->last_nominal=nominal;d->nominal=nominal;d->active=lines;
    d->original_left=x;d->target_left=x+dx;d->original_top=y;d->target_top=y+dy;
    for(i=0;i<6;++i) d->coefficients[i]=t[i];
    d->coefficients[0]=(uint8_t)dx;d->coefficients[1]=(uint8_t)dy;d->coefficients[2]=(uint8_t)bottom;
    d->coefficients[3]=(uint8_t)xf;d->coefficients[pal?5:4]=(uint8_t)((int)yf-300);
    for(i=0;i<9;++i) d->resolution[i]=r[i];
    d->resolution[3]=(uint8_t)step;d->fitted=fit;
    cl=x+dx<0?0:x+dx;ct=y+dy<0?0:y+dy;
    cr=x+dx+(int)width-1;cb=y+dy+(int)height-1;
    if(cr>479)cr=479;
    if(cb>271)cb=271;
    if(d->clip[0]!=cl || d->clip[1]!=ct || d->clip[2]!=cr || d->clip[3]!=cb ||
       d->clip_active!=((d->enabled&PW_PRESENT_CENTER)!=0 || fit))d->clear_pending=2;
    d->clip[0]=cl;d->clip[1]=ct;d->clip[2]=cr;d->clip[3]=cb;
    d->clip_active=((d->enabled&PW_PRESENT_CENTER)!=0 || fit);
    d->key[0]=d->enabled;d->key[1]=pal;d->key[2]=resolution;
    for(i=0;i<6;++i) d->source[i]=gpu[i+2];
    d->cache_valid=1;++d->recomputed;
accepted:
    ++d->applied;
    if(d->clear_pending) {gp[0x365F]=2;--d->clear_pending;++d->clear_requests;}
    return ((uint64_t)(uint32_t)(uintptr_t)d->resolution<<32)|(uint32_t)(uintptr_t)d->coefficients;
decline:
    ++d->declined;
    d->clip_active=0;
    if(d->cache_valid) {d->clear_pending=2;d->cache_valid=0;d->last_delta=d->delta_x=0;d->last_nominal=0;d->fitted=0;}
    if(d->clear_pending && (uintptr_t)gp==0x10000) {gp[0x365F]=2;--d->clear_pending;++d->clear_requests;}
    return ((uint64_t)resolution<<32)|table;
}
