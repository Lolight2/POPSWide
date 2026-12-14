#ifdef POPSWIDE_HOST_TEST
#include "psp_test_api.h"
#else
#include <pspkernel.h>
#include <pspsysmem_kernel.h>
#include <psploadcore.h>
#include <pspintrman.h>
#include <pspinit.h>
#include <pspiofilemgr.h>
#endif
#include "native_pops.h"
#include "database.h"
#include <string.h>
/* Stock PPSSPP 2.0 cannot resolve the kernel DevkitVersion import.
   Never use its error code alone to authorize the emulator path. */
int pw_ppsspp_pops(unsigned int fw) {
    unsigned int flag=0;
    return fw==PW_UNRESOLVED_IMPORT && sceIoDevctl("emulator:",3,0,0,&flag,sizeof(flag))==0 &&
           flag==1 && sceKernelApplicationType()==PSP_INIT_KEYCONFIG_POPS;
}

static int user_window(const PwNative *p,PspSysmemPartitionInfo *part) {
    memset(part,0,sizeof(*part));part->size=sizeof(*part);
    if(!p->emulator) return sceKernelQueryMemoryPartitionInfo(2,part)>=0;
    /* PPSSPP lacks the kernel partition query. Restrict segment and allocator
       results to the common user range of the original 32 MiB PSP map.
       Never infer Community RAM or authorize presentation from this range. */
    part->startaddr=0x08800000U;part->memsize=0x01800000U;
    return 1;
}

static const uint32_t offsets[2]={0x107F4,0x10A44};
static int inside(const SceModule *m,uint32_t at,uint32_t n) {
    unsigned int i;
    for(i=0;i<m->nsegment && i<4;++i)
        if(at>=m->segmentaddr[i] && n<=m->segmentsize[i] && at-m->segmentaddr[i]<=m->segmentsize[i]-n) return 1;
    return 0;
}
static void flush(uint32_t at,unsigned int n) {
    sceKernelDcacheWritebackInvalidateRange((void *)(uintptr_t)at,n);
    sceKernelIcacheInvalidateRange((void *)(uintptr_t)at,n);
}
static int matches(PwNative *p) {
    SceModule *m=sceKernelFindModuleByName("pops");
    return m && (uint32_t)m->modid==p->module_id && m->text_addr==p->base && m->text_size==p->text_size;
}
static uint32_t context_crc(const PwNative *p) {
    return pw_gte_context_crc_at((const uint32_t *)(uintptr_t)(p->base+p->gte_begin),p->base,p->gte_begin);
}
int pw_native_prepare(PwNative *p,unsigned int fw) {
    SceModule *m=sceKernelFindModuleByName("pops");PspSysmemPartitionInfo part;
    unsigned int i,found=0;uint32_t at,limit;
    memset(p,0,sizeof(*p));p->block=p->present_block=-1;p->reason="POPS module missing";
    p->presentation_reason="optional presentation context unavailable";
    if(!m) return 0;
    p->base=m->text_addr;p->text_size=m->text_size;p->module_id=(uint32_t)m->modid;
    p->reason="firmware is not 6.60/6.61";
    p->emulator=pw_ppsspp_pops(fw);
    if(!p->emulator && fw!=0x06060010 && fw!=0x06060110) return 0;
    /* Version is identification metadata, not an executable capability. Vita
       reports 1.27; every hook still needs its complete audited context. */
    p->reason="POPS privilege/alignment mismatch";
    if((m->attribute&~0x0207U)!=0 || (m->text_addr&3) || !m->nsegment || m->nsegment>4) return 0;
    p->reason="POPS executable segment outside user partition";
    if(m->text_size<0x11000 || m->text_size>0x200000 || (m->text_size&3) ||
       !user_window(p,&part) || m->text_addr<part.startaddr ||
       part.memsize<m->text_size || m->text_addr-part.startaddr>part.memsize-m->text_size ||
       !inside(m,m->text_addr,m->text_size)) return 0;
    /* Presentation has its own complete context. A GTE mismatch must not
       disable an independently verified presentation adapter. */
    p->text_fingerprint=pw_crc32((const unsigned char *)(uintptr_t)p->base,256);
    if(!p->emulator) pw_present_prepare(p);
    /* Do not equate native text size or module GP metadata with raw ELF values.
       The self-contained trampoline preserves the incoming GP, never uses the
       module-header GP and requires the entire Sony register context. Scan only
       validated executable memory, then verify both complete routines, including
       registers, delay slots and all local branch/J targets. No absolute hook. */
    limit=m->text_size-(PW_GTE_END-PW_GTE_BEGIN);
    for(at=0;at<=limit;at+=4) {
        const uint32_t *w=(const uint32_t *)(uintptr_t)(p->base+at);
        static const uint32_t entry[]={0xDB9C0030,0xDB9D0040,0x2785FFFC,0xF79C0038};
        unsigned int score=0,paired,j;uint32_t crc;
        p->scan_bytes=at+4;
        if((w[0]&0xFFE0FFFFU)==0x3C0049FEU)++p->bridge_original;
        if((w[0]&0xFFE0FFFFU)==0x3C004BCDU)++p->bridge_relocated;
        for(j=0;j<4;++j)score+=w[j]==entry[j];
        paired=w[0x148/4]==0x010B001C && w[0x14C/4]==0x24A50004 &&
               w[0x398/4]==0x010B001C && w[0x39C/4]==0x24A50004;
        if(score<3 && !paired)continue;
        if(score>=3)++p->entry_candidates;
        if(paired)++p->projection_candidates;
        crc=pw_gte_context_crc_at(w,p->base,at);
        {unsigned int slot=p->probe_count;
         if(slot==PW_GTE_PROBES) {
             unsigned int worst=0;
             for(j=1;j<PW_GTE_PROBES;++j)
                 if(p->probes[j].entry_words*2+p->probes[j].paired_projection<
                    p->probes[worst].entry_words*2+p->probes[worst].paired_projection)worst=j;
             if(score*2+paired>p->probes[worst].entry_words*2+p->probes[worst].paired_projection)slot=worst;
         }
         if(slot<PW_GTE_PROBES) {
            PwGteProbe *probe=&p->probes[slot];if(p->probe_count<PW_GTE_PROBES)++p->probe_count;
            probe->offset=at;probe->crc=crc;probe->entry_words=score;probe->paired_projection=paired;
            memcpy(probe->words,w,32);memcpy(probe->words+8,w+0x138/4,32);memcpy(probe->words+16,w+0x388/4,32);
         }}
        /* Heuristics above collect evidence only. Full entry and body are
           mandatory; no alternate CRC, register substitution or partial match. */
        if(score==4 && crc==PW_GTE_CRC) {p->gte_begin=at;++found;}
    }
    p->exact_contexts=found;
    if(!p->presentation && !p->present_candidates && (p->bridge_original || p->bridge_relocated))
        p->presentation_reason="display bridge observed; PSP GE presentation context absent";
    p->reason="complete GTE context mismatch";
    if(found!=1) {if(found>1)p->reason="ambiguous GTE routine copies";return 0;}
    p->context_crc=context_crc(p);
    for(i=0;i<2;++i) {p->hook[i]=p->base+p->gte_begin+offsets[i]-PW_GTE_BEGIN;if(*(volatile uint32_t *)(uintptr_t)p->hook[i]!=0x010B001C) return 0;}
    p->supported=1;p->reason="audited GTE context; not yet installed";
    return 1;
}
int pw_native_install(PwNative *p,int metrics) {
    PspSysmemPartitionInfo part;uint32_t *code;unsigned int i,flags,bytes=metrics==2?1024U:PW_NATIVE_BYTES;SceUID thread;unsigned int timeout=1000000;
    if(p->installed) return 1;
    if(!p->supported || !matches(p)) {p->reason="POPS module changed before installation";return 0;}
    /* Recheck immediately before allocation; refuse another plugin's hooks. */
    if(context_crc(p)!=PW_GTE_CRC) {p->reason="GTE context changed before installation";return 0;}
    p->block=sceKernelAllocPartitionMemory(2,"POPSWideGTE",p->emulator?PSP_SMEM_Low:PSP_SMEM_High,bytes,0);
    if(p->block<0) {p->reason="user allocation failed";return 0;}
    code=sceKernelGetBlockHeadAddr(p->block);p->stub_address=(uint32_t)(uintptr_t)code;
    p->reason="allocated trampoline range/alignment/jump validation failed";
    if(!code || (p->stub_address&15) || !user_window(p,&part) ||
       p->stub_address<part.startaddr || part.memsize<bytes ||
       p->stub_address-part.startaddr>part.memsize-bytes ||
       (p->stub_address<0x09A00000 && p->stub_address+bytes>0x09800000) ||
       ((p->hook[0]^p->stub_address)&0xF0000000U) || p->stub_address>=0x80000000U) goto fail;
    if(p->emulator && p->stub_address<p->base+p->text_size &&
       p->stub_address+bytes>p->base) goto fail;
    memset(code,0,bytes);
    /* Verify execution permissions with a bounded USER thread before patching Sony. */
    code[64]=0x24020055;code[65]=0x03E00008;code[66]=0;flush(p->stub_address+256,12);
    p->reason="USER execution-check thread creation failed";
    thread=sceKernelCreateThread("pwgte-check",(int (*)(SceSize,void *))(code+64),0x40,0x1000,PSP_THREAD_ATTR_USER,0);
    if(thread<0) goto fail;
    p->reason="USER execution-check thread start failed";
    if(sceKernelStartThread(thread,0,0)<0) {sceKernelDeleteThread(thread);goto fail;}
    p->reason="USER execution-check thread timeout";
    if(sceKernelWaitThreadEnd(thread,&timeout)<0) {
        if(sceKernelTerminateDeleteThread(thread)<0) {p->reason="execution check timeout; allocation retained";return 0;}
        goto fail;
    }
    i=(unsigned int)sceKernelGetThreadExitStatus(thread);sceKernelDeleteThread(thread);
    p->reason="USER execution-check return mismatch";if(i!=0x55) goto fail;
    p->reason="trampoline verification/context race/readback failed";
    p->metrics=metrics;
    for(i=0;i<2;++i) {
        uint32_t expected[80];unsigned int j,n,stride=metrics==2?384U:128U;
        p->observation[i]=metrics==2?p->stub_address+stride*i+320:0;
        p->counter[i]=metrics==2?p->observation[i]+4:(metrics?p->stub_address+128*i+112:0);
        n=metrics==2?pw_gte_build_observed(expected,p->hook[i],p->observation[i]):pw_gte_build(expected,p->hook[i],p->counter[i]);
        if(n*4>(metrics==2?320U:112U)) goto fail;
        for(j=0;j<n;++j) code[stride/4*i+j]=expected[j];
        if(memcmp(code+stride/4*i,expected,n*4)) goto fail;
        if(metrics==2)*(volatile uint32_t *)(uintptr_t)p->observation[i]=1;
        p->jump[i]=0x08000000U|(((p->stub_address+stride*i)>>2)&0x03FFFFFFU);
    }
    flush(p->stub_address,bytes);
    flags=sceKernelCpuSuspendIntr();
    if(!matches(p) || context_crc(p)!=PW_GTE_CRC) {
        sceKernelCpuResumeIntr(flags);goto fail;
    }
    for(i=0;i<2;++i) {*(volatile uint32_t *)(uintptr_t)p->hook[i]=p->jump[i];flush(p->hook[i],4);}
    if(*(volatile uint32_t *)(uintptr_t)p->hook[0]!=p->jump[0] || *(volatile uint32_t *)(uintptr_t)p->hook[1]!=p->jump[1]) {
        for(i=0;i<2;++i) if(*(volatile uint32_t *)(uintptr_t)p->hook[i]==p->jump[i]) {
            *(volatile uint32_t *)(uintptr_t)p->hook[i]=0x010B001C;flush(p->hook[i],4);
        }
        sceKernelCpuResumeIntr(flags);goto fail;
    }
    p->installed=1;sceKernelCpuResumeIntr(flags);p->reason="generic hooks installed; user execution check passed";return 1;
fail:
    sceKernelFreePartitionMemory(p->block);p->block=-1;p->stub_address=0;return 0;
}
unsigned int pw_native_mode(const PwNative *p) {
    return p->presentation && matches((PwNative *)p)?*(volatile uint32_t *)(uintptr_t)p->mode_address:0;
}
uint32_t pw_native_vertices(const PwNative *p) {
    if(!p->stub_address || !p->metrics || !p->counter[0] || !p->counter[1]) return 0;
    return *(volatile uint32_t *)(uintptr_t)p->counter[0]+*(volatile uint32_t *)(uintptr_t)p->counter[1];
}
int pw_native_hooks_owned(const PwNative *p) {
    return p->installed && matches((PwNative *)p) &&
        *(volatile uint32_t *)(uintptr_t)p->hook[0]==p->jump[0] &&
        *(volatile uint32_t *)(uintptr_t)p->hook[1]==p->jump[1];
}
int pw_native_observe(const PwNative *p,unsigned int index,PwGteObservation *out) {
    unsigned int tries,i;uint32_t seq;volatile uint32_t *data;uint32_t values[7];
    if(!out || !p->stub_address || index>1 || p->metrics!=2 || !p->observation[index])return 0;
    data=(volatile uint32_t *)(uintptr_t)p->observation[index];
    for(tries=0;tries<3;++tries) {
        seq=data[7];if(seq&1U)continue;
        for(i=0;i<7;++i)values[i]=data[i+1];
        if(seq==data[7]) {memcpy(out,values,sizeof(*out));return 1;}
    }
    return 0;
}
void pw_native_probe_stop(PwNative *p) {
    unsigned int i;
    if(p->metrics!=2)return;
    for(i=0;i<2;++i)if(p->observation[i]) {
        *(volatile uint32_t *)(uintptr_t)p->observation[i]=0;
        sceKernelDcacheWritebackInvalidateRange((void *)(uintptr_t)p->observation[i],4);
    }
}
void pw_native_presentation(PwNative *p,unsigned int now,int enabled) {
    if(!p->presentation || now-p->last_check<250000U) return;
    p->last_check=now;
    if(enabled && !p->present_installed && !pw_present_install(p)) {
        p->presentation=0;p->present_failed=1;return;
    }
    pw_present_poll(p,enabled);
}
void pw_native_stop(PwNative *p) {
    unsigned int i,flags;
    pw_present_stop(p);
    if(!p->installed) return;
    if(!matches(p)) {p->installed=0;p->reason="POPS module changed before hook withdrawal";return;}
    flags=sceKernelCpuSuspendIntr();
    for(i=0;i<2;++i) {
        if(*(volatile uint32_t *)(uintptr_t)p->hook[i]==p->jump[i]) {
            *(volatile uint32_t *)(uintptr_t)p->hook[i]=0x010B001C;flush(p->hook[i],4);
        } else if(*(volatile uint32_t *)(uintptr_t)p->hook[i]!=0x010B001C)
            p->reason="hook withdrawal ownership conflict; foreign instruction preserved";
    }
    sceKernelCpuResumeIntr(flags);p->installed=0;
    /* A suspended POPS thread may still be inside the stub. Keep this 512/1024-byte
       self-contained allocation until the POPS process/reboot ends; no PRX references. */
    if(!strstr(p->reason,"conflict")) p->reason="hooks withdrawn; in-flight trampoline retained until reboot";
}
