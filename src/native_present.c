#ifdef POPSWIDE_HOST_TEST
#include "psp_test_api.h"
#else
#include <pspkernel.h>
#include <pspsysmem_kernel.h>
#include <psploadcore.h>
#include <pspintrman.h>
#endif
#include "native_pops.h"
#include "present_core.h"
#include "present_blob.h"
#include "present_profiles.h"
#include "database.h"
#include <string.h>
#define PRESENT_BYTES 4096U
static int matches(const PwNative *p) {
    SceModule *m=sceKernelFindModuleByName("pops");
    return m && (uint32_t)m->modid==p->module_id && m->text_addr==p->base && m->text_size==p->text_size;
}
static void flush(uint32_t at,unsigned int n) {
    sceKernelDcacheWritebackInvalidateRange((void *)(uintptr_t)at,n);
    sceKernelIcacheInvalidateRange((void *)(uintptr_t)at,n);
}
static int inside(const SceModule *m,uint32_t at,unsigned int n) {
    unsigned int i;
    for(i=0;i<m->nsegment && i<4;++i) if(at>=m->segmentaddr[i] && n<=m->segmentsize[i] && at-m->segmentaddr[i]<=m->segmentsize[i]-n) return 1;
    return 0;
}
int pw_present_signature(const PwNative *p) {
    static const int rel[]={-0x1F4,-40,0x5C,0x12C,0x380,0x4DC,0x190,0x470};
    static const unsigned int length[]={112,128,40,100,176,64,248,108};
    uint32_t actual[8],w[62];unsigned int i,j,profile;
    SceModule *m=sceKernelFindModuleByName("pops");
    if(!matches(p) || !p->present_hook) return 0;
    for(i=0;i<8;++i) {
        uint32_t at=p->present_hook+rel[i];
        if(at<p->base || at-p->base>p->text_size || length[i]>p->text_size-(at-p->base)) return 0;
        memcpy(w,(void *)(uintptr_t)at,length[i]);
        if(i==0) {
            if((w[1]&0xFFFF0000U)!=0x3C0A0000 || (w[3]&0xFFFF0000U)!=0x255A0000 ||
               ((w[1]&65535)<<16)+(int16_t)w[3]!=p->resolution_base+36) return 0;
            w[1]=0x3C0A0000;w[3]=0x255A0024;
        }
        if(i==1) {
            if((w[5]&0xFFFF0000U)!=0x3C080000 || (w[9]&0xFFFF0000U)!=0x250E0000 ||
               ((w[5]&65535)<<16)+(int16_t)w[9]!=p->table_address-18) return 0;
            w[5]=0x3C080000;w[9]=0x250E0030;
        }
        for(j=0;j<length[i]/4;++j) if(w[j]>>26==2 || w[j]>>26==3) {
            uint32_t target=(w[j]&0x03FFFFFFU)<<2;
            if(target<p->base || target-p->base>=p->text_size) return 0;
            w[j]=(w[j]&0xFC000000U)|(((target-p->present_hook+0x11DF8)&0x0FFFFFFF)>>2);
        }
        actual[i]=pw_crc32((unsigned char *)w,length[i]);
    }
    if(!inside(m,p->resolution_base,72) || p->table_address!=p->resolution_base+0x42 ||
       memcmp((void *)(uintptr_t)p->table_address,"\0\0\344\60\366\305",6)) return 0;
    for(profile=0;profile<sizeof(pw_present_contexts)/sizeof(pw_present_contexts[0]);++profile)
        if(!memcmp(actual,pw_present_contexts[profile],sizeof(actual))) return 1;
    return 0;
}
int pw_present_prepare(PwNative *p) {
    unsigned int at,n=0,found=0,i;uint32_t *w,mode_words[22],crc,best_hook=0,best_table=0,best_resolution=0;
    SceModule *m=sceKernelFindModuleByName("pops");
    if(!matches(p) || p->text_size<0x800) return 0;
    p->presentation_reason="optional presentation context not recognized";
    for(at=0x1F4;at<p->text_size-0x51C;at+=4) {
        w=(uint32_t *)(uintptr_t)(p->base+at);
        if(w[0]!=0x028EA821 || (w[1]!=0x7E2202C0 && w[1]!=0x7E4202C0)) continue;
        ++p->present_candidates;
        p->present_hook=p->base+at;
        w=(uint32_t *)(uintptr_t)(p->present_hook-0x1F4);
        p->resolution_base=((w[1]&65535)<<16)+(int16_t)w[3]-36;
        w=(uint32_t *)(uintptr_t)(p->present_hook-40);
        p->table_address=((w[5]&65535)<<16)+(int16_t)w[9]+18;
        if(pw_present_signature(p)) {++found;best_hook=p->present_hook;best_table=p->table_address;best_resolution=p->resolution_base;}
    }
    p->present_contexts=found;
    if(found!=1) {p->present_hook=0;if(found>1)p->presentation_reason="ambiguous presentation context copies";return 0;}
    p->present_hook=best_hook;p->table_address=best_table;p->resolution_base=best_resolution;
    /* Resolve a complete audited live-mode accessor. No model IDs, raw GP
       assumptions or symbolic firmware-version addresses select this path. */
    for(at=0;at<=p->text_size-96;at+=4) {
        w=(uint32_t *)(uintptr_t)(p->base+at);
        if((w[0]&0xFFFF0000U)!=0x3C020000 || (w[1]&0xFFFF0000U)!=0x8C430000 || w[2]!=0x2402000C || w[3]!=0x24040003) continue;
        memcpy(mode_words,w+2,88);
        for(i=0;i<22;++i) if(mode_words[i]>>26==2) mode_words[i]=0x08000000U|((((mode_words[i]&0x03FFFFFFU)<<2)-p->base)>>2);
        crc=pw_crc32((unsigned char *)mode_words,88);
        for(i=0;i<sizeof(pw_present_modes)/sizeof(pw_present_modes[0]);++i) if(crc==pw_present_modes[i]) {
            uint32_t address=((w[0]&65535)<<16)+(int16_t)w[1];
            if(!(address&3) && inside(m,address,4)) {p->mode_address=address;++n;}
        }
    }
    p->mode_candidates=n;
    if(n!=1) {p->mode_address=0;p->presentation_reason=n>1?"ambiguous live-mode accessor copies":"optional live-mode accessor not recognized";return 0;}
    p->presentation=1;p->presentation_reason="audited shared event-driven presentation capability";return 1;
}
int pw_present_install(PwNative *p) {
    PspSysmemPartitionInfo part;uint32_t *code;PwPresentData *data;
    SceUID thread;unsigned int timeout=1000000,flags,n;
    if(p->present_installed) return 1;
    p->presentation_reason="presentation instruction context changed";
    if(!p->presentation || !pw_present_signature(p)) return 0;
    p->present_block=sceKernelAllocPartitionMemory(2,"POPSWidePresent",PSP_SMEM_High,PRESENT_BYTES,0);
    p->presentation_reason="presentation user allocation failed";
    if(p->present_block<0) return 0;
    code=sceKernelGetBlockHeadAddr(p->present_block);p->present_stub=(uint32_t)(uintptr_t)code;
    memset(&part,0,sizeof(part));part.size=sizeof(part);
    p->presentation_reason="presentation user range/alignment/jump validation failed";
    if(!code || (p->present_stub&15) || sceKernelQueryMemoryPartitionInfo(2,&part)<0 ||
       p->present_stub<part.startaddr || part.memsize<PRESENT_BYTES || p->present_stub-part.startaddr>part.memsize-PRESENT_BYTES ||
       (p->present_stub<0x09A00000 && p->present_stub+PRESENT_BYTES>0x09800000) ||
       ((p->present_hook^p->present_stub)&0xF0000000U) || p->present_stub>=0x80000000U) goto fail;
    memset(code,0,PRESENT_BYTES);
    code[960]=0x24020055;code[961]=0x03E00008;code[962]=0;flush(p->present_stub+3840,12);
    p->presentation_reason="presentation USER execution check failed";
    thread=sceKernelCreateThread("pwgte-check",(int (*)(SceSize,void *))(code+960),0x40,0x1000,PSP_THREAD_ATTR_USER,0);
    if(thread<0) goto fail;
    if(sceKernelStartThread(thread,0,0)<0) {sceKernelDeleteThread(thread);goto fail;}
    if(sceKernelWaitThreadEnd(thread,&timeout)<0) {
        if(sceKernelTerminateDeleteThread(thread)<0) {p->presentation_reason="presentation execution timeout; allocation retained";return 0;}
        goto fail;
    }
    n=(unsigned int)sceKernelGetThreadExitStatus(thread);sceKernelDeleteThread(thread);if(n!=0x55) goto fail;
    p->present_data=p->present_stub+3072;data=(PwPresentData *)(uintptr_t)p->present_data;
    data->enabled=0;data->mode_address=p->mode_address;data->original_table=p->table_address;data->resolution_base=p->resolution_base;
    n=pw_present_trampoline(code,p->present_stub,p->present_stub+256,p->present_data,p->present_hook,0x028EA821);
    p->presentation_reason="presentation trampoline/blob size verification failed";
    if(n*4>256 || sizeof(pw_present_blob)>2560 || sizeof(*data)>256) goto fail;
    n=pw_present_clip_trampoline(code+704,p->present_data,p->present_hook+0x26C);
    if(n*4>256) goto fail;
    memcpy(code+64,pw_present_blob,sizeof(pw_present_blob));
    if(memcmp(code+64,pw_present_blob,sizeof(pw_present_blob))) goto fail;
    flush(p->present_stub,PRESENT_BYTES);
    p->present_jump=0x08000000U|((p->present_stub>>2)&0x03FFFFFFU);
    p->present_clip_jump=0x08000000U|(((p->present_stub+2816)>>2)&0x03FFFFFFU);
    flags=sceKernelCpuSuspendIntr();
    if(!pw_present_signature(p)) {sceKernelCpuResumeIntr(flags);goto fail;}
    *(volatile uint32_t *)(uintptr_t)p->present_hook=p->present_jump;flush(p->present_hook,4);
    *(volatile uint32_t *)(uintptr_t)(p->present_hook+0x26C)=p->present_clip_jump;flush(p->present_hook+0x26C,4);
    if(*(volatile uint32_t *)(uintptr_t)p->present_hook!=p->present_jump ||
       *(volatile uint32_t *)(uintptr_t)(p->present_hook+0x26C)!=p->present_clip_jump) {
        /* A failed readback must never leave our jump installed partially. */
        if(*(volatile uint32_t *)(uintptr_t)p->present_hook==p->present_jump) {
            *(volatile uint32_t *)(uintptr_t)p->present_hook=0x028EA821;flush(p->present_hook,4);
        }
        if(*(volatile uint32_t *)(uintptr_t)(p->present_hook+0x26C)==p->present_clip_jump) {
            *(volatile uint32_t *)(uintptr_t)(p->present_hook+0x26C)=0x9383365F;flush(p->present_hook+0x26C,4);
        }
        sceKernelCpuResumeIntr(flags);goto fail;
    }
    p->present_installed=1;sceKernelCpuResumeIntr(flags);
    p->presentation_reason="event-driven Sony presentation table redirect installed";return 1;
fail:
    sceKernelFreePartitionMemory(p->present_block);p->present_block=-1;p->present_stub=p->present_data=0;return 0;
}
void pw_present_poll(PwNative *p,int enabled) {
    volatile PwPresentData *d=(volatile PwPresentData *)(uintptr_t)p->present_data;
    unsigned int i;volatile uint16_t *gpu=(volatile uint16_t *)0x13610;
    volatile int16_t *v=(volatile int16_t *)0x041BBE00;
    if(!p->present_installed || !matches(p)) return;
    d->enabled=(unsigned int)enabled&3U;p->offset=d->last_delta;p->offset_x=d->delta_x;p->fitted=d->fitted;
    for(i=0;i<4;++i)p->clip[i]=d->clip[i];
    p->clip_active=d->clip_active;
    p->clip_applied=d->clip_applied;p->clip_rejected=d->clip_rejected;
    for(i=0;i<8;++i)p->display[i]=gpu[i];
    p->rectangle[0]=v[2];p->rectangle[1]=v[3];p->rectangle[2]=v[7];p->rectangle[3]=v[8];
    p->presentation_state=pw_native_mode(p)!=12?1:(d->applied?4:2);
    p->presentation_reason=d->cache_valid?(d->fitted?"active-area fit and placement; Sony border clear":"event-driven two-axis centering; Sony border clear"):"waiting for an admitted source display";
}
void pw_present_stop(PwNative *p) {
    unsigned int flags;
    if(!p->present_installed) return;
    if(matches(p)) {
        flags=sceKernelCpuSuspendIntr();
        ((volatile PwPresentData *)(uintptr_t)p->present_data)->enabled=0;
        ((volatile PwPresentData *)(uintptr_t)p->present_data)->clip_active=0;
        if(*(volatile uint32_t *)(uintptr_t)p->present_hook==p->present_jump) {
            *(volatile uint32_t *)(uintptr_t)p->present_hook=0x028EA821;flush(p->present_hook,4);
        }
        if(*(volatile uint32_t *)(uintptr_t)(p->present_hook+0x26C)==p->present_clip_jump) {
            *(volatile uint32_t *)(uintptr_t)(p->present_hook+0x26C)=0x9383365F;flush(p->present_hook+0x26C,4);
        }
        sceKernelCpuResumeIntr(flags);
    }
    p->present_installed=0; /* Retain self-contained user code/data for in-flight calls. */
}
